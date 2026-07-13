#include "../include/PosjDD.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <omp.h>
#include <utility>

#include "../include/Aggtree.h"
#include "../include/DupAggtree.h"
#include "../include/ObliViatorExpand.h"
#include "../include/ORcompact.h"
#include "../include/JTF-PosjEQ.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/PrimitiveProfile.h"
#include "../include/JTFMWJ.h"

namespace
{
double g_lastOIDADDMs = 0.0;
OIDADDTiming g_lastOIDADDTiming;
PosjDDBaselineTiming g_lastBaselineTiming;
PosjDDSeqBaselineTiming g_lastSeqBaselineTiming;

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

PosjDDComparison canonicalComparison(PosjDDComparison comparison)
{
    if (comparison == PosjDDComparison::Less)
        return PosjDDComparison::LessEqual;
    if (comparison == PosjDDComparison::Greater)
        return PosjDDComparison::GreaterEqual;
    return comparison;
}

bool compareValues(int left, int right, PosjDDComparison comparison)
{
    comparison = canonicalComparison(comparison);
    if (comparison == PosjDDComparison::Equal)
        return left == right;
    if (comparison == PosjDDComparison::LessEqual)
        return left <= right;
    return left >= right;
}

vector<int> obliviousSortFlat(vector<int> rows, int rowCount, int rowWidth,
                              vector<int> keys)
{
    ParallelBitonicSorter sorter(std::move(rows), rowCount, rowWidth,
                                 std::move(keys), true);
    sorter.Sorter();
    return sorter.takeSortedFlatData();
}

int outputColumnCount(const vector<Table> &tables,
                      int root,
                      const PosjDDPlan &plan)
{
    int cols = tables[root].empty() ? 0 : (int)tables[root][0].size();
    cols += tables[plan.pair.leftChild].empty()
                ? 0
                : (int)tables[plan.pair.leftChild][0].size();
    cols += tables[plan.pair.rightChild].empty()
                ? 0
                : (int)tables[plan.pair.rightChild][0].size();
    for (const PosjDDBranch &branch : plan.ordinaryBranches)
        cols += tables[branch.child].empty() ? 0 : (int)tables[branch.child][0].size();
    return cols;
}

// Algorithm 5 KEYRANKATTACH. Data and requests are aligned only by OSORT,
// segmented duplicate propagation and fixed-size OCOMPACT.
struct FlatAttachment
{
    vector<int> data;
    int cols = 0;
};

FlatAttachment keyRankAttach(const Table &source,
                             int sourceKeyCol,
                             const vector<int> &sourceRank,
                             const Table &centerCopies,
                             int centerKeyCol,
                             const vector<int> &requestRank)
{
    const int outputRows = (int)centerCopies.size();
    const int payloadCols = source.empty() ? 0 : (int)source[0].size();
    const int Key = 0;
    const int Rank = 1;
    const int Tid = 2;
    const int Pos = 3;
    const int Payload = 4;

    const int rowCount = (int)source.size() + outputRows;
    const int rowWidth = Payload + payloadCols;
    vector<int> N((size_t)rowCount * rowWidth, 0);
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)source.size(); ++sid)
    {
        size_t base = (size_t)sid * rowWidth;
        N[base + Key] = source[sid][sourceKeyCol];
        N[base + Rank] = sourceRank[sid];
        N[base + Tid] = 0;
        N[base + Pos] = -1;
        for (int col = 0; col < payloadCols; ++col)
            N[base + Payload + col] = source[sid][col];
    }
