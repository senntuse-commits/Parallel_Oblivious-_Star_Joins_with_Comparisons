#include "../include/ORcompact.h"
#include "../include/PrimitiveProfile.h"
#include <omp.h>
#ifndef SGX_ENCLAVE_BUILD
#include <chrono>
#endif

#ifndef SGX_ENCLAVE_BUILD
static double profileNowMs()
{
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(now).count();
}
#else
static double profileNowMs()
{
    return sgxProfileNowMs();
}
#endif

static void logCompactProfile(const char *name, int phase, int rows, int cols,
                              int threads, double wallMs, double threadMs)
{
    if (!sgxProfileEnabled())
        return;
    char buf[256];
    snprintf(buf, sizeof(buf),
             "    [%s compact] phase=%d rows=%d cols=%d threads=%d wall=%.2f ms threadMs=%.2f",
             name, phase, rows, cols, threads, wallMs, threadMs);
    sgxProfilePrint(buf);
}

static void obliviousSwapRows(vector<vector<int>> &D, int i, int j, bool b)
{
    if (i == j || D[i].size() != D[j].size())
        return;

    unsigned int mask = 0u - (unsigned int)b;
    for (int k = 0; k < (int)D[i].size(); ++k)
    {
        unsigned int x = (unsigned int)D[i][k];
        unsigned int y = (unsigned int)D[j][k];
        unsigned int diff = (x ^ y) & mask;
        D[i][k] = (int)(x ^ diff);
        D[j][k] = (int)(y ^ diff);
    }
}

static vector<int> prefixSumRangePar(const vector<int> &M, int left, int right, int threads)
{
    int n = right - left;
    vector<int> S(M.size() + 1, 0);
    if (n <= 0)
        return S;

    int blocks = std::max(1, std::min(threads, n));
    int chunk = (n + blocks - 1) / blocks;
    vector<int> blockSum(blocks, 0);

#pragma omp parallel for schedule(static) num_threads(threads)
    for (int b = 0; b < blocks; ++b)
    {
        int begin = left + b * chunk;
        int end = std::min(right, begin + chunk);
        int sum = 0;
        for (int i = begin; i < end; ++i)
            sum += M[i];
        blockSum[b] = sum;
    }

    int offset = 0;
    for (int b = 0; b < blocks; ++b)
    {
        int sum = blockSum[b];
        blockSum[b] = offset;
        offset += sum;
    }
    S[left] = 0;

#pragma omp parallel for schedule(static) num_threads(threads)
    for (int b = 0; b < blocks; ++b)
    {
        int begin = left + b * chunk;
        int end = std::min(right, begin + chunk);
        int running = blockSum[b];
        for (int i = begin; i < end; ++i)
        {
            running += M[i];
            S[i + 1] = running;
        }
    }
    return S;
}

static void serialOffCompactRows(vector<vector<int>> &D, const vector<int> &M, int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        obliviousSwapRows(D, left, left + 1, ((1 - M[left]) * M[left + 1]) ^ z);
    }
    else if (n > 2)
    {
        int mid = left + n / 2;
        int m = 0;
        for (int i = left; i < mid; ++i)
            m += M[i];

        serialOffCompactRows(D, M, left, mid, z % (n / 2));
        serialOffCompactRows(D, M, mid, right, (z + m) % (n / 2));

        bool s = ((z % (n / 2) + m) >= (n / 2)) ^ (z >= (n / 2));
        for (int i = 0; i < n / 2; ++i)
        {
            bool b = s ^ (i >= ((z + m) % (n / 2)));
            obliviousSwapRows(D, left + i, left + i + n / 2, b);
        }
    }
}

static void serialORCompactRows(vector<vector<int>> &D, const vector<int> &M, int left, int right)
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

    serialORCompactRows(D, M, left, left + n2);
    serialOffCompactRows(D, M, left + n2, right, (n1 - n2 + m) % n1);

    for (int i = 0; i < n2; ++i)
        obliviousSwapRows(D, left + i, left + n1 + i, i >= m);
}

