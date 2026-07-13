#include "../include/PosjCD.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <omp.h>
#include <utility>

#include "../include/Aggtree.h"
#include "../include/OIDA.h"
#include "../include/ORcompact.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/JTF-PosjEQ.h"
#include "../include/PrimitiveProfile.h"
#include "../include/JTFMWJ.h"
#include "../include/sgx_profile.h"

namespace
{
double g_lastPosjCDMs = 0.0;
PosjCDTiming g_lastPosjCDTiming;
PosjCDBaselineTiming g_lastPosjCDBaselineTiming;
PosjCDSeqBaselineTiming g_lastPosjCDSeqBaselineTiming;

double profileNowMs()
{
#ifdef SGX_ENCLAVE_BUILD
    return sgxProfileNowMs();
#else
    return std::chrono::duration<double, std::milli>(
               std::chrono::high_resolution_clock::now().time_since_epoch())
        .count();
#endif
}

double elapsedMs(std::chrono::high_resolution_clock::time_point start,
                 std::chrono::high_resolution_clock::time_point end)
{
    return std::chrono::duration<double, std::milli>(end - start).count();
}

bool hasComparisonColumns(const PosjCDBranch &branch)
{
    return branch.centerValueCol >= 0 && branch.childValueCol >= 0;
}

PosjCDComparison canonicalComparison(PosjCDComparison comparison)
{
    if (comparison == PosjCDComparison::Less)
        return PosjCDComparison::LessEqual;
    if (comparison == PosjCDComparison::Greater)
        return PosjCDComparison::GreaterEqual;
    return comparison;
}

bool comparisonMatches(int centerValue, int childValue, PosjCDComparison comparison)
{
    comparison = canonicalComparison(comparison);
    switch (comparison)
    {
    case PosjCDComparison::Equal:
        return centerValue == childValue;
    case PosjCDComparison::Less:
    case PosjCDComparison::LessEqual:
        return centerValue <= childValue;
    case PosjCDComparison::Greater:
    case PosjCDComparison::GreaterEqual:
        return centerValue >= childValue;
    default:
        return false;
    }
}

void setLastPosjCDMs(double ms)
{
#pragma omp critical(PosjCDProfileWrite)
    {
        g_lastPosjCDMs = ms;
    }
}

vector<int> branchDegree(const vector<Table> &tables, int root,
                         const PosjCDBranch &branch, int workerThreads)
{
    if (branch.child < 0 || branch.child >= (int)tables.size())
        return vector<int>(tables[root].size(), 0);

    if (hasComparisonColumns(branch))
    {
        return PosjCD(tables[root], tables[branch.child],
                       branch.centerKeyCol, branch.childKeyCol,
                       branch.centerValueCol, branch.childValueCol,
                       branch.comparison, workerThreads);
    }

    return PosjCD(tables[root], tables[branch.child],
                   branch.centerKeyCol, branch.childKeyCol,
                   PosjCDComparison::Equal, workerThreads);
}

vector<vector<int>> combinedBranchDegrees(const vector<Table> &tables,
                                          int root,
                                          const vector<PosjCDBranch> &branches,
                                          int workerThreads)
{
    const int centerRows = (int)tables[root].size();
    vector<vector<int>> degrees(branches.size(),
                                vector<int>(centerRows, 0));
    long long totalRows64 = (long long)centerRows * branches.size();
    for (const PosjCDBranch &branch : branches)
    {
        if (branch.child < 0 || branch.child >= (int)tables.size())
            return degrees;
        totalRows64 += tables[branch.child].size();
    }
    if (totalRows64 <= 0 || totalRows64 > INT_MAX)
        return degrees;

    int maxRelationRows = centerRows;
    for (const PosjCDBranch &branch : branches)
        maxRelationRows = std::max(maxRelationRows,
                                   (int)tables[branch.child].size());
    if (maxRelationRows >= INT_MAX / 4)
    {
        for (int b = 0; b < (int)branches.size(); ++b)
            degrees[b] = branchDegree(tables, root, branches[b], workerThreads);
        return degrees;
    }
    const int tagBase = maxRelationRows + 1;
    const int totalRows = (int)totalRows64;
    const int rowWidth = 4;
    vector<int> offsets(branches.size() + 1, 0);
    for (int b = 0; b < (int)branches.size(); ++b)
        offsets[b + 1] = offsets[b] + centerRows +
                         (int)tables[branches[b].child].size();

    vector<int> merged((size_t)totalRows * rowWidth, 0);
    int buildThreads = std::max(1, std::min(workerThreads,
                                            (int)branches.size()));
#pragma omp parallel for num_threads(buildThreads) schedule(static)
    for (int b = 0; b < (int)branches.size(); ++b)
    {
        const PosjCDBranch &branch = branches[b];
        const Table &center = tables[root];
        const Table &child = tables[branch.child];
        PosjCDComparison comparison = canonicalComparison(branch.comparison);
        bool compareValues = hasComparisonColumns(branch);
        bool equalValues = compareValues &&
                           comparison == PosjCDComparison::Equal;
        int encodedBranch = b * 2 + (equalValues ? 1 : 0);
        bool reverseValueOrder = compareValues &&
                                 comparison == PosjCDComparison::GreaterEqual;
        int centerTagGroup = 0;
        int childTagGroup = 1;
        int baseRow = offsets[b];

        for (int row = 0; row < centerRows; ++row)
        {
            size_t base = (size_t)(baseRow + row) * rowWidth;
            int value = compareValues ? center[row][branch.centerValueCol] : 0;
            if (reverseValueOrder)
                value = ~value;
            merged[base] = encodedBranch;
            merged[base + 1] = center[row][branch.centerKeyCol];
            merged[base + 2] = compareValues ? value : 0;
            merged[base + 3] = centerTagGroup * tagBase + row;
        }
        for (int row = 0; row < (int)child.size(); ++row)
        {
            size_t base = (size_t)(baseRow + centerRows + row) * rowWidth;
            int value = compareValues ? child[row][branch.childValueCol] : 0;
            if (reverseValueOrder)
                value = ~value;
            merged[base] = encodedBranch;
            merged[base + 1] = child[row][branch.childKeyCol];
            merged[base + 2] = compareValues ? value : 0;
            merged[base + 3] = childTagGroup * tagBase + row;
        }
    }

    ParallelBitonicSorter sorter(std::move(merged), totalRows, rowWidth,
                                 {0, 1, 2, 3}, true,
                                 workerThreads);
    sorter.Sorter();
    merged = sorter.takeSortedFlatData();

    vector<int> sameGroup(totalRows, 0);
    vector<int> childIndicator(totalRows, 0);
#pragma omp parallel for num_threads(workerThreads) schedule(static)
    for (int row = 0; row < totalRows; ++row)
    {
        size_t base = (size_t)row * rowWidth;
        childIndicator[row] = merged[base + 3] >= tagBase;
        if (row > 0)
        {
            size_t prev = base - rowWidth;
            bool equalValueGroup = (merged[base] & 1) != 0;
            sameGroup[row] = merged[base] == merged[prev] &&
                             merged[base + 1] == merged[prev + 1] &&
                             (!equalValueGroup ||
                              merged[base + 2] == merged[prev + 2]);
        }
    }

    // <= uses ascending values; >= reverses both value domains above. In both
    // cases every eligible child is a suffix following its center record, so
    // one aggregation handles ordinary, equality, and ordered branches.
    vector<int> suffix =
        Aggtree(std::move(childIndicator), std::move(sameGroup), 1,
                workerThreads).SuffixTreeRun();
#pragma omp parallel for num_threads(workerThreads) schedule(static)
    for (int row = 0; row < totalRows; ++row)
    {
        size_t base = (size_t)row * rowWidth;
        int tag = merged[base + 3];
        if (tag >= tagBase)
            continue;
        int centerRow = tag;
        int branch = merged[base] >> 1;
        degrees[branch][centerRow] = suffix[row];
    }
    return degrees;
}

vector<vector<int>> computeBranchDegreesWithTiming(const vector<Table> &tables,
                                                   int root,
                                                   const vector<PosjCDBranch> &branches)
{
    vector<vector<int>> thetaW(branches.size(),
                               vector<int>(tables[root].size(), 0));
    g_lastPosjCDTiming.branchDegreeMs.assign(branches.size(), 0.0);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "PosjCD degree: all branches start count=%d",
                 (int)branches.size());
        sgxProfilePrint(buf);
    }
    double degreeStart = profileNowMs();
    int workers = std::max(1, omp_get_max_threads());
    thetaW = combinedBranchDegrees(tables, root, branches, workers);
    g_lastPosjCDTiming.degreeMs = profileNowMs() - degreeStart;
    for (double &branchMs : g_lastPosjCDTiming.branchDegreeMs)
        branchMs = g_lastPosjCDTiming.degreeMs;
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "PosjCD degree: combined done ms=%.2f",
                 g_lastPosjCDTiming.degreeMs);
        sgxProfilePrint(buf);
    }
    return thetaW;
}

