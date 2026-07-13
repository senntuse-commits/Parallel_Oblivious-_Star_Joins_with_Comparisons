#include "../include/JTFWarmupJoin.h"
#include "../include/ParallelBitonicSort.h"
#include "../include/Aggtree.h"
#include "../include/DupAggtree.h"
#include "../include/ObliViatorExpand.h"
#include "../include/ORcompact.h"
#include "../include/PrimitiveProfile.h"
#include "../include/sgx_profile.h"
#ifndef SGX_ENCLAVE_BUILD
#include <chrono>
#endif
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <omp.h>

#ifdef SGX_ENCLAVE_BUILD
#include "sgx_log.h"
#define cout sgx_cout
#define cerr sgx_cerr
#define endl sgx_endl
#endif

/* This file implements the JTFWarmupJoin methods
 * Table schemas:
 *   - T1: {k1,k2,k3,k4,...}
 *   - T2: {k1,k2,k3,k4,...}
 *   - join condition: T1.joinCol_1 = T2.joinCol_2
 *   - result: T1.{k1,k2,...} + T2.{k1,k2,...}
 */

namespace
{
constexpr int kFlatTaskLoopThreshold = 32768;
constexpr int kFlatRecursiveTaskThreshold = 32768;

struct FlatJoinTable
{
    int rows = 0;
    int cols = 0;
    vector<int> data;

    FlatJoinTable() = default;
    FlatJoinTable(int r, int c, int fill = 0)
        : rows(r), cols(c), data((size_t)r * c, fill) {}

    inline int &at(int r, int c)
    {
        return data[(size_t)r * cols + c];
    }

    inline const int &at(int r, int c) const
    {
        return data[(size_t)r * cols + c];
    }