static void orocParRows(vector<vector<int>> &D, const vector<int> &S, int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        int m0 = S[left + 1] - S[left];
        int m1 = S[left + 2] - S[left + 1];
        obliviousSwapRows(D, left, left + 1, ((1 - m0) * m1) ^ z);
    }
    else if (n > 2)
    {
        int half = n / 2;
        int mid = left + half;
        int m = S[mid] - S[left];

#pragma omp task shared(D, S) firstprivate(left, mid, z, half) if (n >= 8192)
        orocParRows(D, S, left, mid, z % half);
#pragma omp task shared(D, S) firstprivate(mid, right, z, m, half) if (n >= 8192)
        orocParRows(D, S, mid, right, (z + m) % half);
#pragma omp taskwait

        bool s = ((z % half + m) >= half) ^ (z >= half);
        int threshold = (z + m) % half;
        if (n >= 8192)
        {
#pragma omp taskloop grainsize(1024) shared(D) firstprivate(left, half, s, threshold)
            for (int i = 0; i < half; ++i)
            {
                bool b = s ^ (i >= threshold);
                obliviousSwapRows(D, left + i, left + i + half, b);
            }
        }
        else
        {
            for (int i = 0; i < half; ++i)
            {
                bool b = s ^ (i >= threshold);
                obliviousSwapRows(D, left + i, left + i + half, b);
            }
        }
    }
}

static void orcParRows(vector<vector<int>> &D, const vector<int> &S, int left, int right)
{
    int n = right - left;
    if (n == 0)
        return;

    int n1 = 1;
    while ((n1 << 1) <= n)
        n1 <<= 1;
    int n2 = n - n1;
    int m = S[left + n2] - S[left];

#pragma omp task shared(D, S) firstprivate(left, n2) if (n >= 8192 && n2 > 0)
    orcParRows(D, S, left, left + n2);
#pragma omp task shared(D, S) firstprivate(left, right, n1, n2, m) if (n >= 8192)
    orocParRows(D, S, left + n2, right, (n1 - n2 + m) % n1);
#pragma omp taskwait

    if (n2 >= 8192)
    {
#pragma omp taskloop grainsize(1024) shared(D) firstprivate(left, n1, n2, m)
        for (int i = 0; i < n2; ++i)
        {
            obliviousSwapRows(D, left + i, left + n1 + i, i >= m);
        }
    }
    else
    {
        for (int i = 0; i < n2; ++i)
            obliviousSwapRows(D, left + i, left + n1 + i, i >= m);
    }
}

static void obliviousSwapFlatRows(vector<int> &D, int rowWidth,
                                  int i, int j, bool swapRows)
{
    unsigned int mask = 0u - (unsigned int)swapRows;
    size_t left = (size_t)i * rowWidth;
    size_t right = (size_t)j * rowWidth;
    for (int col = 0; col < rowWidth; ++col)
    {
        unsigned int x = (unsigned int)D[left + col];
        unsigned int y = (unsigned int)D[right + col];
        unsigned int diff = (x ^ y) & mask;
        D[left + col] = (int)(x ^ diff);
        D[right + col] = (int)(y ^ diff);
    }
}

static void serialOffCompactFlat(vector<int> &D, int rowWidth,
                                 const vector<int> &M,
                                 int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        obliviousSwapFlatRows(D, rowWidth, left, left + 1,
                              ((1 - M[left]) * M[left + 1]) ^ z);
    }
    else if (n > 2)
    {
        int half = n / 2;
        int mid = left + half;
        int m = 0;
        for (int i = left; i < mid; ++i)
            m += M[i];
        serialOffCompactFlat(D, rowWidth, M, left, mid, z % half);
        serialOffCompactFlat(D, rowWidth, M, mid, right,
                             (z + m) % half);
        bool side = ((z % half + m) >= half) ^ (z >= half);
        int threshold = (z + m) % half;
        for (int i = 0; i < half; ++i)
            obliviousSwapFlatRows(D, rowWidth, left + i, left + i + half,
                                  side ^ (i >= threshold));
    }
}

