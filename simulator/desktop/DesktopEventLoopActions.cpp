#include "DesktopEventLoopActions.hpp"

#include <algorithm>
#include <string>

#include "DesktopMaintenance.hpp"
#include "DesktopNavRouting.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::desktop {
using namespace player::presentation;
namespace {

void EmitAndDispatch(LoopContext& ctx, const core::events::RawHwSource source, const int32_t value,
                     const uint64_t nowMs) {
    core::events::RawHwEvent rawEvent{};
    rawEvent.source = source;
    rawEvent.value = value;
    rawEvent.timestampMs = nowMs;
    ctx.hwTranslator.Ingest(rawEvent, ctx.sysBus);
    ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    ctx.sysBus.DispatchPending();
}

void ShowSdStatusChangeToast(LoopContext& ctx, const platform::StorageFaultToggle fault,
                             const bool nextReadOnly, const bool nextFull) {
    if (fault == platform::StorageFaultToggle::ToggleReadOnly) {
        ctx.activeFeedback->ShowSdHud(nextReadOnly ? "microSD Read-Only" : "microSD Writable",
                                      nextReadOnly ? "Exports paused" : "Ready for exports",
                                      nextReadOnly ? FeedbackKind::Warning : FeedbackKind::Success,
                                      ctx.app.State().displayProfile);
        return;
    }
    ctx.activeFeedback->ShowSdHud(nextFull ? "microSD Full" : "microSD Space OK",
                                  nextFull ? "Free up space to export" : "Ready for exports",
                                  nextFull ? FeedbackKind::Warning : FeedbackKind::Success,
                                  ctx.app.State().displayProfile);
}

void FlushDeferredSdTransitions(LoopContext& ctx, const uint64_t nowMs) {
    if (ctx.busCtx.pendingUnmount) {
        ctx.busCtx.pendingUnmount = false;
        ctx.sdStorage.SetMounted(false);
        ctx.sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
            core::events::SystemEventKind::SdRemoved, core::events::EventSeverity::Info, nowMs));
    }
    if (ctx.busCtx.pendingMount) {
        ctx.busCtx.pendingMount = false;
        ctx.sdStorage.SetMounted(true);
        ctx.sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
            core::events::SystemEventKind::SdInserted, core::events::EventSeverity::Info, nowMs));
    }
}

void ShowExportOutcomeToast(LoopContext& ctx, const core::ExportStepResult& result) {
    if (result.ok) {
        ctx.activeFeedback->ShowToast("Exported: " + result.outputPath, FeedbackKind::Success);
        return;
    }
    const std::string errorText =
        result.errorMessage.empty()
            ? core::WorkoutTransferService::FormatStorageFault(result.error)
            : result.errorMessage;
    ctx.activeFeedback->ShowToast(errorText, FeedbackKind::Error);
}

void BeginRequestedWorkoutExport(LoopContext& ctx, const bool isCsv) {
    if (ctx.workoutTransfer.IsExportActive()) {
        return;
    }
    const core::WallClockTime nowUtc = MakeUtcWallClock();
    const uint64_t stampEpoch = nowUtc.hasWallClock ? nowUtc.epochSecUtc : 0U;
    const core::ExportStepResult beginResult =
        isCsv ? ctx.workoutTransfer.BeginExportCsv(stampEpoch,
                                                   ctx.workoutService.Prefs().useMetricUnits,
                                                   ctx.workoutService.History())
              : ctx.workoutTransfer.BeginExportJson(stampEpoch, ctx.workoutService.Exercises(),
                                                    ctx.workoutService.Routines(),
                                                    ctx.workoutService.History());
    if (!beginResult.ok || beginResult.done) {
        ShowExportOutcomeToast(ctx, beginResult);
        return;
    }
    ctx.loadingOverlay.ShowProgress(isCsv ? "Exporting CSV" : "Exporting Backup",
                                    "Writing to microSD...", beginResult.percent,
                                    ctx.app.State().displayProfile);
}

}  // namespace