    void resizeRows(int newRows, int fill = 0)
    {
        data.resize((size_t)newRows * cols, fill);
        rows = newRows;
    }
};

static int parMWJEffectiveWorkers()
{
    int requested = omp_get_max_threads();
#ifdef SGX_ENCLAVE_BUILD
    int cap = 16;
#else
    int cap = 8;
    if (const char *env = std::getenv("JTF_POSJEQ_MAX_WORKERS"))
    {
        int parsed = std::atoi(env);
        if (parsed > 0)
            cap = parsed;
    }
#endif
    return std::max(1, std::min(requested, cap));
}

static void flatSwapRows(FlatJoinTable &D, int i, int j, bool b)
{
    if (i == j)
        return;

    unsigned int mask = 0u - (unsigned int)b;
    int *ri = D.data.data() + (size_t)i * D.cols;
    int *rj = D.data.data() + (size_t)j * D.cols;
    for (int k = 0; k < D.cols; ++k)
    {
        unsigned int x = (unsigned int)ri[k];
        unsigned int y = (unsigned int)rj[k];
        unsigned int diff = (x ^ y) & mask;
        ri[k] = (int)(x ^ diff);
        rj[k] = (int)(y ^ diff);
    }
}

static inline void swapUint64(uint64_t &a, uint64_t &b, bool cond)
{
    uint64_t mask = 0ULL - (uint64_t)cond;
    uint64_t diff = (a ^ b) & mask;
    a ^= diff;
    b ^= diff;
}

static inline void swapUint128(unsigned __int128 &a, unsigned __int128 &b, bool cond)
{
    unsigned __int128 mask = (unsigned __int128)0 - (unsigned __int128)cond;
    unsigned __int128 diff = (a ^ b) & mask;
    a ^= diff;
    b ^= diff;
}

static void flatSwapInts(vector<int> &D, int i, int j, bool b)
{
    unsigned int mask = 0u - (unsigned int)(b && i != j);
    unsigned int x = (unsigned int)D[i];
    unsigned int y = (unsigned int)D[j];
    unsigned int diff = (x ^ y) & mask;
    D[i] = (int)(x ^ diff);
    D[j] = (int)(y ^ diff);
}

static void sortFlatTable(FlatJoinTable &table, vector<int> keyColumns, bool direction)
{
    PrimitiveProfileScope primitiveScope(PrimitiveSort);
    int n = table.rows;
    if (n <= 1 || table.cols <= 0)
        return;

    int workers = parMWJEffectiveWorkers();
    long long maxVal = 0;
#pragma omp parallel for reduction(max : maxVal) schedule(static) num_threads(workers)
    for (int i = 0; i < n; ++i)
    {
        for (int col : keyColumns)
        {
            long long v = table.at(i, col);
            if (v < 0)
                v = -v;
            if (v > maxVal)
                maxVal = v;
        }
    }

    __int128_t keyBase = 1;
    while (keyBase <= maxVal)
        keyBase *= 10;
    if (keyBase < 10)
        keyBase = 10;
    __int128_t encBase = 2 * keyBase;

    int len = 1;
    while (len < n)
        len <<= 1;

    __int128_t maxPacked = 0;
    for (int k = 0; k < (int)keyColumns.size(); ++k)
        maxPacked = maxPacked * encBase + (encBase - 1);
    const __int128_t uint64Max = (unsigned long long)std::numeric_limits<uint64_t>::max();
    bool canPack64 = maxPacked < uint64Max && encBase < uint64Max;

    table.resizeRows(len, 0);

    if (canPack64)
    {
        uint64_t encBase64 = (uint64_t)encBase;
        uint64_t keyBase64 = (uint64_t)keyBase;
        vector<uint64_t> keys(len, 0);
#pragma omp parallel for schedule(static) num_threads(workers)
        for (int i = 0; i < n; ++i)
        {
            uint64_t key = 0;
            for (int col : keyColumns)
                key = key * encBase64 + (uint64_t)((long long)table.at(i, col) + (long long)keyBase64);
            keys[i] = key;
        }

        uint64_t padKey = direction ? std::numeric_limits<uint64_t>::max() : 0;
        for (int i = n; i < len; ++i)
            keys[i] = padKey;

#pragma omp parallel num_threads(workers)
        {
            for (int k = 2; k <= len; k <<= 1)
            {
                for (int j = k >> 1; j > 0; j >>= 1)
                {
                    int pairCount = len >> 1;
#pragma omp for schedule(static)
                    for (int pair = 0; pair < pairCount; ++pair)
                    {
                        int low = pair & (j - 1);
                        int i = (pair << 1) - low;
                        int l = i + j;
                        bool asc = ((i & k) == 0) == direction;
                        bool doSwap = (keys[i] > keys[l]) == asc;
                        swapUint64(keys[i], keys[l], doSwap);
                        flatSwapRows(table, i, l, doSwap);
                    }
                }
            }
        }
    }
    else
    {
        vector<unsigned __int128> keys(len, 0);
#pragma omp parallel for schedule(static) num_threads(workers)
        for (int i = 0; i < n; ++i)
        {
            unsigned __int128 key = 0;
            for (int col : keyColumns)
                key = key * (unsigned __int128)encBase +
                      (unsigned __int128)((__int128_t)table.at(i, col) + keyBase);
            keys[i] = key;
        }

        unsigned __int128 padKey = 0;
        for (int k = 0; k < (int)keyColumns.size(); ++k)
            padKey = padKey * (unsigned __int128)encBase + (direction ? ((unsigned __int128)encBase - 1) : 0);
        for (int i = n; i < len; ++i)
            keys[i] = padKey;

#pragma omp parallel num_threads(workers)
        {
            for (int k = 2; k <= len; k <<= 1)
            {
                for (int j = k >> 1; j > 0; j >>= 1)
                {
                    int pairCount = len >> 1;
#pragma omp for schedule(static)
                    for (int pair = 0; pair < pairCount; ++pair)
                    {
                        int low = pair & (j - 1);
                        int i = (pair << 1) - low;
                        int l = i + j;
                        bool asc = ((i & k) == 0) == direction;
                        bool doSwap = (keys[i] > keys[l]) == asc;
                        swapUint128(keys[i], keys[l], doSwap);
                        flatSwapRows(table, i, l, doSwap);
                    }
                }
            }
        }
    }

    table.resizeRows(n);
}

static void flatOffCompact(FlatJoinTable &D, const vector<int> &M, int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        flatSwapRows(D, left, left + 1, ((1 - M[left]) * M[left + 1]) ^ z);
    }
    else if (n > 2)
    {
        int mid = left + n / 2;
        int m = 0;
        for (int i = left; i < mid; ++i)
            m += M[i];

        flatOffCompact(D, M, left, mid, z % (n / 2));
        flatOffCompact(D, M, mid, right, (z + m) % (n / 2));

        bool s = ((z % (n / 2) + m) >= (n / 2)) ^ (z >= (n / 2));
        for (int i = 0; i < n / 2; ++i)
        {
            bool b = s ^ (i >= ((z + m) % (n / 2)));
            flatSwapRows(D, left + i, left + i + n / 2, b);
        }
    }
}

