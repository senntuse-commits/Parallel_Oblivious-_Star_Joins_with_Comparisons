#include "../include/PosjDD.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <omp.h>
#include <utility>

#include "../include/Aggtree.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/PrimitiveProfile.h"

namespace
{
double g_lastPosjDDMs = 0.0;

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

struct FlatRows
{
    int rows = 0;
    int cols = 0;
    vector<int> data;

    FlatRows() = default;
    FlatRows(int rowCount, int columnCount)
        : rows(rowCount), cols(columnCount),
          data((size_t)rowCount * columnCount, 0)
    {
    }

    int &at(int row, int col)
    {
        return data[(size_t)row * cols + col];
    }

    int at(int row, int col) const
    {
        return data[(size_t)row * cols + col];
    }
};

FlatRows obliviousSort(FlatRows rows, vector<int> keys)
{
    ParallelBitonicSorter sorter(std::move(rows.data), rows.rows, rows.cols,
                                 std::move(keys), true);
    sorter.Sorter();
    rows.data = sorter.takeSortedFlatData();
    return rows;
}

vector<int> ordinaryDescriptor(const vector<Table> &tables,
                               int root,
                               const PosjDDBranch &branch,
                               vector<int> &childRank)
{
    const Table &center = tables[root];
    const Table &child = tables[branch.child];
    vector<int> degree(center.size(), 0);
    childRank.assign(child.size(), 0);

    // (key, tid, sid, metadata). T0 precedes Tj, exactly as the ordinary JTFPosjEQ
    // descriptor construction used by Algorithm 4 line 4.
    const int Key = 0;
    const int Tid = 1;
    const int Sid = 2;
    const int Meta = 3;
    FlatRows merged((int)center.size() + (int)child.size(), 4);
#pragma omp parallel for schedule(static)
    for (int cid = 0; cid < (int)center.size(); ++cid)
    {
        merged.at(cid, Key) = center[cid][branch.centerKeyCol];
        merged.at(cid, Tid) = 0;
        merged.at(cid, Sid) = cid;
    }
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)child.size(); ++sid)
    {
        int row = (int)center.size() + sid;
        merged.at(row, Key) = child[sid][branch.childKeyCol];
        merged.at(row, Tid) = 1;
        merged.at(row, Sid) = sid;
    }
    merged = obliviousSort(std::move(merged), {Key, Tid, Sid});

    vector<int> sameKey(merged.rows, 0);
    vector<int> isChild(merged.rows, 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < merged.rows; ++r)
    {
        sameKey[r] = r > 0 && merged.at(r, Key) == merged.at(r - 1, Key);
        isChild[r] = merged.at(r, Tid);
    }
    vector<int> suffix = Aggtree(isChild, sameKey, 0).SuffixTreeRun();
    vector<int> prefix = Aggtree(isChild, sameKey, 1).PrefixTreeRun();
#pragma omp parallel for schedule(static)
    for (int r = 0; r < merged.rows; ++r)
        merged.at(r, Meta) = (1 - isChild[r]) * suffix[r] +
                             isChild[r] * prefix[r];
    merged = obliviousSort(std::move(merged), {Tid, Sid});
#pragma omp parallel for schedule(static)
    for (int cid = 0; cid < (int)center.size(); ++cid)
        degree[cid] = merged.at(cid, Meta);
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)child.size(); ++sid)
        childRank[sid] = merged.at((int)center.size() + sid, Meta);
    return degree;
}

