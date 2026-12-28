#include <lvgl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "BootDiagnostics.hpp"
#include "Esp32Clock.hpp"
#include "Esp32Display.hpp"
#include "Esp32I2sAudio.hpp"
#include "Esp32Input.hpp"
#include "Esp32InternalStorage.hpp"
#include "Esp32PowerManager.hpp"
#include "Esp32RemovableStorage.hpp"
#include "Esp32SystemStats.hpp"
#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "application/music/MultiCodecDecoder.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#include "apps/WorkoutAppModule.hpp"
#include "board_config.hpp"
#if PLAYER_BOARD_PROFILE_QEMU
#include "driver/uart.h"
#endif
#include "soc/uart_reg.h"
#include "common/components/StatusBar.hpp"
#include "common/fs/LvglStorageBridge.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "home/HomeScreen.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "nvs_flash.h"
#include "settings/ISettingsObserver.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchUiFeedback.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutViewState.hpp"

namespace {

using namespace player;
using namespace player::platform;
using namespace player::presentation;

constexpr const char* kTag = "ModernPlayer";

enum class IoCmd : uint8_t {
    ExportLogs,
};

core::LogTimestamp MakeLogTimestamp();

std::string GetSlotProviderId(const core::UserSettings& s, HomeSlotKey key) {
    switch (key) {
        case HomeSlotKey::PillWide0: return s.home_slot_pill_wide_0;
        case HomeSlotKey::WidgetLarge0: return s.home_slot_widget_large_0;
        case HomeSlotKey::WidgetMedium0: return s.home_slot_widget_medium_0;
        case HomeSlotKey::PillSmall0: return s.home_slot_pill_small_0;
        case HomeSlotKey::PillSmall1: return s.home_slot_pill_small_1;
    }
    return {};
}

void SetSlotProviderId(core::UserSettings& s, HomeSlotKey key, const std::string& id) {
    switch (key) {
        case HomeSlotKey::PillWide0: s.home_slot_pill_wide_0 = id; break;
        case HomeSlotKey::WidgetLarge0: s.home_slot_widget_large_0 = id; break;
        case HomeSlotKey::WidgetMedium0: s.home_slot_widget_medium_0 = id; break;
        case HomeSlotKey::PillSmall0: s.home_slot_pill_small_0 = id; break;
        case HomeSlotKey::PillSmall1: s.home_slot_pill_small_1 = id; break;
    }
}

struct FirmwareContext {
    Esp32Clock clock;
    Esp32Display display{board::kDisplayWidth, board::kDisplayHeight};
    Esp32Input input;
    Esp32PowerManager power{clock, display};
    Esp32InternalStorage internalStorage{board::kInternalMountPoint, board::kInternalPartitionLabel};
    Esp32RemovableStorage sdStorage{board::kSdMountPoint};
    // QEMU esp32s3 has no emulated Octal PSRAM (~336 KB SRAM total); use a compact audio ring.
    Esp32I2sAudio audioOutput{PLAYER_BOARD_PROFILE_QEMU ? 4096U : Esp32I2sAudio::kDefaultRingSamples};
    Esp32SystemStats sysStats;

    core::LogCapture logCapture{&MakeLogTimestamp};
    std::unique_ptr<core::RotatingFileLogSink> fileSink;
    std::unique_ptr<core::SettingsManager> settingsManager;
    std::unique_ptr<core::MusicLibraryService> musicLibrary;
    core::MultiCodecDecoder decoder;
    std::unique_ptr<core::PlaybackService> playback;
    std::unique_ptr<core::WorkoutStore> workoutStore;
    std::unique_ptr<core::WorkoutTransferService> workoutTransfer;
    std::unique_ptr<core::WorkoutService> workoutService;

    BootDiagReport bootDiag{};
    QueueHandle_t ioQueue = nullptr;
    TaskHandle_t uiTaskHandle = nullptr;
    TaskHandle_t audioTaskHandle = nullptr;
    TaskHandle_t ioTaskHandle = nullptr;
    std::atomic<bool> shutdownRequested{false};
    std::atomic<bool> toggleSdRequested{false};
    std::atomic<bool> rebuildCacheRequested{false};
    std::atomic<bool> audioTaskExited{false};
    std::atomic<bool> ioTaskExited{false};
#if PLAYER_BOARD_PROFILE_QEMU
    std::atomic<bool> toggleHpRequested{false};
    std::atomic<bool> toggleChargeRequested{false};
    std::atomic<bool> cycleBatteryRequested{false};
    bool simHeadphones = false;
    bool simCharging = false;
    uint8_t simBatteryPct = 84U;
#endif
    core::events::HardwareEventTranslator hwTranslator;
    core::events::SystemBus sysBus;
};

void SyncWorkoutPrefsFromSettings(const core::UserSettings& cfg,
                                  core::WorkoutService& workoutService) {
    core::WorkoutPrefs prefs{};
    prefs.defaultRestSec = cfg.workout_rest_seconds;
    prefs.restAdjustStepSec = cfg.workout_rest_adjust_step_sec;
    prefs.useMetricUnits = cfg.workout_unit_metric;
    prefs.preferCsvExport = (cfg.workout_export_format == core::WorkoutExportFormat::Csv);
    prefs.autoStartRest = cfg.workout_auto_start_rest;
    prefs.restCuesEnabled = cfg.workout_rest_cues_enabled;
    prefs.weightStepKgX10 = cfg.workout_weight_step_kg_x10;
    prefs.weightStepLbX10 = cfg.workout_weight_step_lb_x10;
    workoutService.SetPrefs(prefs);
}

#if PLAYER_BOARD_PROFILE_QEMU
std::atomic<bool> g_qemuHasLocalTzOffset{false};
std::atomic<int16_t> g_qemuLocalTzOffsetMin{0};
#endif

int16_t GetLocalUtcOffsetMinutes() {
#if PLAYER_BOARD_PROFILE_QEMU
    if (g_qemuHasLocalTzOffset.load(std::memory_order_acquire)) {
        return g_qemuLocalTzOffsetMin.load(std::memory_order_relaxed);
    }
#endif
    const std::time_t now = std::time(nullptr);
    if (now <= 1700000000) {
        return 0;
    }
    struct tm localTm{};
    struct tm utcTm{};
    if (localtime_r(&now, &localTm) == nullptr || gmtime_r(&now, &utcTm) == nullptr) {
        return 0;
    }
    const int64_t localDay = core::DaysFromCivil(localTm.tm_year + 1900,
                                                 static_cast<unsigned>(localTm.tm_mon + 1),
                                                 static_cast<unsigned>(localTm.tm_mday));
    const int64_t utcDay = core::DaysFromCivil(utcTm.tm_year + 1900,
                                               static_cast<unsigned>(utcTm.tm_mon + 1),
                                               static_cast<unsigned>(utcTm.tm_mday));
    const int64_t localMin = localDay * 1440LL + localTm.tm_hour * 60LL + localTm.tm_min;
    const int64_t utcMin = utcDay * 1440LL + utcTm.tm_hour * 60LL + utcTm.tm_min;
    return static_cast<int16_t>(std::clamp<int64_t>(localMin - utcMin, -840LL, 840LL));
}

core::WallClockTime MakeUtcWallClock() {
    core::WallClockTime wt{};
    const std::time_t now = std::time(nullptr);
    if (now > 1700000000) {
        wt.epochSecUtc = static_cast<uint64_t>(now);
        wt.hasWallClock = true;
    }
    return wt;
}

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

std::string FormatClockText(const core::UserSettings& cfg) {
    const std::time_t now = std::time(nullptr);
    if (now <= 1700000000) {
        return "--:--";
    }
    const int16_t tzOffsetMin =
        (cfg.clock_timezone == core::ClockTimezone::Local)
            ? GetLocalUtcOffsetMinutes()
            : core::ClockTimezoneOffsetMinutes(cfg.clock_timezone);
    const int64_t adjSec = static_cast<int64_t>(now) +
                           static_cast<int64_t>(tzOffsetMin + cfg.clock_manual_offset_min) * 60LL;
    const std::time_t adjTime = static_cast<std::time_t>(adjSec);
    struct tm dt{};
    gmtime_r(&adjTime, &dt);
    char buf[16]{};
    const int hour =
        cfg.clock_24h ? dt.tm_hour : ((dt.tm_hour % 12 == 0) ? 12 : (dt.tm_hour % 12));
    std::snprintf(buf, sizeof(buf), cfg.clock_24h ? "%02d:%02d" : "%d:%02d", hour, dt.tm_min);
    return buf;
}

void RegisterTaskWdt() {
    esp_task_wdt_add(nullptr);
}

#if PLAYER_BOARD_PROFILE_QEMU
void InitQemuHostBridge() {
    uart_config_t ucfg{};
    ucfg.baud_rate = 2000000;
    ucfg.data_bits = UART_DATA_8_BITS;
    ucfg.parity = UART_PARITY_DISABLE;
    ucfg.stop_bits = UART_STOP_BITS_1;
    ucfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    ucfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_param_config(UART_NUM_1, &ucfg) == ESP_OK &&
        uart_driver_install(UART_NUM_1, 256, 8192, 0, nullptr, 0) == ESP_OK) {
        static constexpr char kRdy[] = "RDY1\n";
        uart_write_bytes(UART_NUM_1, kRdy, sizeof(kRdy) - 1U);
        ESP_LOGI(kTag, "QEMU UART1 host bridge ready (clock + PCM)");
    } else {
        ESP_LOGW(kTag, "QEMU UART1 host bridge init failed");
    }
}