vector<int> fullAggregationFlag(int n)
{
    vector<int> flag(n, 1);
    if (n > 0)
        flag[0] = 0;
    return flag;
}

Table sortRows(Table table, vector<int> keyColumns, bool direction,
               int workerThreads)
{
    ParallelBitonicSorter sorter(std::move(table), std::move(keyColumns),
                                 direction, workerThreads);
    sorter.Sorter();
    return sorter.getSortedData();
}

vector<int> equalDegreeFromMerged(Table merged, int workerThreads)
{
    merged = sortRows(std::move(merged), {0, 1}, true, workerThreads);
    vector<int> sameKey(merged.size(), 0);
    vector<int> childIndicator(merged.size(), 0);
    vector<int> degree;

    for (int i = 0; i < (int)merged.size(); ++i)
    {
        sameKey[i] = (i > 0 && merged[i][0] == merged[i - 1][0]) ? 1 : 0;
        childIndicator[i] = merged[i][3];
    }

    vector<int> suffixDegree =
        Aggtree(childIndicator, sameKey, 1, workerThreads).SuffixTreeRun();
    int centerRows = 0;
    for (const auto &row : merged)
        if (row[1] == 0)
            centerRows = std::max(centerRows, row[2] + 1);
    degree.assign(centerRows, 0);

    for (int i = 0; i < (int)merged.size(); ++i)
    {
        if (merged[i][1] == 0)
            degree[merged[i][2]] = suffixDegree[i];
    }
    return degree;
}
}

