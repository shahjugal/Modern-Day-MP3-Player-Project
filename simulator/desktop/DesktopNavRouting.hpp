#pragma once

#include <functional>
#include <memory>

#include "DesktopShellHelpers.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/settings/SettingsManager.hpp"
#include "common/navigation/IScreen.hpp"
#include "core/App.hpp"
#include "shell/AppHost.hpp"
#include "shell/AppRegistry.hpp"
#include "workbench/UiScreenFactory.hpp"

namespace player::desktop {

std::unique_ptr<presentation::IScreen> MakeHomeRootScreen(
    presentation::IAppHost& appHost, presentation::Navigator& navigator,
    presentation::UiFactoryContext& uiCtx, const presentation::AppRegistry& appRegistry,
    core::SettingsManager& settingsManager, core::LogCapture& logCapture,
    const SimDeviceState& simDevice, const HomeTelemetryCache& telemetryCache,
    std::function<void()> onOpenNowPlaying, std::function<void()> onShuffleSongs);

}  // namespace player::desktop
