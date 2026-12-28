#include "Esp32Clock.hpp"

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace player::platform {

uint64_t Esp32Clock::NowMs() const {
    return static_cast<uint64_t>(esp_timer_get_time() / 1000LL);
}

void Esp32Clock::SleepMs(uint32_t ms) {
    if (ms == 0U) {
        taskYIELD();
        return;
    }
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    vTaskDelay(ticks > 0U ? ticks : 1U);
}

}  // namespace player::platform