#pragma omp parallel for schedule(static)
    for (int p = 0; p < outputRows; ++p)
    {
        size_t base = ((size_t)source.size() + p) * rowWidth;
        N[base + Key] = centerCopies[p][centerKeyCol];
        N[base + Rank] = requestRank[p];
        N[base + Tid] = 1;
        N[base + Pos] = p;
    }
    N = obliviousSortFlat(std::move(N), rowCount, rowWidth, {Key, Rank, Tid});

    vector<int> B(rowCount, 0);
    vector<int> payload((size_t)rowCount * payloadCols, 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < rowCount; ++r)
    {
        size_t base = (size_t)r * rowWidth;
        B[r] = (N[base + Tid] == 1) &
               (r > 0 && N[base + Key] == N[base - rowWidth + Key]);
        for (int col = 0; col < payloadCols; ++col)
            payload[(size_t)r * payloadCols + col] = N[base + Payload + col];
    }
    if (payloadCols > 0)
    {
        payload = DupAggtree(payload, rowCount, payloadCols, B).DupAggtreeRunFlat();
#pragma omp parallel for schedule(static)
        for (int r = 0; r < rowCount; ++r)
            for (int col = 0; col < payloadCols; ++col)
                N[(size_t)r * rowWidth + Payload + col] =
                    payload[(size_t)r * payloadCols + col];
    }

    vector<int> keep(rowCount, 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < rowCount; ++r)
        keep[r] = N[(size_t)r * rowWidth + Tid];
    ObliCompact().ORCompactFlat(N, rowWidth, keep, 0, rowCount);
    N.resize((size_t)outputRows * rowWidth);
    N = obliviousSortFlat(std::move(N), outputRows, rowWidth, {Pos});

    FlatAttachment attached;
    attached.cols = payloadCols;
    attached.data.resize((size_t)outputRows * payloadCols);
#pragma omp parallel for schedule(static)
    for (int p = 0; p < outputRows; ++p)
        for (int col = 0; col < payloadCols; ++col)
            attached.data[(size_t)p * payloadCols + col] =
                N[(size_t)p * rowWidth + Payload + col];
    return attached;
}

struct BaselinePlan
{
    vector<Table> tables;
    vector<int> parent;
    vector<int> joinParent;
    vector<int> joinChild;
    vector<int> tableKeys;
    int leftOffset = 0;
    int rightOffset = 0;
    int outputCols = 0;
};

BaselinePlan makeBaselinePlan(const vector<Table> &tables,
                              int root,
                              const PosjDDPlan &plan)
{
    BaselinePlan out;
    out.tables.push_back(tables[root]);
    out.tables.push_back(tables[plan.pair.leftChild]);
    out.tables.push_back(tables[plan.pair.rightChild]);
    for (const PosjDDBranch &branch : plan.ordinaryBranches)
        out.tables.push_back(tables[branch.child]);
    int n = (int)out.tables.size();
    out.parent.assign(n, 0);
    out.joinParent.assign(n, -1);
    out.joinChild.assign(n, -1);
    out.tableKeys.resize(n, 0);
    out.parent[0] = -1;
    out.joinParent[1] = plan.pair.centerKeyCol;
    out.joinChild[1] = plan.pair.leftKeyCol;
    out.joinParent[2] = plan.pair.centerKeyCol;
    out.joinChild[2] = plan.pair.rightKeyCol;
    for (int q = 0; q < (int)plan.ordinaryBranches.size(); ++q)
    {
        out.joinParent[q + 3] = plan.ordinaryBranches[q].centerKeyCol;
        out.joinChild[q + 3] = plan.ordinaryBranches[q].childKeyCol;
    }
    for (int t = 0; t < n; ++t)
        out.tableKeys[t] = out.tables[t].empty() ? 0 : (int)out.tables[t][0].size();
    out.leftOffset = out.tableKeys[0];
    out.rightOffset = out.leftOffset + out.tableKeys[1];
    for (int width : out.tableKeys)
        out.outputCols += width;
    return out;
}

long long predicateCompact(Table &joined,
                           int leftOffset,
                           int rightOffset,
                           int leftValueCol,
                           int rightValueCol,
                           PosjDDComparison comparison,
                           double &predicateMs,
                           double &compactMs,
                           int compactPhase)
{
    double predicateStart = nowMs();
    vector<int> keep(joined.size(), 0);
    long long kept = 0;
#pragma omp parallel for reduction(+ : kept) schedule(static)
    for (int r = 0; r < (int)joined.size(); ++r)
    {
        keep[r] = compareValues(joined[r][leftOffset + leftValueCol],
                                joined[r][rightOffset + rightValueCol], comparison);
        kept += keep[r];
    }
    predicateMs = nowMs() - predicateStart;
    int oldPhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(compactPhase);
    double compactStart = nowMs();
    ObliCompact().ORCompact(joined, keep, 0, (int)joined.size());
    joined.resize((size_t)kept);
    compactMs = nowMs() - compactStart;
    setPrimitiveProfilePhase(oldPhase);
    return kept;
}
}