void PollQemuHostBridge(FirmwareContext& ctx) {
    static char s_line[128]{};
    static std::size_t s_len = 0U;
    uint8_t chunk[64]{};
    const int got = uart_read_bytes(UART_NUM_1, chunk, sizeof(chunk), 0);
    for (int i = 0; i < got; ++i) {
        const char ch = static_cast<char>(chunk[i]);
        if (ch == '\r' || ch == '\n') {
            if (s_len == 0U) {
                continue;
            }
            s_line[s_len] = '\0';
            s_len = 0U;
            if (std::strncmp(s_line, "TIME=", 5) == 0) {
                const long long epoch = std::strtoll(s_line + 5, nullptr, 10);
                int16_t tzMin = 0;
                bool hasTz = false;
                const char* tzPtr = std::strstr(s_line, "TZ=");
                if (tzPtr != nullptr) {
                    const long rawTz = std::strtol(tzPtr + 3, nullptr, 10);
                    tzMin = static_cast<int16_t>(std::clamp<long>(rawTz, -840L, 840L));
                    hasTz = true;
                }
                if (epoch > 1700000000LL) {
                    struct timeval tv{};
                    tv.tv_sec = static_cast<time_t>(epoch);
                    tv.tv_usec = 0;
                    settimeofday(&tv, nullptr);
                    if (hasTz) {
                        g_qemuLocalTzOffsetMin.store(tzMin, std::memory_order_relaxed);
                        g_qemuHasLocalTzOffset.store(true, std::memory_order_release);
                    }
                    core::events::RawHwEvent clkEv{};
                    clkEv.source = core::events::RawHwSource::ClockSync;
                    clkEv.i64Value = static_cast<int64_t>(epoch);
                    clkEv.aux = static_cast<int32_t>(tzMin);
                    clkEv.timestampMs = ctx.clock.NowMs();
                    ctx.input.PushRawEvent(clkEv);
                    static constexpr char kOkTime[] = "OKT1\n";
                    uart_write_bytes(UART_NUM_1, kOkTime, sizeof(kOkTime) - 1U);
                    ESP_LOGI(kTag, "QEMU_CLOCK: epoch=%lld tzOffsetMin=%d", epoch,
                             static_cast<int>(tzMin));
                }
            } else if (std::strcmp(s_line, "AUD=1") == 0) {
                ctx.audioOutput.SetQemuPcmStreamEnabled(true);
                static constexpr char kOkAud[] = "OKA1\n";
                uart_write_bytes(UART_NUM_1, kOkAud, sizeof(kOkAud) - 1U);
                ESP_LOGI(kTag, "QEMU_AUDIO: stream=1");
            } else if (std::strcmp(s_line, "AUD=0") == 0) {
                ctx.audioOutput.SetQemuPcmStreamEnabled(false);
                static constexpr char kOkAudOff[] = "OKA0\n";
                uart_write_bytes(UART_NUM_1, kOkAudOff, sizeof(kOkAudOff) - 1U);
                ESP_LOGI(kTag, "QEMU_AUDIO: stream=0");
            }
        } else if (s_len + 1U < sizeof(s_line)) {
            s_line[s_len++] = ch;
        }
    }
}

void PollQemuConsoleKeys(FirmwareContext& ctx) {
    auto pushKey = [&](InputEvent ev) {
        core::events::RawHwEvent raw{};
        raw.source = core::events::RawHwSource::NormalizedInput;
        raw.value = static_cast<int32_t>(ev);
        raw.timestampMs = ctx.clock.NowMs();
        ctx.input.PushRawEvent(raw);
    };
    static bool s_prevWasCr = false;
    static uint8_t s_escState = 0U;  // 0=normal, 1=saw ESC, 2=saw ESC[
    static uint64_t s_escMs = 0ULL;

    auto dispatchByte = [&](uint8_t byte) {
        const char ch = static_cast<char>(byte);
        if (s_escState == 1U) {
            if (ch == '[') {
                s_escState = 2U;
                return;
            }
            // Standalone Esc followed by another key: emit Back first, then handle new byte.
            s_escState = 0U;
            pushKey(InputEvent::Back);
        } else if (s_escState == 2U) {
            s_escState = 0U;
            if (ch == 'A' || ch == 'D') {
                pushKey(InputEvent::RotateCCW);
                return;
            }
            if (ch == 'B' || ch == 'C') {
                pushKey(InputEvent::RotateCW);
                return;
            }
            // Ignore unknown CSI sequences without accidentally triggering '[' (Prev).
            return;
        }
        if (ch == '\x1b') {
            s_escState = 1U;
            s_escMs = ctx.clock.NowMs();
            return;
        }
        if (ch == '\n' && s_prevWasCr) {
            s_prevWasCr = false;
            return;
        }
        s_prevWasCr = (ch == '\r');
        const char printable = (ch >= 32 && ch < 127) ? ch : '.';
        ESP_LOGI(kTag, "QEMU key: 0x%02x ('%c')", static_cast<unsigned>(byte), printable);
        switch (ch) {
            case 'j':
            case 's': pushKey(InputEvent::RotateCW); break;
            case 'k':
            case 'w': pushKey(InputEvent::RotateCCW); break;
            case 'e':
            case '\n':
            case '\r': pushKey(InputEvent::Select); break;
            case 'E': pushKey(InputEvent::SelectLong); break;
            case 'b':
            case 'q':
            case '\x08':
            case '\x7f': pushKey(InputEvent::Back); break;
            case 'B': pushKey(InputEvent::BackLong); break;
            case ' ': pushKey(InputEvent::PlayPause); break;
            case '[': pushKey(InputEvent::Prev); break;
            case ']': pushKey(InputEvent::Next); break;
            case '{': pushKey(InputEvent::PrevLong); break;
            case '}': pushKey(InputEvent::NextLong); break;
            case '-': pushKey(InputEvent::VolDown); break;
            case '_': pushKey(InputEvent::VolDownLong); break;
            case '=':
            case '+': pushKey(InputEvent::VolUp); break;
            case 'p': pushKey(InputEvent::PowerShort); break;
            case 'P': pushKey(InputEvent::PowerLong); break;
            case 'd': ctx.toggleSdRequested.store(true, std::memory_order_release); break;
            case 'h': ctx.toggleHpRequested.store(true, std::memory_order_release); break;
            case 'c': ctx.toggleChargeRequested.store(true, std::memory_order_release); break;
            case 'v': ctx.cycleBatteryRequested.store(true, std::memory_order_release); break;
            case 'r': {
                const SystemStats s = ctx.sysStats.Sample();
                ESP_LOGI(kTag,
                         "STAT | Reset=%s | SRAM=%u/%uKB | PSRAM=%u/%uKB | CPU=%u%% | "
                         "Underruns=%u | PumpMax=%uus | StackFree UI=%uB Aud=%uB IO=%uB",
                         s.resetReason,
                         static_cast<unsigned>(s.internalRamUsedBytes / 1024U),
                         static_cast<unsigned>(s.internalRamTotalBytes / 1024U),
                         static_cast<unsigned>(s.psramUsedBytes / 1024U),
                         static_cast<unsigned>(s.psramTotalBytes / 1024U),
                         static_cast<unsigned>(s.cpuUsagePercent),
                         static_cast<unsigned>(s.audioUnderruns),
                         static_cast<unsigned>(s.audioPumpMaxUs),
                         static_cast<unsigned>(s.uiTaskStackFreeBytes),
                         static_cast<unsigned>(s.audioTaskStackFreeBytes),
                         static_cast<unsigned>(s.ioTaskStackFreeBytes));
                break;
            }
            default:
                break;
        }
    };

    int guard = 0;
    while ((REG_READ(UART_STATUS_REG(0)) & UART_RXFIFO_CNT_M) > 0U && guard < 32) {
        ++guard;
        dispatchByte(static_cast<uint8_t>(REG_READ(UART_FIFO_REG(0)) & 0xFFU));
    }
    if (s_escState == 1U && (ctx.clock.NowMs() - s_escMs) >= 25ULL) {
        s_escState = 0U;
        ESP_LOGI(kTag, "QEMU key: 0x1b (Esc)");
        pushKey(InputEvent::Back);
    }
}
#endif

