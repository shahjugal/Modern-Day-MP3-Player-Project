#pragma once

#include <cstdint>

namespace player::platform {

class IClock {
public:
    virtual ~IClock() = default;

    // Monotonic timestamp in milliseconds.
    virtual uint64_t NowMs() const = 0;

    // Blocks the current thread/task for at least ms milliseconds.
    virtual void SleepMs(uint32_t ms) = 0;
};

}  // namespace player::platform
