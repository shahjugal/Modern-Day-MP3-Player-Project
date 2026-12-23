#pragma once

#include <memory>

#include "shell/AppContracts.hpp"
#include "workbench/UiScreenFactory.hpp"

namespace player::presentation {

// Built-in Settings app module (offline-ready; no Home slots or media session).
class SettingsAppModule final : public IAppModule {
public:
    explicit SettingsAppModule(UiFactoryContext& uiCtx);
    ~SettingsAppModule() override = default;

    SettingsAppModule(const SettingsAppModule&) = delete;
    SettingsAppModule& operator=(const SettingsAppModule&) = delete;
    SettingsAppModule(SettingsAppModule&&) = delete;
    SettingsAppModule& operator=(SettingsAppModule&&) = delete;

    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass layout) const override;
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                            std::function<void()> onBack) override;

private:
    UiFactoryContext& uiCtx_;
    AppTileDescriptor desc_;
};

}  // namespace player::presentation