static void flatORCompactRows(FlatJoinTable &D, const vector<int> &M, int left, int right)
{
    int n = right - left;
    if (n == 0)
        return;

    int n1 = 1;
    while ((n1 << 1) <= n)
        n1 <<= 1;
    int n2 = n - n1;
    int m = 0;
    for (int i = left; i < left + n2; ++i)
        m += M[i];

    flatORCompactRows(D, M, left, left + n2);
    flatOffCompact(D, M, left + n2, right, (n1 - n2 + m) % n1);

    for (int i = 0; i < n2; ++i)
        flatSwapRows(D, left + i, left + n1 + i, i >= m);
}

static void flatProfiledORCompact(FlatJoinTable &D, const vector<int> &M)
{
    PrimitiveProfileScope primitiveScope(PrimitiveCompact);
    int profilePhase = getPrimitiveProfilePhase();
    double start = sgxProfileNowMs();
    flatORCompactRows(D, M, 0, D.rows);
    double elapsed = sgxProfileNowMs() - start;
    addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, elapsed);
}

static void flatOExpandSub(FlatJoinTable &T, vector<int> &Q, int s, int e, int z)
{
    int n = e - s + 1;
    if (n <= 1)
        return;

    int half = n / 2;
    int mid = s + half;
    int m = 0;
    for (int i = 0; i < n; ++i)
        m += (Q[s + i] < mid);

    if (n == 2)
    {
        bool cond = !(m ^ z);
        flatSwapRows(T, s, e, cond);
        flatSwapInts(Q, s, e, cond);
        return;
    }

    bool condition0 = z < half;
    bool condition1 = (((z % half) + m) < half);
    bool condition3 = condition1 ^ condition0;
    int ii = (z + m) % half;

    if (half >= kFlatTaskLoopThreshold)
    {
#pragma omp taskloop
        for (int i = 0; i < half; ++i)
        {
            bool condition2 = condition3 ^ (ii <= i);
            flatSwapRows(T, s + i, s + i + half, condition2);
            flatSwapInts(Q, s + i, s + i + half, condition2);
        }
    }
    else
    {
        for (int i = 0; i < half; ++i)
        {
            bool condition2 = condition3 ^ (ii <= i);
            flatSwapRows(T, s + i, s + i + half, condition2);
            flatSwapInts(Q, s + i, s + i + half, condition2);
        }
    }

#pragma omp task shared(T, Q) firstprivate(s, mid, z, half) if (half >= kFlatRecursiveTaskThreshold)
    flatOExpandSub(T, Q, s, mid - 1, z % half);
#pragma omp task shared(T, Q) firstprivate(mid, e, z, m, half) if (half >= kFlatRecursiveTaskThreshold)
    flatOExpandSub(T, Q, mid, e, (z + m) % half);
#pragma omp taskwait
}

static void flatOExpandDistribute(FlatJoinTable &T, vector<int> &Q, int s, int e)
{
    int n = e - s;
    if (n <= 1)
        return;

    int n1 = 1;
    while ((n1 << 1) <= n)
        n1 <<= 1;
    int n2 = n - n1;
    int temp = s + n2;

    int m = 0;
    for (int i = 0; i < n2; ++i)
        m += (Q[s + i] < temp);

    if (n2 >= kFlatTaskLoopThreshold)
    {
#pragma omp taskloop
        for (int i = 0; i < n2; ++i)
        {
            bool b = m <= i;
            flatSwapRows(T, s + i, s + i + n1, b);
            flatSwapInts(Q, s + i, s + i + n1, b);
        }
    }
    else
    {
        for (int i = 0; i < n2; ++i)
        {
            bool b = m <= i;
            flatSwapRows(T, s + i, s + i + n1, b);
            flatSwapInts(Q, s + i, s + i + n1, b);
        }
    }

#pragma omp task shared(T, Q) firstprivate(s, n2) if (n >= kFlatRecursiveTaskThreshold)
    flatOExpandDistribute(T, Q, s, s + n2);
#pragma omp task shared(T, Q) firstprivate(s, n1, n2, e, m) if (n >= kFlatRecursiveTaskThreshold)
    flatOExpandSub(T, Q, s + n2, e - 1, (n1 - n2 + m) % n1);
#pragma omp taskwait
}

