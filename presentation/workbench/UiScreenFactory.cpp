#include "workbench/UiScreenFactory.hpp"

#include "home/HomeScreen.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"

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

}  // namespace player::presentation
