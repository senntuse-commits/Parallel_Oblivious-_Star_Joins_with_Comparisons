#include "../include/OIDA.h"

#include <algorithm>
#include <climits>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <omp.h>

#include "../include/Aggtree.h"
#include "../include/ObliViatorExpand.h"
#include "../include/ORcompact.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/sgx_profile.h"
#include "../include/TopDown.h"

namespace
{
double g_lastOIDAMs = 0.0;
long long g_lastOIDARowsFromDelta = 0;
OIDATiming g_lastOIDATiming;

double nowMs()
{
#ifdef SGX_ENCLAVE_BUILD
    return sgxProfileNowMs();
#else
    return std::chrono::duration<double, std::milli>(
               std::chrono::high_resolution_clock::now().time_since_epoch())
        .count();
#endif
}

double elapsedMs(double start, double end)
{
    return end - start;
}

bool compareValues(int centerValue, int childValue, PosjCDComparison comparison)
{
    if (comparison == PosjCDComparison::Less)
        comparison = PosjCDComparison::LessEqual;
    else if (comparison == PosjCDComparison::Greater)
        comparison = PosjCDComparison::GreaterEqual;

    switch (comparison)
    {
    case PosjCDComparison::Equal:
        return centerValue == childValue;
    case PosjCDComparison::Less:
        return centerValue < childValue;
    case PosjCDComparison::LessEqual:
        return centerValue <= childValue;
    case PosjCDComparison::Greater:
        return centerValue > childValue;
    case PosjCDComparison::GreaterEqual:
        return centerValue >= childValue;
    default:
        return false;
    }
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

vector<int> obliviousSortFlat(vector<int> rows, int rowCount, int rowWidth,
                              vector<int> keyColumns)
{
    ParallelBitonicSorter sorter(std::move(rows), rowCount, rowWidth,
                                 std::move(keyColumns), true);
    sorter.Sorter();
    return sorter.takeSortedFlatData();
}

int jtfPosjEQEffectiveWorkers()
{
    return std::max(1, omp_get_max_threads());
}

#if 0
bool validColumn(const Table &table, int row, int col)
{
    return row >= 0 && row < (int)table.size() &&
           col >= 0 && col < (int)table[row].size();
}

bool cpBranchMatches(const vector<Table> &tables,
                     int root,
                     int centerRow,
                     int childRow,
                     const PosjCDBranch &branch)
{
    if (root < 0 || root >= (int)tables.size() ||
        branch.child < 0 || branch.child >= (int)tables.size())
    {
        return false;
    }

    if (!validColumn(tables[root], centerRow, branch.centerKeyCol) ||
        !validColumn(tables[branch.child], childRow, branch.childKeyCol))
    {
        return false;
    }

    if (tables[root][centerRow][branch.centerKeyCol] !=
        tables[branch.child][childRow][branch.childKeyCol])
    {
        return false;
    }

    if (!hasComparisonColumns(branch))
        return true;

    if (!validColumn(tables[root], centerRow, branch.centerValueCol) ||
        !validColumn(tables[branch.child], childRow, branch.childValueCol))
    {
        return false;
    }

    return compareValues(tables[root][centerRow][branch.centerValueCol],
                         tables[branch.child][childRow][branch.childValueCol],
                         branch.comparison);
}
#endif

int cpJoinedColumnCount(const vector<Table> &tables,
                        int root,
                        const vector<PosjCDBranch> &branches)
{
    int cols = tables[root].empty() ? 0 : (int)tables[root][0].size();
    for (const PosjCDBranch &branch : branches)
    {
        if (branch.child >= 0 && branch.child < (int)tables.size() &&
            !tables[branch.child].empty())
        {
            cols += (int)tables[branch.child][0].size();
        }
    }
    return cols;
}

#if 0
struct CPBranchMatches
{
    vector<long long> offsets;
    vector<int> rows;
};

using CPMatches = vector<CPBranchMatches>;

struct CPChildKeyIndex
{
    bool denseUnique = false;
    int minKey = 0;
    vector<int> denseRows;
    std::unordered_map<int, vector<int>> sparseRows;
};

void fillCPFlatRow(int *data,
                   long long outputRow,
                   int outputCols,
                   const vector<Table> &tables,
                   int root,
                   int centerRow,
                   const vector<PosjCDBranch> &branches,
                   const CPMatches &matches,
                   const vector<int> &ranks)
{
    long long pos = outputRow * outputCols;
    auto append = [&](const vector<int> &tuple) {
        for (int value : tuple)
            data[pos++] = value;
    };

    append(tables[root][centerRow]);
    for (int b = 0; b < (int)branches.size(); ++b)
    {
        long long matchPos = matches[b].offsets[centerRow] + ranks[b];
        append(tables[branches[b].child][matches[b].rows[(size_t)matchPos]]);
    }
}

CPMatches buildCPMatches(const vector<Table> &tables,
                         int root,
                         const vector<PosjCDBranch> &branches,
                         const vector<vector<int>> &thetaW,
                         vector<vector<int>> &width)
{
    const int centerRows = (int)tables[root].size();
    const int branchCount = (int)branches.size();
    CPMatches matches(branchCount);
    width.assign(branchCount, vector<int>(centerRows, 0));
    vector<CPChildKeyIndex> indexes(branchCount);

#pragma omp parallel for schedule(static) if (branchCount > 1)
    for (int b = 0; b < branchCount; ++b)
    {
        const PosjCDBranch &branch = branches[b];
        if (branch.child < 0 || branch.child >= (int)tables.size())
            continue;

        const Table &child = tables[branch.child];
        CPChildKeyIndex &index = indexes[b];
        int minKey = INT_MAX;
        int maxKey = INT_MIN;
        int validRows = 0;
        for (int childRow = 0; childRow < (int)child.size(); ++childRow)
        {
            if (!validColumn(child, childRow, branch.childKeyCol))
                continue;
            int key = child[childRow][branch.childKeyCol];
            minKey = std::min(minKey, key);
            maxKey = std::max(maxKey, key);
            ++validRows;
        }

        long long span = validRows > 0 ? (long long)maxKey - minKey + 1 : 0;
        bool tryDense = span > 0 && span <= std::max<long long>(1024, (long long)validRows * 2);
        if (tryDense)
        {
            index.minKey = minKey;
            index.denseRows.assign((size_t)span, -1);
            bool unique = true;
            for (int childRow = 0; childRow < (int)child.size(); ++childRow)
            {
                if (!validColumn(child, childRow, branch.childKeyCol))
                    continue;
                size_t slot = (size_t)(child[childRow][branch.childKeyCol] - minKey);
                if (index.denseRows[slot] >= 0)
                {
                    unique = false;
                    break;
                }
                index.denseRows[slot] = childRow;
            }
            index.denseUnique = unique;
            if (unique)
                continue;
            index.denseRows.clear();
        }

        index.sparseRows.reserve((size_t)validRows);
        for (int childRow = 0; childRow < (int)child.size(); ++childRow)
        {
            if (!validColumn(child, childRow, branch.childKeyCol))
                continue;
            index.sparseRows[child[childRow][branch.childKeyCol]].push_back(childRow);
        }
    }

    for (int b = 0; b < branchCount; ++b)
    {
        matches[b].offsets.assign((size_t)centerRows + 1, 0);
        for (int u = 0; u < centerRows; ++u)
        {
            int count = b < (int)thetaW.size() && u < (int)thetaW[b].size()
                            ? thetaW[b][u]
                            : 0;
            width[b][u] = count;
            matches[b].offsets[(size_t)u + 1] = matches[b].offsets[u] + count;
        }
        matches[b].rows.resize((size_t)matches[b].offsets[centerRows]);
    }

#pragma omp parallel for collapse(2) schedule(static)
    for (int b = 0; b < branchCount; ++b)
    {
        for (int u = 0; u < centerRows; ++u)
        {
            const PosjCDBranch &branch = branches[b];
            if (!validColumn(tables[root], u, branch.centerKeyCol))
                continue;

            const CPChildKeyIndex &index = indexes[b];
            int key = tables[root][u][branch.centerKeyCol];
            long long write = matches[b].offsets[u];
            long long end = matches[b].offsets[(size_t)u + 1];
            auto appendMatch = [&](int childRow) {
                if (write < end && cpBranchMatches(tables, root, u, childRow, branch))
                    matches[b].rows[(size_t)write++] = childRow;
            };

            if (index.denseUnique)
            {
                long long slot = (long long)key - index.minKey;
                if (slot >= 0 && slot < (long long)index.denseRows.size())
                {
                    int childRow = index.denseRows[(size_t)slot];
                    if (childRow >= 0)
                        appendMatch(childRow);
                }
            }
            else
            {
                const auto found = index.sparseRows.find(key);
                if (found != index.sparseRows.end())
                    for (int childRow : found->second)
                        appendMatch(childRow);
            }
        }
    }
    return matches;
}
#endif

}

static Table OIDAPosition(vector<Table> tables,
                           const vector<int> &parent,
                           int root,
                           const vector<int> &joinColInParent,
                           const vector<int> &joinColInChild,
                           const vector<int> &tableKeys,
                           const vector<vector<int>> &delta,
                           int materializedOutputRows,
                           TopDownFlatResult *flatOutput)
{
    double start = nowMs();
    g_lastOIDATiming = {};
    g_lastOIDARowsFromDelta = 0;
    Table result;
    if (root < 0 || root >= (int)tables.size() || tables[root].empty())
    {
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return result;
    }

    vector<int> children;
    for (int child = 0; child < (int)parent.size(); ++child)
        if (child != root && parent[child] == root)
            children.push_back(child);
    if (children.empty())
    {
        result = tables[root];
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return result;
    }

    const int centerRows = (int)tables[root].size();
    vector<int> outputDegree(centerRows, 0);
    vector<int> flag(centerRows, 1);
    flag[0] = 0;

    double deltaStart = nowMs();
    long long totalRows = 0;
#pragma omp parallel for reduction(+ : totalRows) schedule(static)
    for (int u = 0; u < centerRows; ++u)
    {
        long long product = 1;
        for (int child : children)
        {
            int degree = (child < (int)delta.size() &&
                          u < (int)delta[child].size())
                             ? delta[child][u]
                             : 0;
            product *= degree;
            if (product <= 0)
                break;
            if (product > INT_MAX)
            {
                product = INT_MAX;
                break;
            }
        }
        outputDegree[u] = (int)product;
        totalRows += product;
    }
    g_lastOIDARowsFromDelta = totalRows;
    if (totalRows <= 0)
    {
        g_lastOIDATiming.deltaMs = elapsedMs(deltaStart, nowMs());
        g_lastOIDATiming.prepareMs = elapsedMs(start, nowMs());
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return result;
    }
    vector<int> startPosition = Aggtree(outputDegree, flag, 1).PrefixTreeRun();
    double deltaEnd = nowMs();
    g_lastOIDATiming.deltaMs = elapsedMs(deltaStart, deltaEnd);

    // Algorithm 1 line 8: C0 <- OEXPAND(T0, Delta). The extra columns are the
    // state consumed by the existing position-propagation implementation:
    // per-child widths, Delta, b, P, and lambda.
    double buildStart = nowMs();
    Table expandInput;
    vector<int> expansion;
    expandInput.reserve(centerRows);
    expansion.reserve(centerRows);
    for (int u = 0; u < centerRows; ++u)
    {
        if (outputDegree[u] <= 0)
            continue;

        vector<int> row = tables[root][u];
        for (int child : children)
            row.push_back(delta[child][u]);
        row.push_back(outputDegree[u]);
        row.push_back(startPosition[u]);
        row.push_back(0);
        row.push_back(1);
        expandInput.push_back(std::move(row));
        expansion.push_back(outputDegree[u]);
    }
    double buildEnd = nowMs();
    g_lastOIDATiming.buildExpandInputMs = elapsedMs(buildStart, buildEnd);
    g_lastOIDATiming.prepareMs = elapsedMs(start, buildEnd);

    double expandStart = nowMs();
    g_lastOIDATiming.expandThreads = jtfPosjEQEffectiveWorkers();
    Table expandedCenter;
    if (!expandInput.empty())
    {
        ObliViatorExpand expander(std::move(expandInput), std::move(expansion));
        expandedCenter = expander.getResult();
    }
    double expandEnd = nowMs();
    g_lastOIDATiming.expandMs = elapsedMs(expandStart, expandEnd);

    const int realRows = (int)expandedCenter.size();
    const int pCol = expandedCenter.empty() ? -1 : (int)expandedCenter[0].size() - 2;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < realRows; ++i)
        expandedCenter[i][pCol] = i + 1;