// Core 0 (prio 6): real-time audio decode + I2S DMA feeding + TWDT heartbeat.
void AudioPumpTask(void* arg) {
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
void BackgroundIoTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.SetIoTaskHandle(xTaskGetCurrentTaskHandle());
    RegisterTaskWdt();
    IoCmd cmd{};
    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        if (ctx->ioQueue != nullptr &&
            xQueueReceive(ctx->ioQueue, &cmd, pdMS_TO_TICKS(250)) == pdTRUE) {
            if (cmd == IoCmd::ExportLogs && ctx->fileSink) {
                const auto res = ctx->fileSink->ExportClosedHours(ctx->sdStorage);
                ESP_LOGI(kTag, "Log export: %s (%u files)", ToString(res.error),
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

// Core 1 (prio 4): sole owner of LVGL (LV_OS_NONE), Navigator, input, power policy & profiling.
void UiTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.SetUiTaskHandle(xTaskGetCurrentTaskHandle());
    RegisterTaskWdt();

    if (!ctx->display.Initialize()) {
        ESP_LOGE(kTag, "Display initialization failed; aborting UI task");
        ctx->sysStats.ClearUiTaskHandle();
        esp_task_wdt_delete(nullptr);
        vTaskDelete(nullptr);
        return;
    }
    ctx->input.Initialize();
    ctx->hwTranslator.SeedPowerHeldAtBoot(ctx->input.ReadInitialPowerHeld());
    {
        const auto pwrSt = ctx->power.Status();
        const bool sdInit = ctx->sdStorage.IsMounted();
        const bool hpInit = ctx->input.IsHeadphonesConnected();
        ctx->hwTranslator.SeedDetectStates(sdInit, hpInit, pwrSt.isCharging, pwrSt.batteryPercent);
        core::events::SystemStateSnapshot initSnap{};
        initSnap.sdMounted = sdInit;
        initSnap.headphonesConnected = hpInit;
        initSnap.charging = pwrSt.isCharging;
        initSnap.batteryPercent = pwrSt.batteryPercent;
        initSnap.displayAwake = ctx->power.IsDisplayOn();
        ctx->sysBus.SeedState(initSnap);
    }
#if PLAYER_BOARD_PROFILE_QEMU
    if (board::kSdCardDetectPin < 0 && board::kHeadphoneDetectPin < 0 &&
        board::kChargeDetectPin < 0) {
        ctx->hwTranslator.SetDetectDebounceMs(0U);
    }
    ESP_LOGI(kTag, "QEMU UART0 FIFO poller ready (j/k/e/b/Space/[/]/-+=/p/h/c/v/d/r)");
#endif
    ctx->power.ConfigurePowerManagement();

    {
    LvglStorageBridge sdBridge(ctx->sdStorage);
    sdBridge.Register();

    core::App app(ctx->clock, ctx->display);
    app.ApplyDisplayPreset(board::kDisplayWidth, board::kDisplayHeight);

    Theme classicTheme(app.State().displayProfile.layoutClass, core::AccentColor::Cyan);
    WorkbenchTheme wbTheme(app.State().displayProfile.layoutClass, core::AccentColor::Cyan);

    lv_obj_t* screen = lv_screen_active();
    lv_obj_add_style(screen, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(screen, false);

    lv_obj_t* root = lv_obj_create(screen);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(root, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(root, false);

    StatusBar classicBar(root, classicTheme, app.State().displayProfile);
    WorkbenchStatusBar wbBar(root, wbTheme, app.State().displayProfile);

    lv_obj_t* contentHost = lv_obj_create(root);
    lv_obj_set_width(contentHost, LV_PCT(100));
    lv_obj_set_flex_grow(contentHost, 1);
    lv_obj_add_style(contentHost, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(contentHost, true, LV_PART_MAIN);
    lv_obj_set_scrollable(contentHost, false);

    WorkbenchToast toast(screen, wbTheme);
    WorkbenchVolumeHud volHud(screen, wbTheme);
    WorkbenchLoadingOverlay loadingOverlay(screen, wbTheme);

    MusicViewState musicState;
    WorkoutViewState workoutState;
    SettingsViewState settingsState;
    MusicPresenter musicPresenter(*ctx->musicLibrary, *ctx->playback, ctx->sdStorage, musicState);
    const core::LibraryStatus libStatus = musicPresenter.Initialize();
    ESP_LOGI(kTag, "MUSIC_LIB: status=%s tracks=%u sd=%d", core::ToString(libStatus),
             static_cast<unsigned>(musicPresenter.TotalTrackCount()),
             ctx->sdStorage.IsMounted() ? 1 : 0);
    SettingsPresenter settingsPresenter(*ctx->settingsManager, ctx->power, ctx->internalStorage,
                                        ctx->sdStorage, app, classicTheme, musicState,
                                        settingsState);
    settingsPresenter.SetSystemStats(&ctx->sysStats);
    settingsPresenter.ApplyLoadedSettings();

    const core::UserSettings& loaded = ctx->settingsManager->Get();
    const bool hasPsram = (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0U);
    wbTheme.SetAccent(loaded.accent);
    wbTheme.SetSurfaceStyle(ctx->bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                              : loaded.surface_style);
    wbTheme.SetColorMode(loaded.color_mode);
    wbTheme.SetStatusBarStyle(loaded.status_bar_style);
    wbTheme.SetLargeText(loaded.large_text);
    wbBar.SetAppearance(loaded.status_bar_style, loaded.status_bar_tint);
    wbBar.SetStatusVisibility(loaded.show_status_battery_pct, loaded.show_status_sd,
                              loaded.show_status_volume);
    wbBar.RefreshThemeColors();
    if (ctx->bootDiag.safeModeRecommended || !hasPsram) {
        musicState.animatedArtworkEnabled = false;
    }
    musicState.displayAwake = ctx->power.IsDisplayOn();
    wbBar.SetDisplayAwake(ctx->power.IsDisplayOn());
    SyncWorkoutPrefsFromSettings(loaded, *ctx->workoutService);

    bool useModern = (loaded.ui_style == core::UiStyle::Modern) &&
                     !ctx->bootDiag.safeModeRecommended;
    bool styleSwitchPending = false;
    core::UiStyle requestedUiStyle = useModern ? core::UiStyle::Modern : core::UiStyle::Classic;
    classicBar.SetVisible(!useModern);
    wbBar.SetVisible(useModern);

    UiFactoryContext uiCtx{useModern ? core::UiStyle::Modern : core::UiStyle::Classic,
                           app,
                           classicTheme,
                           wbTheme,
                           toast,
                           musicState,
                           workoutState,
                           settingsState,
                           musicPresenter,
                           settingsPresenter};
    uiCtx.loadingOverlay = &loadingOverlay;
    uiCtx.getLocalTzOffsetMin = &GetLocalUtcOffsetMinutes;
    uiCtx.onExportLogs = [ctx]() {
        if (ctx->ioQueue != nullptr) {
            const IoCmd cmd = IoCmd::ExportLogs;
            xQueueSend(ctx->ioQueue, &cmd, 0);
        }
    };
    uiCtx.onRebuildCache = [ctx]() {
        ctx->rebuildCacheRequested.store(true, std::memory_order_release);
    };
    uiCtx.onClearCache = [ctx, &toast]() {
        const auto err = ctx->musicLibrary->ClearCache();
        toast.Show(err == StorageError::Ok ? "Cache cleared" : ToString(err),
                   err == StorageError::Ok ? ToastKind::Success : ToastKind::Error);
    };
    uiCtx.onClearLogs = [ctx, &toast]() {
        if (ctx->fileSink) {
            ctx->fileSink->ClearLogs();
            toast.Show("Logs cleared", ToastKind::Success);
        }
    };

    AppRegistry registry;
    MediaSessionRouter mediaRouter;
    IStatusBar* activeBar =
        useModern ? static_cast<IStatusBar*>(&wbBar) : static_cast<IStatusBar*>(&classicBar);
    Navigator navigator(app, ctx->input, classicTheme, *activeBar, contentHost);
    motion::SetEnabled(useModern && !loaded.reduce_motion);
    navigator.SetAnimationsEnabled(useModern && !loaded.reduce_motion);
    navigator.SetErrorCallback([ctx, &toast](const std::string& msg) {
        ctx->logCapture.Error("UI.Recovery", msg);
        toast.Show("Recovered from screen error", ToastKind::Error);
    });

    struct FirmwareSettingsObserver final : ISettingsObserver {
        FirmwareContext& ctx;
        WorkbenchTheme& wbTheme;
        Theme& classicTheme;
        WorkbenchStatusBar& wbBar;
        StatusBar& classicBar;
        WorkbenchToast& toast;
        Navigator& navigator;
        MusicViewState& musicState;
        bool hasPsram;
        bool& useModern;
        bool& styleSwitchPending;
        core::UiStyle& requestedUiStyle;

        FirmwareSettingsObserver(FirmwareContext& c, WorkbenchTheme& wt, Theme& ct,
                                 WorkbenchStatusBar& wb, StatusBar& cb, WorkbenchToast& t,
                                 Navigator& n, MusicViewState& ms, bool psram, bool& modern,
                                 bool& switchPending, core::UiStyle& nextStyle)
            : ctx(c),
              wbTheme(wt),
              classicTheme(ct),
              wbBar(wb),
              classicBar(cb),
              toast(t),
              navigator(n),
              musicState(ms),
              hasPsram(psram),
              useModern(modern),
              styleSwitchPending(switchPending),
              requestedUiStyle(nextStyle) {}

        void OnVolumeApplied(uint8_t volume) override { ctx.audioOutput.SetVolume(volume); }
        void OnUiStyleChanged(core::UiStyle nextStyle) override {
            requestedUiStyle = ctx.bootDiag.safeModeRecommended ? core::UiStyle::Classic : nextStyle;
            styleSwitchPending = true;
        }
        void OnLogCaptureLevelChanged(core::LogCaptureLevel level) override {
            ctx.logCapture.SetCaptureLevel(level);
        }
        void OnHomeWallpaperChanged(core::HomeWallpaper) override {}
        void OnSurfaceStyleChanged(core::SurfaceStyle style) override {
            wbTheme.SetSurfaceStyle(ctx.bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                                     : style);
        }
        void OnColorModeChanged(core::ColorMode mode) override {
            wbTheme.SetColorMode(mode);
            classicTheme.SetColorMode(useModern ? mode : core::ColorMode::Dark);
            wbBar.RefreshThemeColors();
        }
        void OnAccentChanged(core::AccentColor) override { wbBar.RefreshThemeColors(); }
        void OnClockSettingsChanged() override {
            const std::string clk = FormatClockText(ctx.settingsManager->Get());
            wbBar.SetClockText(clk);
            classicBar.SetClockText(clk);
        }
        void OnStatusOptionsChanged() override {
            const auto& cfg = ctx.settingsManager->Get();
            wbTheme.SetStatusBarStyle(cfg.status_bar_style);
            wbBar.SetAppearance(cfg.status_bar_style, cfg.status_bar_tint);
            wbBar.SetStatusVisibility(cfg.show_status_battery_pct, cfg.show_status_sd,
                                      cfg.show_status_volume);
            classicBar.SetStatusVisibility(cfg.show_status_sd);
        }
        void OnPolicySettingsChanged() override {
            const auto& cfg = ctx.settingsManager->Get();
            ctx.hwTranslator.SetLongPressThresholdMs(cfg.long_press_ms);
            wbTheme.SetLargeText(cfg.large_text);
            classicTheme.SetLargeText(cfg.large_text);
            const bool motionOn = (useModern && !cfg.reduce_motion);
            motion::SetEnabled(motionOn);
            navigator.SetAnimationsEnabled(motionOn);
            if (ctx.fileSink) {
                ctx.fileSink->SetAutoPrune(cfg.log_auto_prune);
            }
            musicState.experimentalListThumbnails = cfg.experimental_list_thumbnails;
            if (ctx.bootDiag.safeModeRecommended || !hasPsram) {
                musicState.animatedArtworkEnabled = false;
            }
            SyncWorkoutPrefsFromSettings(cfg, *ctx.workoutService);
        }
        void OnFactoryReset() override {
            ctx.musicLibrary->ClearCache();
            if (ctx.fileSink) {
                ctx.fileSink->ClearLogs();
            }
        }
        void OnToast(const std::string& msg, int kind) override {
            toast.Show(msg, kind == 1 ? ToastKind::Success : ToastKind::Info);
        }
        void OnSaveError(const std::string& msg) override {
            ctx.logCapture.Error("Settings.Save", msg);
            toast.Show(msg, ToastKind::Error);
        }
    } fwSettingsObserver(*ctx, wbTheme, classicTheme, wbBar, classicBar, toast, navigator,
                         musicState, hasPsram, useModern, styleSwitchPending, requestedUiStyle);
    settingsPresenter.SetObserver(&fwSettingsObserver);

    auto openNowPlaying = [&]() {
        navigator.QueuePush(UiScreenFactory::MakeNowPlaying(
            uiCtx, [&]() { navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx)); },
            [&navigator]() { navigator.QueuePop(); }));
    };
    std::function<void(MusicCategory, const std::string&)> openMusicCategory;
    openMusicCategory = [&](MusicCategory cat, const std::string& filter) {
        navigator.QueuePush(UiScreenFactory::MakeMusicLibrary(
            uiCtx, cat, filter, openNowPlaying,
            [&openMusicCategory, cat](const std::string& sub) { openMusicCategory(cat, sub); },
            [&]() {
                navigator.QueuePush(
                    UiScreenFactory::MakePlaylistPicker(uiCtx, [&]() { navigator.QueuePop(); }));
            },
            [&]() { navigator.QueuePop(); }));
    };
    auto openAppById = [&](const char* appId) {
        if (IAppModule* mod = registry.FindModuleById(appId)) {
            navigator.QueuePush(mod->MakeRootScreen(uiCtx.style, [&navigator]() {
                navigator.QueuePop();
            }));
        }
    };
    std::function<void(WorkoutRoute, bool)> openWorkoutRoute;
    openWorkoutRoute = [&](WorkoutRoute route, bool pickForActive) {
#if PLAYER_BOARD_PROFILE_QEMU
        ESP_LOGI(kTag, "WKOUT_NAV: route=%d pick=%d", static_cast<int>(route),
                 pickForActive ? 1 : 0);
#endif
        auto makeCbs = [&](bool activeOrigin) {
            WorkoutScreenCallbacks cbs{};
            cbs.onBack = [&navigator]() { navigator.QueuePop(); };
            cbs.onNavigate = [&openWorkoutRoute, activeOrigin](WorkoutRoute next) {
                openWorkoutRoute(next, activeOrigin && next == WorkoutRoute::Exercises);
            };
            cbs.onReplaceWith = [&navigator, &uiCtx, ctx, &openWorkoutRoute](WorkoutRoute next) {
                if (next == WorkoutRoute::Active) {
                    WorkoutScreenCallbacks ac{};
                    ac.onBack = [&navigator]() { navigator.QueuePop(); };
                    ac.onNavigate = [&openWorkoutRoute](WorkoutRoute r) {
                        openWorkoutRoute(r, r == WorkoutRoute::Exercises);
                    };
                    navigator.QueueReplaceTop(MakeWorkbenchWorkoutActiveScreen(
                        uiCtx, *ctx->workoutService, std::move(ac)));
                    return;
                }
                openWorkoutRoute(next, false);
            };
            cbs.onEditRoutine = [&navigator, &uiCtx, ctx, &openWorkoutRoute](
                                    const core::Routine& draft) {
                WorkoutScreenCallbacks ec{};
                ec.onBack = [&navigator]() { navigator.QueuePop(); };
                ec.onNavigate = [&openWorkoutRoute](WorkoutRoute next) {
                    openWorkoutRoute(next, false);
                };
                navigator.QueuePush(MakeWorkbenchWorkoutCreateRoutineScreen(
                    uiCtx, *ctx->workoutService, std::move(ec), &draft));
            };
            return cbs;
        };
        switch (route) {
            case WorkoutRoute::Hub:
                openAppById("workout");
                return;
            case WorkoutRoute::Active:
                navigator.QueuePush(
                    MakeWorkbenchWorkoutActiveScreen(uiCtx, *ctx->workoutService, makeCbs(true)));
                return;
            case WorkoutRoute::CreateRoutine:
                navigator.QueuePush(MakeWorkbenchWorkoutCreateRoutineScreen(
                    uiCtx, *ctx->workoutService, makeCbs(false)));
                return;
            case WorkoutRoute::Routines:
                navigator.QueuePush(
                    MakeWorkbenchWorkoutRoutinesScreen(uiCtx, *ctx->workoutService, makeCbs(false)));
                return;
            case WorkoutRoute::Exercises:
                navigator.QueuePush(MakeWorkbenchWorkoutExercisesScreen(
                    uiCtx, *ctx->workoutService, pickForActive, makeCbs(false)));
                return;
            case WorkoutRoute::History:
                navigator.QueuePush(
                    MakeWorkbenchWorkoutHistoryScreen(uiCtx, *ctx->workoutService, makeCbs(false)));
                return;
            case WorkoutRoute::Transfer:
                navigator.QueuePush(MakeWorkbenchWorkoutTransferScreen(
                    uiCtx, *ctx->workoutService, *ctx->workoutTransfer, makeCbs(false)));
                return;
        }
    };

    MusicModuleCallbacks musicCbs{};
    musicCbs.onOpenNowPlaying = openNowPlaying;
    musicCbs.onShuffleSongs = [&]() {
        musicPresenter.ShuffleAll();
        openNowPlaying();
    };
    musicCbs.onMenuAction = [&](MusicMenuAction action) {
        switch (action) {
            case MusicMenuAction::NowPlaying: openNowPlaying(); return;
            case MusicMenuAction::Albums: openMusicCategory(MusicCategory::Albums, {}); return;
            case MusicMenuAction::Artists: openMusicCategory(MusicCategory::Artists, {}); return;
            case MusicMenuAction::Genres: openMusicCategory(MusicCategory::Genres, {}); return;
            case MusicMenuAction::AllSongs: openMusicCategory(MusicCategory::AllSongs, {}); return;
            case MusicMenuAction::RecentlyPlayed:
                openMusicCategory(MusicCategory::RecentlyPlayed, {});
                return;
            case MusicMenuAction::Playlists: openMusicCategory(MusicCategory::Playlists, {}); return;
            case MusicMenuAction::ShuffleAll:
                musicPresenter.ShuffleAll();
                openNowPlaying();
                return;
            case MusicMenuAction::RescanLibrary:
                musicPresenter.RescanLibrary();
                return;
        }
    };
    WorkoutModuleCallbacks workoutCbs{};
    workoutCbs.onOpenWorkout = [&]() { openAppById("workout"); };
    workoutCbs.onNavigate = [&](WorkoutRoute route) { openWorkoutRoute(route, false); };

    auto runWorkoutExport = [ctx, &toast](bool csv) {
        const auto nowUtc = MakeUtcWallClock();
        const uint64_t stamp = nowUtc.hasWallClock ? nowUtc.epochSecUtc : 0U;
        const auto res = csv ? ctx->workoutTransfer->ExportCsvSync(
                                   stamp, ctx->workoutService->Prefs().useMetricUnits,
                                   ctx->workoutService->History())
                             : ctx->workoutTransfer->ExportJsonSync(
                                   stamp, ctx->workoutService->Exercises(),
                                   ctx->workoutService->Routines(),
                                   ctx->workoutService->History());
        ESP_LOGI(kTag, "WKOUT_EXPORT: kind=%s err=%s path=%s", csv ? "csv" : "json",
                 ToString(res.error), res.outputPath.c_str());
        toast.Show(res.error == StorageError::Ok ? (csv ? "CSV exported" : "JSON exported")
                                                 : ToString(res.error),
                   res.error == StorageError::Ok ? ToastKind::Success : ToastKind::Error);
    };
    uiCtx.onExportWorkoutJson = [runWorkoutExport]() { runWorkoutExport(false); };
    uiCtx.onExportWorkoutCsv = [runWorkoutExport]() { runWorkoutExport(true); };
    uiCtx.onOpenWorkoutImport = [&openWorkoutRoute]() {
        openWorkoutRoute(WorkoutRoute::Transfer, false);
    };

    MusicAppModule musicModule(uiCtx, std::move(musicCbs));
    WorkoutAppModule workoutModule(uiCtx, std::move(workoutCbs), ctx->workoutService.get(),
                                   ctx->workoutTransfer.get());
    SettingsAppModule settingsModule(uiCtx);
    SystemSlotProviders systemProviders(wbTheme);
    registry.RegisterModule(&musicModule);
    registry.RegisterModule(&workoutModule);
    registry.RegisterModule(&settingsModule);
    for (IHomeSlotProvider* p : systemProviders.All()) {
        registry.RegisterSystemSlotProvider(p);
    }
    mediaRouter.RegisterDefault(musicModule.MediaSession());

    WorkbenchHomeCallbacks homeCbs{};
    homeCbs.onSelectApp = openAppById;
    homeCbs.onSelectEntry = [&](core::ShellEntry entry) {
        const char* id = (entry == core::ShellEntry::Music)
                             ? "music"
                             : ((entry == core::ShellEntry::Workout) ? "workout" : "settings");
        openAppById(id);
    };
#if PLAYER_BOARD_PROFILE_QEMU
    navigator.SetNavigationLogCallback(
        [](const std::string& msg) { ESP_LOGI(kTag, "NAV: %s", msg.c_str()); });
    navigator.SetEventLogCallback([](InputEvent ev) {
        ESP_LOGI(kTag, "EVT: %s", core::App::InputEventName(ev));
    });
#endif
    // Ordered 3-tier SystemBus dispatch: Safety -> Service -> UI (strictly on UiTask Core 1).
    struct BusCtx {
        FirmwareContext* fw = nullptr;
        core::App* app = nullptr;
        MusicViewState* musicState = nullptr;
        MusicPresenter* musicPresenter = nullptr;
        SettingsPresenter* settingsPresenter = nullptr;
        MediaSessionRouter* mediaRouter = nullptr;
        WorkbenchStatusBar* wbBar = nullptr;
        StatusBar* classicBar = nullptr;
        IStatusBar** activeBar = nullptr;
        WorkbenchVolumeHud* volHud = nullptr;
        bool pendingSdUnmount = false;
        bool pendingSdMount = false;
    } busCtx{ctx, &app, &musicState, &musicPresenter, &settingsPresenter, &mediaRouter, &wbBar,
             &classicBar, &activeBar, &volHud, false, false};

    auto safetyBusCb = [](const core::events::SystemEvent& ev, void* user) -> bool {
        auto* bc = static_cast<BusCtx*>(user);
        using core::events::SystemEventKind;
        if (ev.kind == SystemEventKind::SdRemoving) {
            // Phase 1: close open MP3/FatFs streams strictly BEFORE Unmount().
            bc->fw->playback->HandleStorageRemoved();
            bc->pendingSdUnmount = true;
            return false;
        }
        if (ev.kind == SystemEventKind::Input) {
            const InputEvent ie = ev.data.input.event;
            if (ie == InputEvent::PowerShort) {
                bc->fw->power.ToggleDisplay();
                const bool on = bc->fw->power.IsDisplayOn();
                bc->app->SetDisplayOn(on);
                bc->musicState->displayAwake = on;
                bc->wbBar->SetDisplayAwake(on);
                bc->fw->sysBus.SetDisplayAwake(on);
                ESP_LOGI(kTag, "PWR: Display=%s", on ? "ON" : "OFF");
                return true;
            }
            if (ie == InputEvent::PowerLong) {
                ESP_LOGI(kTag, "PWR: Shutdown requested");
                bc->fw->shutdownRequested.store(true, std::memory_order_release);
                return true;
            }
            if (!bc->fw->power.IsDisplayOn()) {
                ESP_LOGI(kTag, "PWR: Ignored %s during sleep", core::App::InputEventName(ie));
                return true;
            }
            bc->fw->power.NotifyUserActivity();
        }
        return false;
    };

    auto serviceBusCb = [](const core::events::SystemEvent& ev, void* user) -> bool {
        auto* bc = static_cast<BusCtx*>(user);
        using core::events::SystemEventKind;
        switch (ev.kind) {
            case SystemEventKind::SdInserted:
                if (!bc->fw->sdStorage.IsMounted()) {
                    bc->pendingSdMount = true;
                } else {
                    bc->musicPresenter->RescanLibrary();
                }
                return false;
            case SystemEventKind::SdRemoved:
                bc->musicPresenter->SyncFromPlayback();
                return false;
            case SystemEventKind::HeadphonesInserted:
                bc->fw->input.SetHeadphonesConnected(true);
                if (bc->fw->settingsManager->Get().music_autoplay_on_headphones) {
                    const auto st = bc->musicPresenter->PlaybackState();
                    if (st == core::PlaybackState::Paused) {
                        bc->musicPresenter->TogglePlayPause();
                    } else if (st == core::PlaybackState::Stopped &&
                               bc->musicPresenter->TotalTrackCount() > 0U) {
                        if (bc->musicState->isPagedLibrary) {
                            bc->musicPresenter->PlayPagedTrackAt(0U);
                        } else {
                            bc->musicPresenter->PlaySubset({0}, 0, /*shuffleNow=*/false);
                        }
                    }
                }
                return false;
            case SystemEventKind::HeadphonesRemoved:
                bc->fw->input.SetHeadphonesConnected(false);
                if (bc->fw->settingsManager->Get().music_pause_on_unplug &&
                    bc->musicPresenter->PlaybackState() == core::PlaybackState::Playing) {
                    bc->musicPresenter->TogglePlayPause();
                }
                return false;
            case SystemEventKind::ClockSynced: {
                const std::string clk = FormatClockText(bc->fw->settingsManager->Get());
                bc->wbBar->SetClockText(clk);
                bc->classicBar->SetClockText(clk);
#if PLAYER_BOARD_PROFILE_QEMU
                ESP_LOGI(kTag, "QEMU_CLOCK_TEXT: %s", clk.c_str());
#endif
                return false;
            }
            case SystemEventKind::Input: {
                const InputEvent ie = ev.data.input.event;
                if (ie == InputEvent::VolUp || ie == InputEvent::VolDown ||
                    ie == InputEvent::VolUpLong || ie == InputEvent::VolDownLong) {
                    const auto& cfg = bc->fw->settingsManager->Get();
                    const int step = std::max<int>(1, static_cast<int>(cfg.volume_step));
                    const int cap = std::clamp<int>(static_cast<int>(cfg.max_volume_cap), 10, 100);
                    const bool isLong =
                        (ie == InputEvent::VolUpLong || ie == InputEvent::VolDownLong);
                    const bool isUp = (ie == InputEvent::VolUp || ie == InputEvent::VolUpLong);
                    const int delta = (isUp ? 1 : -1) * step * (isLong ? 2 : 1);
                    const int cur = static_cast<int>(bc->app->State().volumePercent);
                    const int next = std::clamp<int>(cur + delta, 0, cap);
                    bc->app->SetVolume(static_cast<uint8_t>(next));
                    bc->settingsPresenter->OnExternalVolumeChanged(static_cast<uint8_t>(next));
                    bc->volHud->ShowVolume(static_cast<uint8_t>(next),
                                           bc->fw->input.IsHeadphonesConnected(), (next == cur),
                                           bc->app->State().displayProfile);
                    ESP_LOGI(kTag, "VOL: %d%%", next);
                    return true;
                }
                if (ie == InputEvent::PlayPause || ie == InputEvent::Next ||
                    ie == InputEvent::Prev || ie == InputEvent::NextLong ||
                    ie == InputEvent::PrevLong) {
#if PLAYER_BOARD_PROFILE_QEMU
                    ESP_LOGI(kTag, "EVT: %s", core::App::InputEventName(ie));
#endif
                    const int seekMs =
                        static_cast<int>(bc->fw->settingsManager->Get().music_seek_step_seconds) *
                        1000;
                    return bc->mediaRouter->Dispatch(ie, seekMs);
                }
                // Forward navigation events to Navigator's IInput ring.
                bc->fw->input.PushEvent(ie);
                return false;
            }
            default:
                return false;
        }
    };

    auto uiBusCb = [](const core::events::SystemEvent& ev, void* user) -> bool {
        auto* bc = static_cast<BusCtx*>(user);
        using core::events::SystemEventKind;
        IStatusBar* bar = *bc->activeBar;
        const auto& prof = bc->app->State().displayProfile;
#if PLAYER_BOARD_PROFILE_QEMU
        if (ev.kind != SystemEventKind::Input) {
            ESP_LOGI(kTag, "SYS_EVT: %s", core::events::ToString(ev.kind));
        }
#endif
        switch (ev.kind) {
            case SystemEventKind::SdInserted:
                if (bc->fw->sdStorage.IsMounted()) {
                    bar->SetSdMounted(true);
                    bc->volHud->ShowSdStatus("SD Card", "Mounted", 0x30D158U, true, prof);
                }
                break;
            case SystemEventKind::SdRemoved:
                bar->SetSdMounted(false);
                bc->volHud->ShowSdStatus("SD Card", "Removed", 0xFF453AU, false, prof);
                break;
            case SystemEventKind::HeadphonesInserted:
                bar->SetHeadphonesConnected(true);
                bc->volHud->ShowHeadphones(true, "Audio output switched", prof);
                break;
            case SystemEventKind::HeadphonesRemoved:
                bar->SetHeadphonesConnected(false);
                bc->volHud->ShowHeadphones(false, "Speaker active", prof);
                break;
            case SystemEventKind::ChargingStarted:
                bar->SetBatteryCharging(true);
                bc->volHud->ShowCharging(bc->fw->sysBus.State().batteryPercent,
                                         bc->fw->settingsManager->Get().battery_saver_enabled,
                                         prof);
                break;
            case SystemEventKind::ChargingStopped:
                bar->SetBatteryCharging(false);
                break;
            case SystemEventKind::BatteryChanged:
                bar->SetBatteryPercent(ev.data.battery.percent);
                break;
            case SystemEventKind::LowBattery:
                bar->SetBatteryPercent(ev.data.battery.percent);
                if (bc->fw->power.IsDisplayOn()) {
                    bc->volHud->ShowLowBattery(ev.data.battery.percent, prof);
                }
                break;
            default:
                break;
        }
        return false;
    };

    ctx->sysBus.Subscribe(core::events::EventPriority::Safety,
                          core::events::EventBit(core::events::SystemEventKind::SdRemoving) |
                              core::events::kEventMaskInput,
                          safetyBusCb, &busCtx);
    ctx->sysBus.Subscribe(core::events::EventPriority::Service,
                          core::events::kEventMaskSd | core::events::kEventMaskHeadphones |
                              core::events::kEventMaskClock | core::events::kEventMaskInput,
                          serviceBusCb, &busCtx);
    ctx->sysBus.Subscribe(core::events::EventPriority::Ui,
                          core::events::kEventMaskSd | core::events::kEventMaskHeadphones |
                              core::events::kEventMaskPower,
                          uiBusCb, &busCtx);

    navigator.SetInputInterceptCallback([](InputEvent) -> bool { return false; });
    homeCbs.onOpenNowPlaying = [&]() {
        navigator.QueuePush(UiScreenFactory::MakeNowPlaying(
            uiCtx, [&]() { navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx)); },
            [&navigator]() { navigator.QueuePop(); }));
    };
    homeCbs.onShuffleSongs = [&]() {
        musicPresenter.ShuffleAll();
        homeCbs.onOpenNowPlaying();
    };
    homeCbs.onGetSlotProviderId = [ctx](HomeSlotKey key) {
        return GetSlotProviderId(ctx->settingsManager->Get(), key);
    };
    homeCbs.onSaveSlotProviderId = [ctx](HomeSlotKey key, const std::string& id) {
        core::UserSettings next = ctx->settingsManager->Get();
        SetSlotProviderId(next, key, id);
        ctx->settingsManager->Update(next);
        ctx->settingsManager->Save();
    };
    auto makeHomeScreen = [&]() -> std::unique_ptr<IScreen> {
        if (useModern) {
            return std::make_unique<WorkbenchHomeScreen>(
                app, wbTheme, musicState, workoutState, settingsState, &musicPresenter, homeCbs,
                &registry);
        }
        auto classicHome = std::make_unique<HomeScreen>(app, classicTheme, musicState);
        classicHome->SetEntrySelectedCallback(homeCbs.onSelectEntry);
        return classicHome;
    };
    navigator.ResetToRoot(makeHomeScreen());

    uint64_t lastTickMs = ctx->clock.NowMs();
    uint64_t lastTelemetryMs = lastTickMs;
    uint64_t lastHeartbeatMs = lastTickMs;
    uint64_t idleOffAccumMs = 0ULL;
    uint64_t bootStartMs = lastTickMs;
#if PLAYER_BOARD_PROFILE_QEMU
    InitQemuHostBridge();
#endif
    ESP_LOGI(kTag, "UiTask loop started | FreeSRAM=%uB | MinSRAM=%uB",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));

    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        const uint64_t nowMs = ctx->clock.NowMs();
        const uint64_t dtMs = (nowMs >= lastTickMs) ? (nowMs - lastTickMs) : 0ULL;
        lastTickMs = nowMs;

#if PLAYER_BOARD_PROFILE_QEMU
        PollQemuConsoleKeys(*ctx);
        PollQemuHostBridge(*ctx);
#endif
        // Hardware-agnostic Layer 1 -> Layer 2 -> Layer 3 event pump.
        ctx->input.PollHardware(nowMs, ctx->hwTranslator, ctx->sysBus);
        {
            bool wantSdMounted = false;
            if (ctx->sdStorage.PollCardDetectDesired(wantSdMounted)) {
                core::events::RawHwEvent sdRaw{};
                sdRaw.source = core::events::RawHwSource::SdCardDetect;
                sdRaw.value = wantSdMounted ? 1 : 0;
                sdRaw.timestampMs = nowMs;
                ctx->hwTranslator.Ingest(sdRaw, ctx->sysBus);
                ctx->hwTranslator.Tick(nowMs, ctx->sysBus);
            }
        }
#if PLAYER_BOARD_PROFILE_QEMU
        if (ctx->toggleSdRequested.exchange(false, std::memory_order_acq_rel)) {
            const bool nextMounted = !ctx->sdStorage.IsMounted();
            core::events::RawHwEvent sdRaw{};
            sdRaw.source = core::events::RawHwSource::SdCardDetect;
            sdRaw.value = nextMounted ? 1 : 0;
            sdRaw.timestampMs = nowMs;
            ctx->hwTranslator.Ingest(sdRaw, ctx->sysBus);
            ctx->hwTranslator.Tick(nowMs, ctx->sysBus);
        }
        if (ctx->toggleHpRequested.exchange(false, std::memory_order_acq_rel)) {
            ctx->simHeadphones = !ctx->simHeadphones;
            core::events::RawHwEvent hpRaw{};
            hpRaw.source = core::events::RawHwSource::HeadphoneDetect;
            hpRaw.value = ctx->simHeadphones ? 1 : 0;
            hpRaw.timestampMs = nowMs;
            ctx->hwTranslator.Ingest(hpRaw, ctx->sysBus);
            ctx->hwTranslator.Tick(nowMs, ctx->sysBus);
        }
        if (ctx->toggleChargeRequested.exchange(false, std::memory_order_acq_rel)) {
            ctx->simCharging = !ctx->simCharging;
            ctx->power.SetExternalTelemetry(ctx->simBatteryPct, ctx->simCharging);
            core::events::RawHwEvent chgRaw{};
            chgRaw.source = core::events::RawHwSource::ChargeDetect;
            chgRaw.value = ctx->simCharging ? 1 : 0;
            chgRaw.timestampMs = nowMs;
            ctx->hwTranslator.Ingest(chgRaw, ctx->sysBus);
            ctx->hwTranslator.Tick(nowMs, ctx->sysBus);
        }
        if (ctx->cycleBatteryRequested.exchange(false, std::memory_order_acq_rel)) {
            static constexpr uint8_t kLevels[] = {100U, 50U, 15U, 5U, 84U};
            uint8_t nextPct = 84U;
            for (std::size_t i = 0U; i < 5U; ++i) {
                if (ctx->simBatteryPct == kLevels[i]) {
                    nextPct = kLevels[(i + 1U) % 5U];
                    break;
                }
            }
            ctx->simBatteryPct = nextPct;
            ctx->power.SetExternalTelemetry(ctx->simBatteryPct, ctx->simCharging);
            core::events::RawHwEvent batRaw{};
            batRaw.source = core::events::RawHwSource::BatteryPercent;
            batRaw.value = static_cast<int32_t>(ctx->simBatteryPct);
            batRaw.timestampMs = nowMs;
            ctx->hwTranslator.Ingest(batRaw, ctx->sysBus);
            ctx->hwTranslator.Tick(nowMs, ctx->sysBus);
        }
#endif
        ctx->sysBus.DispatchPending();
        if (busCtx.pendingSdUnmount) {
            busCtx.pendingSdUnmount = false;
            ctx->sdStorage.Unmount();
            ctx->sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
                core::events::SystemEventKind::SdRemoved, core::events::EventSeverity::Info,
                nowMs));
            ESP_LOGI(kTag, "SD_STATE: mounted=0");
        }
        if (busCtx.pendingSdMount) {
            busCtx.pendingSdMount = false;
            const bool mounted = ctx->sdStorage.TryMount();
            if (mounted) {
                ctx->sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
                    core::events::SystemEventKind::SdInserted, core::events::EventSeverity::Info,
                    nowMs));
            } else {
                volHud.ShowSdStatus("SD Card", "Not found", 0xFF9F0AU, false,
                                    app.State().displayProfile);
            }
            ESP_LOGI(kTag, "SD_STATE: mounted=%d tracks=%u", mounted ? 1 : 0,
                     static_cast<unsigned>(musicPresenter.TotalTrackCount()));
        }
        if (ctx->rebuildCacheRequested.exchange(false, std::memory_order_acq_rel)) {
            ctx->playback->Stop();
            const auto st = musicPresenter.RescanLibrary();
            toast.Show(st == core::LibraryStatus::Ok ? "Cache rebuilt" : "Cache rebuild failed",
                       st == core::LibraryStatus::Ok ? ToastKind::Success : ToastKind::Error);
        }
        ctx->workoutService->Tick(dtMs);
        ctx->power.Tick();
        const bool dispOnNow = ctx->power.IsDisplayOn();
        app.SetDisplayOn(dispOnNow);
        musicState.displayAwake = dispOnNow;
        wbBar.SetDisplayAwake(dispOnNow);
        ctx->sysBus.SetDisplayAwake(dispOnNow);
        BootDiagnostics::MarkHealthyIfReady(nowMs - bootStartMs);
        if (ctx->shutdownRequested.load(std::memory_order_acquire)) {
            break;
        }

        const auto& cfg = ctx->settingsManager->Get();
        const bool batterySaverLow = cfg.battery_saver_enabled && !ctx->power.Status().isCharging &&
                                     ctx->power.Status().batteryPercent < 20U;
        musicState.animatedArtworkEnabled =
            cfg.animated_artwork_enabled && !batterySaverLow && hasPsram &&
            !ctx->bootDiag.safeModeRecommended;
        if (cfg.auto_power_off_min > 0U && !ctx->power.IsDisplayOn() &&
            !ctx->workoutService->HasActiveSession() &&
            musicPresenter.PlaybackState() != core::PlaybackState::Playing) {
            idleOffAccumMs += dtMs;
            if (idleOffAccumMs >= static_cast<uint64_t>(cfg.auto_power_off_min) * 60000ULL) {
                ctx->shutdownRequested.store(true, std::memory_order_release);
                break;
            }
        } else {
            idleOffAccumMs = 0ULL;
        }

        if (styleSwitchPending) {
            styleSwitchPending = false;
            const auto& scfg = ctx->settingsManager->Get();
            useModern = (requestedUiStyle == core::UiStyle::Modern) &&
                        !ctx->bootDiag.safeModeRecommended;
            uiCtx.style = useModern ? core::UiStyle::Modern : core::UiStyle::Classic;
            wbTheme.SetAccent(scfg.accent);
            wbTheme.SetSurfaceStyle(ctx->bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                                      : scfg.surface_style);
            wbTheme.SetColorMode(scfg.color_mode);
            wbTheme.SetLargeText(scfg.large_text);
            wbTheme.SetStatusBarStyle(scfg.status_bar_style);
            classicTheme.SetColorMode(useModern ? scfg.color_mode : core::ColorMode::Dark);
            classicTheme.SetLargeText(scfg.large_text);
            wbBar.SetAppearance(scfg.status_bar_style, scfg.status_bar_tint);
            wbBar.RefreshThemeColors();
            classicBar.SetVisible(!useModern);
            wbBar.SetVisible(useModern);
            activeBar = useModern ? static_cast<IStatusBar*>(&wbBar)
                                  : static_cast<IStatusBar*>(&classicBar);
            navigator.SetStatusBar(*activeBar);
            const std::string clk = FormatClockText(scfg);
            const auto& st = ctx->sysBus.State();
            activeBar->SetClockText(clk);
            activeBar->SetSdMounted(st.sdMounted);
            activeBar->SetHeadphonesConnected(st.headphonesConnected);
            activeBar->SetBatteryCharging(st.charging);
            activeBar->SetBatteryPercent(st.batteryPercent);
            activeBar->SetPlaying(musicState.isPlaying);
            activeBar->SetVolumePercent(app.State().volumePercent);
            activeBar->SetRestTimerText(ctx->workoutService->RestTimerBarText(),
                                        ctx->workoutService->IsRestPaused());
            motion::SetEnabled(useModern && !scfg.reduce_motion);
            navigator.SetAnimationsEnabled(useModern && !scfg.reduce_motion);
            navigator.ResetToRoot(makeHomeScreen());
            ESP_LOGI(kTag, "UI_STYLE: %s", core::ToString(uiCtx.style));
        }

        const uint32_t nextWaitMs = ctx->display.RenderTickMs();
        navigator.FlushPending();
        musicPresenter.SyncFromPlayback();
        activeBar->SetSdMounted(musicState.sdAvailable);
        activeBar->SetPlaying(musicState.isPlaying);
        activeBar->SetVolumePercent(app.State().volumePercent);
        activeBar->SetRestTimerText(ctx->workoutService->RestTimerBarText(),
                                    ctx->workoutService->IsRestPaused());
        navigator.SyncActive();