vector<int> PosjCD(const Table &center,
                    const Table &descriptive,
                    int centerCol,
                    int descriptiveCol,
                    PosjCDComparison comparison,
                    int workerThreads)
{
    auto start = std::chrono::high_resolution_clock::now();
    comparison = canonicalComparison(comparison);
    vector<int> degree(center.size(), 0);
    if (center.empty() || descriptive.empty() || centerCol < 0 || descriptiveCol < 0)
    {
        setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
        return degree;
    }

    Table merged;
    merged.reserve(center.size() + descriptive.size());

    auto pushCenter = [&](int orderForTie) {
        for (int r = 0; r < (int)center.size(); ++r)
            merged.push_back({center[r][centerCol], orderForTie, r, 0});
    };
    auto pushDescriptive = [&](int orderForTie) {
        for (int r = 0; r < (int)descriptive.size(); ++r)
            merged.push_back({descriptive[r][descriptiveCol], orderForTie, r, 1});
    };

    if (comparison == PosjCDComparison::Equal)
    {
        pushCenter(0);
        pushDescriptive(1);
        degree = equalDegreeFromMerged(std::move(merged), workerThreads);
        setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
        return degree;
    }

    bool useSuffix = false;
    switch (comparison)
    {
    case PosjCDComparison::Less:
        pushDescriptive(0);
        pushCenter(1);
        useSuffix = true;
        break;
    case PosjCDComparison::LessEqual:
        pushCenter(0);
        pushDescriptive(1);
        useSuffix = true;
        break;
    case PosjCDComparison::Greater:
        pushCenter(0);
        pushDescriptive(1);
        useSuffix = false;
        break;
    case PosjCDComparison::GreaterEqual:
        pushDescriptive(0);
        pushCenter(1);
        useSuffix = false;
        break;
    case PosjCDComparison::Equal:
        break;
    }

    merged = sortRows(std::move(merged), {0, 1}, true, workerThreads);
    vector<int> childIndicator(merged.size(), 0);
    for (int i = 0; i < (int)merged.size(); ++i)
        childIndicator[i] = merged[i][3];

    vector<int> flag = fullAggregationFlag((int)merged.size());
    vector<int> counts = useSuffix
                             ? Aggtree(childIndicator, flag, 1, workerThreads).SuffixTreeRun()
                             : Aggtree(childIndicator, flag, 0, workerThreads).PrefixTreeRun();

    for (int i = 0; i < (int)merged.size(); ++i)
        if (merged[i][3] == 0)
            degree[merged[i][2]] = counts[i];

    setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
    return degree;
}

