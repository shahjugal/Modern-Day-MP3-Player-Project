#pragma once

#include "FirmwareContext.hpp"
#include "esp_log.h"
#include "esp_task_wdt.h"

namespace player::firmware {

inline void RegisterTaskWdt() {
    esp_task_wdt_add(nullptr);
}

inline void PumpAudioBatch(FirmwareContext& ctx) {
    if (!ctx.playback) {
        return;
    }
    // Pump up to 2 chunks so an EOF track switch opens + decodes the first frame
    // before PumpDmaChunk() reads the freshly reset ring buffer.
    for (int pumpIdx = 0; pumpIdx < 2; ++pumpIdx) {
        if (!ctx.playback->PumpOnce()) {
            break;
        }
    }
    ctx.sysStats.SetAudioPumpMaxUs(ctx.playback->AudioPumpMaxUs());
}

inline void HandleIoQueueCommand(FirmwareContext& ctx, const IoCmd cmd) {
    if (cmd == IoCmd::ExportLogs && ctx.fileSink) {
        const auto result = ctx.fileSink->ExportClosedHours(ctx.sdStorage);
        ESP_LOGI("ModernPlayer", "Log export: %s (%u files)", ToString(result.error),
                 static_cast<unsigned>(result.exportedFiles));
    }
}

// Core 0 (prio 6): real-time audio decode + I2S DMA feeding + TWDT heartbeat.
inline void AudioPumpTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.RecordAudioTaskStackHwm();
    RegisterTaskWdt();
    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        PumpAudioBatch(*ctx);
        ctx->audioOutput.PumpDmaChunk();
        ctx->sysStats.RecordAudioTaskStackHwm();
        esp_task_wdt_reset();
    }
    ctx->audioOutput.PowerDownForSleep();
    ctx->sysStats.ClearAudioTaskStackHwm();
    ctx->audioTaskExited.store(true, std::memory_order_release);
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

// Core 0 (prio 2): blocking SD/LittleFS log export isolated from UI.
inline void BackgroundIoTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.RecordIoTaskStackHwm();
    RegisterTaskWdt();
    IoCmd cmd{};
    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        if (ctx->ioQueue == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(250));
            ctx->sysStats.RecordIoTaskStackHwm();
            esp_task_wdt_reset();
            continue;
        }
        if (xQueueReceive(ctx->ioQueue, &cmd, pdMS_TO_TICKS(250)) == pdTRUE) {
            HandleIoQueueCommand(*ctx, cmd);
        }
        ctx->sysStats.RecordIoTaskStackHwm();
        esp_task_wdt_reset();
    }
    ctx->sysStats.ClearIoTaskStackHwm();
    ctx->ioTaskExited.store(true, std::memory_order_release);
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

}  // namespace player::firmware
