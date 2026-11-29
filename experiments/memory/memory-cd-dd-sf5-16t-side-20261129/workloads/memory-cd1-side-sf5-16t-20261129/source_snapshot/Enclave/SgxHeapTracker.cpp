#include "../include/SgxHeapTracker.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>

#if defined(SGX_ENCLAVE_BUILD)
// Intel SGX SDK 2.30's trusted stdc++/new declares the replaceable operators
// without an exception specification.  The definitions must match exactly.
#define TRACKER_NEW_NOEXCEPT
#else
#define TRACKER_NEW_NOEXCEPT noexcept
#endif

namespace
{
struct AllocationRecord
{
    void *pointer;
    std::uint64_t requestedBytes;
};

constexpr std::size_t kInitialCapacity = 1U << 14;
constexpr std::size_t kGrowNumerator = 7;
constexpr std::size_t kGrowDenominator = 10;

AllocationRecord *g_records = nullptr;
std::size_t g_capacity = 0;
std::size_t g_entryCount = 0;
std::size_t g_tombstoneCount = 0;
std::uint64_t g_liveBytes = 0;
std::uint64_t g_peakLiveBytes = 0;
std::uint64_t g_allocationCount = 0;
bool g_trackingValid = true;

std::atomic<bool> g_measurementActive{false};
std::atomic_flag g_measurementOwner = ATOMIC_FLAG_INIT;
std::atomic_flag g_stateLock = ATOMIC_FLAG_INIT;

void lockState() noexcept
{
    while (g_stateLock.test_and_set(std::memory_order_acquire))
    {
    }
}

void unlockState() noexcept
{
    g_stateLock.clear(std::memory_order_release);
}

void *tombstonePointer() noexcept
{
    // malloc returns suitably aligned storage, so address 1 cannot be a real
    // allocation returned by any of the operators below.
    return reinterpret_cast<void *>(static_cast<std::uintptr_t>(1));
}

bool isLiveRecord(const AllocationRecord &record) noexcept
{
    return record.pointer != nullptr && record.pointer != tombstonePointer();
}

std::size_t hashPointer(void *pointer) noexcept
{
    std::uintptr_t value = reinterpret_cast<std::uintptr_t>(pointer);
    value >>= 4;
#if UINTPTR_MAX > 0xffffffffU
    value ^= value >> 33;
    value *= UINT64_C(0xff51afd7ed558ccd);
    value ^= value >> 33;
    value *= UINT64_C(0xc4ceb9fe1a85ec53);
    value ^= value >> 33;
#else
    value ^= value >> 16;
    value *= UINT32_C(0x7feb352d);
    value ^= value >> 15;
    value *= UINT32_C(0x846ca68b);
    value ^= value >> 16;
#endif
    return static_cast<std::size_t>(value);
}

AllocationRecord *allocateRecordTable(std::size_t capacity) noexcept
{
    if (capacity == 0 ||
        capacity > std::numeric_limits<std::size_t>::max() /
                       sizeof(AllocationRecord))
        return nullptr;
    return static_cast<AllocationRecord *>(
        std::calloc(capacity, sizeof(AllocationRecord)));
}

void insertWithoutGrowth(AllocationRecord *records,
                         std::size_t capacity,
                         void *pointer,
                         std::uint64_t requestedBytes) noexcept
{
    const std::size_t mask = capacity - 1;
    std::size_t slot = hashPointer(pointer) & mask;
    while (records[slot].pointer != nullptr)
        slot = (slot + 1) & mask;
    records[slot].pointer = pointer;
    records[slot].requestedBytes = requestedBytes;
}

bool rehashLocked(std::size_t newCapacity) noexcept
{
    AllocationRecord *replacement = allocateRecordTable(newCapacity);
    if (!replacement)
        return false;

    for (std::size_t i = 0; i < g_capacity; ++i)
    {
        if (isLiveRecord(g_records[i]))
            insertWithoutGrowth(replacement, newCapacity,
                                g_records[i].pointer,
                                g_records[i].requestedBytes);
    }

    std::free(g_records);
    g_records = replacement;
    g_capacity = newCapacity;
    g_tombstoneCount = 0;
    return true;
}

bool ensureInsertCapacityLocked() noexcept
{
    if (!g_records || g_capacity == 0)
        return false;

    const std::size_t occupied = g_entryCount + g_tombstoneCount;
    const std::size_t threshold =
        (g_capacity / kGrowDenominator) * kGrowNumerator;
    if (occupied + 1 <= threshold)
        return true;

    // If tombstones alone caused the threshold crossing, compact in place.
    if (g_entryCount + 1 <= threshold)
        return rehashLocked(g_capacity);

    if (g_capacity > std::numeric_limits<std::size_t>::max() / 2)
        return false;
    return rehashLocked(g_capacity * 2);
}

bool insertRecordLocked(void *pointer, std::uint64_t requestedBytes) noexcept
{
    if (!ensureInsertCapacityLocked())
        return false;

    const std::size_t mask = g_capacity - 1;
    std::size_t slot = hashPointer(pointer) & mask;
    std::size_t firstTombstone = g_capacity;
    for (std::size_t probes = 0; probes < g_capacity; ++probes)
    {
        void *current = g_records[slot].pointer;
        if (current == nullptr)
        {
            const std::size_t destination =
                firstTombstone == g_capacity ? slot : firstTombstone;
            if (firstTombstone != g_capacity)
                --g_tombstoneCount;
            g_records[destination].pointer = pointer;
            g_records[destination].requestedBytes = requestedBytes;
            ++g_entryCount;
            return true;
        }
        if (current == tombstonePointer())
        {
            if (firstTombstone == g_capacity)
                firstTombstone = slot;
        }
        else if (current == pointer)
        {
            // A live allocation address must not be inserted twice.
            return false;
        }
        slot = (slot + 1) & mask;
    }
    return false;
}

bool eraseRecordLocked(void *pointer, std::uint64_t &requestedBytes) noexcept
{
    if (!g_records || g_capacity == 0)
        return false;

    const std::size_t mask = g_capacity - 1;
    std::size_t slot = hashPointer(pointer) & mask;
    for (std::size_t probes = 0; probes < g_capacity; ++probes)
    {
        void *current = g_records[slot].pointer;
        if (current == nullptr)
            return false;
        if (current == pointer)
        {
            requestedBytes = g_records[slot].requestedBytes;
            g_records[slot].pointer = tombstonePointer();
            g_records[slot].requestedBytes = 0;
            --g_entryCount;
            ++g_tombstoneCount;
            return true;
        }
        slot = (slot + 1) & mask;
    }
    return false;
}

void recordAllocationIfActive(void *pointer,
                              std::size_t requestedBytes) noexcept
{
    if (!pointer ||
        !g_measurementActive.load(std::memory_order_acquire))
        return;

    lockState();
    if (g_measurementActive.load(std::memory_order_relaxed))
    {
        ++g_allocationCount;
        if (g_trackingValid)
        {
            const std::uint64_t bytes =
                static_cast<std::uint64_t>(requestedBytes);
            if (!insertRecordLocked(pointer, bytes) ||
                bytes > std::numeric_limits<std::uint64_t>::max() -
                            g_liveBytes)
            {
                g_trackingValid = false;
            }
            else
            {
                g_liveBytes += bytes;
                if (g_peakLiveBytes < g_liveBytes)
                    g_peakLiveBytes = g_liveBytes;
            }
        }
    }
    unlockState();
}

void recordDeallocationIfActive(void *pointer) noexcept
{
    if (!pointer ||
        !g_measurementActive.load(std::memory_order_acquire))
        return;

    lockState();
    if (g_measurementActive.load(std::memory_order_relaxed))
    {
        std::uint64_t bytes = 0;
        if (eraseRecordLocked(pointer, bytes))
        {
            if (bytes > g_liveBytes)
                g_trackingValid = false;
            else
                g_liveBytes -= bytes;
        }
        // A miss is an allocation that predates begin(); it is intentionally
        // outside the incremental-live metric.
    }
    unlockState();
}

void *allocateUnaligned(std::size_t requestedBytes) noexcept
{
    const std::size_t storageBytes = requestedBytes == 0 ? 1 : requestedBytes;
    void *pointer = std::malloc(storageBytes);
    if (pointer)
        recordAllocationIfActive(pointer, requestedBytes);
    return pointer;
}

bool isPowerOfTwo(std::size_t value) noexcept
{
    return value != 0 && (value & (value - 1)) == 0;
}

void *allocateAligned(std::size_t requestedBytes,
                      std::size_t alignment) noexcept
{
    if (alignment < alignof(std::max_align_t))
        alignment = alignof(std::max_align_t);
    if (!isPowerOfTwo(alignment))
        return nullptr;

    const std::size_t storageBytes = requestedBytes == 0 ? 1 : requestedBytes;
    void *pointer = nullptr;
    if (::posix_memalign(&pointer, alignment, storageBytes) != 0)
        pointer = nullptr;
    if (pointer)
        recordAllocationIfActive(pointer, requestedBytes);
    return pointer;
}

void deallocateTracked(void *pointer) noexcept
{
    if (!pointer)
        return;
    recordDeallocationIfActive(pointer);
    std::free(pointer);
}

void *allocateOrThrow(std::size_t bytes)
{
    if (void *pointer = allocateUnaligned(bytes))
        return pointer;
    throw std::bad_alloc();
}

void *allocateAlignedOrThrow(std::size_t bytes, std::size_t alignment)
{
    if (void *pointer = allocateAligned(bytes, alignment))
        return pointer;
    throw std::bad_alloc();
}
}