static void serialORCompactFlat(vector<int> &D, int rowWidth,
                                const vector<int> &M,
                                int left, int right)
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
    serialORCompactFlat(D, rowWidth, M, left, left + n2);
    serialOffCompactFlat(D, rowWidth, M, left + n2, right,
                         (n1 - n2 + m) % n1);
    for (int i = 0; i < n2; ++i)
        obliviousSwapFlatRows(D, rowWidth, left + i, left + n1 + i,
                              i >= m);
}

static void orocParFlat(vector<int> &D, int rowWidth, const vector<int> &S,
                        int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        int m0 = S[left + 1] - S[left];
        int m1 = S[left + 2] - S[left + 1];
        obliviousSwapFlatRows(D, rowWidth, left, left + 1,
                              ((1 - m0) * m1) ^ z);
    }
    else if (n > 2)
    {
        int half = n / 2;
        int mid = left + half;
        int m = S[mid] - S[left];

#pragma omp task shared(D, S) firstprivate(rowWidth, left, mid, z, half) if (n >= 8192)
        orocParFlat(D, rowWidth, S, left, mid, z % half);
#pragma omp task shared(D, S) firstprivate(rowWidth, mid, right, z, m, half) if (n >= 8192)
        orocParFlat(D, rowWidth, S, mid, right, (z + m) % half);
#pragma omp taskwait

        bool side = ((z % half + m) >= half) ^ (z >= half);
        int threshold = (z + m) % half;
        if (n >= 8192)
        {
#pragma omp taskloop grainsize(1024) shared(D) firstprivate(rowWidth, left, half, side, threshold)
            for (int i = 0; i < half; ++i)
                obliviousSwapFlatRows(D, rowWidth, left + i, left + i + half,
                                      side ^ (i >= threshold));
        }
        else
        {
            for (int i = 0; i < half; ++i)
                obliviousSwapFlatRows(D, rowWidth, left + i, left + i + half,
                                      side ^ (i >= threshold));
        }
    }
}

static void orcParFlat(vector<int> &D, int rowWidth, const vector<int> &S,
                       int left, int right)
{
    int n = right - left;
    if (n == 0)
        return;

    int n1 = 1;
    while ((n1 << 1) <= n)
        n1 <<= 1;
    int n2 = n - n1;
    int m = S[left + n2] - S[left];

#pragma omp task shared(D, S) firstprivate(rowWidth, left, n2) if (n >= 8192 && n2 > 0)
    orcParFlat(D, rowWidth, S, left, left + n2);
#pragma omp task shared(D, S) firstprivate(rowWidth, left, right, n1, n2, m) if (n >= 8192)
    orocParFlat(D, rowWidth, S, left + n2, right,
                (n1 - n2 + m) % n1);
#pragma omp taskwait

    if (n2 >= 8192)
    {
#pragma omp taskloop grainsize(1024) shared(D) firstprivate(rowWidth, left, n1, n2, m)
        for (int i = 0; i < n2; ++i)
            obliviousSwapFlatRows(D, rowWidth, left + i, left + n1 + i,
                                  i >= m);
    }
    else
    {
        for (int i = 0; i < n2; ++i)
            obliviousSwapFlatRows(D, rowWidth, left + i, left + n1 + i,
                                  i >= m);
    }
}

void ObliCompact::Swap(vector<vector<int>> &D, int i, int j, bool b)
{
    obliviousSwapRows(D, i, j, b);
}

