#pragma once

#include <string>

#include "FirmwareClockHelpers.hpp"
#include "FirmwareContext.hpp"
#include "common/components/IStatusBar.hpp"
#include "common/components/StatusBar.hpp"
#include "core/App.hpp"
#include "esp_log.h"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsPresenter.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/ShellHostController.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::firmware {

struct FwBusFlags {
    bool pendingSdUnmount = false;
    bool pendingSdMount = false;
};

inline void AttachFirmwareShellHost(
    presentation::ShellHostController& shellHost, FirmwareContext* ctx, core::App& app,
    presentation::MusicViewState& musicState,
    presentation::MediaSessionRouter& mediaRouter,
    presentation::SettingsPresenter& settingsPresenter, presentation::IStatusBar*& activeBar,
    presentation::WorkbenchStatusBar& wbBar, presentation::StatusBar& classicBar,
    presentation::WorkbenchVolumeHud& volHud, FwBusFlags& busCtx, const char* logTag) {
    using platform::InputEvent;
    presentation::ShellHostBindings hostBindings{};
    hostBindings.bus = &ctx->sysBus;
    hostBindings.app = &app;
    hostBindings.power = &ctx->power;
    hostBindings.settings = ctx->settingsManager.get();
    hostBindings.mediaRouter = &mediaRouter;
    hostBindings.activeBarPtr = &activeBar;
    hostBindings.handleInputEvents = true;
    hostBindings.onExternalVolumeChanged = [&settingsPresenter](const uint8_t nextVol) {
        settingsPresenter.OnExternalVolumeChanged(nextVol);
    };
    hostBindings.onDisplayAwakeChanged = [&musicState](const bool awake) {
        musicState.displayAwake = awake;
    };
    hostBindings.isSdMounted = [ctx]() { return ctx->sdStorage.IsMounted(); };
    hostBindings.onBeforeSdUnmount = [ctx, &busCtx]() {
        ctx->playback->HandleStorageRemoved();
        busCtx.pendingSdUnmount = true;
    };
    hostBindings.onRequestSdMount = [&busCtx]() { busCtx.pendingSdMount = true; };
    hostBindings.onSdMountedUi = [&app, &volHud]() {
        volHud.ShowSdStatus("SD Card", "Mounted", 0x30D158U, true, app.State().displayProfile);
    };
    hostBindings.onSdRemovedUi = [&app, &volHud]() {
        volHud.ShowSdStatus("SD Card", "Removed", 0xFF453AU, false, app.State().displayProfile);
    };
    hostBindings.onHeadphonesChanged = [ctx, &app, &volHud](bool connected, bool pausedOnUnplug) {
        ctx->input.SetHeadphonesConnected(connected);
        volHud.ShowHeadphones(connected,
                              connected ? "Audio output switched"
                                        : (pausedOnUnplug ? "Playback paused" : "Speaker active"),
                              app.State().displayProfile);
    };
    hostBindings.onChargingChanged = [ctx, &app, &volHud](bool charging, uint8_t batPct) {
        if (charging) {
            volHud.ShowCharging(batPct, ctx->settingsManager->Get().battery_saver_enabled,
                                app.State().displayProfile);
        }
    };
    hostBindings.onLowBattery = [ctx, &app, &volHud](uint8_t batPct) {
        if (ctx->power.IsDisplayOn()) {
            volHud.ShowLowBattery(batPct, app.State().displayProfile);
        }
    };
    hostBindings.onClockSynced = [ctx, &wbBar, &classicBar, logTag](int64_t, int16_t) {
        const std::string clk = FormatClockText(ctx->settingsManager->Get());
        wbBar.SetClockText(clk);
        classicBar.SetClockText(clk);
#if PLAYER_BOARD_PROFILE_QEMU
        ESP_LOGI(logTag, "QEMU_CLOCK_TEXT: %s", clk.c_str());
#else
        (void)logTag;
#endif
    };
    hostBindings.onForwardInput = [ctx](InputEvent ie) { ctx->input.PushEvent(ie); };
    hostBindings.onPowerToggled = [&wbBar, logTag](bool on) {
        wbBar.SetDisplayAwake(on);
        ESP_LOGI(logTag, "PWR: Display=%s", on ? "ON" : "OFF");
    };
    hostBindings.onShutdownRequested = [ctx, logTag]() {
        ESP_LOGI(logTag, "PWR: Shutdown requested");
        ctx->shutdownRequested.store(true, std::memory_order_release);
    };
    hostBindings.onVolumeChanged = [ctx, &app, &volHud, logTag](uint8_t nextVol, bool atLimit) {
        volHud.ShowVolume(nextVol, ctx->input.IsHeadphonesConnected(), atLimit,
                          app.State().displayProfile);
        ESP_LOGI(logTag, "VOL: %u%%", static_cast<unsigned>(nextVol));
    };
#if PLAYER_BOARD_PROFILE_QEMU
    hostBindings.onMediaKey = [logTag](InputEvent ie) {
        ESP_LOGI(logTag, "EVT: %s", core::App::InputEventName(ie));
    };
    hostBindings.onSleepIgnoredKey = [logTag](InputEvent ie) {
        ESP_LOGI(logTag, "PWR: Ignored %s during sleep", core::App::InputEventName(ie));
    };
    hostBindings.onSysEventLogged = [logTag](const core::events::SystemEvent& ev) {
        if (ev.kind != core::events::SystemEventKind::Input) {
            ESP_LOGI(logTag, "SYS_EVT: %s", core::events::ToString(ev.kind));
        }
    };
#endif
    shellHost.Attach(std::move(hostBindings));
}

}  // namespace player::firmware