vector<int> PosjCD(const Table &center,
                    const Table &descriptive,
                    int centerKeyCol,
                    int descriptiveKeyCol,
                    int centerValueCol,
                    int descriptiveValueCol,
                    PosjCDComparison comparison,
                    int workerThreads)
{
    auto start = std::chrono::high_resolution_clock::now();
    comparison = canonicalComparison(comparison);
    vector<int> degree(center.size(), 0);
    if (center.empty() || descriptive.empty() ||
        centerKeyCol < 0 || descriptiveKeyCol < 0 ||
        centerValueCol < 0 || descriptiveValueCol < 0)
    {
        setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
        return degree;
    }

    if (comparison == PosjCDComparison::Equal)
    {
        Table merged;
        merged.reserve(center.size() + descriptive.size());
        for (int r = 0; r < (int)center.size(); ++r)
            merged.push_back({center[r][centerKeyCol], center[r][centerValueCol], 0, r, 0});
        for (int r = 0; r < (int)descriptive.size(); ++r)
            merged.push_back({descriptive[r][descriptiveKeyCol],
                              descriptive[r][descriptiveValueCol], 1, r, 1});

        merged = sortRows(std::move(merged), {0, 1, 2}, true, workerThreads);
        vector<int> sameKeyValue(merged.size(), 0);
        vector<int> childIndicator(merged.size(), 0);
        for (int i = 0; i < (int)merged.size(); ++i)
        {
            sameKeyValue[i] = (i > 0 &&
                               merged[i][0] == merged[i - 1][0] &&
                               merged[i][1] == merged[i - 1][1])
                                  ? 1
                                  : 0;
            childIndicator[i] = merged[i][4];
        }

        vector<int> suffixDegree =
            Aggtree(childIndicator, sameKeyValue, 1, workerThreads).SuffixTreeRun();
        for (int i = 0; i < (int)merged.size(); ++i)
            if (merged[i][4] == 0)
                degree[merged[i][3]] = suffixDegree[i];
        setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
        return degree;
    }

    Table merged;
    merged.reserve(center.size() + descriptive.size());
    auto pushCenter = [&](int orderForTie) {
        for (int r = 0; r < (int)center.size(); ++r)
            merged.push_back({center[r][centerKeyCol], center[r][centerValueCol],
                              orderForTie, r, 0});
    };
    auto pushDescriptive = [&](int orderForTie) {
        for (int r = 0; r < (int)descriptive.size(); ++r)
            merged.push_back({descriptive[r][descriptiveKeyCol],
                              descriptive[r][descriptiveValueCol], orderForTie, r, 1});
    };

    bool useSuffix = false;
    switch (comparison)
    {
    case PosjCDComparison::Less:
        pushDescriptive(0);
        pushCenter(1);
        useSuffix = true;
        break;
    case PosjCDComparison::LessEqual:
        pushCenter(0);
        pushDescriptive(1);
        useSuffix = true;
        break;
    case PosjCDComparison::Greater:
        pushCenter(0);
        pushDescriptive(1);
        useSuffix = false;
        break;
    case PosjCDComparison::GreaterEqual:
        pushDescriptive(0);
        pushCenter(1);
        useSuffix = false;
        break;
    case PosjCDComparison::Equal:
        break;
    }

    merged = sortRows(std::move(merged), {0, 1, 2}, true, workerThreads);
    vector<int> sameKey(merged.size(), 0);
    vector<int> childIndicator(merged.size(), 0);
    for (int i = 0; i < (int)merged.size(); ++i)
    {
        sameKey[i] = (i > 0 && merged[i][0] == merged[i - 1][0]) ? 1 : 0;
        childIndicator[i] = merged[i][4];
    }

    vector<int> counts = useSuffix
                             ? Aggtree(childIndicator, sameKey, 1, workerThreads).SuffixTreeRun()
                             : Aggtree(childIndicator, sameKey, 0, workerThreads).PrefixTreeRun();

    for (int i = 0; i < (int)merged.size(); ++i)
        if (merged[i][4] == 0)
            degree[merged[i][3]] = counts[i];

    setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
    return degree;
}