void pairDescriptor(const vector<Table> &tables,
                    int root,
                    const PosjDDPair &pair,
                    PosjDDStats &stats)
{
    const Table &center = tables[root];
    const Table &left = tables[pair.leftChild];
    const Table &right = tables[pair.rightChild];
    const int T0 = 0;
    const int Ta = 1;
    const int Tb = 2;
    const int Key = 0;
    const int Val = 1;
    const int Tid = 2;
    const int Sid = 3;
    const int Orig = 4;
    const int MetaPa = 5;
    const int MetaPb = 6;
    const int MetaSb = 7;
    const int MetaL = 8;
    const int MetaWidth = 9;
    const int MetaA = 10;
    const int MetaTotal = 11;

    PosjDDComparison comparison = canonicalComparison(pair.comparison);
    FlatRows M((int)center.size() + (int)left.size() + (int)right.size(),
               MetaTotal + 1);
#pragma omp parallel for schedule(static)
    for (int cid = 0; cid < (int)center.size(); ++cid)
    {
        M.at(cid, Key) = center[cid][pair.centerKeyCol];
        M.at(cid, Val) = -INT_MAX;
        M.at(cid, Tid) = T0;
        M.at(cid, Sid) = cid;
        M.at(cid, Orig) = T0;
    }
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)left.size(); ++sid)
    {
        // For <=, Ta precedes equal-valued Tb rows so Pb is the number of
        // strictly smaller right values. For >=, Tb precedes Ta so Pb includes
        // equal values. Equal uses the <= ordering and a key/value segment.
        int tie = comparison == PosjDDComparison::GreaterEqual ? 2 : 1;
        int row = (int)center.size() + sid;
        M.at(row, Key) = left[sid][pair.leftKeyCol];
        M.at(row, Val) = left[sid][pair.leftValueCol];
        M.at(row, Tid) = tie;
        M.at(row, Sid) = sid;
        M.at(row, Orig) = Ta;
    }
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)right.size(); ++sid)
    {
        int tie = comparison == PosjDDComparison::GreaterEqual ? 1 : 2;
        int row = (int)center.size() + (int)left.size() + sid;
        M.at(row, Key) = right[sid][pair.rightKeyCol];
        M.at(row, Val) = right[sid][pair.rightValueCol];
        M.at(row, Tid) = tie;
        M.at(row, Sid) = sid;
        M.at(row, Orig) = Tb;
    }
    M = obliviousSort(std::move(M), {Key, Val, Tid, Sid});

    vector<int> sameKey(M.rows, 0);
    vector<int> sameKeyValue(M.rows, 0);
    vector<int> isA(M.rows, 0);
    vector<int> isB(M.rows, 0);
#pragma omp parallel for schedule(static)
    for (int r = 0; r < M.rows; ++r)
    {
        sameKey[r] = r > 0 && M.at(r, Key) == M.at(r - 1, Key);
        sameKeyValue[r] = sameKey[r] &
                          (M.at(r, Val) == M.at(r - 1, Val));
        isA[r] = M.at(r, Orig) == Ta;
        isB[r] = M.at(r, Orig) == Tb;
    }

    vector<int> Pa = Aggtree(isA, sameKey, 1).PrefixTreeRun();
    vector<int> Pb = Aggtree(isB, sameKey, 1).PrefixTreeRun();
    vector<int> Sb = Aggtree(isB, sameKey, 0).SuffixTreeRun();
    vector<int> fullB = Aggtree(isB, sameKey, 0).FullRun();
    vector<int> equalB(M.rows, 0);
    if (comparison == PosjDDComparison::Equal)
        equalB = Aggtree(isB, sameKeyValue, 0).FullRun();

    vector<int> width(M.rows, 0);
    vector<int> lower(M.rows, 0);
    const int useLessEqual = comparison == PosjDDComparison::LessEqual;
    const int useGreaterEqual = comparison == PosjDDComparison::GreaterEqual;
    const int useEqual = comparison == PosjDDComparison::Equal;
#pragma omp parallel for schedule(static)
    for (int r = 0; r < M.rows; ++r)
    {
        // Algorithm 4 lines 14-17 (MAP-CMP). The comparison mode is public;
        // isA and every descriptor value are private. Arithmetic masking keeps
        // the loop's control flow and memory accesses independent of them.
        int equalWidth = useEqual * equalB[r];
        int mappedLower = (useLessEqual + useEqual) * Pb[r];
        int mappedWidth = useLessEqual * (fullB[r] - Pb[r]) +
                          useGreaterEqual * Pb[r] + useEqual * equalWidth;
        lower[r] = isA[r] * mappedLower;
        width[r] = isA[r] * mappedWidth;
    }
    vector<int> A = Aggtree(width, sameKey, 1).PrefixTreeRun();
    vector<int> totalWidth = Aggtree(width, sameKey, 0).FullRun();

    // Algorithm 4 line 20: restore the public (tid,id) order before writing
    // metadata back. No secret-sorted sid is ever used as an address.
