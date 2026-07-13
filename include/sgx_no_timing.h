#pragma once

#ifdef SGX_ENCLAVE_BUILD

namespace std
{
namespace chrono
{
struct milli
{
};

template <typename Rep, typename Period = milli>
struct duration
{
    using rep = Rep;
    using period = Period;

    Rep value;

    duration() : value()
    {
    }

    explicit duration(Rep v) : value(v)
    {
    }

    template <typename OtherRep, typename OtherPeriod>
    duration(const duration<OtherRep, OtherPeriod> &other)
        : value((Rep)other.count())
    {
    }

    Rep count() const
    {
        return value;
    }

    static duration zero()
    {
        return duration();
    }
};

struct SgxNoClock
{
    using duration = std::chrono::duration<long long, milli>;

    using rep = duration::rep;
    using period = duration::period;

    struct time_point
    {
        explicit time_point(duration = duration())
        {
        }
    };

    static constexpr bool is_steady = false;

    static time_point now()
    {
        return time_point();
    }
};

inline SgxNoClock::duration operator-(SgxNoClock::time_point, SgxNoClock::time_point)
{
    return SgxNoClock::duration::zero();
}
}

using milli = chrono::milli;
}

using SgxNoClock = std::chrono::SgxNoClock;
#define high_resolution_clock SgxNoClock

#endif