Table PosjCD(const vector<Table> &tables,
              int root,
              const vector<PosjCDBranch> &branches,
              int materializedOutputRows)
{
    auto start = std::chrono::high_resolution_clock::now();
    g_lastPosjCDTiming = {};
    if (root < 0 || root >= (int)tables.size())
    {
        setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
        return Table();
    }

    // Algorithm 3, lines 3-5 and 22-26: compute each branch width Theta_i.W
    // and pass the resulting Delta/Suff information to Algorithm 1 (OPROP).
    vector<vector<int>> thetaW = computeBranchDegreesWithTiming(tables, root, branches);

    auto oidaStart = std::chrono::high_resolution_clock::now();
    Table output = OIDA(tables, root, branches, thetaW, materializedOutputRows);
    g_lastPosjCDTiming.oidaMs =
        elapsedMs(oidaStart, std::chrono::high_resolution_clock::now());
    setLastPosjCDMs(elapsedMs(start, std::chrono::high_resolution_clock::now()));
    return output;
}

PosjCDFlatResult PosjCDFlat(const vector<Table> &tables,
                             int root,
                             const vector<PosjCDBranch> &branches)
{
    double start = profileNowMs();
    g_lastPosjCDTiming = {};
    int previousPrimitivePhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(PrimitivePhasePosjCDDegree);
    sgxProfilePrint("PosjCDFlat: degree stage start");
    vector<vector<int>> thetaW = computeBranchDegreesWithTiming(tables, root, branches);
    setPrimitiveProfilePhase(PrimitivePhasePosjCDOIDA);
    sgxProfilePrint("PosjCDFlat: OIDAFlat start");
    double oidaStart = profileNowMs();
    PosjCDFlatResult result = OIDAFlat(tables, root, branches, thetaW);
    g_lastPosjCDTiming.oidaMs = profileNowMs() - oidaStart;
    if (g_lastPosjCDTiming.oidaMs <= 0.0)
        g_lastPosjCDTiming.oidaMs = getLastOIDAMs();
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "PosjCDFlat: OIDAFlat done ms=%.2f rows=%lld cols=%d",
                 g_lastPosjCDTiming.oidaMs, result.rows, result.cols);
        sgxProfilePrint(buf);
    }
    double totalMs = profileNowMs() - start;
    if (totalMs <= 0.0)
        totalMs = g_lastPosjCDTiming.degreeMs + g_lastPosjCDTiming.oidaMs;
    setLastPosjCDMs(totalMs);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "PosjCDFlat: total done ms=%.2f",
                 g_lastPosjCDMs);
        sgxProfilePrint(buf);
    }
    setPrimitiveProfilePhase(previousPrimitivePhase);
    return result;
}