void ProcessStorageFaultToggle(LoopContext& ctx, const platform::StorageFaultToggle fault) {
    const auto currentInfo = ctx.sdStorage.GetInfo();
    const uint64_t nowMs = ctx.clock.NowMs();
    if (fault == platform::StorageFaultToggle::ToggleMounted) {
        EmitAndDispatch(ctx, core::events::RawHwSource::SdCardDetect,
                        currentInfo.available ? 0 : 1, nowMs);
        FlushDeferredSdTransitions(ctx, nowMs);
        return;
    }
    const bool nextReadOnly = (fault == platform::StorageFaultToggle::ToggleReadOnly)
                                  ? !currentInfo.read_only
                                  : currentInfo.read_only;
    const bool nextFull = (fault == platform::StorageFaultToggle::ToggleFull)
                              ? !currentInfo.simulated_full
                              : currentInfo.simulated_full;
    const int32_t faultBits = (nextReadOnly ? 1 : 0) | (nextFull ? 2 : 0);
    EmitAndDispatch(ctx, core::events::RawHwSource::SdFaultOverride, faultBits, nowMs);
    if (currentInfo.available) {
        ShowSdStatusChangeToast(ctx, fault, nextReadOnly, nextFull);
    }
    FlushDeferredSdTransitions(ctx, nowMs);
}

void ProcessDeviceStateToggle(LoopContext& ctx, const platform::DeviceStateToggle toggle) {
    const uint64_t nowMs = ctx.clock.NowMs();
    if (toggle == platform::DeviceStateToggle::ToggleHeadphones) {
        EmitAndDispatch(ctx, core::events::RawHwSource::HeadphoneDetect,
                        ctx.simDevice.headphonesConnected ? 0 : 1, nowMs);
        return;
    }
    if (toggle == platform::DeviceStateToggle::ToggleCharging) {
        EmitAndDispatch(ctx, core::events::RawHwSource::ChargeDetect,
                        ctx.simDevice.batteryCharging ? 0 : 1, nowMs);
        return;
    }
    EmitAndDispatch(ctx, core::events::RawHwSource::BatteryPercent,
                    static_cast<int32_t>(NextBatteryLevel(ctx.simDevice.batteryPercent)), nowMs);
}

void TickPowerTimers(LoopContext& ctx, const uint64_t dtMs) {
    const auto& cfg = ctx.settingsManager.Get();
    const bool batterySaverActive =
        cfg.battery_saver_enabled && !ctx.simDevice.batteryCharging &&
        ctx.simDevice.batteryPercent < 20U;
    ctx.power.SetBrightness(batterySaverActive ? std::min<uint8_t>(cfg.brightness, 40U)
                                               : cfg.brightness);
    ctx.power.SetSleepTimeoutSeconds(
        (cfg.keep_awake_charging && ctx.simDevice.batteryCharging) ? 0U
                                                                   : cfg.sleep_timeout_seconds);
    ctx.states.workout.AdvanceMs(dtMs);
    ctx.workoutService.Tick(dtMs);
    ctx.power.Tick();
    const bool displayOnNow = ctx.power.IsDisplayOn();
    if (ctx.wasDisplayOn && !displayOnNow) {
        ctx.workoutService.FlushCheckpoint();
    }
    ctx.wasDisplayOn = displayOnNow;
    ctx.app.SetDisplayOn(displayOnNow);

    const bool musicPlaying =
        ctx.uiCtx.musicPresenter.PlaybackState() == core::PlaybackState::Playing;
    const bool sleepTimerActive = cfg.music_sleep_timer_min > 0U && musicPlaying;
    ctx.sleepTimerAccumMs = sleepTimerActive ? (ctx.sleepTimerAccumMs + dtMs) : 0U;
    const uint64_t sleepLimitMs = static_cast<uint64_t>(cfg.music_sleep_timer_min) * 60000ULL;
    if (sleepTimerActive && ctx.sleepTimerAccumMs >= sleepLimitMs) {
        ctx.sleepTimerAccumMs = 0U;
        ctx.playback.Pause();
        ctx.power.SetDisplayOn(false);
        ctx.app.SetDisplayOn(false);
        ctx.workoutService.FlushCheckpoint();
        ctx.pending.wakeToast = "Sleep timer paused playback";
    }

    // Active workout inhibits auto power-off during Display Sleep so rest timer survives.
    const bool idleOffActive = cfg.auto_power_off_min > 0U && !ctx.power.IsDisplayOn() &&
                               !ctx.workoutService.HasActiveSession() && !musicPlaying;
    ctx.idleOffAccumMs = idleOffActive ? (ctx.idleOffAccumMs + dtMs) : 0U;
    const uint64_t idleLimitMs = static_cast<uint64_t>(cfg.auto_power_off_min) * 60000ULL;
    if (idleOffActive && ctx.idleOffAccumMs >= idleLimitMs) {
        ctx.idleOffAccumMs = 0U;
        ctx.power.RequestShutdown();
        ctx.pending.powerOff = true;
    }
}

