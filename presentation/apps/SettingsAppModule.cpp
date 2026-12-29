#include "apps/SettingsAppModule.hpp"

#include <lvgl.h>

#include "workbench/UiScreenFactory.hpp"

namespace player::presentation {

SettingsAppModule::SettingsAppModule(UiFactoryContext& uiCtx)
    : uiCtx_(uiCtx), desc_{"settings", "Settings", LV_SYMBOL_SETTINGS, AppBadgeColors::kSettings} {}

std::string SettingsAppModule::SubtitleForLayout(core::LayoutClass layout) const {
    if (layout == core::LayoutClass::Qvga) {
        return "System";
    }
    return ThemeTokens::ResolveAccent(uiCtx_.settingsState.accent).name;
}

std::unique_ptr<IScreen> SettingsAppModule::MakeRootScreen(core::UiStyle style,
                                                           std::function<void()> onBack) {
    (void)onBack;
    uiCtx_.style = style;
    return UiScreenFactory::MakeSettings(uiCtx_);
}

}  // namespace player::presentation
