#pragma once

#ifdef SGX_ENCLAVE_BUILD
#include "Enclave_t.h"

extern bool g_sgxProfileEnabled;
extern bool g_sgxProfileTimingEnabled;

inline bool sgxProfileEnabled()
{
    return g_sgxProfileEnabled;
}

inline void setSgxProfileEnabled(bool enabled)
{
    g_sgxProfileEnabled = enabled;
    g_sgxProfileTimingEnabled = enabled;
}

inline void setSgxProfileTimingEnabled(bool enabled)
{
    g_sgxProfileTimingEnabled = enabled;
}

inline double sgxProfileNowMs()
{
    if (!g_sgxProfileTimingEnabled)
        return 0.0;
    double outMs = 0.0;
    ocall_now_ms(&outMs);
    return outMs;
}

inline void sgxProfilePrint(const char *s)
{
    if (!g_sgxProfileEnabled || !s)
        return;

    // Verbose profiling can be reached by several OpenMP workers at once.
    // Serialize the OCALL itself: concurrent print OCALLs are not safe on all
    // SGX runtimes and can corrupt host-side logging state.
#pragma omp critical(SgxProfilePrint)
    {
        ocall_print(s);
    }
}
#else
#include <chrono>
#include <cstdio>

inline bool g_hostProfileEnabled = false;
inline bool g_hostProfileTimingEnabled = false;

inline bool sgxProfileEnabled() { return g_hostProfileEnabled; }
inline void setSgxProfileEnabled(bool enabled)
{
    g_hostProfileEnabled = enabled;
    g_hostProfileTimingEnabled = enabled;
}
inline void setSgxProfileTimingEnabled(bool enabled)
{
    g_hostProfileTimingEnabled = enabled;
}
inline double sgxProfileNowMs()
{
    if (!g_hostProfileTimingEnabled)
        return 0.0;
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    return std::chrono::duration<double, std::milli>(now).count();
}
inline void sgxProfilePrint(const char *s)
{
    if (!g_hostProfileEnabled || !s)
        return;

#pragma omp critical(SgxProfilePrint)
    {
        std::printf("%s\n", s);
    }
}
#endif
