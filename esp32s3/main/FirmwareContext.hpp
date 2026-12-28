#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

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
#include "board_config.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace player::firmware {

enum class IoCmd : uint8_t {
    ExportLogs,
};

core::LogTimestamp MakeLogTimestamp();

struct FirmwareContext {
    platform::Esp32Clock clock;
    platform::Esp32Display display{platform::board::kDisplayWidth, platform::board::kDisplayHeight};
    platform::Esp32Input input;
    platform::Esp32PowerManager power{clock, display};
    platform::Esp32InternalStorage internalStorage{platform::board::kInternalMountPoint,
                                                   platform::board::kInternalPartitionLabel};
    platform::Esp32RemovableStorage sdStorage{platform::board::kSdMountPoint};
    // QEMU esp32s3 has no emulated Octal PSRAM (~336 KB SRAM total); use a compact audio ring.
    platform::Esp32I2sAudio audioOutput{PLAYER_BOARD_PROFILE_QEMU
                                            ? 4096U
                                            : platform::Esp32I2sAudio::kDefaultRingSamples};
    platform::Esp32SystemStats sysStats;

    core::LogCapture logCapture{&MakeLogTimestamp};
    std::unique_ptr<core::RotatingFileLogSink> fileSink;
    std::unique_ptr<core::SettingsManager> settingsManager;
    std::unique_ptr<core::MusicLibraryService> musicLibrary;
    core::MultiCodecDecoder decoder;
    std::unique_ptr<core::PlaybackService> playback;
    std::unique_ptr<core::WorkoutStore> workoutStore;
    std::unique_ptr<core::WorkoutTransferService> workoutTransfer;
    std::unique_ptr<core::WorkoutService> workoutService;

    platform::BootDiagReport bootDiag{};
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

}  // namespace player::firmware
