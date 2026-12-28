#include "DesktopNavRouting.hpp"

#include "shell/AppContracts.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workout/WorkoutExportScreen.hpp"
#include "workout/WorkoutHistoryScreen.hpp"
#include "workout/WorkoutSessionScreen.hpp"

namespace player::desktop {
using namespace player::presentation;

void QueueNowPlaying(Navigator& navigator, UiFactoryContext& uiCtx) {
    auto openQueue = [&navigator, &uiCtx]() {
        navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx));
    };
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakeNowPlaying(uiCtx, openQueue, onBack));
}

void QueuePlaylistPicker(Navigator& navigator, UiFactoryContext& uiCtx) {
    auto onSaved = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakePlaylistPicker(uiCtx, onSaved));
}

void QueueLibraryScreen(Navigator& navigator, UiFactoryContext& uiCtx, MusicCategory category,
                        const std::string& filter = {}) {
    auto openNowPlaying = [&navigator, &uiCtx]() { QueueNowPlaying(navigator, uiCtx); };
    auto openSubList = [&navigator, &uiCtx, category](const std::string& subFilter) {
        QueueLibraryScreen(navigator, uiCtx, category, subFilter);
    };
    auto openNewPlaylist = [&navigator, &uiCtx]() { QueuePlaylistPicker(navigator, uiCtx); };
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakeMusicLibrary(uiCtx, category, filter, openNowPlaying,
                                                          openSubList, openNewPlaylist, onBack));
}

void HandleMusicMenuAction(MusicMenuAction action, Navigator& navigator, UiFactoryContext& uiCtx) {
    switch (action) {
        case MusicMenuAction::NowPlaying:
            QueueNowPlaying(navigator, uiCtx);
            return;
        case MusicMenuAction::Albums:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Albums);
            return;
        case MusicMenuAction::Artists:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Artists);
            return;
        case MusicMenuAction::Genres:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Genres);
            return;
        case MusicMenuAction::AllSongs:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::AllSongs);
            return;
        case MusicMenuAction::RecentlyPlayed:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::RecentlyPlayed);
            return;
        case MusicMenuAction::Playlists:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Playlists);
            return;
        case MusicMenuAction::ShuffleAll:
            uiCtx.musicPresenter.ShuffleAll();
            QueueNowPlaying(navigator, uiCtx);
            return;
        case MusicMenuAction::RescanLibrary:
            if (uiCtx.onRebuildCache) {
                uiCtx.onRebuildCache();
            }
            return;
    }
}

void HandleWorkoutMenuAction(WorkoutMenuAction action, Navigator& navigator, Theme& theme,
                             WorkoutViewState& workoutState) {
    if (action == WorkoutMenuAction::StartOrResume) {
        auto onFinished = [&navigator]() { navigator.QueuePop(); };
        navigator.QueuePush(
            std::make_unique<WorkoutSessionScreen>(theme, workoutState, onFinished));
        return;
    }
    if (action == WorkoutMenuAction::History) {
        navigator.QueuePush(std::make_unique<WorkoutHistoryScreen>(theme, workoutState));
        return;
    }
    navigator.QueuePush(std::make_unique<WorkoutExportScreen>(theme, workoutState));
}


const char* ShellEntryToAppId(player::core::ShellEntry entry) {
    switch (entry) {
        case player::core::ShellEntry::Music:
            return "music";
        case player::core::ShellEntry::Workout:
            return "workout";
        case player::core::ShellEntry::Settings:
            return "settings";
    }
    return "music";
}

void QueueAppById(const char* appId, const AppRegistry& registry, Navigator& navigator,
                  UiFactoryContext& uiCtx) {
    IAppModule* mod = registry.FindModuleById(appId);
    if (mod == nullptr) {
        return;
    }
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    if (auto screen = mod->MakeRootScreen(uiCtx.style, onBack)) {
        navigator.QueuePush(std::move(screen));
    }
}

void QueueHomeEntry(player::core::ShellEntry entry, const AppRegistry& registry,
                    Navigator& navigator, UiFactoryContext& uiCtx) {
    QueueAppById(ShellEntryToAppId(entry), registry, navigator, uiCtx);
}

