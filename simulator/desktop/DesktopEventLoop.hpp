#pragma once

#include <functional>

#include "DesktopInputPolicy.hpp"
#include "DesktopShellHelpers.hpp"
#include "WindowsClock.hpp"
#include "WindowsDisplay.hpp"
#include "WindowsInput.hpp"
#include "WindowsInternalStorage.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "common/components/StatusBar.hpp"
#include "common/navigation/Navigator.hpp"
#include "core/App.hpp"
#include "settings/SettingsPresenter.hpp"
#include "shell/AppHost.hpp"
#include "shell/AppRegistry.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchUiFeedback.hpp"

namespace player::desktop {

void RunEventLoop(platform::WindowsClock& clock, platform::WindowsDisplay& display,
                  platform::WindowsInput& input, platform::WindowsPowerManager& power,
                  platform::WindowsInternalStorage& internalStorage,
                  platform::WindowsRemovableStorage& sdStorage,
                  core::MusicLibraryService& musicLibrary, core::PlaybackService& playback,
                  core::WorkoutService& workoutService,
                  core::WorkoutTransferService& workoutTransfer,
                  presentation::WorkbenchLoadingOverlay& loadingOverlay,
                  core::SettingsManager& settingsManager,
                  presentation::SettingsPresenter& settingsPresenter, core::LogCapture& logCapture,
                  core::RotatingFileLogSink& fileSink, core::App& app,
                  presentation::StatusBar& classicBar, presentation::WorkbenchStatusBar& wbBar,
                  presentation::IUiFeedback& wbFeedback, presentation::IUiFeedback& nullFeedback,
                  presentation::Navigator& navigator, LiveStates& states,
                  SimDeviceState& simDevice, presentation::UiFactoryContext& uiCtx,
                  PendingUiTasks& pending, const presentation::AppRegistry& appRegistry,
                  presentation::IAppHost& appHost, presentation::MediaSessionRouter& mediaRouter,
                  std::function<void()> onOpenNowPlaying,
                  std::function<void()> onShuffleSongs,
                  std::function<void(uint8_t)> onExternalVolumeChanged,
                  HomeTelemetryCache& telemetryCache);

}  // namespace player::desktop
