#include "../include/ParallelBitonicSort.h"
#include "../include/PrimitiveProfile.h"
#include <omp.h>
#include <climits>
#include <iostream>
#include <algorithm>
#include <cstdlib>

#ifdef SGX_ENCLAVE_BUILD
#include "sgx_log.h"
#define cout sgx_cout
#define cerr sgx_cerr
#define endl sgx_endl
#endif

namespace
{
static inline void conditionalSwapKey(__int128_t &a, __int128_t &b, bool cond)
{
    unsigned __int128 mask = (unsigned __int128)0 - (unsigned __int128)cond;
    unsigned __int128 ua = (unsigned __int128)a;
    unsigned __int128 ub = (unsigned __int128)b;
    unsigned __int128 diff = (ua ^ ub) & mask;
    a = (__int128_t)(ua ^ diff);
    b = (__int128_t)(ub ^ diff);
}

static inline void conditionalSwapInt(int &a, int &b, bool cond)
{
    unsigned int mask = 0u - (unsigned int)cond;
    unsigned int ua = (unsigned int)a;
    unsigned int ub = (unsigned int)b;
    unsigned int diff = (ua ^ ub) & mask;
    a = (int)(ua ^ diff);
    b = (int)(ub ^ diff);
}

static void conditionalSwapFlatRow(std::vector<int> &rows, int aBase, int bBase, int cols, bool cond)
{
    for (int i = 0; i < cols; ++i)
        conditionalSwapInt(rows[aBase + i], rows[bBase + i], cond);
}

static int greatestPowerOfTwoLessThan(int value)
{
    int power = 1;
    while ((power << 1) < value)
        power <<= 1;
    return power;
}

static void arbitraryBitonicMerge(std::vector<int> &rows,
                                  std::vector<__int128_t> &keys,
                                  int rowWidth, int first, int count,
                                  bool ascending)
{
    if (count <= 1)
        return;
    constexpr int TaskThreshold = 16384;
    int stride = greatestPowerOfTwoLessThan(count);
    int comparisons = count - stride;
    if (count >= TaskThreshold)
    {
#pragma omp taskloop grainsize(1024) shared(rows, keys) firstprivate(rowWidth, first, stride, comparisons, ascending)
        for (int offset = 0; offset < comparisons; ++offset)
        {
            int i = first + offset;
            int j = i + stride;
            bool doSwap = ascending ? keys[i] > keys[j] : keys[i] < keys[j];
            conditionalSwapKey(keys[i], keys[j], doSwap);
            conditionalSwapFlatRow(rows, i * rowWidth, j * rowWidth,
                                   rowWidth, doSwap);
        }
    }
    else
    {
        for (int offset = 0; offset < comparisons; ++offset)
        {
            int i = first + offset;
            int j = i + stride;
            bool doSwap = ascending ? keys[i] > keys[j] : keys[i] < keys[j];
            conditionalSwapKey(keys[i], keys[j], doSwap);
            conditionalSwapFlatRow(rows, i * rowWidth, j * rowWidth,
                                   rowWidth, doSwap);
        }
    }

    if (count >= TaskThreshold)
    {
#pragma omp task shared(rows, keys) firstprivate(rowWidth, first, stride, ascending)
        arbitraryBitonicMerge(rows, keys, rowWidth, first, stride, ascending);
#pragma omp task shared(rows, keys) firstprivate(rowWidth, first, count, stride, ascending)
        arbitraryBitonicMerge(rows, keys, rowWidth, first + stride,
                              count - stride, ascending);
#pragma omp taskwait
    }
    else
    {
        arbitraryBitonicMerge(rows, keys, rowWidth, first, stride, ascending);
        arbitraryBitonicMerge(rows, keys, rowWidth, first + stride,
                              count - stride, ascending);
    }
}

static void arbitraryBitonicSort(std::vector<int> &rows,
                                 std::vector<__int128_t> &keys,
                                 int rowWidth, int first, int count,
                                 bool ascending)
{
    if (count <= 1)
        return;
    constexpr int TaskThreshold = 16384;
    int leftCount = count / 2;
    int rightCount = count - leftCount;
    if (count >= TaskThreshold)
    {
#pragma omp task shared(rows, keys) firstprivate(rowWidth, first, leftCount, ascending)
        arbitraryBitonicSort(rows, keys, rowWidth, first, leftCount, !ascending);
#pragma omp task shared(rows, keys) firstprivate(rowWidth, first, leftCount, rightCount, ascending)
        arbitraryBitonicSort(rows, keys, rowWidth, first + leftCount,
                             rightCount, ascending);
#pragma omp taskwait
    }
    else
    {
        arbitraryBitonicSort(rows, keys, rowWidth, first, leftCount, !ascending);
        arbitraryBitonicSort(rows, keys, rowWidth, first + leftCount,
                             rightCount, ascending);
    }
    arbitraryBitonicMerge(rows, keys, rowWidth, first, count, ascending);
}

int jtfPosjEQEffectiveWorkers(int requestedOverride = 0)
{
    int requested = requestedOverride > 0 ? requestedOverride : omp_get_max_threads();
    return std::max(1, requested);
}

}