PosjCDFlatResult PosjCDViaJTFPosjEQCompact(const vector<Table> &tables,
                                         int root,
                                         const vector<PosjCDBranch> &branches)
{
    PosjCDFlatResult result;
    g_lastPosjCDBaselineTiming = {};
    if (root < 0 || root >= (int)tables.size())
        return result;

    double totalStart = profileNowMs();
    int n = (int)tables.size();
    vector<int> parent(n, root);
    vector<int> joinColInParent(n, -1);
    vector<int> joinColInChild(n, -1);
    vector<int> tableKeys(n, 0);
    parent[root] = -1;
    for (int table = 0; table < n; ++table)
        tableKeys[table] = tables[table].empty() ? 0 : (int)tables[table][0].size();
    for (const PosjCDBranch &branch : branches)
    {
        if (branch.child < 0 || branch.child >= n)
            continue;
        parent[branch.child] = root;
        joinColInParent[branch.child] = branch.centerKeyCol;
        joinColInChild[branch.child] = branch.childKeyCol;
    }

    sgxProfilePrint("PosjCD baseline: JTF-PosjEQ equality join start");
    double jtfPosjEQStart = profileNowMs();
    Table joined = JTFPosjEQWithProfilePhases(
        tables, parent, root, joinColInParent, joinColInChild, tableKeys, 1,
        PrimitivePhasePosjCDBaselineDegree,
        PrimitivePhasePosjCDBaselineOIDA);
    double jtfPosjEQEnd = profileNowMs();
    g_lastPosjCDBaselineTiming.jtfPosjEQMs = jtfPosjEQEnd - jtfPosjEQStart;
    g_lastPosjCDBaselineTiming.jtfPosjEQDegreeMs = getLastJTFPosjEQDegreeMs();
    g_lastPosjCDBaselineTiming.jtfPosjEQOIDAMs = getLastOIDAMs();
    g_lastPosjCDBaselineTiming.equalityRows = (long long)joined.size();
    {
        char buf[176];
        snprintf(buf, sizeof(buf),
                 "PosjCD baseline: JTF-PosjEQ equality join done ms=%.2f rows=%lld",
                 g_lastPosjCDBaselineTiming.jtfPosjEQMs,
                 g_lastPosjCDBaselineTiming.equalityRows);
        sgxProfilePrint(buf);
    }

    vector<int> tableOffset(n, -1);
    tableOffset[root] = 0;
    int outputCols = tableKeys[root];
    for (int table = 0; table < n; ++table)
    {
        if (table == root || parent[table] != root)
            continue;
        tableOffset[table] = outputCols;
        outputCols += tableKeys[table];
    }

    sgxProfilePrint("PosjCD baseline: predicate marking start");
    double predicateStart = profileNowMs();
    vector<int> marker(joined.size(), 0);
    long long keptRows = 0;
#pragma omp parallel for reduction(+ : keptRows) schedule(static)
    for (int row = 0; row < (int)joined.size(); ++row)
    {
        bool keep = true;
        for (const PosjCDBranch &branch : branches)
        {
            if (!hasComparisonColumns(branch))
                continue;
            int childBase = branch.child >= 0 && branch.child < n
                                ? tableOffset[branch.child]
                                : -1;
            int centerCol = branch.centerValueCol;
            int childCol = childBase < 0 ? -1 : childBase + branch.childValueCol;
            if (centerCol < 0 || childCol < 0 ||
                centerCol >= (int)joined[row].size() ||
                childCol >= (int)joined[row].size() ||
                !comparisonMatches(joined[row][centerCol], joined[row][childCol],
                                   branch.comparison))
            {
                keep = false;
                break;
            }
        }
        marker[row] = keep ? 1 : 0;
        keptRows += keep ? 1 : 0;
    }
    double predicateEnd = profileNowMs();
    g_lastPosjCDBaselineTiming.predicateMs = predicateEnd - predicateStart;
    {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "PosjCD baseline: predicate marking done ms=%.2f kept=%lld",
                 g_lastPosjCDBaselineTiming.predicateMs, keptRows);
        sgxProfilePrint(buf);
    }

    sgxProfilePrint("PosjCD baseline: compact start");
    int previousPrimitivePhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(PrimitivePhasePosjCDBaselineCompact);
    double compactStart = profileNowMs();
    ObliCompact().ORCompact(joined, marker, 0, (int)joined.size());
    joined.resize((size_t)keptRows);
    double compactEnd = profileNowMs();
    setPrimitiveProfilePhase(previousPrimitivePhase);
    g_lastPosjCDBaselineTiming.compactMs = compactEnd - compactStart;
    g_lastPosjCDBaselineTiming.totalMs = compactEnd - totalStart;
    {
        char buf[176];
        snprintf(buf, sizeof(buf),
                 "PosjCD baseline: compact done ms=%.2f resultRows=%lld total=%.2f",
                 g_lastPosjCDBaselineTiming.compactMs, keptRows,
                 g_lastPosjCDBaselineTiming.totalMs);
        sgxProfilePrint(buf);
    }

    result.rows = keptRows;
    result.cols = outputCols;
    return result;
}

