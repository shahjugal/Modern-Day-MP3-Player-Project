#pragma once

#include <chrono>
#include <cstdint>

#include "platform/IClock.hpp"

namespace player::platform {

class WindowsClock final : public IClock {
public:
    WindowsClock();

    uint64_t NowMs() const override;
    void SleepMs(uint32_t ms) override;

private:
    std::chrono::steady_clock::time_point start_;
};

}  // namespace player::platform