std::unique_ptr<IScreen> MakeHomeRootScreen(
    Navigator& navigator, UiFactoryContext& uiCtx, const AppRegistry& appRegistry,
    player::core::SettingsManager& settingsManager, player::core::LogCapture& logCapture,
    const SimDeviceState& simDevice, const HomeTelemetryCache& telemetryCache) {
    auto onSelect = [&navigator, &uiCtx, &appRegistry](player::core::ShellEntry e) {
        LogInfo("Shell.Select", std::string("Selected: ") + player::core::App::ShellEntryName(e));
        QueueHomeEntry(e, appRegistry, navigator, uiCtx);
    };
    auto onOpenNowPlaying = [&navigator, &uiCtx]() { QueueNowPlaying(navigator, uiCtx); };
    auto onShuffleSongs = [&navigator, &uiCtx]() {
        uiCtx.musicPresenter.ShuffleAll();
        QueueNowPlaying(navigator, uiCtx);
    };
    if (uiCtx.style != player::core::UiStyle::Modern) {
        return UiScreenFactory::MakeHome(uiCtx, onSelect, onOpenNowPlaying, onShuffleSongs);
    }
    WorkbenchHomeCallbacks cbs{};
    cbs.onSelectEntry = onSelect;
    cbs.onOpenNowPlaying = onOpenNowPlaying;
    cbs.onShuffleSongs = onShuffleSongs;
    cbs.onLoadCustomWallpaper = uiCtx.onLoadCustomWallpaper;
    cbs.onSelectApp = [&navigator, &uiCtx, &appRegistry](const char* appId) {
        LogInfo("Shell.Select", std::string("Selected: ") + (appId != nullptr ? appId : ""));
        QueueAppById(appId, appRegistry, navigator, uiCtx);
    };
    cbs.onCaptureLaunchOrigin = [&navigator](const LaunchRect& rect) {
        navigator.SetNextLaunchOrigin(rect);
    };
    cbs.onGetSlotProviderId = [&settingsManager](HomeSlotKey key) {
        return GetConfiguredSlotId(settingsManager.Get(), key);
    };
    cbs.onSaveSlotProviderId = [&settingsManager, &logCapture](HomeSlotKey key,
                                                               const std::string& providerId) {
        player::core::UserSettings next = settingsManager.Get();
        SetConfiguredSlotId(next, key, providerId);
        settingsManager.Update(next);
        const player::platform::StorageError err = settingsManager.Save();
        if (err != player::platform::StorageError::Ok) {
            logCapture.Error("Settings.Save",
                             std::string("Failed saving Home slot: ") +
                                 std::to_string(static_cast<int>(err)));
        }
    };
    cbs.onReadTelemetry = [&telemetryCache, &simDevice, &uiCtx]() {
        HomeTelemetrySnapshot snap{};
        snap.sdAvailable = uiCtx.musicState.sdAvailable;
        snap.batteryPercent = simDevice.batteryPercent;
        snap.batteryCharging = simDevice.batteryCharging;
        snap.clockText = telemetryCache.clockText;
        snap.dateText = telemetryCache.dateText;
        snap.internalUsedKb = telemetryCache.internalUsedKb;
        snap.internalTotalKb = telemetryCache.internalTotalKb;
        snap.sdUsedKb = telemetryCache.sdUsedKb;
        snap.sdTotalKb = telemetryCache.sdTotalKb;
        return snap;
    };
    return std::make_unique<WorkbenchHomeScreen>(uiCtx.app, uiCtx.wbTheme, uiCtx.musicState,
                                                 uiCtx.workoutState, uiCtx.settingsState,
                                                 &uiCtx.musicPresenter, std::move(cbs),
                                                 &appRegistry);
}


void QueueWorkoutRoute(WorkoutRoute route, bool pickForActive, Navigator& navigator,
                       UiFactoryContext& uiCtx, player::core::WorkoutService& workoutService,
                       player::core::WorkoutTransferService& workoutTransfer,
                       const AppRegistry& appRegistry) {
    auto makeCbs = [&navigator, &uiCtx, &workoutService, &workoutTransfer, &appRegistry](
                       bool activeOrigin) {
        WorkoutScreenCallbacks cbs{};
        cbs.onBack = [&navigator]() { navigator.QueuePop(); };
        cbs.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer, &appRegistry,
                          activeOrigin](WorkoutRoute next) {
            QueueWorkoutRoute(next, activeOrigin && next == WorkoutRoute::Exercises, navigator,
                              uiCtx, workoutService, workoutTransfer, appRegistry);
        };
        cbs.onReplaceWith = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](WorkoutRoute next) {
            if (next == WorkoutRoute::Active) {
                WorkoutScreenCallbacks ac{};
                ac.onBack = [&navigator]() { navigator.QueuePop(); };
                ac.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                                 &appRegistry](WorkoutRoute r) {
                    QueueWorkoutRoute(r, r == WorkoutRoute::Exercises, navigator, uiCtx,
                                      workoutService, workoutTransfer, appRegistry);
                };
                navigator.QueueReplaceTop(
                    MakeWorkbenchWorkoutActiveScreen(uiCtx, workoutService, std::move(ac)));
                return;
            }
            QueueWorkoutRoute(next, false, navigator, uiCtx, workoutService, workoutTransfer,
                              appRegistry);
        };
        cbs.onEditRoutine = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](const player::core::Routine& draft) {
            WorkoutScreenCallbacks ec{};
            ec.onBack = [&navigator]() { navigator.QueuePop(); };
            ec.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](WorkoutRoute next) {
                QueueWorkoutRoute(next, false, navigator, uiCtx, workoutService, workoutTransfer,
                                  appRegistry);
            };
            navigator.QueuePush(MakeWorkbenchWorkoutCreateRoutineScreen(uiCtx, workoutService,
                                                                          std::move(ec), &draft));
        };
        return cbs;
    };
    switch (route) {
        case WorkoutRoute::Hub:
            QueueAppById("workout", appRegistry, navigator, uiCtx);
            return;
        case WorkoutRoute::Active:
            navigator.QueuePush(
                MakeWorkbenchWorkoutActiveScreen(uiCtx, workoutService, makeCbs(true)));
            return;
        case WorkoutRoute::CreateRoutine:
            navigator.QueuePush(
                MakeWorkbenchWorkoutCreateRoutineScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Routines:
            navigator.QueuePush(
                MakeWorkbenchWorkoutRoutinesScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Exercises:
            navigator.QueuePush(MakeWorkbenchWorkoutExercisesScreen(uiCtx, workoutService,
                                                                    pickForActive, makeCbs(false)));
            return;
        case WorkoutRoute::History:
            navigator.QueuePush(
                MakeWorkbenchWorkoutHistoryScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Transfer:
            navigator.QueuePush(MakeWorkbenchWorkoutTransferScreen(uiCtx, workoutService,
                                                                   workoutTransfer, makeCbs(false)));
            return;
    }
}

}  // namespace player::desktop
