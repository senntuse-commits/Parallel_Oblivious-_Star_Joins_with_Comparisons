#include "../include/JTFWarmup.h"
#include "../include/ParallelSemiJoin.h"
#include "../include/JTFWarmupJoin.h"
#include "../include/JTF-PosjEQ.h"
#include "../include/PrimitiveProfile.h"
#include "../include/sgx_profile.h"
#include <cstdio>
#ifndef SGX_ENCLAVE_BUILD
#include <chrono>
#endif

#ifdef SGX_ENCLAVE_BUILD
#include "sgx_log.h"
#define cout sgx_cout
#define cerr sgx_cerr
#define endl sgx_endl
#endif

#ifndef SGX_ENCLAVE_BUILD
using namespace std::chrono;
#endif

static double g_lastJTFWarmupJoinParallelMs = 0.0;
static double g_lastJTFWarmupJoinAugmentMs = 0.0;
static double g_lastJTFWarmupJoinFillDimMs = 0.0;
static double g_lastJTFWarmupJoinExpandMs = 0.0;
static double g_lastJTFWarmupJoinAlignMs = 0.0;
static double g_lastJTFWarmupJoinResultMs = 0.0;
static double g_lastJTFWarmupFilterParallelMs = 0.0;
static double g_lastJTFWarmupFilterUpMs = 0.0;
static double g_lastJTFWarmupFilterMaterializeMs = 0.0;
static double g_lastJTFWarmupFilterDownMs = 0.0;

static void markZeroJoinKeysAsDummy(Table &table, int joinCol, int sentinel)
{
    if (joinCol < 0)
        return;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < (int)table.size(); ++i)
    {
        if (joinCol < (int)table[i].size() && table[i][joinCol] == 0)
            table[i][joinCol] = sentinel;
    }
}

double getLastJTFWarmupJoinParallelMs()
{
    return g_lastJTFWarmupJoinParallelMs;
}

double getLastJTFWarmupJoinAugmentMs()
{
    return g_lastJTFWarmupJoinAugmentMs;
}

double getLastJTFWarmupJoinFillDimMs()
{
    return g_lastJTFWarmupJoinFillDimMs;
}

double getLastJTFWarmupJoinExpandMs()
{
    return g_lastJTFWarmupJoinExpandMs;
}

double getLastJTFWarmupJoinAlignMs()
{
    return g_lastJTFWarmupJoinAlignMs;
}

double getLastJTFWarmupJoinResultMs()
{
    return g_lastJTFWarmupJoinResultMs;
}

double getLastJTFWarmupFilterParallelMs()
{
    return g_lastJTFWarmupFilterParallelMs;
}

double getLastJTFWarmupFilterUpMs()
{
    return g_lastJTFWarmupFilterUpMs;
}

double getLastJTFWarmupFilterMaterializeMs()
{
    return g_lastJTFWarmupFilterMaterializeMs;
}

double getLastJTFWarmupFilterDownMs()
{
    return g_lastJTFWarmupFilterDownMs;
}

