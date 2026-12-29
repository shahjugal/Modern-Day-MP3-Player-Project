#include "workbench/UiScreenFactory.hpp"

#include "music/PlaylistPickerScreen.hpp"
#include "music/QueueAndRateScreen.hpp"
#include "workbench/WorkbenchMusicListScreens.hpp"
#include "workbench/WorkbenchNowPlayingScreen.hpp"

namespace player::presentation {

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

}  // namespace player::presentation
