#include "DesktopEventLoop.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#include "DesktopEventLoopActions.hpp"
#include "DesktopMaintenance.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::desktop {
using namespace player::presentation;
namespace {

void AbortActiveExportIfAny(LoopContext& ctx) {
    if (ctx.workoutTransfer.IsExportActive()) {
        ctx.workoutTransfer.AbortExport();
        ctx.loadingOverlay.Hide();
    }
}

void HandlePowerOffRequest(LoopContext& ctx) {
    ctx.pending.powerOff = false;
    AbortActiveExportIfAny(ctx);
    ctx.workoutService.FlushCheckpoint();
    ctx.playback.Stop();
    ctx.activeBar->SetPlaying(false);
    LogInfo("Power.State", "Powered OFF");
    ctx.fileSink.Flush();
}

void CaptureGlassStatusBarBackdrop(LoopContext& ctx) {
    const bool needsGlass =
        ctx.uiCtx.style == core::UiStyle::Modern && ctx.wbBar.IsFloatingOverlay() &&
        ctx.settingsManager.Get().status_bar_style == core::StatusBarStyle::Glass &&
        ctx.wbBar.Root() != nullptr;
    if (!needsGlass) {
        return;
    }
    const std::string curTitle =
        ctx.navigator.Current() != nullptr ? ctx.navigator.Current()->Title() : "";
    const bool isHome = (ctx.navigator.Depth() == 1U || curTitle == "Home");
    uint32_t signature = 2166136261U;
    auto mixHash = [&signature](const uint32_t val) { signature = (signature ^ val) * 16777619U; };
    const auto& cfg = ctx.settingsManager.Get();
    mixHash(isHome ? 1U : 2U);
    mixHash(static_cast<uint32_t>(cfg.home_wallpaper));
    mixHash(static_cast<uint32_t>(cfg.color_mode));
    mixHash(static_cast<uint32_t>(cfg.surface_style));
    mixHash(static_cast<uint32_t>(cfg.accent));
    mixHash(ctx.states.music.sdAvailable ? 1U : 0U);
    mixHash(static_cast<uint32_t>(ctx.app.State().displayProfile.width));
    mixHash(static_cast<uint32_t>(ctx.app.State().displayProfile.height));
    mixHash(static_cast<uint32_t>(cfg.now_playing_layout));
    mixHash(ctx.states.music.animatedArtworkEnabled ? 1U : 0U);
    mixHash(ctx.states.music.displayAwake ? 1U : 0U);
    if (!isHome && ctx.states.music.HasAnyTracks()) {
        mixHash(ctx.states.music.CurrentTrack().id);
    }
    lv_obj_t* shellRoot = lv_obj_get_parent(ctx.wbBar.Root());
    if (shellRoot == nullptr) {
        return;
    }
    const uint32_t childCount = lv_obj_get_child_count(shellRoot);
    for (uint32_t childIdx = 0U; childIdx < childCount; ++childIdx) {
        lv_obj_t* child = lv_obj_get_child(shellRoot, static_cast<int32_t>(childIdx));
        if (child != ctx.wbBar.Root() && lv_obj_get_style_flex_grow(child, LV_PART_MAIN) > 0) {
            ctx.wbBar.CaptureGlassBackdrop(child, signature);
            return;
        }
    }
}

void PollBatteryIfDue(LoopContext& ctx, const uint64_t nowMs) {
    if (nowMs - ctx.lastBatteryPollMs < 5000ULL) {
        return;
    }
    ctx.lastBatteryPollMs = nowMs;
    RefreshHomeStorageCache(ctx.internalStorage, ctx.sdStorage, ctx.telemetryCache);
    if (ctx.simDevice.batteryOverride) {
        return;
    }
    const platform::PowerStatus powerStatus = ctx.power.Status();
    const bool becameCharging = (!ctx.simDevice.batteryCharging && powerStatus.isCharging);
    ctx.simDevice.batteryPercent = powerStatus.batteryPercent;
    ctx.simDevice.batteryCharging = powerStatus.isCharging;
    if (becameCharging && ctx.power.IsDisplayOn()) {
        ctx.activeFeedback->ShowChargingHud(ctx.simDevice.batteryPercent,
                                            ctx.settingsManager.Get().battery_saver_enabled,
                                            ctx.app.State().displayProfile);
    }
}

void UpdatePeriodicTelemetryAndChrome(LoopContext& ctx, const double emaRenderUs) {
    const uint64_t nowMs = ctx.clock.NowMs();
    if (nowMs - ctx.lastClockPollMs >= 1000ULL) {
        ctx.lastClockPollMs = nowMs;
        const auto& cfg = ctx.settingsManager.Get();
        const std::string clockText =
            FormatWallClockText(cfg.clock_24h, cfg.clock_timezone, cfg.clock_manual_offset_min);
        if (clockText != ctx.lastClockText) {
            ctx.lastClockText = clockText;
            ctx.telemetryCache.clockText = clockText;
            ctx.telemetryCache.dateText = FormatLocalDateShort();
            ctx.classicBar.SetClockText(clockText);
            ctx.wbBar.SetClockText(clockText);
        }
    }
    PollBatteryIfDue(ctx, nowMs);
    static uint64_t s_lastCpuUpdateMs = 0U;
    if (nowMs - s_lastCpuUpdateMs >= 500ULL) {
        s_lastCpuUpdateMs = nowMs;
        const double loadPct = std::min(100.0, (emaRenderUs / 16666.0) * 100.0);
        char cpuBuf[40]{};
        std::snprintf(cpuBuf, sizeof(cpuBuf), "%.0f%% (%.1f ms/f)", loadPct, emaRenderUs / 1000.0);
        ctx.states.settings.cpuRenderText = cpuBuf;
    }
}

void SyncFrameStatusAndBackdrop(LoopContext& ctx) {
    ctx.navigator.FlushPending();
    ctx.uiCtx.musicPresenter.SyncFromPlayback();
    const auto& cfg = ctx.settingsManager.Get();
    const bool batterySaverActive =
        cfg.battery_saver_enabled && !ctx.simDevice.batteryCharging &&
        ctx.simDevice.batteryPercent < 20U;
    ctx.states.music.animatedArtworkEnabled = cfg.animated_artwork_enabled && !batterySaverActive;
    ctx.states.music.displayAwake = ctx.power.IsDisplayOn();
    ctx.wbBar.SetDisplayAwake(ctx.power.IsDisplayOn());
    ctx.uiCtx.wbTheme.SetAccent(ctx.uiCtx.settingsState.accent);
    ctx.activeBar->SetPlaying(ctx.states.music.isPlaying);
    ctx.activeBar->SetSdMounted(ctx.states.music.sdAvailable);
    ctx.activeBar->SetHeadphonesConnected(ctx.simDevice.headphonesConnected);
    ctx.activeBar->SetBatteryCharging(ctx.simDevice.batteryCharging);
    ctx.activeBar->SetBatteryPercent(ctx.simDevice.batteryPercent);
    if (ctx.uiCtx.style == core::UiStyle::Modern) {
        const std::string curTitle =
            ctx.navigator.Current() != nullptr ? ctx.navigator.Current()->Title() : "";
        const bool isHome = (ctx.navigator.Depth() == 1U || curTitle == "Home");
        const bool isNowPlaying = (curTitle == "Now Playing");
        const bool homeDarkWallpaper =
            isHome && cfg.home_wallpaper != core::HomeWallpaper::None &&
            cfg.home_wallpaper != core::HomeWallpaper::CustomSd;
        ctx.wbBar.SetScreenBackdropContext(isHome || isNowPlaying,
                                           (isNowPlaying && ctx.states.music.sdAvailable) ||
                                               homeDarkWallpaper);
        ctx.wbBar.ApplyFloatingState(ctx.wbBar.IsFloatingOverlay());
    } else {
        ctx.wbBar.ApplyFloatingState(false);
    }
    ctx.activeBar->SetVolumePercent(ctx.app.State().volumePercent);
    ctx.activeBar->SetRestTimerText(ctx.workoutService.RestTimerBarText(),
                                    ctx.workoutService.IsRestPaused());
    ctx.navigator.SyncActive();
    CaptureGlassStatusBarBackdrop(ctx);
}

void DrainPendingInputToggles(LoopContext& ctx, const bool isPoweredOff) {
    platform::StorageFaultToggle fault{};
    while (ctx.input.ConsumeStorageFaultToggle(fault)) {
        if (!isPoweredOff) {
            ProcessStorageFaultToggle(ctx, fault);
        }
    }
    platform::DeviceStateToggle devToggle{};
    while (ctx.input.ConsumeDeviceStateToggle(devToggle)) {
        if (!isPoweredOff) {
            ProcessDeviceStateToggle(ctx, devToggle);
        }
    }
}

}  // namespace

