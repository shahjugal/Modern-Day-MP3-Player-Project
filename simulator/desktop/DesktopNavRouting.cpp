#include "DesktopNavRouting.hpp"

#include "common/navigation/Navigator.hpp"
#include "shell/AppContracts.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"

namespace player::desktop {
using namespace player::presentation;

std::unique_ptr<IScreen> MakeHomeRootScreen(
    IAppHost& appHost, Navigator& navigator, UiFactoryContext& uiCtx,
    const AppRegistry& appRegistry, core::SettingsManager& settingsManager,
    core::LogCapture& logCapture, const SimDeviceState& simDevice,
    const HomeTelemetryCache& telemetryCache, std::function<void()> onOpenNowPlaying,
    std::function<void()> onShuffleSongs) {
    auto onSelect = [&appHost](core::ShellEntry entry) {
        LogInfo("Shell.Select", std::string("Selected: ") + core::App::ShellEntryName(entry));
        appHost.LaunchApp(ShellEntryToAppId(entry));
    };
    if (uiCtx.style != core::UiStyle::Modern) {
        return UiScreenFactory::MakeHome(uiCtx, std::move(onSelect), std::move(onOpenNowPlaying),
                                         std::move(onShuffleSongs));
    }
    WorkbenchHomeCallbacks cbs{};
    cbs.onSelectEntry = std::move(onSelect);
    cbs.onOpenNowPlaying = std::move(onOpenNowPlaying);
    cbs.onShuffleSongs = std::move(onShuffleSongs);
    cbs.onLoadCustomWallpaper = uiCtx.onLoadCustomWallpaper;
    cbs.onSelectApp = [&appHost](const char* appId) {
        LogInfo("Shell.Select", std::string("Selected: ") + (appId != nullptr ? appId : ""));
        appHost.LaunchApp(appId);
    };
    cbs.onCaptureLaunchOrigin = [&navigator](const LaunchRect& rect) {
        navigator.SetNextLaunchOrigin(rect);
    };
    cbs.onGetSlotProviderId = [&settingsManager](HomeSlotKey key) {
        return GetConfiguredSlotId(settingsManager.Get(), key);
    };
    cbs.onSaveSlotProviderId = [&settingsManager, &logCapture](HomeSlotKey key,
                                                               const std::string& providerId) {
        core::UserSettings next = settingsManager.Get();
        SetConfiguredSlotId(next, key, providerId);
        settingsManager.Update(next);
        const platform::StorageError err = settingsManager.Save();
        if (err != platform::StorageError::Ok) {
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

}  // namespace player::desktop
