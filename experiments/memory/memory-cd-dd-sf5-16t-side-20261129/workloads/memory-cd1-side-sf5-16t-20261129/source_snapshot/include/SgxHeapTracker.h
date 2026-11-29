#pragma once

#include <cstdint>

struct SgxHeapMeasurement
{
    // This tracker reports bytes allocated during the measurement interval.
    // Allocations that were already live at begin() are deliberately outside
    // the metric, so the entry value is always zero.
    std::uint64_t entryLiveBytes = 0;
    std::uint64_t peakLiveBytes = 0;
    std::uint64_t endLiveBytes = 0;
    std::uint64_t allocationCount = 0;
    bool valid = true;
};

// Tracks requested C++ heap payload bytes allocated inside the measurement
// interval.  The global new/delete replacements preserve the allocator's
// payload address: no header is inserted before the returned pointer.
//
// sgxHeapMeasurementBegin() returns false for a nested measurement or when the
// side table cannot be initialized.  A later table-growth failure does not
// fail an application allocation, but finish().valid becomes false; callers
// must reject an invalid measurement rather than report a partial peak.
bool sgxHeapMeasurementBegin() noexcept;
SgxHeapMeasurement sgxHeapMeasurementEnd() noexcept;

class ScopedSgxHeapMeasurement
{
public:
    explicit ScopedSgxHeapMeasurement(bool enabled = true) noexcept
        : active_(enabled && sgxHeapMeasurementBegin())
    {
    }

    ~ScopedSgxHeapMeasurement()
    {
        if (active_)
            (void)sgxHeapMeasurementEnd();
    }

    ScopedSgxHeapMeasurement(const ScopedSgxHeapMeasurement &) = delete;
    ScopedSgxHeapMeasurement &operator=(const ScopedSgxHeapMeasurement &) = delete;

    bool active() const noexcept { return active_; }

    SgxHeapMeasurement finish() noexcept
    {
        if (!active_)
            return {};
        active_ = false;
        return sgxHeapMeasurementEnd();
    }

private:
    bool active_ = false;
};
