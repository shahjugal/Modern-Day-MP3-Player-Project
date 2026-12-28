#include "FirmwareClockHelpers.hpp"
#include "FirmwareContext.hpp"
#include "FirmwareTasks.hpp"

#include <ctime>
#include <memory>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "nvs_flash.h"

namespace player::firmware {

void UiTask(void* arg);

core::LogTimestamp MakeLogTimestamp() {
    core::LogTimestamp ts{};
    const std::time_t now = std::time(nullptr);
    if (now > 1700000000) {
        struct tm utc{};
        gmtime_r(&now, &utc);
        ts.hasWallClock = true;
        ts.year = static_cast<uint16_t>(utc.tm_year + 1900);
        ts.month = static_cast<uint8_t>(utc.tm_mon + 1);
        ts.day = static_cast<uint8_t>(utc.tm_mday);
        ts.hour = static_cast<uint8_t>(utc.tm_hour);
        ts.minute = static_cast<uint8_t>(utc.tm_min);
        ts.second = static_cast<uint8_t>(utc.tm_sec);
    }
    return ts;
}

}  // namespace player::firmware

namespace {
using namespace player;
using namespace player::firmware;
using namespace player::platform;
constexpr const char* kTag = "ModernPlayer";
}  // namespace

extern "C" void app_main(void) {
    esp_err_t nvsErr = nvs_flash_init();
    if (nvsErr == ESP_ERR_NVS_NO_FREE_PAGES || nvsErr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        const esp_err_t eraseErr = nvs_flash_erase();
        if (eraseErr != ESP_OK) {
            ESP_LOGE(kTag, "nvs_flash_erase failed: %s", esp_err_to_name(eraseErr));
        }
        nvsErr = nvs_flash_init();
    }
    if (nvsErr != ESP_OK) {
        ESP_LOGE(kTag, "nvs_flash_init failed: %s", esp_err_to_name(nvsErr));
    }

    // Instantiate inside app_main() so FreeRTOS objects, heap buffers, and GPIOs never run
    // during static C++ constructors before system/NVS startup.
    static FirmwareContext ctx;
    FirmwareContext& g_ctx = ctx;

    g_ctx.bootDiag = BootDiagnostics::RecordBoot();
    ESP_LOGI(kTag, "Modern Player ESP32-S3 boot | Reset=%s | Streak=%u | SafeMode=%d | DeepWake=%d",
             g_ctx.bootDiag.resetReasonText,
             static_cast<unsigned>(g_ctx.bootDiag.consecutiveAbnormalBoots),
             g_ctx.bootDiag.safeModeRecommended ? 1 : 0,
             g_ctx.bootDiag.wokeFromDeepSleep ? 1 : 0);

    if (!g_ctx.internalStorage.Mount(/*formatIfFailed=*/true)) {
        ESP_LOGE(kTag, "Internal LittleFS mount failed; settings/workouts will run degraded");
    }
    const bool sdOk = g_ctx.sdStorage.TryMount();
    ESP_LOGI(kTag, "SD_STATE: mounted=%d", sdOk ? 1 : 0);

    g_ctx.fileSink =
        std::make_unique<core::RotatingFileLogSink>(g_ctx.internalStorage, &MakeLogTimestamp);
    g_ctx.logCapture.AddSink(g_ctx.fileSink.get());

    g_ctx.settingsManager = std::make_unique<core::SettingsManager>(g_ctx.internalStorage);
    const core::SettingsLoadStatus loadSt = g_ctx.settingsManager->Load();
    if (loadSt == core::SettingsLoadStatus::NotFoundUsedDefaults &&
        !g_ctx.bootDiag.safeModeRecommended) {
        // Default fresh ESP32-S3 devices to Modern UI while preserving Classic defaults in core.
        core::UserSettings defaults = g_ctx.settingsManager->Get();
        defaults.ui_style = core::UiStyle::Modern;
        g_ctx.settingsManager->Update(defaults);
    }
    if (g_ctx.bootDiag.safeModeRecommended) {
        ESP_LOGW(kTag, "Safe-mode fallback active: Classic UI, GIFs off, Solid surface");
    }

    g_ctx.musicLibrary =
        std::make_unique<core::MusicLibraryService>(g_ctx.sdStorage, g_ctx.internalStorage);
    // start_worker_thread=false: Core-0 AudioPumpTask drives PumpOnce() with explicit stack & TWDT.
    g_ctx.playback = std::make_unique<core::PlaybackService>(
        g_ctx.sdStorage, *g_ctx.musicLibrary, g_ctx.decoder, g_ctx.audioOutput, g_ctx.clock,
        /*start_worker_thread=*/false);

    g_ctx.workoutStore = std::make_unique<core::WorkoutStore>(g_ctx.internalStorage);
    g_ctx.workoutTransfer =
        std::make_unique<core::WorkoutTransferService>(*g_ctx.workoutStore, g_ctx.sdStorage);
    g_ctx.workoutService = std::make_unique<core::WorkoutService>(
        *g_ctx.workoutStore, &MakeUtcWallClock,
        [&g_ctx](SfxKind k) { g_ctx.audioOutput.PlaySfx(k); });
    g_ctx.workoutService->Init();
    ESP_LOGI(kTag, "BOOT_WKOUT: active=%d routines=%u exercises=%u history=%u",
             g_ctx.workoutService->HasActiveSession() ? 1 : 0,
             static_cast<unsigned>(g_ctx.workoutService->Routines().size()),
             static_cast<unsigned>(g_ctx.workoutService->Exercises().size()),
             static_cast<unsigned>(g_ctx.workoutService->History().size()));

    g_ctx.ioQueue = xQueueCreate(8, sizeof(IoCmd));
    if (g_ctx.ioQueue == nullptr) {
        ESP_LOGE(kTag, "Failed to create BackgroundIoTask queue");
    }
    g_ctx.sysStats.SetAudioSource(&g_ctx.audioOutput);

    ESP_LOGI(kTag, "Heap before tasks: free=%uB min=%uB internal=%uB",
             static_cast<unsigned>(esp_get_free_heap_size()),
             static_cast<unsigned>(esp_get_minimum_free_heap_size()),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));

    const BaseType_t rAud = xTaskCreatePinnedToCore(&AudioPumpTask, "audio_pump",
                                                    board::kAudioTaskStackBytes, &g_ctx,
                                                    board::kAudioTaskPriority,
                                                    &g_ctx.audioTaskHandle, board::kAudioCoreId);
    const BaseType_t rIo = xTaskCreatePinnedToCore(&BackgroundIoTask, "bg_io",
                                                   board::kIoTaskStackBytes, &g_ctx,
                                                   board::kIoTaskPriority, &g_ctx.ioTaskHandle,
                                                   board::kIoCoreId);
    const BaseType_t rUi = xTaskCreatePinnedToCore(&UiTask, "ui_lvgl", board::kUiTaskStackBytes,
                                                   &g_ctx, board::kUiTaskPriority,
                                                   &g_ctx.uiTaskHandle, board::kUiCoreId);
    if (rAud != pdPASS) {
        ESP_LOGE(kTag, "AudioPumpTask creation failed");
        g_ctx.audioTaskHandle = nullptr;
        g_ctx.audioTaskExited.store(true, std::memory_order_release);
    }
    if (rIo != pdPASS) {
        ESP_LOGE(kTag, "BackgroundIoTask creation failed");
        g_ctx.ioTaskHandle = nullptr;
        g_ctx.ioTaskExited.store(true, std::memory_order_release);
    }
    if (rUi != pdPASS) {
        ESP_LOGE(kTag, "UiTask creation failed");
        g_ctx.uiTaskHandle = nullptr;
    }
    ESP_LOGI(kTag, "Tasks created: audio=%ld io=%ld ui=%ld | FreeAfter=%uB",
             static_cast<long>(rAud), static_cast<long>(rIo), static_cast<long>(rUi),
             static_cast<unsigned>(esp_get_free_heap_size()));
    // Each task self-registers/clears its own handle in sysStats to avoid dangling-handle races.
}