bool sgxHeapMeasurementBegin() noexcept
{
    if (g_measurementOwner.test_and_set(std::memory_order_acquire))
        return false;

    AllocationRecord *records = allocateRecordTable(kInitialCapacity);
    if (!records)
    {
        g_measurementOwner.clear(std::memory_order_release);
        return false;
    }

    lockState();
    g_records = records;
    g_capacity = kInitialCapacity;
    g_entryCount = 0;
    g_tombstoneCount = 0;
    g_liveBytes = 0;
    g_peakLiveBytes = 0;
    g_allocationCount = 0;
    g_trackingValid = true;
    g_measurementActive.store(true, std::memory_order_release);
    unlockState();
    return true;
}

SgxHeapMeasurement sgxHeapMeasurementEnd() noexcept
{
    SgxHeapMeasurement result;
    result.valid = false;

    lockState();
    if (!g_measurementActive.load(std::memory_order_relaxed))
    {
        unlockState();
        return result;
    }

    g_measurementActive.store(false, std::memory_order_release);
    result.entryLiveBytes = 0;
    result.peakLiveBytes = g_peakLiveBytes;
    result.endLiveBytes = g_liveBytes;
    result.allocationCount = g_allocationCount;
    result.valid = g_trackingValid;

    AllocationRecord *records = g_records;
    g_records = nullptr;
    g_capacity = 0;
    g_entryCount = 0;
    g_tombstoneCount = 0;
    g_liveBytes = 0;
    g_peakLiveBytes = 0;
    g_allocationCount = 0;
    g_trackingValid = true;
    unlockState();

    std::free(records);
    g_measurementOwner.clear(std::memory_order_release);
    return result;
}