PosjDDFlatResult OIDADDFlat(const vector<Table> &tables,
                              int root,
                              const PosjDDPlan &plan,
                              const PosjDDStats &stats)
{
    double totalStart = nowMs();
    g_lastOIDADDTiming = {};
    PosjDDFlatResult result;
    if (root < 0 || root >= (int)tables.size() || !isStrictPosjDDPlan(plan) ||
        stats.delta.size() != tables[root].size())
        return result;

    long long outputRows = 0;
    for (int value : stats.delta)
        outputRows += value;
    result.rows = outputRows;
    result.cols = outputColumnCount(tables, root, plan);
    if (outputRows <= 0 || outputRows > INT_MAX)
        return result;

    // Algorithm 5 lines 4-8: OEXPAND and segmented local position R0.
    double expandStart = nowMs();
    Table expandInput;
    vector<int> expansion;
    expandInput.reserve(tables[root].size());
    expansion.reserve(tables[root].size());
    int outputStart = 0;
    for (int cid = 0; cid < (int)tables[root].size(); ++cid)
    {
        vector<int> row = tables[root][cid];
        row.push_back(cid);
        row.push_back(outputStart);
        expandInput.push_back(std::move(row));
        expansion.push_back(stats.delta[cid] + 1);
        outputStart += stats.delta[cid];
    }
    Table C0 = ObliViatorExpand(std::move(expandInput), std::move(expansion)).getResult();
    const int cidCol = tables[root].empty() ? 0 : (int)tables[root][0].size();
    const int outputStartCol = cidCol + 1;
    vector<int> keepExpanded(C0.size(), 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)C0.size(); ++r)
        keepExpanded[r] = r != C0[r][outputStartCol] + C0[r][cidCol];
    ObliCompact().ORCompact(C0, keepExpanded, 0, (int)C0.size());
    C0.resize((size_t)outputRows);
    vector<int> B0(C0.size(), 0);
    vector<int> ones(C0.size(), 1);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)C0.size(); ++r)
        B0[r] = r > 0 && C0[r][cidCol] == C0[r - 1][cidCol];
    vector<int> R0 = Aggtree(ones, B0, 1).PrefixTreeRun();
    g_lastOIDADDTiming.expandMs = nowMs() - expandStart;
    g_lastOIDADDTiming.expandThreads = omp_get_max_threads();

    // Algorithm 5 lines 9-15: mixed-radix pair and ordinary ranks.
    double rankStart = nowMs();
    const int ordinaryCount = (int)plan.ordinaryBranches.size();
    vector<int> Rab(outputRows, 0);
    vector<vector<int>> Q(ordinaryCount, vector<int>(outputRows, 0));
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)outputRows; ++r)
    {
        int cid = C0[r][cidCol];
        long long ordinaryProduct = 1;
        for (int q = 0; q < ordinaryCount; ++q)
            ordinaryProduct *= stats.ordinaryDegree[q][cid];
        // C0 contains exactly Delta[cid] copies. Therefore every retained row
        // has positive pair and ordinary widths, as required by Algorithm 5.
        Rab[r] = (int)((R0[r] / ordinaryProduct) % stats.pairDegree[cid]);
        long long suffix = 1;
        for (int q = ordinaryCount - 1; q >= 0; --q)
        {
            int width = stats.ordinaryDegree[q][cid];
            Q[q][r] = (int)((R0[r] / suffix) % width);
            suffix *= width;
        }
    }

    // Algorithm 5 lines 16-32: pi_a/Gamma_a, Na, dup, compact and Qa/Qb.
    const Table &left = tables[plan.pair.leftChild];
    Table gammaSource(left.size(), vector<int>(3, 0));
    vector<int> pi(left.size(), -INT_MAX);
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)left.size(); ++sid)
    {
        unsigned int validMask =
            0u - (unsigned int)(stats.leftWidth[sid] > 0);
        pi[sid] = (int)(((unsigned int)stats.leftA[sid] & validMask) |
                        ((unsigned int)-INT_MAX & ~validMask));
        gammaSource[sid][0] = stats.leftRank[sid];
        gammaSource[sid][1] = stats.leftL[sid];
        gammaSource[sid][2] = stats.leftA[sid];
    }
    Table leftKeyOnly(left.size(), vector<int>(1, 0));
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)left.size(); ++sid)
        leftKeyOnly[sid][0] = left[sid][plan.pair.leftKeyCol];

    // keyRankAttach carries the Gamma payload; its source table is assembled
    // as (key, Gamma) to retain the paper's Na layout.
    Table gammaRows(left.size(), vector<int>(4, 0));
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)left.size(); ++sid)
    {
        gammaRows[sid][0] = leftKeyOnly[sid][0];
        gammaRows[sid][1] = gammaSource[sid][0];
        gammaRows[sid][2] = gammaSource[sid][1];
        gammaRows[sid][3] = gammaSource[sid][2];
    }
    FlatAttachment H = keyRankAttach(gammaRows, 0, pi, C0,
                                     plan.pair.centerKeyCol, Rab);
    vector<int> Qa(outputRows, 0);
    vector<int> Qb(outputRows, 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)outputRows; ++r)
    {
        size_t base = (size_t)r * H.cols;
        Qa[r] = H.data[base + 1];
        Qb[r] = H.data[base + 2] + (Rab[r] - H.data[base + 3]);
    }

    // Algorithm 5 lines 33-35: all relations use the same oblivious
    // KEYRANKATTACH primitive.
    FlatAttachment leftAttached = keyRankAttach(left, plan.pair.leftKeyCol,
                                                stats.leftRank, C0,
                                                plan.pair.centerKeyCol, Qa);
    FlatAttachment rightAttached = keyRankAttach(tables[plan.pair.rightChild],
                                                 plan.pair.rightKeyCol,
                                                 stats.rightRank, C0,
                                                 plan.pair.centerKeyCol, Qb);
    vector<FlatAttachment> ordinaryAttached(ordinaryCount);
    for (int q = 0; q < ordinaryCount; ++q)
        ordinaryAttached[q] = keyRankAttach(
            tables[plan.ordinaryBranches[q].child],
            plan.ordinaryBranches[q].childKeyCol,
            stats.ordinaryRank[q], C0,
            plan.ordinaryBranches[q].centerKeyCol, Q[q]);
    g_lastOIDADDTiming.rankBuildMs = nowMs() - rankStart;

    double materializeStart = nowMs();
    result.data.reset(new int[(size_t)result.rows * result.cols]);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)outputRows; ++r)
    {
        long long pos = (long long)r * result.cols;
        for (int col = 0; col < cidCol; ++col)
            result.data[pos++] = C0[r][col];
        for (int col = 0; col < leftAttached.cols; ++col)
            result.data[pos++] = leftAttached.data[(size_t)r * leftAttached.cols + col];
        for (int col = 0; col < rightAttached.cols; ++col)
            result.data[pos++] = rightAttached.data[(size_t)r * rightAttached.cols + col];
        for (int q = 0; q < ordinaryCount; ++q)
            for (int col = 0; col < ordinaryAttached[q].cols; ++col)
                result.data[pos++] = ordinaryAttached[q].data[
                    (size_t)r * ordinaryAttached[q].cols + col];
    }
    g_lastOIDADDTiming.materializeMs = nowMs() - materializeStart;
    g_lastOIDADDTiming.materializeThreads = omp_get_max_threads();
    g_lastOIDADDMs = nowMs() - totalStart;
    return result;
}

