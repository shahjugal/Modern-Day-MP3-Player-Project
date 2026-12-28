#pragma once

#include "FirmwareContext.hpp"
#include "esp_log.h"
#include "esp_task_wdt.h"

namespace player::firmware {

inline void RegisterTaskWdt() {
    esp_task_wdt_add(nullptr);
}

// Core 0 (prio 6): real-time audio decode + I2S DMA feeding + TWDT heartbeat.
inline void AudioPumpTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.SetAudioTaskHandle(xTaskGetCurrentTaskHandle());
    RegisterTaskWdt();
    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        if (ctx->playback) {
            // Pump up to 2 chunks so an EOF track switch opens + decodes the first frame
            // before PumpDmaChunk() reads the freshly reset ring buffer.
            for (int i = 0; i < 2; ++i) {
                if (!ctx->playback->PumpOnce()) {
                    break;
                }
            }
            ctx->sysStats.SetAudioPumpMaxUs(ctx->playback->AudioPumpMaxUs());
        }
        ctx->audioOutput.PumpDmaChunk();
        esp_task_wdt_reset();
    }
    ctx->audioOutput.PowerDownForSleep();
    ctx->sysStats.ClearAudioTaskHandle();
    ctx->audioTaskExited.store(true, std::memory_order_release);
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

// Core 0 (prio 2): blocking SD/LittleFS log export isolated from UI.
inline void BackgroundIoTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.SetIoTaskHandle(xTaskGetCurrentTaskHandle());
    RegisterTaskWdt();
    IoCmd cmd{};
    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        if (ctx->ioQueue != nullptr &&
            xQueueReceive(ctx->ioQueue, &cmd, pdMS_TO_TICKS(250)) == pdTRUE) {
            if (cmd == IoCmd::ExportLogs && ctx->fileSink) {
                const auto res = ctx->fileSink->ExportClosedHours(ctx->sdStorage);
                ESP_LOGI("ModernPlayer", "Log export: %s (%u files)", ToString(res.error),
                         static_cast<unsigned>(res.exportedFiles));
            }
        } else if (ctx->ioQueue == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(250));
        }
        esp_task_wdt_reset();
    }
    ctx->sysStats.ClearIoTaskHandle();
    ctx->ioTaskExited.store(true, std::memory_order_release);
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

}  // namespace player::firmware