void RunEventLoop(platform::WindowsClock& clock, platform::WindowsDisplay& display,
                  platform::WindowsInput& input, platform::WindowsPowerManager& power,
                  platform::WindowsInternalStorage& internalStorage,
                  platform::WindowsRemovableStorage& sdStorage,
                  core::MusicLibraryService& musicLibrary, core::PlaybackService& playback,
                  core::WorkoutService& workoutService,
                  core::WorkoutTransferService& workoutTransfer,
                  WorkbenchLoadingOverlay& loadingOverlay,
                  core::SettingsManager& settingsManager, SettingsPresenter& settingsPresenter,
                  core::LogCapture& logCapture, core::RotatingFileLogSink& fileSink,
                  core::App& app, StatusBar& classicBar, WorkbenchStatusBar& wbBar,
                  IUiFeedback& wbFeedback, IUiFeedback& nullFeedback, Navigator& navigator,
                  LiveStates& states, SimDeviceState& simDevice, UiFactoryContext& uiCtx,
                  PendingUiTasks& pending, const AppRegistry& appRegistry, IAppHost& appHost,
                  MediaSessionRouter& mediaRouter, std::function<void()> onOpenNowPlaying,
                  std::function<void()> onShuffleSongs,
                  std::function<void(uint8_t)> onExternalVolumeChanged,
                  HomeTelemetryCache& telemetryCache) {
    core::events::HardwareEventTranslator hwTranslator;
    core::events::SystemBus sysBus;
    DesktopBusCtx busCtx{};
    LoopContext ctx{clock,           display,         input,
                    power,           internalStorage, sdStorage,
                    musicLibrary,    playback,        workoutService,
                    workoutTransfer, loadingOverlay,  settingsManager,
                    logCapture,      fileSink,        app,
                    classicBar,      wbBar,           wbFeedback,
                    nullFeedback,    navigator,       states,
                    simDevice,       uiCtx,           pending,
                    appRegistry,     appHost,         mediaRouter,
                    std::move(onOpenNowPlaying), std::move(onShuffleSongs),
                    std::move(onExternalVolumeChanged),
                    telemetryCache,  hwTranslator,    sysBus,
                    busCtx};
    ctx.activeBar = &ActivateUiChrome(uiCtx.style, classicBar, wbBar, navigator);
    ctx.activeFeedback = (uiCtx.style == core::UiStyle::Modern) ? &wbFeedback : &nullFeedback;
    const platform::PowerStatus initialPwr = power.Status();
    simDevice.batteryPercent = initialPwr.batteryPercent;
    simDevice.batteryCharging = initialPwr.isCharging;
    ctx.lastClockText = FormatWallClockText(settingsManager.Get().clock_24h,
                                             settingsManager.Get().clock_timezone,
                                             settingsManager.Get().clock_manual_offset_min);
    classicBar.SetClockText(ctx.lastClockText);
    wbBar.SetClockText(ctx.lastClockText);
    telemetryCache.clockText = ctx.lastClockText;
    telemetryCache.dateText = FormatLocalDateShort();
    RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
    ctx.wasDisplayOn = power.IsDisplayOn();
    ctx.activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
    ctx.activeBar->SetBatteryCharging(simDevice.batteryCharging);
    ctx.activeBar->SetBatteryPercent(simDevice.batteryPercent);
    ctx.activeBar->SetRestTimerText(workoutService.RestTimerBarText(),
                                    workoutService.IsRestPaused());
    ctx.lastTitle = FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
    display.SetTitle(ctx.lastTitle);

    hwTranslator.SetDetectDebounceMs(0U);  // SDL hotkeys are already debounced.
    hwTranslator.SeedDetectStates(sdStorage.GetInfo().available, simDevice.headphonesConnected,
                                  simDevice.batteryCharging, simDevice.batteryPercent);
    const auto sdInfo = sdStorage.GetInfo();
    sysBus.SeedState(core::events::SystemStateSnapshot{
        sdInfo.available, sdInfo.read_only, sdInfo.simulated_full, simDevice.headphonesConnected,
        simDevice.batteryCharging, simDevice.batteryPercent, power.IsDisplayOn(), false, 0});

    ShellHostController shellHost;
    shellHost.Attach(BuildDesktopHostBindings(ctx));

    uint64_t lastTickMs = clock.NowMs();
    ctx.lastClockPollMs = lastTickMs;
    ctx.lastBatteryPollMs = lastTickMs;
    double emaRenderUs = 0.0;

    while (true) {
        input.PumpSdlEvents();
        if (input.ConsumeQuitRequested()) {
            AbortActiveExportIfAny(ctx);
            workoutService.FlushCheckpoint();
            return;
        }
        if (pending.powerOff) {
            HandlePowerOffRequest(ctx);
        }
        if (pending.powerOn) {
            pending.powerOn = false;
            ExecutePowerOnSequence(clock, display, input, power, settingsManager, settingsPresenter,
                                   app, uiCtx, logCapture);
        }
        const bool isPoweredOff = (power.State() == platform::PowerState::Off);
        DrainPendingInputToggles(ctx, isPoweredOff);
        const uint64_t dtMs = clock.NowMs() - lastTickMs;
        lastTickMs += dtMs;
        if (!isPoweredOff) {
            TickPowerTimers(ctx, dtMs);
        }
        ProcessPendingMaintenanceAndExports(ctx);
        if (pending.styleSwitch) {
            ApplyDesktopStyleSwitch(ctx);
        }
        ApplyDisplayResizeIfRequested(ctx, isPoweredOff);
        if (!pending.wakeToast.empty() && power.IsDisplayOn()) {
            const std::string wakeMsg = pending.wakeToast;
            pending.wakeToast.clear();
            ctx.activeFeedback->ShowToast(wakeMsg, FeedbackKind::Info);
        }
        const auto renderStart = std::chrono::steady_clock::now();
        const uint32_t nextWaitMs = display.RenderTickMs();
        const double renderUs =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - renderStart)
                .count();
        emaRenderUs = (emaRenderUs == 0.0) ? renderUs : (emaRenderUs * 0.92 + renderUs * 0.08);
        UpdatePeriodicTelemetryAndChrome(ctx, emaRenderUs);
        SyncFrameStatusAndBackdrop(ctx);

        const std::string nextTitle =
            FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
        if (nextTitle != ctx.lastTitle) {
            ctx.lastTitle = nextTitle;
            display.SetTitle(ctx.lastTitle);
        }
        clock.SleepMs(std::clamp<uint32_t>(nextWaitMs, 1U, 5U));
    }
}

}  // namespace player::desktop