#if PLAYER_BOARD_PROFILE_QEMU
        {
            static core::PlaybackState s_lastPb = core::PlaybackState::Stopped;
            static std::string s_lastTrack;
            static std::string s_lastStatusMsg;
            static int s_lastWkActive = -1;
            static int s_lastWkSaveErr = -1;
            static std::size_t s_lastWkHist = 999999U;
            const auto pbSt = musicPresenter.PlaybackState();
            const std::string curTitle =
                musicState.hasActiveTrack ? musicState.activeTrack.title : std::string{};
            if (pbSt != s_lastPb || curTitle != s_lastTrack) {
                s_lastPb = pbSt;
                s_lastTrack = curTitle;
                ESP_LOGI(kTag, "MEDIA: state=%s track=%s vol=%u", core::ToString(pbSt),
                         s_lastTrack.c_str(), static_cast<unsigned>(app.State().volumePercent));
            }
            if (musicState.statusMessage != s_lastStatusMsg) {
                s_lastStatusMsg = musicState.statusMessage;
                if (!s_lastStatusMsg.empty()) {
                    ESP_LOGI(kTag, "MEDIA_ERR: %s (FreeSRAM=%uB Largest=%uB)",
                             s_lastStatusMsg.c_str(),
                             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                             static_cast<unsigned>(
                                 heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
                }
            }
            const int wkActive = ctx->workoutService->HasActiveSession() ? 1 : 0;
            const int wkSaveErr = ctx->workoutService->SaveFailed() ? 1 : 0;
            const std::size_t wkHist = ctx->workoutService->History().size();
            if (wkActive != s_lastWkActive || wkSaveErr != s_lastWkSaveErr ||
                wkHist != s_lastWkHist) {
                s_lastWkActive = wkActive;
                s_lastWkSaveErr = wkSaveErr;
                s_lastWkHist = wkHist;
                ESP_LOGI(kTag, "WKOUT_STATE: active=%d unsaved=%d saveErr=%d history=%u",
                         wkActive, ctx->workoutService->HasUnsavedChanges() ? 1 : 0, wkSaveErr,
                         static_cast<unsigned>(wkHist));
            }
        }
#endif

        if (!ctx->shutdownRequested.load(std::memory_order_acquire) &&
            (nowMs - lastTelemetryMs) >= 1000ULL) {
            lastTelemetryMs = nowMs;
            const std::string clk = FormatClockText(cfg);
            wbBar.SetClockText(clk);
            classicBar.SetClockText(clk);
            settingsPresenter.RefreshLiveTelemetry();
        }
        if (!ctx->shutdownRequested.load(std::memory_order_acquire) &&
            (nowMs - lastHeartbeatMs) >= 10000ULL) {
            lastHeartbeatMs = nowMs;
            const SystemStats s = ctx->sysStats.Sample();
            ESP_LOGI(kTag,
                     "HB | Reset=%s | SRAM=%u/%uKB | PSRAM=%u/%uKB | CPU=%u%% | Underruns=%u | "
                     "StackFree UI=%uB Aud=%uB IO=%uB | U0=%u",
                     s.resetReason,
                     static_cast<unsigned>(s.internalRamUsedBytes / 1024U),
                     static_cast<unsigned>(s.internalRamTotalBytes / 1024U),
                     static_cast<unsigned>(s.psramUsedBytes / 1024U),
                     static_cast<unsigned>(s.psramTotalBytes / 1024U),
                     static_cast<unsigned>(s.cpuUsagePercent),
                     static_cast<unsigned>(s.audioUnderruns),
                     static_cast<unsigned>(s.uiTaskStackFreeBytes),
                     static_cast<unsigned>(s.audioTaskStackFreeBytes),
                     static_cast<unsigned>(s.ioTaskStackFreeBytes),
                     static_cast<unsigned>(REG_READ(UART_STATUS_REG(0)) & UART_RXFIFO_CNT_M));
        }

        esp_task_wdt_reset();
        ctx->clock.SleepMs(std::clamp<uint32_t>(nextWaitMs, 1U, 16U));
    }
    settingsPresenter.SetObserver(nullptr);
    }

    // Wait for Core-0 audio/IO tasks to finish cleanly (feeding TWDT) before flushing storage
    // so we never race an active SD export or cut power mid-write.
    ctx->shutdownRequested.store(true, std::memory_order_release);
    bool core0Clean = false;
    for (int i = 0; i < 400; ++i) {  // Up to 10s for blocking SD export / I2S teardown.
        if (ctx->audioTaskExited.load(std::memory_order_acquire) &&
            ctx->ioTaskExited.load(std::memory_order_acquire)) {
            core0Clean = true;
            break;
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    if (!core0Clean) {
        ESP_LOGW(kTag, "Core-0 tasks did not exit within 10s; forcing audio power-down");
        ctx->audioOutput.PowerDownForSleep();
    }

    // Orderly flush before entering Deep Sleep.
    ctx->workoutService->FlushCheckpoint();
    ctx->settingsManager->Save();
    if (ctx->fileSink) {
        ctx->fileSink->Flush();
    }
    ctx->sysStats.ClearUiTaskHandle();
    ctx->power.EnterDeepSleepNow();
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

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