pair<vector<Table>, long long> JTFWarmupFilter(vector<Table> &tables, const vector<int> &parent, int root,
                                              const vector<int> &joinColInParent, const vector<int> &joinColInChild, const vector<int> &tableKeys)
{
    g_lastJTFWarmupFilterParallelMs = 0.0;
    g_lastJTFWarmupFilterUpMs = 0.0;
    g_lastJTFWarmupFilterMaterializeMs = 0.0;
    g_lastJTFWarmupFilterDownMs = 0.0;
    int n = tables.size();

    // On pure star equi-joins the binary JTFWarmupJoin stage already assigns
    // zero weight to non-matching tuples and suppresses them during expand.
    // Running the two-phase semijoin filter first only repeats large sorts on
    // projected TPC-DS star inputs, especially q27 with multiple branches.
    if (isJTFPosjEQShape(parent, root))
        return {tables, 0};

    // Build children list from parent array
    vector<vector<int>> children(n);
    for (int i = 0; i < n; i++)
        if (parent[i] != -1)
            children[parent[i]].push_back(i);

    // BFS from root, grouped by depth. This supports subtree-level parallelism:
    // bottom-up runs deeper levels first, top-down runs shallower levels first.
    vector<int> order;
    vector<vector<int>> levels;
    vector<int> depth(n, -1);
    queue<int> q;
    q.push(root);
    depth[root] = 0;
    while (!q.empty())
    {
        int cur = q.front();
        q.pop();
        if ((int)levels.size() <= depth[cur])
            levels.resize(depth[cur] + 1);
        levels[depth[cur]].push_back(cur);
        order.push_back(cur);
        for (int c : children[cur])
        {
            depth[c] = depth[cur] + 1;
            q.push(c);
        }
    }

    long long total_delta = 0;
#ifndef SGX_ENCLAVE_BUILD
    vector<double> bottomUpNodeMs(n, 0.0), topDownNodeMs(n, 0.0);
#endif

    auto bottomUpNode = [&](int p, bool parallelChildren)
    {
        if (children[p].empty())
            return;

#ifndef SGX_ENCLAVE_BUILD
        auto nodeStart = high_resolution_clock::now();
#endif
        int k = (int)children[p].size();
        vector<vector<int>> semiJoinValues(k);

        if (parallelChildren)
        {
#pragma omp parallel for schedule(static)
            for (int i = 0; i < k; i++)
            {
                int c = children[p][i];
                int valueCol = children[c].empty() ? -1 : (int)tables[c][0].size() - 1;
                ParallelSemiJoin semiJoin(tables[p], joinColInParent[c], tables[c], joinColInChild[c], valueCol);
                semiJoin.executeValueOnly();
                semiJoinValues[i] = semiJoin.getResultValues();
            }
        }
        else
        {
            for (int i = 0; i < k; i++)
            {
                int c = children[p][i];
                int valueCol = children[c].empty() ? -1 : (int)tables[c][0].size() - 1;
                ParallelSemiJoin semiJoin(tables[p], joinColInParent[c], tables[c], joinColInChild[c], valueCol);
                semiJoin.executeValueOnly();
                semiJoinValues[i] = semiJoin.getResultValues();
            }
        }

#pragma omp parallel for schedule(static)
        for (int i = 0; i < (int)tables[p].size(); i++)
        {
            int oldSize = tables[p][i].size();
            tables[p][i].resize(oldSize + k + 1);

            int product = 1;

            for (int j = 0; j < k; j++)
            {
                int val = semiJoinValues[j][i];
                product *= val;
                tables[p][i][oldSize + j] = val;
            }

            tables[p][i][oldSize + k] = product;
        }
#ifndef SGX_ENCLAVE_BUILD
        bottomUpNodeMs[p] = duration<double, milli>(high_resolution_clock::now() - nodeStart).count();
#endif
    };

    setPrimitiveProfilePhase(PrimitivePhaseJTFWarmupUpFilter);
    double sgxBottomUpStart = sgxProfileNowMs();
    // 1、Bottom-up filter: independent subtrees at the same depth run in parallel.
    for (int d = (int)levels.size() - 1; d >= 0; --d)
    {
        vector<int> internalNodes;
        internalNodes.reserve(levels[d].size());
        for (int p : levels[d])
            if (!children[p].empty())
                internalNodes.push_back(p);
        if (internalNodes.empty())
            continue;

        if ((int)internalNodes.size() == 1)
        {
            bottomUpNode(internalNodes[0], false);
        }
        else
        {
#pragma omp parallel for schedule(static)
            for (int i = 0; i < (int)internalNodes.size(); ++i)
                bottomUpNode(internalNodes[i], false);
        }
    }
    double sgxBottomUpEnd = sgxProfileNowMs();
    setPrimitiveProfilePhase(PrimitivePhaseUnscoped);

#ifndef SGX_ENCLAVE_BUILD
    vector<double> bottomUpCritical(n, 0.0);
    for (int d = (int)levels.size() - 1; d >= 0; --d)
    {
        for (int u : levels[d])
        {
            double slowestChild = 0.0;
            for (int c : children[u])
                slowestChild = max(slowestChild, bottomUpCritical[c]);
            bottomUpCritical[u] = slowestChild + bottomUpNodeMs[u];
        }
    }

    auto materializeStart = high_resolution_clock::now();
#endif
    double sgxMaterializeStart = sgxProfileNowMs();
    vector<Table> semiJoinTables(n);
    for (int oi = (int)order.size() - 1; oi >= 0; --oi)
    {
        int p = order[oi];
        if (children[p].empty())
        {
            semiJoinTables[p] = tables[p];
        }
        else
        {
            int keyCount = tableKeys[p];
            int sz = (int)tables[p].size();
            semiJoinTables[p].resize(sz);

            if (p == root)
            {
#pragma omp parallel for reduction(+ : total_delta)
                for (int i = 0; i < sz; i++)
                {
                    long long product = tables[p][i].back();
                    if (product == 0)
                        semiJoinTables[p][i].assign(keyCount, 0);
                    else
                    {
                        total_delta += product;
                        semiJoinTables[p][i].assign(tables[p][i].begin(),
                                                    tables[p][i].begin() + keyCount);
                    }
                }
            }
            else
            {
#pragma omp parallel for
                for (int i = 0; i < sz; i++)
                {
                    if (tables[p][i].back() == 0)
                        semiJoinTables[p][i].assign(keyCount, 0);
                    else
                        semiJoinTables[p][i].assign(tables[p][i].begin(),
                                                    tables[p][i].begin() + keyCount);
                }
            }
        }
    }
#ifndef SGX_ENCLAVE_BUILD
    double materializeMs = duration<double, milli>(high_resolution_clock::now() - materializeStart).count();
#endif
    double sgxMaterializeEnd = sgxProfileNowMs();

    // 2. Top-down filter: use parent to filter child tuples
    setPrimitiveProfilePhase(PrimitivePhaseJTFWarmupDownFilter);
    double sgxTopDownStart = sgxProfileNowMs();
    vector<Table> topDownTables(n);
    topDownTables[root] = std::move(semiJoinTables[root]);

    auto topDownNode = [&](int p, bool parallelChildren)
    {
        if (children[p].empty())
            return;

#ifndef SGX_ENCLAVE_BUILD
        auto nodeStart = high_resolution_clock::now();
#endif
        int k = (int)children[p].size();
        vector<vector<int>> tdValues(k);

        if (parallelChildren)
        {
            // Semi-join each child against current parent: child ⋉ parent
#pragma omp parallel for schedule(static)
            for (int i = 0; i < k; i++)
            {
                int c = children[p][i];
                ParallelSemiJoin semiJoin(semiJoinTables[c], joinColInChild[c],
                                          topDownTables[p], joinColInParent[c], -1);
                semiJoin.executeValueOnly();
                tdValues[i] = semiJoin.getResultValues();
            }
        }
        else
        {
            for (int i = 0; i < k; i++)
            {
                int c = children[p][i];
                ParallelSemiJoin semiJoin(semiJoinTables[c], joinColInChild[c],
                                          topDownTables[p], joinColInParent[c], -1);
                semiJoin.executeValueOnly();
                tdValues[i] = semiJoin.getResultValues();
            }
        }

        // Build topDownTables[c]: keep row if Sc > 0, else zero out
        for (int i = 0; i < k; i++)
        {
            int c = children[p][i];
            int sz = (int)semiJoinTables[c].size();
            int keyCount = tableKeys[c];
            topDownTables[c].resize(sz);

#pragma omp parallel for schedule(static)
            for (int j = 0; j < sz; j++)
            {
                if (tdValues[i][j] == 0)
                    topDownTables[c][j].assign(keyCount, 0);
                else
                    topDownTables[c][j] = semiJoinTables[c][j];
            }
            Table().swap(semiJoinTables[c]);
        }
#ifndef SGX_ENCLAVE_BUILD
        topDownNodeMs[p] = duration<double, milli>(high_resolution_clock::now() - nodeStart).count();
#endif
    };

    // Process top-down. Nodes at the same depth have already received their
    // parent-filtered tables, and they write to disjoint child subtrees.
    for (int d = 0; d < (int)levels.size(); ++d)
    {
        vector<int> internalNodes;
        internalNodes.reserve(levels[d].size());
        for (int p : levels[d])
            if (!children[p].empty())
                internalNodes.push_back(p);
        if (internalNodes.empty())
            continue;

        if ((int)internalNodes.size() == 1)
        {
            topDownNode(internalNodes[0], false);
        }
        else
        {
#pragma omp parallel for schedule(static)
            for (int i = 0; i < (int)internalNodes.size(); ++i)
                topDownNode(internalNodes[i], false);
        }
    }
    double sgxTopDownEnd = sgxProfileNowMs();
    setPrimitiveProfilePhase(PrimitivePhaseUnscoped);

    g_lastJTFWarmupFilterUpMs = sgxBottomUpEnd - sgxBottomUpStart;
    g_lastJTFWarmupFilterMaterializeMs = sgxMaterializeEnd - sgxMaterializeStart;
    g_lastJTFWarmupFilterDownMs = sgxTopDownEnd - sgxTopDownStart;
    g_lastJTFWarmupFilterParallelMs = g_lastJTFWarmupFilterUpMs +
                                     g_lastJTFWarmupFilterMaterializeMs +
                                     g_lastJTFWarmupFilterDownMs;

#ifndef SGX_ENCLAVE_BUILD
    vector<double> topDownCritical(n, 0.0);
    topDownCritical[root] = topDownNodeMs[root];
    for (int u : order)
    {
        for (int c : children[u])
            topDownCritical[c] = topDownCritical[u] + topDownNodeMs[c];
    }
    double topDownPathMs = 0.0;
    for (double v : topDownCritical)
        topDownPathMs = max(topDownPathMs, v);

    g_lastJTFWarmupFilterUpMs = bottomUpCritical[root];
    g_lastJTFWarmupFilterMaterializeMs = materializeMs;
    g_lastJTFWarmupFilterDownMs = topDownPathMs;
    g_lastJTFWarmupFilterParallelMs = g_lastJTFWarmupFilterUpMs +
                                     g_lastJTFWarmupFilterMaterializeMs +
                                     g_lastJTFWarmupFilterDownMs;
    if (sgxProfileEnabled())
        printf("  [JTF-WarmupFilter parallel-estimate] bottomUpCritical=%.2f ms  materialize=%.2f ms  topDownCritical=%.2f ms  total=%.2f ms\n",
               g_lastJTFWarmupFilterUpMs, g_lastJTFWarmupFilterMaterializeMs,
               g_lastJTFWarmupFilterDownMs, g_lastJTFWarmupFilterParallelMs);

    if (sgxProfileEnabled())
        cout << "JTF-Warmup: sum of delta at root = " << total_delta << endl;
#endif
    return {topDownTables, total_delta};
}