void ProcessPendingMaintenanceAndExports(LoopContext& ctx) {
    if (ctx.pending.rebuildCache) {
        ctx.pending.rebuildCache = false;
        ExecuteCacheRebuild(ctx.display, ctx.app, ctx.uiCtx, *ctx.activeFeedback);
    }
    if (ctx.pending.clearCache) {
        ctx.pending.clearCache = false;
        ExecuteClearCache(ctx.musicLibrary, ctx.logCapture, *ctx.activeFeedback);
    }
    if (ctx.pending.exportLogs) {
        ctx.pending.exportLogs = false;
        ExecuteLogExport(ctx.display, ctx.app, ctx.sdStorage, ctx.logCapture, ctx.fileSink,
                         *ctx.activeFeedback);
    }
    if (ctx.pending.clearLogs) {
        ctx.pending.clearLogs = false;
        ExecuteClearLogs(ctx.fileSink, *ctx.activeFeedback);
    }
    if (ctx.pending.cancelWorkoutExport) {
        ctx.pending.cancelWorkoutExport = false;
        if (ctx.workoutTransfer.IsExportActive()) {
            ctx.workoutTransfer.AbortExport();
            ctx.loadingOverlay.Hide();
            ctx.activeFeedback->ShowToast("Workout export cancelled", FeedbackKind::Info);
        }
    }
    if (ctx.pending.exportWorkoutJson || ctx.pending.exportWorkoutCsv) {
        const bool isCsv = ctx.pending.exportWorkoutCsv;
        ctx.pending.exportWorkoutJson = false;
        ctx.pending.exportWorkoutCsv = false;
        BeginRequestedWorkoutExport(ctx, isCsv);
    }
    if (ctx.workoutTransfer.IsExportActive()) {
        const core::ExportStepResult stepResult = ctx.workoutTransfer.StepExport();
        ctx.loadingOverlay.UpdateProgress(stepResult.percent, "Writing to microSD...");
        if (stepResult.done) {
            ctx.loadingOverlay.Hide();
            ShowExportOutcomeToast(ctx, stepResult);
        }
    }
}

