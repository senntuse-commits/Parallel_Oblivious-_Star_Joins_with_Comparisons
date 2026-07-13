#include "../include/JTF-PosjEQ.h"

#include <algorithm>
#include <climits>
#include <chrono>
#include <utility>

#include "../include/Aggtree.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/sgx_profile.h"

namespace
{
double g_lastJTFPosjEQDegreeMs = 0.0;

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

vector<int> equalityDegree(const Table &center,
                           const Table &leaf,
                           int centerKeyCol,
                           int leafKeyCol,
                           int threads)
{
    vector<int> degree(center.size(), 0);
    if (center.empty() || leaf.empty() ||
        centerKeyCol < 0 || leafKeyCol < 0)
    {
        return degree;
    }

    Table merged;
    merged.reserve(center.size() + leaf.size());
    for (int r = 0; r < (int)center.size(); ++r)
        merged.push_back({center[r][centerKeyCol], 0, r, 0});
    for (int r = 0; r < (int)leaf.size(); ++r)
        merged.push_back({leaf[r][leafKeyCol], 1, r, 1});

    ParallelBitonicSorter sorter(std::move(merged), {0, 1}, true, threads);
    sorter.Sorter();
    merged = sorter.getSortedData();

    vector<int> sameKey(merged.size(), 0);
    vector<int> leafIndicator(merged.size(), 0);
    for (int i = 0; i < (int)merged.size(); ++i)
    {
        sameKey[i] = (i > 0 && merged[i][0] == merged[i - 1][0]) ? 1 : 0;
        leafIndicator[i] = merged[i][3];
    }

    vector<int> suffixDegree = Aggtree(leafIndicator, sameKey, 1, threads).SuffixTreeRun();
    for (int i = 0; i < (int)merged.size(); ++i)
        if (merged[i][3] == 0)
            degree[merged[i][2]] = suffixDegree[i];

    return degree;
}
}

vector<vector<int>> JTFPosjEQDegrees(const vector<Table> &tables,
                                 int root,
                                 const vector<int> &parent,
                                 const vector<int> &joinColInParent,
                                 const vector<int> &joinColInChild,
                                 int workerThreads)
{
    double start = nowMs();
    vector<vector<int>> degrees(tables.size());
    if (root < 0 || root >= (int)tables.size())
    {
        g_lastJTFPosjEQDegreeMs = nowMs() - start;
        return degrees;
    }

    vector<int> children;
    for (int child = 0; child < (int)tables.size(); ++child)
    {
        if (child == root || parent[child] != root)
            continue;
        if (joinColInParent[child] < 0 || joinColInChild[child] < 0)
            continue;
        children.push_back(child);
    }

    int maxThreads = std::max(
        1, workerThreads > 0 ? workerThreads : omp_get_max_threads());

    const int centerRows = (int)tables[root].size();
    long long totalRows64 = (long long)centerRows * (long long)children.size();
    for (int child : children)
        totalRows64 += (long long)tables[child].size();

    // The flat sorter uses int row indexes. Extremely large inputs retain the
    // original per-branch implementation instead of overflowing those indexes.
    if (totalRows64 > INT_MAX)
    {
        for (int child : children)
            degrees[child] = equalityDegree(tables[root], tables[child],
                                            joinColInParent[child],
                                            joinColInChild[child], maxThreads);
        g_lastJTFPosjEQDegreeMs = nowMs() - start;
        return degrees;
    }

    const int totalRows = (int)totalRows64;
    const int rowWidth = 4;
    vector<int> offsets(children.size() + 1, 0);
    for (int branch = 0; branch < (int)children.size(); ++branch)
        offsets[branch + 1] = offsets[branch] + centerRows +
                              (int)tables[children[branch]].size();

    vector<int> merged((size_t)totalRows * rowWidth, 0);
    int buildWorkers = std::max(1, std::min((int)children.size(), maxThreads));
#pragma omp parallel for num_threads(buildWorkers) schedule(static)
    for (int branch = 0; branch < (int)children.size(); ++branch)
    {
        int child = children[branch];
        int baseRow = offsets[branch];
        for (int row = 0; row < centerRows; ++row)
        {
            size_t base = (size_t)(baseRow + row) * rowWidth;
            merged[base] = branch;
            merged[base + 1] = tables[root][row][joinColInParent[child]];
            merged[base + 2] = 0;
            merged[base + 3] = row;
        }
        for (int row = 0; row < (int)tables[child].size(); ++row)
        {
            size_t base = (size_t)(baseRow + centerRows + row) * rowWidth;
            merged[base] = branch;
            merged[base + 1] = tables[child][row][joinColInChild[child]];
            merged[base + 2] = 1;
            merged[base + 3] = -1;
        }
        degrees[child].assign(centerRows, 0);
    }

    ParallelBitonicSorter sorter(std::move(merged), totalRows, rowWidth,
                                 {0, 1, 2}, true, maxThreads);
    sorter.Sorter();
    merged = sorter.takeSortedFlatData();

    vector<int> sameGroup(totalRows, 0);
    vector<int> leafIndicator(totalRows, 0);
#pragma omp parallel for num_threads(maxThreads) schedule(static)
    for (int row = 0; row < totalRows; ++row)
    {
        size_t base = (size_t)row * rowWidth;
        leafIndicator[row] = merged[base + 2];
        if (row > 0)
        {
            size_t prev = base - rowWidth;
            sameGroup[row] = merged[base] == merged[prev] &&
                             merged[base + 1] == merged[prev + 1];
        }
    }

    vector<int> suffixDegree =
        Aggtree(std::move(leafIndicator), std::move(sameGroup), 1, maxThreads)
            .SuffixTreeRun();
#pragma omp parallel for num_threads(maxThreads) schedule(static)
    for (int row = 0; row < totalRows; ++row)
    {
        size_t base = (size_t)row * rowWidth;
        if (merged[base + 2] != 0)
            continue;
        int branch = merged[base];
        int centerRow = merged[base + 3];
        degrees[children[branch]][centerRow] = suffixDegree[row];
    }

    g_lastJTFPosjEQDegreeMs = nowMs() - start;
    return degrees;
}

double getLastJTFPosjEQDegreeMs()
{
    return g_lastJTFPosjEQDegreeMs;
}