PosjCDFlatResult PosjCDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const vector<PosjCDBranch> &branches,
                                          int equalityRows)
{
    PosjCDFlatResult result;
    g_lastPosjCDSeqBaselineTiming = {};
    if (root < 0 || root >= (int)tables.size() || equalityRows <= 0)
        return result;

    double totalStart = profileNowMs();
    int n = (int)tables.size();
    vector<int> parent(n, root);
    vector<int> joinColInParent(n, -1);
    vector<int> joinColInChild(n, -1);
    vector<int> tableKeys(n, 0);
    parent[root] = -1;
    for (int table = 0; table < n; ++table)
        tableKeys[table] = tables[table].empty() ? 0 : (int)tables[table][0].size();
    for (const PosjCDBranch &branch : branches)
    {
        if (branch.child < 0 || branch.child >= n)
            continue;
        parent[branch.child] = root;
        joinColInParent[branch.child] = branch.centerKeyCol;
        joinColInChild[branch.child] = branch.childKeyCol;
    }

    double seqStart = profileNowMs();
    Table joined = JTFMWJWithProfilePhases(
        tables, parent, root, joinColInParent, joinColInChild, equalityRows,
        PrimitivePhasePosjCDSeqUpFilter,
        PrimitivePhasePosjCDSeqDownFilter,
        PrimitivePhasePosjCDSeqJoin);
    double seqEnd = profileNowMs();
    g_lastPosjCDSeqBaselineTiming.seqMs = seqEnd - seqStart;
    g_lastPosjCDSeqBaselineTiming.seqUpMs = getLastJTFMWJUpFilterMs();
    g_lastPosjCDSeqBaselineTiming.seqDownMs = getLastJTFMWJDownFilterMs();
    g_lastPosjCDSeqBaselineTiming.seqJoinMs = getLastJTFMWJMs();

    vector<int> tableOffset(n, -1);
    tableOffset[root] = 0;
    int outputCols = tableKeys[root];
    for (int table = 0; table < n; ++table)
    {
        if (table == root || parent[table] != root)
            continue;
        tableOffset[table] = outputCols;
        outputCols += tableKeys[table];
    }

    double predicateStart = profileNowMs();
    vector<int> marker(joined.size(), 0);
    long long keptRows = 0;
#pragma omp parallel for reduction(+ : keptRows) schedule(static)
    for (int row = 0; row < (int)joined.size(); ++row)
    {
        bool keep = true;
        for (const PosjCDBranch &branch : branches)
        {
            if (!hasComparisonColumns(branch))
                continue;
            int childBase = branch.child >= 0 && branch.child < n
                                ? tableOffset[branch.child]
                                : -1;
            int centerCol = branch.centerValueCol;
            int childCol = childBase < 0 ? -1 : childBase + branch.childValueCol;
            if (centerCol < 0 || childCol < 0 ||
                centerCol >= (int)joined[row].size() ||
                childCol >= (int)joined[row].size() ||
                !comparisonMatches(joined[row][centerCol], joined[row][childCol],
                                   branch.comparison))
            {
                keep = false;
                break;
            }
        }
        marker[row] = keep ? 1 : 0;
        keptRows += keep ? 1 : 0;
    }
    double predicateEnd = profileNowMs();
    g_lastPosjCDSeqBaselineTiming.predicateMs = predicateEnd - predicateStart;

    int previousPrimitivePhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(PrimitivePhasePosjCDSeqCompact);
    double compactStart = profileNowMs();
    ObliCompact().ORCompact(joined, marker, 0, (int)joined.size());
    joined.resize((size_t)keptRows);
    double compactEnd = profileNowMs();
    setPrimitiveProfilePhase(previousPrimitivePhase);
    g_lastPosjCDSeqBaselineTiming.compactMs = compactEnd - compactStart;
    g_lastPosjCDSeqBaselineTiming.totalMs = compactEnd - totalStart;

    result.rows = keptRows;
    result.cols = outputCols;
    return result;
}


double getLastPosjCDMs()
{
    return g_lastPosjCDMs;
}

PosjCDTiming getLastPosjCDTiming()
{
    return g_lastPosjCDTiming;
}

PosjCDBaselineTiming getLastPosjCDBaselineTiming()
{
    return g_lastPosjCDBaselineTiming;
}

PosjCDSeqBaselineTiming getLastPosjCDSeqBaselineTiming()
{
    return g_lastPosjCDSeqBaselineTiming;
}
