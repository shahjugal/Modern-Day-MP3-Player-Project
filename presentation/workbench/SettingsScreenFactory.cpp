#include "workbench/UiScreenFactory.hpp"

#include "settings/SettingsScreen.hpp"
#include "workbench/WorkbenchSettingsScreen.hpp"

namespace player::presentation {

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