    if (materializedOutputRows > realRows)
    {
        constexpr int DummyValue = 100000007;
        const int originalCols = (int)tables[root][0].size();
        const int rowWidth = originalCols + (int)children.size() + 4;
        const int deltaCol = originalCols + (int)children.size();
        const int bCol = deltaCol + 1;
        const int paddedPCol = deltaCol + 2;
        const int lambdaCol = deltaCol + 3;
        expandedCenter.resize(materializedOutputRows, vector<int>(rowWidth, 0));
#pragma omp parallel for schedule(static)
        for (int i = realRows; i < materializedOutputRows; ++i)
        {
            for (int col = 0; col < originalCols; ++col)
                expandedCenter[i][col] = DummyValue;
            expandedCenter[i][deltaCol] = 0;
            expandedCenter[i][bCol] = i + 1;
            expandedCenter[i][paddedPCol] = i + 1;
            expandedCenter[i][lambdaCol] = 1;
        }
    }

    tables[root] = std::move(expandedCenter);
    double materializeStart = nowMs();
    // Position propagation is intentionally delegated to TopDown itself. This
    // keeps OSORT, OCOMPACT, DupAggtree, and every intermediate row layout on
    // exactly the same implementation used by the original TopDown pipeline.
    if (!tables[root].empty())
    {
        if (flatOutput)
            *flatOutput = topDownFlat(tables, parent, root, joinColInParent,
                                      joinColInChild, tableKeys);
        else
            result = topDown(tables, parent, root, joinColInParent,
                             joinColInChild, tableKeys);
    }
    double materializeEnd = nowMs();
    g_lastOIDATiming.materializeMs = elapsedMs(materializeStart, materializeEnd);
    g_lastOIDATiming.materializeThreads = omp_get_max_threads();

