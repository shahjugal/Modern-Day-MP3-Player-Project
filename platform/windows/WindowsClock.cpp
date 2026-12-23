#include "WindowsClock.hpp"

#include <thread>

namespace player::platform {

WindowsClock::WindowsClock() : start_(std::chrono::steady_clock::now()) {}

uint64_t WindowsClock::NowMs() const {
    const auto elapsed = std::chrono::steady_clock::now() - start_;
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}

void WindowsClock::SleepMs(uint32_t ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

}  // namespace player::platform