ParallelBitonicSorter::ParallelBitonicSorter(std::vector<std::vector<int>> arr,
                                             std::vector<int> keyColumns,
                                             bool direction,
                                             int workerThreads)
    : length((int)arr.size()),
      original_length((int)arr.size()),
      array(std::move(arr)),
      rowWidth(array.empty() ? 0 : (int)array[0].size()),
      keyCols(std::move(keyColumns)),
      dire(direction),
      workerThreads(workerThreads)
{
    computeLexKeys();
}

ParallelBitonicSorter::ParallelBitonicSorter(std::vector<int> flatRows,
                                             int rows,
                                             int cols,
                                             std::vector<int> keyColumns,
                                             bool direction,
                                             int workerThreads)
    : length(rows),
      original_length(rows),
      flatRows(std::move(flatRows)),
      rowWidth(cols),
      keyCols(std::move(keyColumns)),
      dire(direction),
      workerThreads(workerThreads)
{
    computeLexKeys();
}

void ParallelBitonicSorter::computeLexKeys()
{
    int workers = jtfPosjEQEffectiveWorkers(workerThreads);
    if (!array.empty())
    {
        flatRows.resize((size_t)length * rowWidth);
#pragma omp parallel for schedule(static) num_threads(workers)
        for (int i = 0; i < length; ++i)
        {
            int base = i * rowWidth;
            for (int j = 0; j < rowWidth; ++j)
                flatRows[base + j] = array[i][j];
        }
        array.clear();
        array.shrink_to_fit();
    }

    int maxVal = 0;
#pragma omp parallel for reduction(max : maxVal) schedule(static) num_threads(workers)
    for (int i = 0; i < length; ++i)
        for (int col : keyCols)
        {
            int v = std::abs(flatRows[i * rowWidth + col]);
            if (v > maxVal) maxVal = v;
        }

    __int128_t keyBase = 1;
    while (keyBase <= maxVal) keyBase *= 10;
    if (keyBase < 10) keyBase = 10;
    __int128_t enc_base = 2 * keyBase;

    lex_keys.resize(length);
#pragma omp parallel for schedule(static) num_threads(workers)
    for (int i = 0; i < length; ++i)
    {
        __int128_t key = 0;
        for (int col : keyCols)
            key = key * enc_base + ((__int128_t)flatRows[i * rowWidth + col] + keyBase);
        lex_keys[i] = key;
    }
}

void ParallelBitonicSorter::Sorter()
{
    PrimitiveProfileScope primitiveScope(PrimitiveSort);
    if (length <= 0 || rowWidth <= 0)
        return;

    int n = length;
    int teamThreads = 1;

    // The arbitrary-length sorting network has the same oblivious
    // compare-exchange semantics without padding n to the next power of two.
    // Its task graph depends only on the public row count.
    int workers = jtfPosjEQEffectiveWorkers(workerThreads);
#pragma omp parallel num_threads(workers)
    {
#pragma omp single
        {
            teamThreads = omp_get_num_threads();
            arbitraryBitonicSort(flatRows, lex_keys, rowWidth, 0, n, dire);
        }
    }

#if defined(BITONIC_SORT_DEBUG) && !defined(SGX_ENCLAVE_BUILD)
    if (n >= 100000)
    {
#pragma omp critical(BitonicDebugPrint)
        {
            printf("    [BitonicSort debug] rows=%d cols=%d keys=%d direction=%s teamThreads=%d maxThreads=%d activeLevel=%d\n",
                   n,
                   rowWidth,
                   (int)keyCols.size(),
                   dire ? "asc" : "desc",
                   teamThreads,
                   omp_get_max_threads(),
                   omp_get_active_level());
        }
    }
#endif

    length = original_length;
}

void ParallelBitonicSorter::printData()
{
#ifdef SGX_ENCLAVE_BUILD
    return;
#else
    for (int i = 0; i < length; ++i)
    {
        for (int j = 0; j < rowWidth; ++j)
        {
            cout << flatRows[i * rowWidth + j] << " ";
        }
        cout << "\n";
    }
#endif
}

std::vector<std::vector<int>> ParallelBitonicSorter::getSortedData()
{
    std::vector<std::vector<int>> sorted;
    sorted.resize(original_length, std::vector<int>(rowWidth));

#pragma omp parallel for schedule(static) num_threads(jtfPosjEQEffectiveWorkers(workerThreads))
    for (int i = 0; i < original_length; ++i)
    {
        int base = i * rowWidth;
        for (int j = 0; j < rowWidth; ++j)
            sorted[i][j] = flatRows[base + j];
    }
    return sorted;
}

std::vector<int> ParallelBitonicSorter::takeSortedFlatData()
{
    flatRows.resize((size_t)original_length * rowWidth);
    return std::move(flatRows);
}