    g_lastOIDAMs = elapsedMs(start, nowMs());
    return result;
}

Table OIDA(vector<Table> tables,
            const vector<int> &parent,
            int root,
            const vector<int> &joinColInParent,
            const vector<int> &joinColInChild,
            const vector<int> &tableKeys,
            const vector<vector<int>> &delta,
            int materializedOutputRows)
{
    return OIDAPosition(std::move(tables), parent, root, joinColInParent,
                         joinColInChild, tableKeys, delta,
                         materializedOutputRows, nullptr);
}

#if 0
static Table OIDAIndexedLegacy(const vector<Table> &tables,
                                int root,
                                const vector<PosjCDBranch> &branches,
                                const vector<vector<int>> &thetaW,
                                int materializedOutputRows)
{
    double start = nowMs();
    g_lastOIDATiming = {};
    Table output;
    if (root < 0 || root >= (int)tables.size())
    {
        g_lastOIDARowsFromDelta = 0;
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return output;
    }

    const int centerRows = (int)tables[root].size();
    if (branches.empty())
    {
        output = tables[root];
        if (materializedOutputRows > 0 && (int)output.size() > materializedOutputRows)
            output.resize(materializedOutputRows);
        g_lastOIDARowsFromDelta = (long long)output.size();
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return output;
    }

    vector<vector<int>> width;
    double matchStart = nowMs();
    CPMatches matches = buildCPMatches(tables, root, branches, thetaW, width);
    double matchEnd = nowMs();
    g_lastOIDATiming.matchMs = elapsedMs(matchStart, matchEnd);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): match build done ms=%.2f",
                 g_lastOIDATiming.matchMs);
        sgxProfilePrint(buf);
    }

    vector<long long> delta(centerRows, 0);
    vector<int> deltaInt(centerRows, 0);
    long long totalRowsFromDelta = 0;
    double deltaStart = nowMs();