void ApplyDesktopStyleSwitch(LoopContext& ctx) {
    ctx.pending.styleSwitch = false;
    if (ctx.workoutTransfer.IsExportActive()) {
        ctx.workoutTransfer.AbortExport();
        ctx.loadingOverlay.Hide();
    }
    ctx.wbFeedback.HideToast();
    ctx.wbFeedback.HideVolumeHud();
    ctx.uiCtx.style = ctx.pending.requestedStyle;
    const bool isModern = (ctx.uiCtx.style == core::UiStyle::Modern);
    ctx.activeFeedback = isModern ? &ctx.wbFeedback : &ctx.nullFeedback;
    ctx.uiCtx.wbTheme.SetAccent(ctx.uiCtx.settingsState.accent);
    ctx.uiCtx.wbTheme.SetSurfaceStyle(ctx.uiCtx.settingsState.surfaceStyle);
    ctx.uiCtx.wbTheme.SetColorMode(ctx.uiCtx.settingsState.colorMode);
    ctx.uiCtx.wbTheme.SetLargeText(ctx.uiCtx.settingsState.largeText);
    ctx.uiCtx.wbTheme.ApplyLayout(ctx.app.State().displayProfile.layoutClass);
    ctx.uiCtx.classicTheme.SetColorMode(isModern ? ctx.uiCtx.settingsState.colorMode
                                                 : core::ColorMode::Dark);
    ctx.uiCtx.classicTheme.SetLargeText(ctx.uiCtx.settingsState.largeText);
    ctx.uiCtx.wbTheme.SetStatusBarStyle(ctx.settingsManager.Get().status_bar_style);
    ctx.wbBar.SetAppearance(ctx.settingsManager.Get().status_bar_style,
                            ctx.settingsManager.Get().status_bar_tint);
    ctx.wbBar.RefreshThemeColors();
    ctx.activeBar = &ActivateUiChrome(ctx.uiCtx.style, ctx.classicBar, ctx.wbBar, ctx.navigator);
    ctx.activeBar->ApplyProfile(ctx.app.State().displayProfile);
    ctx.activeBar->SetHeadphonesConnected(ctx.simDevice.headphonesConnected);
    ctx.activeBar->SetBatteryCharging(ctx.simDevice.batteryCharging);
    ctx.activeBar->SetBatteryPercent(ctx.simDevice.batteryPercent);
    ctx.activeBar->SetRestTimerText(ctx.workoutService.RestTimerBarText(),
                                    ctx.workoutService.IsRestPaused());
    const bool motionOn = (isModern && !ctx.settingsManager.Get().reduce_motion);
    motion::SetEnabled(motionOn);
    ctx.navigator.SetAnimationsEnabled(motionOn);
    ctx.navigator.ResetToRoot(MakeHomeRootScreen(
        ctx.appHost, ctx.navigator, ctx.uiCtx, ctx.appRegistry, ctx.settingsManager, ctx.logCapture,
        ctx.simDevice, ctx.telemetryCache, ctx.onOpenNowPlaying, ctx.onShuffleSongs));
    LogInfo("UI.SwitchStyle", std::string("Switched style -> ") + core::ToString(ctx.uiCtx.style));
}

void ApplyDisplayResizeIfRequested(LoopContext& ctx, const bool isPoweredOff) {
    uint16_t presetW = 0U;
    uint16_t presetH = 0U;
    if (!ctx.input.ConsumeDisplayPreset(presetW, presetH) || isPoweredOff) {
        return;
    }
    ctx.power.NotifyUserActivity();
    ctx.app.ApplyDisplayPreset(presetW, presetH);
    ctx.uiCtx.classicTheme.ApplyLayout(ctx.app.State().displayProfile.layoutClass);
    ctx.uiCtx.wbTheme.ApplyLayout(ctx.app.State().displayProfile.layoutClass);
    ctx.classicBar.ApplyProfile(ctx.app.State().displayProfile);
    ctx.wbBar.ApplyProfile(ctx.app.State().displayProfile);
    ctx.navigator.ResizeActive(ctx.app.State().displayProfile);
    LogInfo("Preset.Resize", std::to_string(ctx.app.State().displayProfile.width) + "x" +
                                 std::to_string(ctx.app.State().displayProfile.height) + " (" +
                                 core::DisplayProfile::LayoutClassName(
                                     ctx.app.State().displayProfile.layoutClass) +
                                 ")");
}

