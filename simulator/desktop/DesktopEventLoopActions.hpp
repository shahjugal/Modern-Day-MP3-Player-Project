#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "DesktopEventLoop.hpp"
#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"
#include "shell/ShellHostController.hpp"

namespace player::desktop {

struct DesktopBusCtx {
    bool pendingUnmount = false;
    bool pendingMount = false;
};

struct LoopContext {
    platform::WindowsClock& clock;
    platform::WindowsDisplay& display;
    platform::WindowsInput& input;
    platform::WindowsPowerManager& power;
    platform::WindowsInternalStorage& internalStorage;
    platform::WindowsRemovableStorage& sdStorage;
    core::MusicLibraryService& musicLibrary;
    core::PlaybackService& playback;
    core::WorkoutService& workoutService;
    core::WorkoutTransferService& workoutTransfer;
    presentation::WorkbenchLoadingOverlay& loadingOverlay;
    core::SettingsManager& settingsManager;
    core::LogCapture& logCapture;
    core::RotatingFileLogSink& fileSink;
    core::App& app;
    presentation::StatusBar& classicBar;
    presentation::WorkbenchStatusBar& wbBar;
    presentation::IUiFeedback& wbFeedback;
    presentation::IUiFeedback& nullFeedback;
    presentation::Navigator& navigator;
    LiveStates& states;
    SimDeviceState& simDevice;
    presentation::UiFactoryContext& uiCtx;
    PendingUiTasks& pending;
    const presentation::AppRegistry& appRegistry;
    presentation::IAppHost& appHost;
    presentation::MediaSessionRouter& mediaRouter;
    std::function<void()> onOpenNowPlaying;
    std::function<void()> onShuffleSongs;
    std::function<void(uint8_t)> onExternalVolumeChanged;
    HomeTelemetryCache& telemetryCache;
    core::events::HardwareEventTranslator& hwTranslator;
    core::events::SystemBus& sysBus;
    DesktopBusCtx& busCtx;

    presentation::IStatusBar* activeBar = nullptr;
    presentation::IUiFeedback* activeFeedback = nullptr;
    uint64_t sleepTimerAccumMs = 0U;
    uint64_t idleOffAccumMs = 0U;
    bool wasDisplayOn = true;
    uint64_t lastClockPollMs = 0U;
    uint64_t lastBatteryPollMs = 0U;
    std::string lastClockText;
    std::string lastTitle;
};

void ProcessStorageFaultToggle(LoopContext& ctx, platform::StorageFaultToggle fault);
void ProcessDeviceStateToggle(LoopContext& ctx, platform::DeviceStateToggle toggle);
void TickPowerTimers(LoopContext& ctx, uint64_t dtMs);
void ProcessPendingMaintenanceAndExports(LoopContext& ctx);
void ApplyDesktopStyleSwitch(LoopContext& ctx);
void ApplyDisplayResizeIfRequested(LoopContext& ctx, bool isPoweredOff);
presentation::ShellHostBindings BuildDesktopHostBindings(LoopContext& ctx);

}  // namespace player::desktop