#pragma omp parallel for reduction(+ : totalRowsFromDelta) schedule(static)
    for (int u = 0; u < centerRows; ++u)
    {
        long long product = 1;
        for (int b = 0; b < (int)branches.size(); ++b)
        {
            product *= width[b][u];
            if (product == 0)
                break;
        }
        delta[u] = product;
        totalRowsFromDelta += product;
        deltaInt[u] = product > INT32_MAX ? INT32_MAX : (int)product;
    }
    double deltaEnd = nowMs();
    g_lastOIDATiming.deltaMs = elapsedMs(deltaStart, deltaEnd);
    g_lastOIDARowsFromDelta = totalRowsFromDelta;
    double prepareEnd = nowMs();
    g_lastOIDATiming.prepareMs = elapsedMs(start, prepareEnd);

    if (g_lastOIDARowsFromDelta <= 0)
    {
        g_lastOIDAMs = elapsedMs(start, nowMs());
        return output;
    }

    // Algorithm 1 line 8: C0 <- OEXPAND(T0, Delta). Append an internal center
    // row id before expansion so the following rank propagation can recover u.
    double buildExpandInputStart = nowMs();
    Table expandInput;
    expandInput.reserve(centerRows);
    for (int u = 0; u < centerRows; ++u)
    {
        vector<int> row = tables[root][u];
        row.push_back(u);
        expandInput.push_back(std::move(row));
    }
    double buildExpandInputEnd = nowMs();
    g_lastOIDATiming.buildExpandInputMs =
        elapsedMs(buildExpandInputStart, buildExpandInputEnd);
    double expandStart = nowMs();
    int requestedThreads = omp_get_max_threads();
    g_lastOIDATiming.expandThreads = jtfPosjEQEffectiveWorkers();
    {
        ObliViatorExpand expander(std::move(expandInput), std::move(deltaInt));
        Table expandedCenter = expander.getResult();
    }
    double expandEnd = nowMs();
    g_lastOIDATiming.expandMs = elapsedMs(expandStart, expandEnd);

    vector<long long> offsets(centerRows + 1, 0);
    double offsetStart = nowMs();
    for (int u = 0; u < centerRows; ++u)
        offsets[u + 1] = offsets[u] + delta[u];
    double offsetEnd = nowMs();
    g_lastOIDATiming.offsetMs = elapsedMs(offsetStart, offsetEnd);

    long long outputRows = g_lastOIDARowsFromDelta;
    if (materializedOutputRows > 0)
        outputRows = std::min<long long>(outputRows, materializedOutputRows);
    double allocateStart = nowMs();
    output.resize((size_t)outputRows);
    double allocateEnd = nowMs();
    g_lastOIDATiming.allocateMs = elapsedMs(allocateStart, allocateEnd);

    double materializeStart = nowMs();
    g_lastOIDATiming.materializeThreads = requestedThreads;
#pragma omp parallel for schedule(monotonic : dynamic, 1)
    for (int u = 0; u < centerRows; ++u)
    {
        long long beginRow = offsets[u];
        long long endRow = std::min(offsets[u + 1], outputRows);
        if (beginRow >= endRow)
            continue;

        vector<long long> suffix(branches.size(), 1);
        for (int b = (int)branches.size() - 2; b >= 0; --b)
            suffix[b] = suffix[b + 1] * width[b + 1][u];

        for (long long p = 0; p < endRow - beginRow; ++p)
        {
            vector<int> row = tables[root][u];
            bool valid = true;
            for (int b = 0; b < (int)branches.size(); ++b)
            {
                int w = width[b][u];
                long long matchCount = matches[b].offsets[(size_t)u + 1] -
                                       matches[b].offsets[u];
                if (w <= 0 || matchCount <= 0)
                {
                    valid = false;
                    break;
                }

                int rank = (int)((p / suffix[b]) % w);
                if (rank < 0 || rank >= matchCount)
                {
                    valid = false;
                    break;
                }

                const Table &child = tables[branches[b].child];
                long long matchPos = matches[b].offsets[u] + rank;
                const vector<int> &childTuple = child[matches[b].rows[(size_t)matchPos]];
                row.insert(row.end(), childTuple.begin(), childTuple.end());
            }

            if (valid)
                output[(size_t)(beginRow + p)] = std::move(row);
        }
    }
    double materializeEnd = nowMs();
    g_lastOIDATiming.materializeMs = elapsedMs(materializeStart, materializeEnd);

    g_lastOIDAMs = elapsedMs(start, nowMs());
    return output;
}
#endif

