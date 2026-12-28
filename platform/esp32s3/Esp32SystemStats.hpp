#pragma once

#include <atomic>
#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "platform/ISystemStats.hpp"

namespace player::platform {

class Esp32I2sAudio;

// Live ESP32-S3 telemetry using heap_caps_get_* (Internal SRAM / Octal PSRAM),
// FreeRTOS idle-task CPU %, task stack high-water marks, audio health, and boot reset reason.
class Esp32SystemStats final : public ISystemStats {
public:
    Esp32SystemStats() = default;

    void SetTaskHandles(TaskHandle_t uiTask, TaskHandle_t audioTask, TaskHandle_t ioTask) {
        uiTask_.store(uiTask, std::memory_order_release);
        audioTask_.store(audioTask, std::memory_order_release);
        ioTask_.store(ioTask, std::memory_order_release);
    }
    void SetUiTaskHandle(TaskHandle_t h) { uiTask_.store(h, std::memory_order_release); }
    void SetAudioTaskHandle(TaskHandle_t h) { audioTask_.store(h, std::memory_order_release); }
    void SetIoTaskHandle(TaskHandle_t h) { ioTask_.store(h, std::memory_order_release); }
    void ClearUiTaskHandle() { uiTask_.store(nullptr, std::memory_order_release); }
    void ClearAudioTaskHandle() { audioTask_.store(nullptr, std::memory_order_release); }
    void ClearIoTaskHandle() { ioTask_.store(nullptr, std::memory_order_release); }
    void SetAudioSource(const Esp32I2sAudio* audio) {
        audio_.store(audio, std::memory_order_release);
    }
    void SetAudioPumpMaxUs(uint32_t maxUs) {
        audioPumpMaxUs_.store(maxUs, std::memory_order_relaxed);
    }

    SystemStats Sample() const override;

private:
    std::atomic<TaskHandle_t> uiTask_{nullptr};
    std::atomic<TaskHandle_t> audioTask_{nullptr};
    std::atomic<TaskHandle_t> ioTask_{nullptr};
    std::atomic<const Esp32I2sAudio*> audio_{nullptr};
    std::atomic<uint32_t> audioPumpMaxUs_{0U};
    mutable bool hasBaseline_ = false;
    mutable uint32_t prevIdleTicks_ = 0U;
    mutable uint32_t prevTotalTicks_ = 0U;
    mutable uint8_t cachedCpuPct_ = 0U;
};

}  // namespace player::platform