Table OIDADD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              const PosjDDStats &stats,
              int materializedOutputRows)
{
    (void)materializedOutputRows;
    PosjDDFlatResult flat = OIDADDFlat(tables, root, plan, stats);
    Table result((size_t)flat.rows, vector<int>(flat.cols, 0));
#pragma omp parallel for schedule(static)
    for (int r = 0; r < (int)flat.rows; ++r)
        for (int col = 0; col < flat.cols; ++col)
            result[r][col] = flat.data[(size_t)r * flat.cols + col];
    return result;
}

Table OIDADD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              int materializedOutputRows)
{
    return OIDADD(tables, root, plan, PosjDDDegrees(tables, root, plan),
                   materializedOutputRows);
}

long long OIDADDRankWork(const vector<Table> &tables,
                          int root,
                          const PosjDDPlan &plan,
                          const PosjDDStats &stats)
{
    PosjDDFlatResult result = OIDADDFlat(tables, root, plan, stats);
    return result.rows;
}

PosjDDFlatResult PosjDDViaJTFPosjEQCompact(const vector<Table> &tables,
                                         int root,
                                         const PosjDDPlan &plan)
{
    g_lastBaselineTiming = {};
    PosjDDFlatResult result;
    if (!isStrictPosjDDPlan(plan))
        return result;
    double totalStart = nowMs();
    BaselinePlan baseline = makeBaselinePlan(tables, root, plan);
    double joinStart = nowMs();
    Table joined = JTFPosjEQWithProfilePhases(
        baseline.tables, baseline.parent, 0, baseline.joinParent,
        baseline.joinChild, baseline.tableKeys, 1,
        PrimitivePhasePosjDDBaselineDegree,
        PrimitivePhasePosjDDBaselineOIDA);
    g_lastBaselineTiming.jtfPosjEQMs = nowMs() - joinStart;
    g_lastBaselineTiming.jtfPosjEQDegreeMs = getLastJTFPosjEQDegreeMs();
    g_lastBaselineTiming.jtfPosjEQOIDAMs = getLastOIDAMs();
    g_lastBaselineTiming.equalityRows = joined.size();
    result.rows = predicateCompact(
        joined, baseline.leftOffset, baseline.rightOffset,
        plan.pair.leftValueCol, plan.pair.rightValueCol,
        plan.pair.comparison, g_lastBaselineTiming.predicateMs,
        g_lastBaselineTiming.compactMs, PrimitivePhasePosjDDBaselineCompact);
    result.cols = baseline.outputCols;
    g_lastBaselineTiming.totalMs = nowMs() - totalStart;
    return result;
}