static FlatJoinTable flatOExpand(FlatJoinTable T, vector<int> M)
{
    PrimitiveProfileScope primitiveScope(PrimitiveExpand);
    if (T.rows == 0 || M.empty())
        return T;

    vector<int> flag(M.size(), 1);
    flag[0] = 0;
    vector<int> Q = Aggtree(M, flag, 1).PrefixTreeRun();
    int outSize = M[T.rows - 1] + Q[T.rows - 1];

    T.resizeRows(outSize, INT_MAX);
    Q.resize(outSize, INT_MAX);
#pragma omp parallel
    {
#pragma omp single
        flatOExpandDistribute(T, Q, 0, outSize);
    }

    vector<int> B(outSize, 0);
#pragma omp parallel for schedule(static)
    for (int i = 0; i < outSize; ++i)
        B[i] = (T.at(i, 0) == INT_MAX);

    T.data = DupAggtree(T.data, T.rows, T.cols, B).DupAggtreeRunFlat();
    return T;
}

static FlatJoinTable augmentTablesFlat(const Table &T1, int joinCol1, int keys1,
                                       const Table &T2, int joinCol2, int keys2)
{
    int n1 = (int)T1.size();
    int n2 = (int)T2.size();
    int width = std::max(keys1, keys2) + 1;
    FlatJoinTable T(n1 + n2, width, 0);

#pragma omp parallel for schedule(static)
    for (int i = 0; i < n1; ++i)
    {
        T.at(i, 0) = T1[i][joinCol1];
        T.at(i, 1) = 1;
        int out = 2;
        for (int j = 0; j < keys1; ++j)
            if (j != joinCol1)
                T.at(i, out++) = T1[i][j];
    }

#pragma omp parallel for schedule(static)
    for (int i = 0; i < n2; ++i)
    {
        int row = n1 + i;
        T.at(row, 0) = T2[i][joinCol2];
        T.at(row, 1) = 2;
        int out = 2;
        for (int j = 0; j < keys2; ++j)
            if (j != joinCol2)
                T.at(row, out++) = T2[i][j];
    }

    sortFlatTable(T, {0, 1, 2}, true);
    return T;
}

static void fillDimensionFlat(FlatJoinTable &T)
{
    int n = T.rows;
    vector<int> B(n, 0), M1(n, 0), M2(n, 0);

#pragma omp parallel for schedule(static)
    for (int i = 1; i < n; ++i)
        B[i] = T.at(i, 0) == T.at(i - 1, 0);

#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i)
    {
        M1[i] = T.at(i, 1) == 1;
        M2[i] = T.at(i, 1) == 2;
    }

    M1 = Aggtree(std::move(M1), B, 1).FullRun();
    M2 = Aggtree(std::move(M2), std::move(B), 1).FullRun();

    int oldCols = T.cols;
    FlatJoinTable out(T.rows, oldCols + 2, 0);
#pragma omp parallel for schedule(static)
    for (int i = 0; i < T.rows; ++i)
    {
        for (int k = 0; k < oldCols; ++k)
            out.at(i, k) = T.at(i, k);
        out.at(i, oldCols) = M1[i];
        out.at(i, oldCols + 1) = M2[i];
    }
    T = std::move(out);
}

