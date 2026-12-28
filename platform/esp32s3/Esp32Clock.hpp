#pragma once

#include <cstdint>

#include "platform/IClock.hpp"

namespace player::platform {

// Monotonic millisecond clock backed by esp_timer_get_time() and non-busy vTaskDelay().
class Esp32Clock final : public IClock {
public:
    uint64_t NowMs() const override;
    void SleepMs(uint32_t ms) override;
};

}  // namespace player::platform