PosjDDFlatResult PosjDDViaJTFMWJCompact(const vector<Table> &tables,
                                          int root,
                                          const PosjDDPlan &plan,
                                          int equalityRows)
{
    g_lastSeqBaselineTiming = {};
    PosjDDFlatResult result;
    if (!isStrictPosjDDPlan(plan) || equalityRows <= 0)
        return result;
    double totalStart = nowMs();
    BaselinePlan baseline = makeBaselinePlan(tables, root, plan);
    double joinStart = nowMs();
    Table joined = JTFMWJWithProfilePhases(
        baseline.tables, baseline.parent, 0, baseline.joinParent,
        baseline.joinChild, equalityRows,
        PrimitivePhasePosjDDSeqUpFilter,
        PrimitivePhasePosjDDSeqDownFilter,
        PrimitivePhasePosjDDSeqJoin);
    g_lastSeqBaselineTiming.seqMs = nowMs() - joinStart;
    g_lastSeqBaselineTiming.seqUpMs = getLastJTFMWJUpFilterMs();
    g_lastSeqBaselineTiming.seqDownMs = getLastJTFMWJDownFilterMs();
    g_lastSeqBaselineTiming.seqJoinMs = getLastJTFMWJMs();
    result.rows = predicateCompact(
        joined, baseline.leftOffset, baseline.rightOffset,
        plan.pair.leftValueCol, plan.pair.rightValueCol,
        plan.pair.comparison, g_lastSeqBaselineTiming.predicateMs,
        g_lastSeqBaselineTiming.compactMs, PrimitivePhasePosjDDSeqCompact);
    result.cols = baseline.outputCols;
    g_lastSeqBaselineTiming.totalMs = nowMs() - totalStart;
    return result;
}


double getLastOIDADDMs()
{
    return g_lastOIDADDMs;
}

OIDADDTiming getLastOIDADDTiming()
{
    return g_lastOIDADDTiming;
}

PosjDDBaselineTiming getLastPosjDDBaselineTiming()
{
    return g_lastBaselineTiming;
}

PosjDDSeqBaselineTiming getLastPosjDDSeqBaselineTiming()
{
    return g_lastSeqBaselineTiming;
}