static void fetchExpandFlat(const FlatJoinTable &T, int keys1, int keys2, int outSize,
                            FlatJoinTable &expandT1, FlatJoinTable &expandT2)
{
    int n = T.rows;
    int t1Width = keys1 + 4;
    int t2Width = keys2 + 3;
    FlatJoinTable t1Candidates(n, t1Width, 0);
    FlatJoinTable t2Candidates(n, t2Width, 0);
    vector<int> M1(n, 0), M2(n, 0);

#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i)
    {
        if (T.at(i, 0) != 0 && T.at(i, 1) == 1 && T.at(i, T.cols - 1) != 0)
        {
            for (int k = 0; k < keys1 + 1; ++k)
                t1Candidates.at(i, k) = T.at(i, k);
            t1Candidates.at(i, keys1 + 1) = T.at(i, T.cols - 2);
            t1Candidates.at(i, keys1 + 2) = T.at(i, T.cols - 1);
            M1[i] = 1;
        }
        if (T.at(i, 0) != 0 && T.at(i, 1) == 2 && T.at(i, T.cols - 2) != 0)
        {
            for (int k = 0; k < keys2 + 1; ++k)
                t2Candidates.at(i, k) = T.at(i, k);
            t2Candidates.at(i, keys2 + 1) = T.at(i, T.cols - 2);
            t2Candidates.at(i, keys2 + 2) = T.at(i, T.cols - 1);
            M2[i] = 1;
        }
    }

    flatProfiledORCompact(t1Candidates, M1);
    flatProfiledORCompact(t2Candidates, M2);

    int t1Count = 0;
    int t2Count = 0;
    for (int flag : M1)
        t1Count += flag;
    for (int flag : M2)
        t2Count += flag;

    int cnt = 0;
    int idx = 1;
    vector<int> g1;
    vector<int> g2;
    g1.reserve(t1Count + 1);
    g2.reserve(t2Count + 1);

    for (int i = 0; i < t1Count; ++i)
        cnt += t1Candidates.at(i, t1Width - 2);

    bool addDummy = cnt < outSize;
    expandT1 = FlatJoinTable(t1Count + (addDummy ? 1 : 0), t1Width, 0);
    expandT2 = FlatJoinTable(t2Count + (addDummy ? 1 : 0), t2Width, 0);

#pragma omp parallel for schedule(static)
    for (int i = 0; i < t1Count; ++i)
        for (int k = 0; k < t1Width; ++k)
            expandT1.at(i, k) = t1Candidates.at(i, k);

    for (int i = 0; i < t1Count; ++i)
    {
        expandT1.at(i, t1Width - 1) = idx++;
        g1.push_back(expandT1.at(i, t1Width - 2));
    }

#pragma omp parallel for schedule(static)
    for (int i = 0; i < t2Count; ++i)
        for (int k = 0; k < t2Width; ++k)
            expandT2.at(i, k) = t2Candidates.at(i, k);

    for (int i = 0; i < t2Count; ++i)
        g2.push_back(expandT2.at(i, t2Width - 2));

    if (addDummy)
    {
        int toAdd = outSize - cnt;
        int row1 = t1Count;
        expandT1.at(row1, 1) = 1;
        expandT1.at(row1, keys1 + 1) = 1;
        expandT1.at(row1, keys1 + 2) = toAdd;
        expandT1.at(row1, keys1 + 3) = idx++;
        g1.push_back(toAdd);

        int row2 = t2Count;
        expandT2.at(row2, 1) = 2;
        expandT2.at(row2, keys2 + 1) = 1;
        expandT2.at(row2, keys2 + 2) = toAdd;
        g2.push_back(toAdd);
    }

    if (expandT1.rows == 0 || expandT2.rows == 0)
        return;

    expandT1 = flatOExpand(std::move(expandT1), std::move(g1));
    expandT2 = flatOExpand(std::move(expandT2), std::move(g2));
}

static void alignTableFlat(FlatJoinTable &T)
{
    int n = T.rows;
    if (n == 0)
        return;

    vector<int> C(n, 0);
#pragma omp parallel for schedule(static)
    for (int i = 1; i < n; ++i)
        C[i] = T.at(i, 0) == T.at(i - 1, 0);

    C = Aggtree(C, C, 0).PrefixTreeRun();

    int oldCols = T.cols;
    FlatJoinTable out(T.rows, oldCols + 1, 0);
#pragma omp parallel for schedule(static)
    for (int i = 0; i < T.rows; ++i)
    {
        for (int k = 0; k < oldCols; ++k)
            out.at(i, k) = T.at(i, k);
        int a1 = T.at(i, oldCols - 2);
        int a2 = T.at(i, oldCols - 1);
        out.at(i, oldCols) = (C[i] / a1) + (C[i] % a1) * a2;
    }
    T = std::move(out);
    sortFlatTable(T, {0, T.cols - 1, 1}, true);
}
}

