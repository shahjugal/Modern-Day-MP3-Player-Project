#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <new>
#include <vector>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace player::platform {

inline void* AllocateLargeBytes(std::size_t bytes) {
    if (bytes == 0U) {
        return nullptr;
    }
#ifdef ESP_PLATFORM
    void* ptr = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr != nullptr) {
        return ptr;
    }
    return heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
#else
    return std::malloc(bytes);
#endif
}

inline void FreeLargeBytes(void* ptr) {
    if (ptr == nullptr) {
        return;
    }
#ifdef ESP_PLATFORM
    heap_caps_free(ptr);
#else
    std::free(ptr);
#endif
}

// STL allocator routing large temporary/media buffers to PSRAM on ESP32-S3 (falling back to
// internal heap when PSRAM is absent) with zero overhead on desktop builds.
template <typename T>
class LargeAllocator {
public:
    using value_type = T;

    LargeAllocator() noexcept = default;

    template <typename U>
    constexpr LargeAllocator(const LargeAllocator<U>&) noexcept {}

    T* allocate(std::size_t n) {
        if (n > (std::numeric_limits<std::size_t>::max() / sizeof(T))) {
#if defined(__cpp_exceptions)
            throw std::bad_alloc();
#else
            std::abort();
#endif
        }
        void* ptr = AllocateLargeBytes(n * sizeof(T));
        if (ptr == nullptr) {
#if defined(__cpp_exceptions)
            throw std::bad_alloc();
#else
            std::abort();
#endif
        }
        return static_cast<T*>(ptr);
    }

    void deallocate(T* ptr, std::size_t) noexcept { FreeLargeBytes(ptr); }

    template <typename U>
    bool operator==(const LargeAllocator<U>&) const noexcept {
        return true;
    }

    template <typename U>
    bool operator!=(const LargeAllocator<U>&) const noexcept {
        return false;
    }
};

template <typename T>
using LargeVector = std::vector<T, LargeAllocator<T>>;

}  // namespace player::platform