Table JoinByJTFWarmup(vector<Table> &tables, const vector<int> &parent, int root,
                       const vector<int> &joinColInParent, const vector<int> &joinColInChild, const vector<int> &tableKeys, const int out_size)
{
    int previousPrimitivePhase = getPrimitiveProfilePhase();
    setPrimitiveProfilePhase(PrimitivePhaseJTFWarmupJoin);
    g_lastJTFWarmupJoinParallelMs = 0.0;
    g_lastJTFWarmupJoinAugmentMs = 0.0;
    g_lastJTFWarmupJoinFillDimMs = 0.0;
    g_lastJTFWarmupJoinExpandMs = 0.0;
    g_lastJTFWarmupJoinAlignMs = 0.0;
    g_lastJTFWarmupJoinResultMs = 0.0;
    double sgxJoinStart = sgxProfileNowMs();
    int n = tables.size();

    // Build children list
    vector<vector<int>> children(n);
    for (int i = 0; i < n; i++)
        if (parent[i] != -1)
            children[parent[i]].push_back(i);

    // BFS order: root first, then children level by level. The level grouping
    // lets independent subtrees join in parallel during the bottom-up pass.
    vector<int> order;
    vector<vector<int>> levels;
    vector<int> depth(n, -1);
    queue<int> q;
    q.push(root);
    depth[root] = 0;
    while (!q.empty())
    {
        int cur = q.front(); q.pop();
        if ((int)levels.size() <= depth[cur])
            levels.resize(depth[cur] + 1);
        levels[depth[cur]].push_back(cur);
        order.push_back(cur);
        for (int c : children[cur])
        {
            depth[c] = depth[cur] + 1;
            q.push(c);
        }
    }

    // Keep the old output column order: root-first BFS order.
    // The joins below are bottom-up, so subtree columns may be appended in a
    // different order; offsets let us restore the original layout at the end.
    vector<int> outputOrder = order;
    int outputCols = 0;
    for (int u : outputOrder)
        outputCols += tableKeys[u];

    vector<Table> partial(n);
    vector<int> partialCols(n, 0);
    vector<vector<int>> colOffset(n, vector<int>(n, -1));
    for (int u = 0; u < n; ++u)
    {
        partial[u] = tables[u];
        partialCols[u] = tableKeys[u];
        colOffset[u][u] = 0;
    }

    vector<double> augByNode(n, 0.0), fillByNode(n, 0.0), expByNode(n, 0.0), alnByNode(n, 0.0), resByNode(n, 0.0);
#ifndef SGX_ENCLAVE_BUILD
    vector<double> joinNodeMs(n, 0.0);
#endif

    auto joinNode = [&](int p)
    {
#ifndef SGX_ENCLAVE_BUILD
        auto nodeStart = high_resolution_clock::now();
#endif
        double localAug = 0.0, localFill = 0.0, localExp = 0.0, localAln = 0.0, localRes = 0.0;

        for (int c : children[p])
        {
            // Map both join columns to their positions in the two accumulated
            // subtree results.
            int joinCol1 = colOffset[p][p] + joinColInParent[c];
            int joinCol2 = colOffset[c][c] + joinColInChild[c];
            int keys2 = partialCols[c];
            int leftInputRows = (int)partial[p].size();
            int rightInputRows = (int)partial[c].size();
            bool useFinalOIDAJoin = (n == 2);

            if (useFinalOIDAJoin)
            {
                vector<Table> binaryTables(2);
                binaryTables[0] = std::move(partial[p]);
                binaryTables[1] = std::move(partial[c]);
                markZeroJoinKeysAsDummy(binaryTables[0], joinCol1, 100000007);
                markZeroJoinKeysAsDummy(binaryTables[1], joinCol2, 100000009);

                vector<int> binaryParent = {-1, 0};
                vector<int> binaryJoinParent = {-1, joinCol1};
                vector<int> binaryJoinChild = {-1, joinCol2};
                vector<int> binaryKeys = {partialCols[p], keys2};

                double degreeStart = sgxProfileNowMs();
                vector<vector<int>> binaryDelta =
                    JTFPosjEQDegrees(binaryTables, 0, binaryParent,
                                 binaryJoinParent, binaryJoinChild);
                double degreeEnd = sgxProfileNowMs();
                partial[p] = OIDA(std::move(binaryTables), binaryParent, 0,
                                   binaryJoinParent, binaryJoinChild,
                                   binaryKeys, binaryDelta, out_size);
                OIDATiming binaryTiming = getLastOIDATiming();
                if (partial[p].empty() && out_size > 0)
                    partial[p].assign(out_size, vector<int>(partialCols[p] + keys2, 0));
                Table().swap(partial[c]);

                if (sgxProfileEnabled())
                {
                    char buf[320];
                    snprintf(buf, sizeof(buf),
                             "  [JTF-WarmupJoin final-OIDA edge p=%d c=%d] inputRows=%d,%d outSize=%d resultRows=%d cols=%d degree=%.2f prepare=%.2f expand=%.2f topDown=%.2f",
                             p, c, leftInputRows, rightInputRows, out_size,
                             (int)partial[p].size(), partial[p].empty() ? 0 : (int)partial[p][0].size(),
                             degreeEnd - degreeStart,
                             binaryTiming.prepareMs,
                             binaryTiming.expandMs,
                             binaryTiming.materializeMs);
                    sgxProfilePrint(buf);
                }
#ifndef SGX_ENCLAVE_BUILD
#pragma omp critical(JTFWarmupJoinPrint)
                {
                    if (sgxProfileEnabled())
                        printf("  [JTF-WarmupJoin final-OIDA p=%d->c=%d] degree=%.1f ms  prepare=%.1f ms  expand=%.1f ms  topDown=%.1f ms\n",
                               p, c, degreeEnd - degreeStart, binaryTiming.prepareMs,
                               binaryTiming.expandMs, binaryTiming.materializeMs);
                }
#endif
                localAug += degreeEnd - degreeStart;
                localFill += binaryTiming.prepareMs;
                localExp += binaryTiming.expandMs;
                localAln += binaryTiming.materializeMs;
            }
            else
            {
                JTFWarmupJoin joiner(std::move(partial[p]), joinCol1, partialCols[p],
                                  std::move(partial[c]), joinCol2, keys2, out_size);
                joiner.join();
                partial[p] = joiner.getResult();
                Table().swap(partial[c]);
                if (sgxProfileEnabled())
                {
                    char buf[320];
                    snprintf(buf, sizeof(buf),
                             "  [JTF-WarmupJoin edge p=%d c=%d] inputRows=%d,%d outSize=%d resultRows=%d cols=%d augment=%.2f fillDim=%.2f expand=%.2f align=%.2f result=%.2f",
                             p, c, leftInputRows, rightInputRows, out_size,
                             (int)partial[p].size(), partial[p].empty() ? 0 : (int)partial[p][0].size(),
                             joiner.ms_augment, joiner.ms_fillDim, joiner.ms_expand, joiner.ms_align, joiner.ms_result);
                    sgxProfilePrint(buf);
                }

#ifndef SGX_ENCLAVE_BUILD
#pragma omp critical(JTFWarmupJoinPrint)
                {
                    if (sgxProfileEnabled())
                        printf("  [JTF-WarmupJoin p=%d->c=%d] augment=%.1f ms  fillDim=%.1f ms  expand=%.1f ms  align=%.1f ms  result=%.1f ms\n",
                               p, c, joiner.ms_augment, joiner.ms_fillDim, joiner.ms_expand, joiner.ms_align, joiner.ms_result);
                }
#endif
                localAug += joiner.ms_augment;
                localFill += joiner.ms_fillDim;
                localExp += joiner.ms_expand;
                localAln += joiner.ms_align;
                localRes += joiner.ms_result;
            }

            int childBase = partialCols[p];
            for (int v = 0; v < n; ++v)
            {
                if (colOffset[c][v] >= 0)
                    colOffset[p][v] = childBase + colOffset[c][v];
            }
            partialCols[p] += keys2;
            partialCols[c] = 0;
        }
        augByNode[p] = localAug;
        fillByNode[p] = localFill;
        expByNode[p] = localExp;
        alnByNode[p] = localAln;
        resByNode[p] = localRes;
#ifndef SGX_ENCLAVE_BUILD
        joinNodeMs[p] = duration<double, milli>(high_resolution_clock::now() - nodeStart).count();
#endif
    };

    // Join children into their parent in bottom-up order. Nodes on the same
    // depth own disjoint subtrees, so they can run concurrently. A single
    // parent still joins its children sequentially because each join updates
    // partial[p] and the next child depends on that accumulated result.
    for (int d = (int)levels.size() - 1; d >= 0; --d)
    {
        vector<int> internalNodes;
        internalNodes.reserve(levels[d].size());
        for (int p : levels[d])
            if (!children[p].empty())   
                internalNodes.push_back(p);
        if (internalNodes.empty())
            continue;

        // If there is only one node at this depth, run it outside an outer
        // OpenMP region so the parallel sort/expand inside JTFWarmupJoin can
        // use all threads. With nested OpenMP disabled, wrapping one node in a
        // parallel-for serializes most inner parallel work.
        if ((int)internalNodes.size() == 1)
        {
            joinNode(internalNodes[0]);
            continue;
        }

        // Independent subtree roots at this level can really run in parallel.
#pragma omp parallel for
        for (int i = 0; i < (int)internalNodes.size(); ++i)
            joinNode(internalNodes[i]);
    }

    double _tot_aug = 0, _tot_fill = 0, _tot_exp = 0, _tot_aln = 0, _tot_res = 0;
    for (int u = 0; u < n; ++u)
    {
        _tot_aug += augByNode[u];
        _tot_fill += fillByNode[u];
        _tot_exp += expByNode[u];
        _tot_aln += alnByNode[u];
        _tot_res += resByNode[u];
    }
    g_lastJTFWarmupJoinAugmentMs = _tot_aug;
    g_lastJTFWarmupJoinFillDimMs = _tot_fill;
    g_lastJTFWarmupJoinExpandMs = _tot_exp;
    g_lastJTFWarmupJoinAlignMs = _tot_aln;
    g_lastJTFWarmupJoinResultMs = _tot_res;

#ifndef SGX_ENCLAVE_BUILD
    if (sgxProfileEnabled())
        printf("  [JTF-WarmupJoin TOTAL] augment=%.1f ms  fillDim=%.1f ms  expand=%.1f ms  align=%.1f ms  result=%.1f ms\n",
               _tot_aug, _tot_fill, _tot_exp, _tot_aln, _tot_res);

    vector<double> criticalMs(n, 0.0);
    for (int d = (int)levels.size() - 1; d >= 0; --d)
    {
        for (int u : levels[d])
        {
            double slowestChild = 0.0;
            for (int c : children[u])
                slowestChild = max(slowestChild, criticalMs[c]);
            criticalMs[u] = slowestChild + joinNodeMs[u];
        }
    }

    auto finalStart = high_resolution_clock::now();
#endif
    Table result(partial[root].size(), vector<int>(outputCols, 0));
#pragma omp parallel for schedule(static)
    for (int i = 0; i < (int)partial[root].size(); ++i)
    {
        int dst = 0;
        for (int u : outputOrder)
        {
            int src = colOffset[root][u];
            for (int k = 0; k < tableKeys[u]; ++k)
                result[i][dst + k] = partial[root][i][src + k];
            dst += tableKeys[u];
        }
    }
#ifndef SGX_ENCLAVE_BUILD
    double finalMaterializeMs = duration<double, milli>(high_resolution_clock::now() - finalStart).count();
    g_lastJTFWarmupJoinParallelMs = criticalMs[root] + finalMaterializeMs;
    if (sgxProfileEnabled())
        printf("  [JTF-WarmupJoin parallel] criticalJoin=%.1f ms  finalMaterialize=%.1f ms  total=%.1f ms\n",
               criticalMs[root], finalMaterializeMs, g_lastJTFWarmupJoinParallelMs);
#else
    g_lastJTFWarmupJoinParallelMs = sgxProfileNowMs() - sgxJoinStart;
#endif

    setPrimitiveProfilePhase(previousPrimitivePhase);
    return result;
}