void JTFWarmupJoin::join()
{
#ifndef SGX_ENCLAVE_BUILD
    using namespace std::chrono;
#endif
    result.clear();
    // 1、 Augment tables
    Table mergedTable;
#ifndef SGX_ENCLAVE_BUILD
    auto _j0 = high_resolution_clock::now();
#else
    double _j0 = sgxProfileNowMs();
#endif
    augmentTables(mergedTable);
    Table().swap(T1);
    Table().swap(T2);
#ifndef SGX_ENCLAVE_BUILD
    auto _j1 = high_resolution_clock::now();
#else
    double _j1 = sgxProfileNowMs();
#endif

    // 2、 Fill dimension
    fillDimension(mergedTable);
#ifndef SGX_ENCLAVE_BUILD
    auto _j2 = high_resolution_clock::now();
#else
    double _j2 = sgxProfileNowMs();
#endif

    // 3、 Expand table
    Table ExpandT1, ExpandT2;
    fetchExpand(mergedTable, ExpandT1, ExpandT2);
    Table().swap(mergedTable);
#ifndef SGX_ENCLAVE_BUILD
    auto _j3 = high_resolution_clock::now();
#else
    double _j3 = sgxProfileNowMs();
#endif
    if (ExpandT1.empty() || ExpandT2.empty())
        return;

    // 4、Align table
    ExpandT1 = sortTable(std::move(ExpandT1), {0, static_cast<int>(ExpandT1[0].size()) - 1}, true);
    alignTable(ExpandT2);
#ifndef SGX_ENCLAVE_BUILD
    auto _j4 = high_resolution_clock::now();
#else
    double _j4 = sgxProfileNowMs();
#endif
    // // [DEBUG] Check key pairing after sort/align
    // {
    //     int key_mismatch = 0, nonzero_pairs = 0;
    //     int typeA = 0, typeB = 0, typeC = 0;
    //     int n4 = (int)ExpandT1.size();
    //     int first_mm = -1;
    //     for (int i = 0; i < n4; i++)
    //     {
    //         if (ExpandT1[i][0] != 0) nonzero_pairs++;
    //         if (ExpandT1[i][0] != ExpandT2[i][0])
    //         {
    //             if (first_mm < 0) first_mm = i;
    //             key_mismatch++;
    //             if      (ExpandT1[i][0] == 0) typeA++;  // dummy T1, real T2
    //             else if (ExpandT2[i][0] == 0) typeB++;  // real T1, dummy T2
    //             else                           typeC++;  // real-real but different key
    //         }
    //     }
    //     cerr << "[DBG4] After sort/align: key_mismatch=" << key_mismatch
    //          << " (A:T1=0,T2!=0=" << typeA
    //          << " B:T1!=0,T2=0=" << typeB
    //          << " C:both!=0,diff=" << typeC << ")"
    //          << " nonzero_T1_rows=" << nonzero_pairs << "/" << n4 << "\n";
    //     if (first_mm >= 0)
    //     {
    //         cerr << "[DBG4] First mismatch idx=" << first_mm
    //              << " T1[0]=" << ExpandT1[first_mm][0]
    //              << " T2[0]=" << ExpandT2[first_mm][0] << "\n";
    //     }
    //     // Print first 15 h-values of each table to see ordering
    //     cerr << "[DBG4] T1 h[0..14]: ";
    //     for (int i = 0; i < min(15, n4); i++) cerr << ExpandT1[i][0] << " ";
    //     cerr << "\n[DBG4] T2 h[0..14]: ";
    //     for (int i = 0; i < min(15, n4); i++) cerr << ExpandT2[i][0] << " ";
    //     cerr << "\n[DBG4] T1 h[last 10]: ";
    //     for (int i = max(0, n4-10); i < n4; i++) cerr << ExpandT1[i][0] << " ";
    //     cerr << "\n[DBG4] T2 h[last 10]: ";
    //     for (int i = max(0, n4-10); i < n4; i++) cerr << ExpandT2[i][0] << " ";
    //     cerr << "\n";
    // }

    // 5、 Get result
    int n = ExpandT1.size();
    result.resize(n, vector<int>(keys_1 + keys_2));
#pragma omp parallel for
    for (int i = 0; i < n; i++)
    {
        // Reconstruct T1 original row: put joinkey back to joinCol_1, fill others in order
        int k = 2;
        result[i][joinCol_1] = ExpandT1[i][0];
        for (int j = 0; j < keys_1; j++)
        {
            if (j != joinCol_1)
                result[i][j] = ExpandT1[i][k++];
        }

        // Reconstruct T2 original row: put joinkey back to joinCol_2, fill others in order
        k = 2;
        result[i][keys_1 + joinCol_2] = ExpandT2[i][0];
        for (int j = 0; j < keys_2; j++)
        {
            if (j != joinCol_2)
                result[i][keys_1 + j] = ExpandT2[i][k++];
        }
    }
    Table().swap(ExpandT1);
    Table().swap(ExpandT2);
#ifndef SGX_ENCLAVE_BUILD
    auto _j5 = high_resolution_clock::now();
    ms_augment  = duration<double, milli>(_j1 - _j0).count();
    ms_fillDim  = duration<double, milli>(_j2 - _j1).count();
    ms_expand   = duration<double, milli>(_j3 - _j2).count();
    ms_align    = duration<double, milli>(_j4 - _j3).count();
    ms_result   = duration<double, milli>(_j5 - _j4).count();
#else
    double _j5 = sgxProfileNowMs();
    ms_augment = _j1 - _j0;
    ms_fillDim = _j2 - _j1;
    ms_expand = _j3 - _j2;
    ms_align = _j4 - _j3;
    ms_result = _j5 - _j4;
#endif
}