void *operator new(std::size_t bytes)
{
    return allocateOrThrow(bytes);
}

void *operator new[](std::size_t bytes)
{
    return allocateOrThrow(bytes);
}

void *operator new(std::size_t bytes,
                   const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    return allocateUnaligned(bytes);
}

void *operator new[](std::size_t bytes,
                     const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    return allocateUnaligned(bytes);
}

void operator delete(void *pointer) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete(void *pointer, std::size_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer, std::size_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete(void *pointer,
                     const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer,
                       const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

#if defined(__cpp_aligned_new)
void *operator new(std::size_t bytes, std::align_val_t alignment)
{
    return allocateAlignedOrThrow(bytes, static_cast<std::size_t>(alignment));
}

void *operator new[](std::size_t bytes, std::align_val_t alignment)
{
    return allocateAlignedOrThrow(bytes, static_cast<std::size_t>(alignment));
}

void *operator new(std::size_t bytes, std::align_val_t alignment,
                   const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    return allocateAligned(bytes, static_cast<std::size_t>(alignment));
}

void *operator new[](std::size_t bytes, std::align_val_t alignment,
                     const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    return allocateAligned(bytes, static_cast<std::size_t>(alignment));
}

void operator delete(void *pointer,
                     std::align_val_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer,
                       std::align_val_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete(void *pointer, std::size_t,
                     std::align_val_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer, std::size_t,
                       std::align_val_t) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete(void *pointer, std::align_val_t,
                     const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}

void operator delete[](void *pointer, std::align_val_t,
                       const std::nothrow_t &) TRACKER_NEW_NOEXCEPT
{
    deallocateTracked(pointer);
}
#endif

#undef TRACKER_NEW_NOEXCEPT
