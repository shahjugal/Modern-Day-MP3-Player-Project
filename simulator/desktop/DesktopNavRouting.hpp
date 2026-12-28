#pragma once

#include <memory>
#include <string>

#include "DesktopShellHelpers.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/settings/SettingsManager.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "music/MusicMenuScreen.hpp"
#include "music/MusicViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutHomeScreen.hpp"
#include "workout/WorkoutViewState.hpp"

namespace player::desktop {

void QueueNowPlaying(presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx);
void QueuePlaylistPicker(presentation::Navigator& navigator,
                         presentation::UiFactoryContext& uiCtx);
void QueueLibraryScreen(presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx,
                        presentation::MusicCategory category, const std::string& filter);
void HandleMusicMenuAction(presentation::MusicMenuAction action,
                           presentation::Navigator& navigator,
                           presentation::UiFactoryContext& uiCtx);
void HandleWorkoutMenuAction(presentation::WorkoutMenuAction action,
                             presentation::Navigator& navigator, presentation::Theme& theme,
                             presentation::WorkoutViewState& workoutState);
const char* ShellEntryToAppId(core::ShellEntry entry);
void QueueAppById(const char* appId, const presentation::AppRegistry& registry,
                  presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx);
void QueueHomeEntry(core::ShellEntry entry, const presentation::AppRegistry& registry,
                    presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx);
std::unique_ptr<presentation::IScreen> MakeHomeRootScreen(
    presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx,
    const presentation::AppRegistry& appRegistry, core::SettingsManager& settingsManager,
    core::LogCapture& logCapture, const SimDeviceState& simDevice,
    const HomeTelemetryCache& telemetryCache);
void QueueWorkoutRoute(presentation::WorkoutRoute route, bool pickForActive,
                       presentation::Navigator& navigator, presentation::UiFactoryContext& uiCtx,
                       core::WorkoutService& workoutService,
                       core::WorkoutTransferService& workoutTransfer,
                       const presentation::AppRegistry& appRegistry);

}  // namespace player::desktop
