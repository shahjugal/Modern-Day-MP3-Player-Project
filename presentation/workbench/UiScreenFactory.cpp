#include "workbench/UiScreenFactory.hpp"

#include "home/HomeScreen.hpp"
#include "music/PlaylistPickerScreen.hpp"
#include "music/QueueAndRateScreen.hpp"
#include "settings/SettingsScreen.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchMusicListScreens.hpp"
#include "workbench/WorkbenchNowPlayingScreen.hpp"
#include "workbench/WorkbenchSettingsScreen.hpp"

namespace player::presentation {

std::unique_ptr<IScreen> UiScreenFactory::MakeHome(
    UiFactoryContext& ctx, std::function<void(core::ShellEntry)> onSelect,
    std::function<void()> onOpenNowPlaying, std::function<void()> onShuffleSongs) {
    if (ctx.style == core::UiStyle::Modern) {
        WorkbenchHomeCallbacks callbacks{std::move(onSelect), std::move(onOpenNowPlaying),
                                         std::move(onShuffleSongs), ctx.onLoadCustomWallpaper};
        return std::make_unique<WorkbenchHomeScreen>(ctx.app, ctx.wbTheme, ctx.musicState,
                                                     ctx.workoutState, ctx.settingsState,
                                                     &ctx.musicPresenter, std::move(callbacks));
    }
    auto home = std::make_unique<HomeScreen>(ctx.app, ctx.classicTheme, ctx.musicState);
    home->SetEntrySelectedCallback(std::move(onSelect));
    return home;
}

std::unique_ptr<IScreen> UiScreenFactory::MakeMusicMenu(
    UiFactoryContext& ctx, std::function<void(MusicMenuAction)> onAction,
    std::function<void()> onBack) {
    if (ctx.style == core::UiStyle::Modern) {
        return std::make_unique<WorkbenchMusicMenuScreen>(ctx.wbTheme, ctx.musicState,
                                                          std::move(onAction), std::move(onBack),
                                                          &ctx.musicPresenter);
    }
    return std::make_unique<MusicMenuScreen>(ctx.classicTheme, ctx.musicState, std::move(onAction),
                                             /*showRescan=*/true);
}

std::unique_ptr<IScreen> UiScreenFactory::MakeMusicLibrary(
    UiFactoryContext& ctx, MusicCategory category, const std::string& filter,
    MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying,
    MusicLibraryScreen::OpenSubListCallback onOpenSubList,
    MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist, std::function<void()> onBack) {
    if (ctx.style == core::UiStyle::Modern) {
        return std::make_unique<WorkbenchMusicLibraryScreen>(
            ctx.wbTheme, ctx.musicState, category, filter, std::move(onOpenNowPlaying),
            std::move(onOpenSubList), &ctx.musicPresenter, std::move(onNewPlaylist),
            std::move(onBack));
    }
    return std::make_unique<MusicLibraryScreen>(
        ctx.classicTheme, ctx.musicState, category, filter, std::move(onOpenNowPlaying),
        std::move(onOpenSubList), &ctx.musicPresenter, std::move(onNewPlaylist));
}

std::unique_ptr<IScreen> UiScreenFactory::MakeNowPlaying(
    UiFactoryContext& ctx, NowPlayingScreen::OpenQueueCallback onOpenQueue,
    std::function<void()> onBack) {
    if (ctx.style == core::UiStyle::Modern) {
        return std::make_unique<WorkbenchNowPlayingScreen>(ctx.wbTheme, ctx.musicState,
                                                           &ctx.musicPresenter, &ctx.toast,
                                                           std::move(onBack), &ctx.settingsState);
    }
    return std::make_unique<NowPlayingScreen>(ctx.classicTheme, ctx.musicState,
                                              std::move(onOpenQueue), &ctx.musicPresenter);
}

std::unique_ptr<IScreen> UiScreenFactory::MakeQueueAndRate(UiFactoryContext& ctx) {
    return std::make_unique<QueueAndRateScreen>(ctx.classicTheme, ctx.musicState,
                                                &ctx.musicPresenter);
}

std::unique_ptr<IScreen> UiScreenFactory::MakePlaylistPicker(UiFactoryContext& ctx,
                                                             std::function<void()> onSaved) {
    if (ctx.style == core::UiStyle::Modern) {
        return std::make_unique<WorkbenchPlaylistPickerScreen>(
            ctx.wbTheme, ctx.musicState, ctx.musicPresenter, &ctx.toast, std::move(onSaved));
    }
    return std::make_unique<PlaylistPickerScreen>(ctx.classicTheme, ctx.musicState,
                                                  ctx.musicPresenter, std::move(onSaved));
}

std::unique_ptr<IScreen> UiScreenFactory::MakeSettings(UiFactoryContext& ctx) {
    ctx.settingsPresenter.RefreshLiveTelemetry();
    if (ctx.style == core::UiStyle::Modern) {
        return std::make_unique<WorkbenchSettingsScreen>(
            ctx.app, ctx.wbTheme, ctx.settingsState, ctx.musicState, ctx.settingsPresenter,
            &ctx.musicPresenter, &ctx.toast, ctx.onRebuildCache, ctx.onExportLogs,
            ctx.onClearCache, ctx.onClearLogs, ctx.onExportWorkoutJson, ctx.onExportWorkoutCsv,
            ctx.onOpenWorkoutImport);
    }
    SettingsCallbacks classicCbs{};
    classicCbs.onRebuildCache = ctx.onRebuildCache;
    classicCbs.onClearCache = ctx.onClearCache;
    classicCbs.onExportLogs = ctx.onExportLogs;
    classicCbs.onClearLogs = ctx.onClearLogs;
    return std::make_unique<SettingsScreen>(ctx.app, ctx.classicTheme, ctx.settingsState,
                                            ctx.musicState, std::move(classicCbs),
                                            &ctx.settingsPresenter);
}

}  // namespace player::presentation