#if 0
static PosjCDFlatResult OIDAFlatIndexedLegacy(const vector<Table> &tables,
                                                int root,
                                                const vector<PosjCDBranch> &branches,
                                                const vector<vector<int>> &thetaW)
{
    double start = nowMs();
    g_lastOIDATiming = {};
    PosjCDFlatResult result;
    if (root < 0 || root >= (int)tables.size() || branches.empty())
        return result;

    const int centerRows = (int)tables[root].size();
    vector<vector<int>> width;
    double matchStart = nowMs();
    CPMatches matches = buildCPMatches(tables, root, branches, thetaW, width);
    double matchEnd = nowMs();
    g_lastOIDATiming.matchMs = elapsedMs(matchStart, matchEnd);

    vector<long long> delta(centerRows, 0);
    vector<int> deltaInt(centerRows, 0);
    long long totalRows = 0;
    double deltaStart = nowMs();
#pragma omp parallel for reduction(+ : totalRows) schedule(static)
    for (int u = 0; u < centerRows; ++u)
    {
        long long product = 1;
        for (int b = 0; b < (int)branches.size(); ++b)
        {
            product *= width[b][u];
            if (product == 0)
                break;
        }
        delta[u] = product;
        deltaInt[u] = product > INT32_MAX ? INT32_MAX : (int)product;
        totalRows += product;
    }
    double deltaEnd = nowMs();
    g_lastOIDATiming.deltaMs = elapsedMs(deltaStart, deltaEnd);
    g_lastOIDARowsFromDelta = totalRows;
    double prepareEnd = nowMs();
    g_lastOIDATiming.prepareMs = elapsedMs(start, prepareEnd);
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): delta done ms=%.2f rows=%lld",
                 g_lastOIDATiming.deltaMs, totalRows);
        sgxProfilePrint(buf);
    }
    if (totalRows <= 0)
        return result;

    double buildExpandInputStart = nowMs();
    Table expandInput;
    expandInput.reserve(centerRows);
    for (int u = 0; u < centerRows; ++u)
    {
        vector<int> row = tables[root][u];
        row.push_back(u);
        expandInput.push_back(std::move(row));
    }
    double buildExpandInputEnd = nowMs();
    g_lastOIDATiming.buildExpandInputMs =
        elapsedMs(buildExpandInputStart, buildExpandInputEnd);

    double expandStart = nowMs();
    int requestedThreads = omp_get_max_threads();
    g_lastOIDATiming.expandThreads = jtfPosjEQEffectiveWorkers();
    sgxProfilePrint("OIDAFlat(CP): expand start");
    {
        ObliViatorExpand expander(std::move(expandInput), std::move(deltaInt));
        Table expandedCenter = expander.getResult();
    }
    double expandEnd = nowMs();
    g_lastOIDATiming.expandMs = elapsedMs(expandStart, expandEnd);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): expand done ms=%.2f",
                 g_lastOIDATiming.expandMs);
        sgxProfilePrint(buf);
    }

    vector<long long> offsets(centerRows + 1, 0);
    double offsetStart = nowMs();
    for (int u = 0; u < centerRows; ++u)
        offsets[u + 1] = offsets[u] + delta[u];
    double offsetEnd = nowMs();
    g_lastOIDATiming.offsetMs = elapsedMs(offsetStart, offsetEnd);

    result.rows = totalRows;
    result.cols = cpJoinedColumnCount(tables, root, branches);
    double allocateStart = nowMs();
    result.data.reset(new int[(size_t)(result.rows * result.cols)]);
    double allocateEnd = nowMs();
    g_lastOIDATiming.allocateMs = elapsedMs(allocateStart, allocateEnd);

    double materializeStart = nowMs();
    g_lastOIDATiming.materializeThreads = requestedThreads;
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): materialize start rows=%lld cols=%d",
                 result.rows, result.cols);
        sgxProfilePrint(buf);
    }
#pragma omp parallel
    {
        int tid = omp_get_thread_num();
        int nth = omp_get_num_threads();
        long long begin = (totalRows * tid) / nth;
        long long end = (totalRows * (tid + 1)) / nth;
        int u = 0;
        if (begin > 0)
            u = (int)(std::upper_bound(offsets.begin(), offsets.end(), begin) - offsets.begin()) - 1;
        if (u < 0)
            u = 0;
        vector<long long> suffix(branches.size(), 1);
        vector<int> ranks(branches.size(), 0);
        for (long long outRow = begin; outRow < end; ++outRow)
        {
            while (u + 1 < (int)offsets.size() && outRow >= offsets[u + 1])
                ++u;
            if (u < 0 || u >= centerRows || delta[u] <= 0)
                continue;

            suffix.assign(branches.size(), 1);
            for (int b = (int)branches.size() - 2; b >= 0; --b)
                suffix[b] = suffix[b + 1] * width[b + 1][u];

            long long p = outRow - offsets[u];
            bool valid = true;
            for (int b = 0; b < (int)branches.size(); ++b)
            {
                int w = width[b][u];
                long long matchCount = matches[b].offsets[(size_t)u + 1] -
                                       matches[b].offsets[u];
                if (w <= 0 || matchCount <= 0)
                {
                    valid = false;
                    break;
                }
                int rank = (int)((p / suffix[b]) % w);
                if (rank < 0 || rank >= matchCount)
                {
                    valid = false;
                    break;
                }
                ranks[b] = rank;
            }
            if (valid)
                fillCPFlatRow(result.data.get(), outRow, result.cols,
                              tables, root, u, branches, matches, ranks);
        }
    }
    double materializeEnd = nowMs();
    g_lastOIDATiming.materializeMs = elapsedMs(materializeStart, materializeEnd);
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): materialize done ms=%.2f",
                 g_lastOIDATiming.materializeMs);
        sgxProfilePrint(buf);
    }
    g_lastOIDAMs = elapsedMs(start, materializeEnd);
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "OIDAFlat(CP): total done ms=%.2f",
                 g_lastOIDAMs);
        sgxProfilePrint(buf);
    }
    return result;
}
#endif

static bool canUseJTFPosjEQPipeline(const vector<Table> &tables,
                                const vector<PosjCDBranch> &branches)
{
    for (const PosjCDBranch &branch : branches)
    {
        if (!hasComparisonColumns(branch))
            continue;
        PosjCDComparison comparison = canonicalComparison(branch.comparison);
        if (comparison == PosjCDComparison::Equal ||
            branch.child < 0 || branch.child >= (int)tables.size() ||
            tables[branch.child].empty() ||
            branch.childValueCol != (int)tables[branch.child][0].size() - 1)
        {
            return false;
        }
    }
    return true;
}