void ObliCompact::offcompact(vector<vector<int>> &D, vector<int> &M, int left, int right, int z)
{
    int n = right - left;
    if (n == 2)
    {
        Swap(D, left, left + 1, ((1 - M[left]) * M[left + 1]) ^ z);
    }
    else if (n > 2)
    {
        int mid = left + n / 2;
        int m = 0;
        for (int i = left; i < mid; ++i)
            m += M[i];

        offcompact(D, M, left, mid, z % (n / 2));
        offcompact(D, M, mid, right, (z + m) % (n / 2));

        bool s = ((z % (n / 2) + m) >= (n / 2)) ^ (z >= (n / 2));
        for (int i = 0; i < n / 2; ++i)
        {
            bool b = s ^ (i >= ((z + m) % (n / 2)));
            Swap(D, left + i, left + i + n / 2, b);
        }
    }
}

void ObliCompact::ORCompact(vector<vector<int>> &D, vector<int> &M, int left, int right)
{
    PrimitiveProfileScope primitiveScope(PrimitiveCompact);
    int profilePhase = getPrimitiveProfilePhase();
    double profileStart = profileNowMs();
    int n = right - left;
    if (n == 0)
    {
        addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, 0.0);
        logCompactProfile("ORCompact", profilePhase, 0, D.empty() ? 0 : (int)D[0].size(),
                          1, 0.0, 0.0);
        return;
    }
    int threads = omp_get_max_threads();
    int cols = D.empty() ? 0 : (int)D[0].size();
    if (threads > 1 && n >= 8192)
    {
        vector<int> S = prefixSumRangePar(M, left, right, threads);
#pragma omp parallel num_threads(threads)
        {
#pragma omp single
            orcParRows(D, S, left, right);
        }
        double elapsed = profileNowMs() - profileStart;
        double threadMs = elapsed * threads;
        addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
        addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, threadMs);
        logCompactProfile("ORCompact", profilePhase, n, cols, threads, elapsed, threadMs);
        return;
    }

    serialORCompactRows(D, M, left, right);
    double elapsed = profileNowMs() - profileStart;
    addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    logCompactProfile("ORCompact", profilePhase, n, cols, 1, elapsed, elapsed);
}

void ObliCompact::ORCompactFlat(vector<int> &D, int rowWidth, vector<int> &M,
                                int left, int right)
{
    PrimitiveProfileScope primitiveScope(PrimitiveCompact);
    int profilePhase = getPrimitiveProfilePhase();
    double profileStart = profileNowMs();
    int n = right - left;
    if (n <= 0 || rowWidth <= 0)
    {
        addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, 0.0);
        return;
    }

    int threads = omp_get_max_threads();
    if (threads <= 1 || n < 8192)
    {
        serialORCompactFlat(D, rowWidth, M, left, right);
        double elapsed = profileNowMs() - profileStart;
        addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
        addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, elapsed);
        logCompactProfile("ORCompactFlat", profilePhase, n, rowWidth, 1,
                          elapsed, elapsed);
        return;
    }
    vector<int> prefix = prefixSumRangePar(M, left, right, threads);
#pragma omp parallel num_threads(threads)
    {
#pragma omp single
        orcParFlat(D, rowWidth, prefix, left, right);
    }
    double elapsed = profileNowMs() - profileStart;
    addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact,
                                        elapsed * threads);
    logCompactProfile("ORCompactFlat", profilePhase, n, rowWidth, threads,
                      elapsed, elapsed * threads);
}

void ObliCompact::ORCompactSerial(vector<vector<int>> &D, vector<int> &M, int left, int right)
{
    PrimitiveProfileScope primitiveScope(PrimitiveCompact);
    int profilePhase = getPrimitiveProfilePhase();
    double profileStart = profileNowMs();
    int n = right - left;
    int cols = D.empty() ? 0 : (int)D[0].size();
    serialORCompactRows(D, M, left, right);
    double elapsed = profileNowMs() - profileStart;
    addPrimitiveProfileSpanMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    addPrimitiveProfileThreadMsForPhase(profilePhase, PrimitiveCompact, elapsed);
    logCompactProfile("ORCompactSerial", profilePhase, n, cols, 1, elapsed, elapsed);
}