#pragma omp parallel for schedule(static)
    for (int r = 0; r < M.rows; ++r)
    {
        M.at(r, MetaPa) = Pa[r];
        M.at(r, MetaPb) = Pb[r];
        M.at(r, MetaSb) = Sb[r];
        M.at(r, MetaL) = lower[r];
        M.at(r, MetaWidth) = width[r];
        M.at(r, MetaA) = A[r];
        M.at(r, MetaTotal) = totalWidth[r];
    }
    M = obliviousSort(std::move(M), {Orig, Sid});

    stats.pairDegree.assign(center.size(), 0);
    stats.leftA.assign(left.size(), 0);
    stats.leftL.assign(left.size(), 0);
    stats.leftWidth.assign(left.size(), 0);
    stats.leftRank.assign(left.size(), 0);
    stats.rightRank.assign(right.size(), 0);
#pragma omp parallel for schedule(static)
    for (int cid = 0; cid < (int)center.size(); ++cid)
        stats.pairDegree[cid] = M.at(cid, MetaTotal);
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)left.size(); ++sid)
    {
        int row = (int)center.size() + sid;
        stats.leftA[sid] = M.at(row, MetaA);
        stats.leftL[sid] = M.at(row, MetaL);
        stats.leftWidth[sid] = M.at(row, MetaWidth);
        stats.leftRank[sid] = M.at(row, MetaPa);
    }
#pragma omp parallel for schedule(static)
    for (int sid = 0; sid < (int)right.size(); ++sid)
        stats.rightRank[sid] =
            M.at((int)center.size() + (int)left.size() + sid, MetaPb);
}
}

bool isStrictPosjDDPlan(const PosjDDPlan &plan)
{
    return plan.pair.rightCenterKeyCol < 0 ||
           plan.pair.rightCenterKeyCol == plan.pair.centerKeyCol;
}

PosjDDStats PosjDDDegrees(const vector<Table> &tables,
                            int root,
                            const PosjDDPlan &plan)
{
    double start = nowMs();
    PosjDDStats stats;
    if (root < 0 || root >= (int)tables.size() || !isStrictPosjDDPlan(plan) ||
        plan.pair.leftChild < 0 || plan.pair.leftChild >= (int)tables.size() ||
        plan.pair.rightChild < 0 || plan.pair.rightChild >= (int)tables.size())
    {
        g_lastPosjDDMs = nowMs() - start;
        return stats;
    }

    pairDescriptor(tables, root, plan.pair, stats);
    const int centerRows = (int)tables[root].size();
    stats.ordinaryDegree.resize(plan.ordinaryBranches.size());
    stats.ordinaryRank.resize(plan.ordinaryBranches.size());
    for (int q = 0; q < (int)plan.ordinaryBranches.size(); ++q)
        stats.ordinaryDegree[q] = ordinaryDescriptor(
            tables, root, plan.ordinaryBranches[q], stats.ordinaryRank[q]);

    stats.delta.assign(centerRows, 0);
#pragma omp parallel for schedule(static)
    for (int u = 0; u < centerRows; ++u)
    {
        long long product = stats.pairDegree[u];
        for (const vector<int> &degree : stats.ordinaryDegree)
        {
            long long candidate = product * degree[u];
            unsigned long long overflowMask =
                0ULL - (unsigned long long)(candidate > INT_MAX);
            product = (long long)(((unsigned long long)candidate & ~overflowMask) |
                                  ((unsigned long long)INT_MAX & overflowMask));
        }
        stats.delta[u] = (int)product;
    }
    g_lastPosjDDMs = nowMs() - start;
    return stats;
}

Table PosjDD(const vector<Table> &tables,
              int root,
              const PosjDDPlan &plan,
              int materializedOutputRows)
{
    double start = nowMs();
    PosjDDStats stats = PosjDDDegrees(tables, root, plan);
    Table result = OIDADD(tables, root, plan, stats, materializedOutputRows);
    g_lastPosjDDMs = nowMs() - start;
    return result;
}

double getLastPosjDDMs()
{
    return g_lastPosjDDMs;
}