ShellHostBindings BuildDesktopHostBindings(LoopContext& ctx) {
    ShellHostBindings bindings{};
    bindings.bus = &ctx.sysBus;
    bindings.app = &ctx.app;
    bindings.power = &ctx.power;
    bindings.settings = &ctx.settingsManager;
    bindings.mediaRouter = &ctx.mediaRouter;
    bindings.activeBarPtr = &ctx.activeBar;
    bindings.handleInputEvents = false;
    bindings.onExternalVolumeChanged = ctx.onExternalVolumeChanged;
    bindings.onDisplayAwakeChanged = [&ctx](const bool awake) {
        ctx.states.music.displayAwake = awake;
    };
    bindings.isSdMounted = [&ctx]() { return ctx.sdStorage.GetInfo().available; };
    bindings.onBeforeSdUnmount = [&ctx]() {
        ctx.busCtx.pendingUnmount = true;
        ctx.uiCtx.musicPresenter.HandleStorageChanged();
    };
    bindings.onRequestSdMount = [&ctx]() { ctx.busCtx.pendingMount = true; };
    bindings.onSdMountedUi = [&ctx]() {
        RefreshHomeStorageCache(ctx.internalStorage, ctx.sdStorage, ctx.telemetryCache);
        ctx.activeFeedback->ShowSdHud("microSD Mounted", "Library ready", FeedbackKind::Success,
                                      ctx.app.State().displayProfile);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") + platform::WindowsRemovableStorage::FormatHudStatus(
                                            ctx.sdStorage.GetInfo()));
    };
    bindings.onSdRemovedUi = [&ctx]() {
        RefreshHomeStorageCache(ctx.internalStorage, ctx.sdStorage, ctx.telemetryCache);
        ctx.activeFeedback->ShowSdHud("microSD Removed", "Media paused", FeedbackKind::Error,
                                      ctx.app.State().displayProfile);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") + platform::WindowsRemovableStorage::FormatHudStatus(
                                            ctx.sdStorage.GetInfo()));
    };
    bindings.onSdStatusChanged = [&ctx](const bool readOnly, const bool full) {
        const auto currentInfo = ctx.sdStorage.GetInfo();
        if (readOnly != currentInfo.read_only) {
            ctx.sdStorage.SetReadOnly(readOnly);
        }
        if (full != currentInfo.simulated_full) {
            ctx.sdStorage.SetSimulatedFull(full);
        }
        ctx.uiCtx.musicPresenter.HandleStorageChanged();
        RefreshHomeStorageCache(ctx.internalStorage, ctx.sdStorage, ctx.telemetryCache);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") + platform::WindowsRemovableStorage::FormatHudStatus(
                                            ctx.sdStorage.GetInfo()));
    };
    bindings.onHeadphonesChanged = [&ctx](const bool connected, const bool pausedOnUnplug) {
        ctx.simDevice.headphonesConnected = connected;
        ctx.activeFeedback->ShowHeadphonesHud(
            connected,
            connected ? "Audio output switched"
                      : (pausedOnUnplug ? "Playback paused" : "Speaker active"),
            ctx.app.State().displayProfile);
        LogInfo("Device.Headphones", connected ? "Inserted" : "Removed");
    };
    bindings.onChargingChanged = [&ctx](const bool charging, const uint8_t batPct) {
        ctx.simDevice.batteryOverride = true;
        ctx.simDevice.batteryCharging = charging;
        if (charging && ctx.power.IsDisplayOn()) {
            ctx.activeFeedback->ShowChargingHud(batPct,
                                                ctx.settingsManager.Get().battery_saver_enabled,
                                                ctx.app.State().displayProfile);
        }
        LogInfo("Device.Charging", charging ? "Charging started" : "Charging stopped");
    };
    bindings.onBatteryChanged = [&ctx](const uint8_t batPct) {
        ctx.simDevice.batteryOverride = true;
        ctx.simDevice.batteryPercent = batPct;
        LogInfo("Device.Battery", std::to_string(batPct) + "%");
    };
    bindings.onLowBattery = [&ctx](const uint8_t batPct) {
        if (ctx.power.IsDisplayOn()) {
            ctx.activeFeedback->ShowLowBatteryHud(batPct, ctx.app.State().displayProfile);
        }
    };
    return bindings;
}

}  // namespace player::desktop
