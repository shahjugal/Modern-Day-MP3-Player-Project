#pragma once

#include <memory>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "domain/settings/UserSettings.hpp"
#include "music/MusicLibraryScreen.hpp"
#include "music/MusicMenuScreen.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "music/NowPlayingScreen.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workout/WorkoutViewState.hpp"

namespace player::presentation {

class WorkbenchLoadingOverlay;

// Scoped context views so callers/factories can consume only the slice they need.
struct ShellUiContext {
    core::UiStyle style = core::UiStyle::Classic;
    core::App& app;
    Theme& classicTheme;
    WorkbenchTheme& wbTheme;
    WorkbenchToast& toast;
    WorkbenchLoadingOverlay* loadingOverlay = nullptr;
    std::function<int16_t()> getLocalTzOffsetMin{};
};

struct MusicUiDeps {
    MusicViewState& musicState;
    MusicPresenter& musicPresenter;
    std::function<void()> onRebuildCache{};
};

struct WorkoutUiDeps {
    WorkoutViewState& workoutState;
    std::function<void()> onExportWorkoutJson{};
    std::function<void()> onExportWorkoutCsv{};
    std::function<void()> onOpenWorkoutImport{};
};

struct SettingsUiDeps {
    SettingsViewState& settingsState;
    SettingsPresenter& settingsPresenter;
    std::function<void()> onRebuildCache{};
    std::function<void()> onExportLogs{};
    std::function<void()> onClearCache{};
    std::function<void()> onClearLogs{};
};

struct UiFactoryContext {
    core::UiStyle style = core::UiStyle::Classic;
    core::App& app;
    Theme& classicTheme;
    WorkbenchTheme& wbTheme;
    WorkbenchToast& toast;
    MusicViewState& musicState;
    WorkoutViewState& workoutState;
    SettingsViewState& settingsState;
    MusicPresenter& musicPresenter;
    SettingsPresenter& settingsPresenter;
    std::function<void()> onRebuildCache{};
    std::function<void()> onExportLogs{};
    std::function<void()> onClearCache{};
    std::function<void()> onClearLogs{};
    std::function<bool(std::vector<uint8_t>&)> onLoadCustomWallpaper{};
    WorkbenchLoadingOverlay* loadingOverlay = nullptr;
    // Trailing defaults keep existing positional aggregate initializers compiling cleanly.
    std::function<void()> onExportWorkoutJson{};
    std::function<void()> onExportWorkoutCsv{};
    std::function<void()> onOpenWorkoutImport{};
    std::function<int16_t()> getLocalTzOffsetMin{};

    ShellUiContext AsShell() const {
        return ShellUiContext{style, app, classicTheme, wbTheme, toast, loadingOverlay,
                              getLocalTzOffsetMin};
    }
    MusicUiDeps AsMusic() const { return MusicUiDeps{musicState, musicPresenter, onRebuildCache}; }
    WorkoutUiDeps AsWorkout() const {
        return WorkoutUiDeps{workoutState, onExportWorkoutJson, onExportWorkoutCsv,
                             onOpenWorkoutImport};
    }
    SettingsUiDeps AsSettings() const {
        return SettingsUiDeps{settingsState, settingsPresenter, onRebuildCache, onExportLogs,
                              onClearCache, onClearLogs};
    }
};

// Central factory dispatching between Classic (Phase 1-4 UI) and Modern (Workbench mockup UI).
// Workout routes via WorkoutAppModule (Modern WorkbenchWorkout* vs Classic fallback).
class UiScreenFactory {
public:
    static std::unique_ptr<IScreen> MakeHome(
        UiFactoryContext& ctx, std::function<void(core::ShellEntry)> onSelect,
        std::function<void()> onOpenNowPlaying = {},
        std::function<void()> onShuffleSongs = {});
    static std::unique_ptr<IScreen> MakeMusicMenu(
        UiFactoryContext& ctx, std::function<void(MusicMenuAction)> onAction,
        std::function<void()> onBack = {});
    static std::unique_ptr<IScreen> MakeMusicLibrary(
        UiFactoryContext& ctx, MusicCategory category, const std::string& filter,
        MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying,
        MusicLibraryScreen::OpenSubListCallback onOpenSubList,
        MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist,
        std::function<void()> onBack = {});
    static std::unique_ptr<IScreen> MakeNowPlaying(
        UiFactoryContext& ctx, NowPlayingScreen::OpenQueueCallback onOpenQueue,
        std::function<void()> onBack = {});
    static std::unique_ptr<IScreen> MakeQueueAndRate(UiFactoryContext& ctx);
    static std::unique_ptr<IScreen> MakePlaylistPicker(
        UiFactoryContext& ctx, std::function<void()> onSaved);
    static std::unique_ptr<IScreen> MakeSettings(UiFactoryContext& ctx);
};

}  // namespace player::presentation