static PosjCDFlatResult OIDAFlatViaJTFPosjEQPipeline(
    const vector<Table> &tables,
    int root,
    const vector<PosjCDBranch> &branches,
    const vector<vector<int>> &thetaW)
{
    const int localCount = (int)branches.size() + 1;
    vector<Table> localTables(localCount);
    vector<int> parent(localCount, 0);
    vector<int> joinColInParent(localCount, -1);
    vector<int> joinColInChild(localCount, -1);
    vector<int> tableKeys(localCount, 0);
    vector<vector<int>> delta(localCount);
    parent[0] = -1;
    localTables[0] = tables[root];
    tableKeys[0] = tables[root].empty() ? 0 : (int)tables[root][0].size();

    vector<int> negateOutputColumn(localCount, -1);
    int outputColumn = tableKeys[0];
    for (int b = 0; b < (int)branches.size(); ++b)
    {
        const PosjCDBranch &branch = branches[b];
        int localChild = b + 1;
        localTables[localChild] = tables[branch.child];
        joinColInParent[localChild] = branch.centerKeyCol;
        joinColInChild[localChild] = branch.childKeyCol;
        tableKeys[localChild] = tables[branch.child].empty()
                                    ? 0
                                    : (int)tables[branch.child][0].size();
        delta[localChild] = thetaW[b];

        if (hasComparisonColumns(branch) &&
            canonicalComparison(branch.comparison) ==
                PosjCDComparison::GreaterEqual)
        {
            int valueCol = branch.childValueCol;
#pragma omp parallel for schedule(static)
            for (int row = 0; row < (int)localTables[localChild].size(); ++row)
                localTables[localChild][row][valueCol] =
                    -localTables[localChild][row][valueCol];
            negateOutputColumn[localChild] = outputColumn + branch.childValueCol;
        }
        outputColumn += tableKeys[localChild];
    }

    TopDownFlatResult output;
    OIDAPosition(std::move(localTables), parent, 0,
                  joinColInParent, joinColInChild,
                  tableKeys, delta, 1, &output);
    for (int localChild = 1; localChild < localCount; ++localChild)
    {
        int col = negateOutputColumn[localChild];
        if (col < 0)
            continue;
#pragma omp parallel for schedule(static)
        for (int row = 0; row < output.rows; ++row)
            output.data[(size_t)row * output.cols + col] =
                -output.data[(size_t)row * output.cols + col];
    }

    PosjCDFlatResult result;
    result.rows = output.rows;
    result.cols = output.rows > 0 ? output.cols : outputColumn;
    result.data = std::move(output.data);
    return result;
}

