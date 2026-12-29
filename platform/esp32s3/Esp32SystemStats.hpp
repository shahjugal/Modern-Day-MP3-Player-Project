#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "platform/ISystemStats.hpp"

namespace player::platform {

class Esp32I2sAudio;

// Live ESP32-S3 telemetry using heap_caps_get_* (Internal SRAM / Octal PSRAM),
// FreeRTOS idle-task CPU %, in-task sampled stack high-water marks (no cross-task TaskHandle
// dereference / TOCTOU UAF), audio health, and boot reset reason.
class Esp32SystemStats final : public ISystemStats {
public:
    Esp32SystemStats() = default;

    // Call from inside each task so uxTaskGetStackHighWaterMark(nullptr) is always valid.
    void RecordUiTaskStackHwm() {
        uiStackFreeBytes_.store(SampleCurrentStackBytes(), std::memory_order_relaxed);
    }
    void RecordAudioTaskStackHwm() {
        audioStackFreeBytes_.store(SampleCurrentStackBytes(), std::memory_order_relaxed);
    }
    void RecordIoTaskStackHwm() {
        ioStackFreeBytes_.store(SampleCurrentStackBytes(), std::memory_order_relaxed);
    }
    void ClearUiTaskStackHwm() { uiStackFreeBytes_.store(0U, std::memory_order_relaxed); }
    void ClearAudioTaskStackHwm() { audioStackFreeBytes_.store(0U, std::memory_order_relaxed); }
    void ClearIoTaskStackHwm() { ioStackFreeBytes_.store(0U, std::memory_order_relaxed); }
    void SetAudioSource(const Esp32I2sAudio* audio) {
        audio_.store(audio, std::memory_order_release);
    }
    void SetAudioPumpMaxUs(uint32_t maxUs) {
        audioPumpMaxUs_.store(maxUs, std::memory_order_relaxed);
    }

    SystemStats Sample() const override;

private:
    static uint32_t SampleCurrentStackBytes() {
        return static_cast<uint32_t>(uxTaskGetStackHighWaterMark(nullptr)) * sizeof(StackType_t);
    }

    std::atomic<uint32_t> uiStackFreeBytes_{0U};
    std::atomic<uint32_t> audioStackFreeBytes_{0U};
    std::atomic<uint32_t> ioStackFreeBytes_{0U};
    std::atomic<const Esp32I2sAudio*> audio_{nullptr};
    std::atomic<uint32_t> audioPumpMaxUs_{0U};
    mutable std::mutex statsMutex_;
    mutable bool hasBaseline_ = false;
    mutable uint32_t prevIdleTicks_ = 0U;
    mutable uint32_t prevTotalTicks_ = 0U;
    mutable uint8_t cachedCpuPct_ = 0U;
};

}  // namespace player::platform