void JTFWarmupJoin::augmentTables(Table &T)
{
    FlatJoinTable flat = augmentTablesFlat(T1, joinCol_1, keys_1, T2, joinCol_2, keys_2);
    T.assign(flat.rows, vector<int>(flat.cols));
#pragma omp parallel for schedule(static)
    for (int i = 0; i < flat.rows; ++i)
    {
        for (int k = 0; k < flat.cols; ++k)
            T[i][k] = flat.at(i, k);
    }
}

void JTFWarmupJoin::fillDimension(Table &T)
{
    // T(h, d, tid)
    int n = T.size();
    int oldCols = T.empty() ? 0 : (int)T[0].size();
    vector<int> B(n, 0);
    vector<int> M1(n, 0);
    vector<int> M2(n, 0);

#pragma omp parallel for
    for (int i = 1; i < n; i++)
    {
        B[i] = (T[i][0] == T[i - 1][0]);
    }

#pragma omp parallel for
    for (int i = 0; i < n; i++)
    {
        M1[i] = (T[i][1] == 1);
        M2[i] = (T[i][1] == 2);
    }

    M1 = Aggtree(M1, B, 1).FullRun();
    M2 = Aggtree(M2, B, 1).FullRun();

    Table out(n, vector<int>(oldCols + 2, 0));
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; i++)
    {
        for (int k = 0; k < oldCols; ++k)
            out[i][k] = T[i][k];
        out[i][oldCols] = M1[i];     // a1
        out[i][oldCols + 1] = M2[i]; // a2
    }
    T = std::move(out);
}

void JTFWarmupJoin::fetchExpand(const Table &T, Table &ExpandT1, Table &ExpandT2)
{
    vector<int> g1;
    vector<int> g2;
    int cnt = 0;
    int idx = 1;
    int n = T.size();
    ExpandT1.clear();
    ExpandT2.clear();

    // T(h, tid, otherkeys, a1, a2)
    // joinkey=0 ====> dummy tuple, no need to expand
    const int t1Width = keys_1 + 4; // T1 adds a unique idx after a1/a2.
    const int t2Width = keys_2 + 3;
    Table T1Candidates(n, vector<int>(t1Width, 0));
    Table T2Candidates(n, vector<int>(t2Width, 0));
    vector<int> M1(n, 0), M2(n, 0);

#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; i++)
    {
        if (T[i][0] != 0 && T[i][1] == 1 && T[i].back() != 0) // T1
        {
            for (int k = 0; k < keys_1 + 1; ++k)
                T1Candidates[i][k] = T[i][k];
            T1Candidates[i][keys_1 + 1] = T[i][(int)T[i].size() - 2];
            T1Candidates[i][keys_1 + 2] = T[i][(int)T[i].size() - 1];
            M1[i] = 1;
        }
        if (T[i][0] != 0 && T[i][1] == 2 && T[i][T[i].size() - 2] != 0) // T2
        {
            for (int k = 0; k < keys_2 + 1; ++k)
                T2Candidates[i][k] = T[i][k];
            T2Candidates[i][keys_2 + 1] = T[i][(int)T[i].size() - 2];
            T2Candidates[i][keys_2 + 2] = T[i][(int)T[i].size() - 1];
            M2[i] = 1;
        }
    }

    // Paper lines 14-15: compact the two candidate streams by table id.
    ObliCompact().ORCompact(T1Candidates, M1, 0, (int)T1Candidates.size());
    ObliCompact().ORCompact(T2Candidates, M2, 0, (int)T2Candidates.size());

    int t1Count = 0;
    int t2Count = 0;
    for (int flag : M1)
        t1Count += flag;
    for (int flag : M2)
        t2Count += flag;

    ExpandT1.reserve(t1Count + 1);
    ExpandT2.reserve(t2Count + 1);
    g1.reserve(t1Count + 1);
    g2.reserve(t2Count + 1);

    for (int i = 0; i < t1Count; ++i)
    {
        T1Candidates[i].back() = idx++; // unique idx for T1 sorting.
        int weight = T1Candidates[i][t1Width - 2];
        ExpandT1.push_back(std::move(T1Candidates[i]));
        g1.push_back(weight);
        cnt += weight;
    }
    for (int i = 0; i < t2Count; ++i)
    {
        int weight = T2Candidates[i][t2Width - 2];
        ExpandT2.push_back(std::move(T2Candidates[i]));
        g2.push_back(weight);
    }

    if (cnt < out_size)
    {
        int to_add = out_size - cnt;
        // T1 dummy: keys_1 zeros, tid=1, a1=to_add, a2=to_add
        vector<int> dummy1(keys_1 + 4, 0);
        dummy1[1] = 1;
        dummy1[keys_1 + 1] = 1;
        dummy1[keys_1 + 2] = to_add;
        dummy1[keys_1 + 3] = idx++; // unique idx for T1
        ExpandT1.push_back(dummy1);
        g1.push_back(to_add);
        // T2 dummy: keys_2 zeros, tid=2, a1=1, a2=to_add
        // a1=1 keeps oid = C[i] (0..to_add-1), preventing oid*base from
        // overflowing the lex key and mis-sorting dummy rows after real rows.
        vector<int> dummy2(keys_2 + 3, 0);
        dummy2[1] = 2;
        dummy2[keys_2 + 1] = 1;       // a1=1 (not to_add)
        dummy2[keys_2 + 2] = to_add;
        ExpandT2.push_back(dummy2);
        g2.push_back(to_add);
    }

    if (ExpandT1.empty() || ExpandT2.empty())
    {
#ifndef SGX_ENCLAVE_BUILD
        cerr << "No valid tuples to expand." << endl;
#endif
        return;
    }

    // print ExpandT1 and ExpandT2 before expansion
    // cout << "=== Before Expansion ===\n";
    // printTable(ExpandT1, {"h", "tid", "other keys...", "a1", "a2"});
    // printTable(ExpandT2, {"h", "tid", "other keys...", "a1", "a2"});

    ObliViatorExpand expand(std::move(ExpandT1), std::move(g1));
    ExpandT1 = expand.getResult();
    expand = ObliViatorExpand(std::move(ExpandT2), std::move(g2));
    ExpandT2 = expand.getResult();

    // print ExpandT1 and ExpandT2 after expansion
    // cout << "=== After Expansion ===\n";
    // printTable(ExpandT1, {"h", "tid", "other keys...", "a1", "a2"});
    // printTable(ExpandT2, {"h", "tid", "other keys...", "a1", "a2"});
}