PosjCDFlatResult OIDAFlat(const vector<Table> &tables,
                           int root,
                           const vector<PosjCDBranch> &branches,
                           const vector<vector<int>> &thetaW)
{
    if (root >= 0 && root < (int)tables.size() && !branches.empty() &&
        canUseJTFPosjEQPipeline(tables, branches))
    {
        return OIDAFlatViaJTFPosjEQPipeline(tables, root, branches, thetaW);
    }

    // Value-equality predicates are not prefix ranges in TopDown's child
    // order. Keep the generic oblivious aligner only for that API case;
    // projected <=/>= queries use the JTF-PosjEQ pipeline above.
    double start = nowMs();
    g_lastOIDATiming = {};
    PosjCDFlatResult result;
    if (root < 0 || root >= (int)tables.size() || branches.empty())
        return result;

    const int centerRows = (int)tables[root].size();
    const int branchCount = (int)branches.size();
    vector<vector<int>> width(branchCount, vector<int>(centerRows, 0));
    vector<long long> delta(centerRows, 0);
    vector<int> deltaInt(centerRows, 0);
    long long totalRows = 0;
    double deltaStart = nowMs();
#pragma omp parallel for reduction(+ : totalRows) schedule(static)
    for (int u = 0; u < centerRows; ++u)
    {
        long long product = 1;
        for (int b = 0; b < branchCount; ++b)
        {
            int value = b < (int)thetaW.size() && u < (int)thetaW[b].size()
                            ? thetaW[b][u]
                            : 0;
            width[b][u] = value;
            product *= value;
            if (product == 0)
                break;
        }
        delta[u] = product;
        deltaInt[u] = product > INT32_MAX ? INT32_MAX : (int)product;
        totalRows += product;
    }
    g_lastOIDATiming.deltaMs = elapsedMs(deltaStart, nowMs());
    g_lastOIDARowsFromDelta = totalRows;
    if (totalRows <= 0 || totalRows > INT_MAX ||
        totalRows * branchCount > INT_MAX)
        return result;

    const int rootCols = tables[root].empty() ? 0 : (int)tables[root][0].size();
    double expandStart = nowMs();
    Table expandInput;
    vector<int> expansion;
    expandInput.reserve(centerRows);
    expansion.reserve(centerRows);
    long long outputOffset = 0;
    for (int u = 0; u < centerRows; ++u)
    {
        vector<int> row = tables[root][u];
        row.push_back(u);
        row.push_back((int)outputOffset);
        for (int b = 0; b < branchCount; ++b)
            row.push_back(width[b][u]);
        expandInput.push_back(std::move(row));
        expansion.push_back(deltaInt[u] + 1);
        outputOffset += delta[u];
    }
    Table expandedCenter;
    {
        ObliViatorExpand expander(std::move(expandInput), std::move(expansion));
        expandedCenter = expander.getResult();
    }
    vector<int> keepExpanded(expandedCenter.size(), 0);
#pragma omp parallel for schedule(static)
    for (int row = 0; row < (int)expandedCenter.size(); ++row)
    {
        int centerRow = expandedCenter[row][rootCols];
        int outputStart = expandedCenter[row][rootCols + 1];
        keepExpanded[row] = row != outputStart + centerRow;
    }
    ObliCompact().ORCompact(expandedCenter, keepExpanded, 0,
                            (int)expandedCenter.size());
    expandedCenter.resize((size_t)totalRows);
    g_lastOIDATiming.expandMs = elapsedMs(expandStart, nowMs());

    double matchStart = nowMs();
    int maxChildCols = 0;
    int sourceRows = 0;
    vector<int> sourceOffset(branchCount + 1, 0);
    for (int b = 0; b < branchCount; ++b)
    {
        int child = branches[b].child;
        int childRows = child >= 0 && child < (int)tables.size()
                            ? (int)tables[child].size()
                            : 0;
        int childCols = childRows > 0 ? (int)tables[child][0].size() : 0;
        maxChildCols = std::max(maxChildCols, childCols);
        sourceOffset[b + 1] = sourceOffset[b] + childRows;
    }
    sourceRows = sourceOffset.back();
    bool needsValueGroup = false;
    for (const PosjCDBranch &branch : branches)
        needsValueGroup = needsValueGroup ||
                          (hasComparisonColumns(branch) &&
                           canonicalComparison(branch.comparison) ==
                               PosjCDComparison::Equal);

    const int srcBranchCol = 0;
    const int srcKeyCol = 1;
    const int srcGroupCol = needsValueGroup ? 2 : -1;
    const int srcOrderCol = 2 + (needsValueGroup ? 1 : 0);
    const int srcRowCol = srcOrderCol + 1;
    const int srcPayloadCol = srcRowCol + 1;
    const int sourceWidth = srcPayloadCol + maxChildCols;
    vector<int> source((size_t)sourceRows * sourceWidth, 0);
#pragma omp parallel for schedule(static)
    for (int b = 0; b < branchCount; ++b)
    {
        const PosjCDBranch &branch = branches[b];
        const Table &child = tables[branch.child];
        PosjCDComparison comparison = canonicalComparison(branch.comparison);
        for (int row = 0; row < (int)child.size(); ++row)
        {
            int dstRow = sourceOffset[b] + row;
            size_t base = (size_t)dstRow * sourceWidth;
            int value = hasComparisonColumns(branch)
                            ? child[row][branch.childValueCol]
                            : 0;
            source[base + srcBranchCol] = b;
            source[base + srcKeyCol] = child[row][branch.childKeyCol];
            if (needsValueGroup)
                source[base + srcGroupCol] =
                    hasComparisonColumns(branch) &&
                            comparison == PosjCDComparison::Equal
                        ? value
                        : 0;
            source[base + srcOrderCol] = comparison == PosjCDComparison::LessEqual
                                             ? -value
                                             : value;
            source[base + srcRowCol] = row;
            for (int col = 0; col < (int)child[row].size(); ++col)
                source[base + srcPayloadCol + col] = child[row][col];
        }
    }
    vector<int> sourceSortKeys = {srcBranchCol, srcKeyCol};
    if (needsValueGroup)
        sourceSortKeys.push_back(srcGroupCol);
    sourceSortKeys.push_back(srcOrderCol);
    sourceSortKeys.push_back(srcRowCol);
    source = obliviousSortFlat(std::move(source), sourceRows, sourceWidth,
                               std::move(sourceSortKeys));

    vector<int> sourceRank(sourceRows, 0);
    int runningRank = 0;
    for (int row = 1; row < sourceRows; ++row)
    {
        size_t base = (size_t)row * sourceWidth;
        size_t prev = base - sourceWidth;
        int sameGroup =
            (source[base + srcBranchCol] == source[prev + srcBranchCol]) &
            (source[base + srcKeyCol] == source[prev + srcKeyCol]) &
            (!needsValueGroup ||
             source[base + srcGroupCol] == source[prev + srcGroupCol]);
        runningRank = sameGroup * (runningRank + 1);
        sourceRank[row] = runningRank;
    }

    const int alignBranchCol = 0;
    const int alignKeyCol = 1;
    const int alignGroupCol = needsValueGroup ? 2 : -1;
    const int alignRankTypeCol = 2 + (needsValueGroup ? 1 : 0);
    const int alignOutputCol = alignRankTypeCol + 1;
    const int alignPayloadCol = alignOutputCol + 1;
    const int alignWidth = alignPayloadCol + maxChildCols;
    const int requestRows = (int)totalRows * branchCount;
    const int alignRows = sourceRows + requestRows;
    vector<int> aligned((size_t)alignRows * alignWidth, 0);
#pragma omp parallel for schedule(static)
    for (int row = 0; row < sourceRows; ++row)
    {
        size_t src = (size_t)row * sourceWidth;
        size_t dst = (size_t)row * alignWidth;
        aligned[dst + alignBranchCol] = source[src + srcBranchCol];
        aligned[dst + alignKeyCol] = source[src + srcKeyCol];
        if (needsValueGroup)
            aligned[dst + alignGroupCol] = source[src + srcGroupCol];
        aligned[dst + alignRankTypeCol] = sourceRank[row] * 2;
        aligned[dst + alignOutputCol] = INT_MAX;
        for (int col = 0; col < maxChildCols; ++col)
            aligned[dst + alignPayloadCol + col] =
                source[src + srcPayloadCol + col];
    }
#pragma omp parallel for collapse(2) schedule(static)
    for (int outRow = 0; outRow < (int)totalRows; ++outRow)
    {
        for (int b = 0; b < branchCount; ++b)
        {
            const PosjCDBranch &branch = branches[b];
            int startCol = rootCols + 1;
            int widthCol = rootCols + 2;
            int localPosition = outRow - expandedCenter[outRow][startCol];
            long long suffix = 1;
            for (int j = b + 1; j < branchCount; ++j)
                suffix *= expandedCenter[outRow][widthCol + j];
            int branchWidth = expandedCenter[outRow][widthCol + b];
            int rank = branchWidth > 0 ? (int)((localPosition / suffix) % branchWidth) : 0;
            int value = hasComparisonColumns(branch)
                            ? expandedCenter[outRow][branch.centerValueCol]
                            : 0;
            int row = sourceRows + outRow * branchCount + b;
            size_t dst = (size_t)row * alignWidth;
            aligned[dst + alignBranchCol] = b;
            aligned[dst + alignKeyCol] =
                expandedCenter[outRow][branch.centerKeyCol];
            if (needsValueGroup)
                aligned[dst + alignGroupCol] =
                    hasComparisonColumns(branch) &&
                            canonicalComparison(branch.comparison) ==
                                PosjCDComparison::Equal
                        ? value
                        : 0;
            aligned[dst + alignRankTypeCol] = rank * 2 + 1;
            aligned[dst + alignOutputCol] = outRow;
        }
    }
    vector<int> alignSortKeys = {alignBranchCol, alignKeyCol};
    if (needsValueGroup)
        alignSortKeys.push_back(alignGroupCol);
    alignSortKeys.push_back(alignRankTypeCol);
    aligned = obliviousSortFlat(std::move(aligned), alignRows, alignWidth,
                                std::move(alignSortKeys));

    for (int row = 1; row < alignRows; ++row)
    {
        size_t dst = (size_t)row * alignWidth;
        size_t prev = dst - alignWidth;
        int rankType = aligned[dst + alignRankTypeCol];
        int previousRankType = aligned[prev + alignRankTypeCol];
        bool copy = (rankType & 1) &&
                    aligned[dst + alignBranchCol] ==
                        aligned[prev + alignBranchCol] &&
                    aligned[dst + alignKeyCol] == aligned[prev + alignKeyCol] &&
                    (!needsValueGroup ||
                     aligned[dst + alignGroupCol] ==
                         aligned[prev + alignGroupCol]) &&
                    rankType / 2 == previousRankType / 2;
        unsigned int mask = 0u - (unsigned int)copy;
        for (int col = 0; col < maxChildCols; ++col)
        {
            unsigned int current =
                (unsigned int)aligned[dst + alignPayloadCol + col];
            unsigned int previous =
                (unsigned int)aligned[prev + alignPayloadCol + col];
            aligned[dst + alignPayloadCol + col] =
                (int)((current & ~mask) | (previous & mask));
        }
    }
    vector<int> keepRequest(alignRows, 0);
#pragma omp parallel for schedule(static)
    for (int row = 0; row < alignRows; ++row)
    {
        size_t base = (size_t)row * alignWidth;
        keepRequest[row] = aligned[base + alignRankTypeCol] & 1;
    }
    ObliCompact().ORCompactFlat(aligned, alignWidth, keepRequest, 0, alignRows);
    aligned.resize((size_t)requestRows * alignWidth);
    aligned = obliviousSortFlat(std::move(aligned), requestRows, alignWidth,
                                {alignOutputCol, alignBranchCol});
    g_lastOIDATiming.matchMs = elapsedMs(matchStart, nowMs());
    g_lastOIDATiming.prepareMs = elapsedMs(start, nowMs()) -
                                 g_lastOIDATiming.expandMs;

    result.rows = totalRows;
    result.cols = cpJoinedColumnCount(tables, root, branches);
    result.data.reset(new int[(size_t)result.rows * result.cols]);
    double materializeStart = nowMs();
#pragma omp parallel for schedule(static)
    for (int outRow = 0; outRow < (int)totalRows; ++outRow)
    {
        size_t resultBase = (size_t)outRow * result.cols;
        for (int col = 0; col < rootCols; ++col)
            result.data[resultBase + col] = expandedCenter[outRow][col];
        int resultCol = rootCols;
        for (int b = 0; b < branchCount; ++b)
        {
            int child = branches[b].child;
            int childCols = tables[child].empty() ? 0 : (int)tables[child][0].size();
            size_t alignBase = (size_t)(outRow * branchCount + b) * alignWidth;
            for (int col = 0; col < childCols; ++col)
                result.data[resultBase + resultCol + col] =
                    aligned[alignBase + alignPayloadCol + col];
            resultCol += childCols;
        }
    }
    g_lastOIDATiming.materializeMs = elapsedMs(materializeStart, nowMs());
    g_lastOIDAMs = elapsedMs(start, nowMs());
    return result;
}

Table OIDA(const vector<Table> &tables,
            int root,
            const vector<PosjCDBranch> &branches,
            const vector<vector<int>> &thetaW,
            int materializedOutputRows)
{
    PosjCDFlatResult flat = OIDAFlat(tables, root, branches, thetaW);
    long long rows = flat.rows;
    if (materializedOutputRows > 0)
        rows = std::min<long long>(rows, materializedOutputRows);

    Table result((size_t)rows, vector<int>(flat.cols, 0));
#pragma omp parallel for schedule(static)
    for (long long row = 0; row < rows; ++row)
        for (int col = 0; col < flat.cols; ++col)
            result[(size_t)row][col] = flat.data[(size_t)(row * flat.cols + col)];
    return result;
}

long long getLastOIDARowsFromDelta()
{
    return g_lastOIDARowsFromDelta;
}

double getLastOIDAMs()
{
    return g_lastOIDAMs;
}

OIDATiming getLastOIDATiming()
{
    return g_lastOIDATiming;
}