void JTFWarmupJoin::alignTable(Table &T)
{
    // T(h, tid, k,..., a1, a2)
    int n = T.size();
    if (n == 0)
        return;
    int oldCols = (int)T[0].size();
    vector<int> C(n, 0);

#pragma omp parallel for
    for (int i = 1; i < n; i++)
    {
        C[i] = T[i][0] == T[i - 1][0];
    }
    C = Aggtree(C, C, 0).PrefixTreeRun();

    FlatJoinTable flat(n, oldCols + 1);
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; i++)
    {
        for (int k = 0; k < oldCols; ++k)
            flat.at(i, k) = T[i][k];
        int a1 = T[i][oldCols - 2];
        int a2 = T[i][oldCols - 1];
        flat.at(i, oldCols) = (C[i] / a1) + (C[i] % a1) * a2; // oid
    }
    Table().swap(T);

    // T(h, tid, k,..., a1, a2, q)
    sortFlatTable(flat, {0, oldCols, 1}, true); // Sort by h, oid, d
    T.resize(n, vector<int>(flat.cols));
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < flat.cols; ++k)
            T[i][k] = flat.at(i, k);
}

Table JTFWarmupJoin::sortTable(Table table, vector<int> keyColumns, bool direction)
{
    if (table.empty())
        return table;

    int rows = (int)table.size();
    int cols = (int)table[0].size();
    FlatJoinTable flat(rows, cols);
#pragma omp parallel for schedule(static) num_threads(parMWJEffectiveWorkers())
    for (int i = 0; i < rows; ++i)
    {
        for (int k = 0; k < cols; ++k)
            flat.at(i, k) = table[i][k];
    }
    Table().swap(table);

    sortFlatTable(flat, std::move(keyColumns), direction);

    Table sorted(rows, vector<int>(cols));
#pragma omp parallel for schedule(static) num_threads(parMWJEffectiveWorkers())
    for (int i = 0; i < rows; ++i)
    {
        for (int k = 0; k < cols; ++k)
            sorted[i][k] = flat.at(i, k);
    }
    return sorted;
}

void JTFWarmupJoin::printTable(const Table &vec, const vector<string> &headers)
{
#ifdef SGX_ENCLAVE_BUILD
    (void)vec;
    (void)headers;
    return;
#else
    int width = 6;
    for (const auto &h : headers)
        cout << left << setw(width) << h;
    cout << '\n';

    for (const auto &row : vec)
    {
        for (int num : row)
            cout << left << setw(width) << num;
        cout << '\n';
    }
#endif
}
