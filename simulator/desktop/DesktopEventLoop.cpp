#include "DesktopEventLoop.hpp"

#include <algorithm>
#include <string>

#include "DesktopMaintenance.hpp"
#include "DesktopNavRouting.hpp"
#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"
#include "shell/ShellHostController.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::desktop {
using namespace player::presentation;

void RunEventLoop(player::platform::WindowsClock& clock, player::platform::WindowsDisplay& display,
                  player::platform::WindowsInput& input,
                  player::platform::WindowsPowerManager& power,
                  player::platform::WindowsInternalStorage& internalStorage,
                  player::platform::WindowsRemovableStorage& sdStorage,
                  player::core::MusicLibraryService& musicLibrary,
                  player::core::PlaybackService& playback,
                  player::core::WorkoutService& workoutService,
                  player::core::WorkoutTransferService& workoutTransfer,
                  WorkbenchLoadingOverlay& loadingOverlay,
                  player::core::SettingsManager& settingsManager,
                  SettingsPresenter& settingsPresenter,
                  player::core::LogCapture& logCapture,
                  player::core::RotatingFileLogSink& fileSink, player::core::App& app,
                  StatusBar& classicBar, WorkbenchStatusBar& wbBar, IUiFeedback& wbFeedback,
                  IUiFeedback& nullFeedback, Navigator& navigator, LiveStates& states,
                  SimDeviceState& simDevice, UiFactoryContext& uiCtx, PendingUiTasks& pending,
                  const AppRegistry& appRegistry, HomeTelemetryCache& telemetryCache) {
    IStatusBar* activeBar = &ActivateUiChrome(uiCtx.style, classicBar, wbBar, navigator);
    IUiFeedback* activeFeedback =
        (uiCtx.style == player::core::UiStyle::Modern) ? &wbFeedback : &nullFeedback;
    const player::platform::PowerStatus initialPwr = power.Status();
    simDevice.batteryPercent = initialPwr.batteryPercent;
    simDevice.batteryCharging = initialPwr.isCharging;
    std::string lastClockText = FormatWallClockText(
        settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
        settingsManager.Get().clock_manual_offset_min);
    classicBar.SetClockText(lastClockText);
    wbBar.SetClockText(lastClockText);
    telemetryCache.clockText = lastClockText;
    telemetryCache.dateText = FormatLocalDateShort();
    RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
    uint64_t sleepTimerAccumMs = 0;
    uint64_t idleOffAccumMs = 0;
    bool wasDisplayOn = power.IsDisplayOn();
    activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
    activeBar->SetBatteryCharging(simDevice.batteryCharging);
    activeBar->SetBatteryPercent(simDevice.batteryPercent);
    activeBar->SetRestTimerText(workoutService.RestTimerBarText(), workoutService.IsRestPaused());
    std::string lastTitle =
        FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
    display.SetTitle(lastTitle);

    // Shared 3-stage Phase 7 event pipeline (desktop parity with ESP32-S3 firmware).
    player::core::events::HardwareEventTranslator hwTranslator;
    player::core::events::SystemBus sysBus;
    hwTranslator.SetDetectDebounceMs(0U);  // SDL hotkeys are already debounced.
    hwTranslator.SeedDetectStates(sdStorage.GetInfo().available, simDevice.headphonesConnected,
                                  simDevice.batteryCharging, simDevice.batteryPercent);
    {
        player::core::events::SystemStateSnapshot snap{};
        const auto sd0 = sdStorage.GetInfo();
        snap.sdMounted = sd0.available;
        snap.sdReadOnly = sd0.read_only;
        snap.sdFull = sd0.simulated_full;
        snap.headphonesConnected = simDevice.headphonesConnected;
        snap.charging = simDevice.batteryCharging;
        snap.batteryPercent = simDevice.batteryPercent;
        snap.displayAwake = power.IsDisplayOn();
        sysBus.SeedState(snap);
    }
    struct DesktopBusCtx {
        bool pendingUnmount = false;
        bool pendingMount = false;
    } desktopBusCtx{};

    ShellHostController shellHost;
    ShellHostBindings hostBindings{};
    hostBindings.bus = &sysBus;
    hostBindings.app = &app;
    hostBindings.power = &power;
    hostBindings.settings = &settingsManager;
    hostBindings.musicPresenter = &uiCtx.musicPresenter;
    hostBindings.musicState = &states.music;
    hostBindings.activeBarPtr = &activeBar;
    hostBindings.handleInputEvents = false;
    hostBindings.isSdMounted = [&sdStorage]() { return sdStorage.GetInfo().available; };
    hostBindings.onBeforeSdUnmount = [&desktopBusCtx, &uiCtx]() {
        desktopBusCtx.pendingUnmount = true;
        uiCtx.musicPresenter.HandleStorageChanged();
    };
    hostBindings.onRequestSdMount = [&desktopBusCtx]() { desktopBusCtx.pendingMount = true; };
    hostBindings.onSdMountedUi = [&sdStorage, &internalStorage, &telemetryCache, &activeFeedback,
                                  &app]() {
        RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
        activeFeedback->ShowSdHud("microSD Mounted", "Library ready", FeedbackKind::Success,
                                  app.State().displayProfile);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") +
                    player::platform::WindowsRemovableStorage::FormatHudStatus(sdStorage.GetInfo()));
    };
    hostBindings.onSdRemovedUi = [&sdStorage, &internalStorage, &telemetryCache, &activeFeedback,
                                  &app]() {
        RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
        activeFeedback->ShowSdHud("microSD Removed", "Media paused", FeedbackKind::Error,
                                  app.State().displayProfile);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") +
                    player::platform::WindowsRemovableStorage::FormatHudStatus(sdStorage.GetInfo()));
    };
    hostBindings.onSdStatusChanged = [&sdStorage, &internalStorage, &telemetryCache, &uiCtx](
                                         bool readOnly, bool full) {
        const auto cur = sdStorage.GetInfo();
        if (readOnly != cur.read_only) {
            sdStorage.SetReadOnly(readOnly);
        }
        if (full != cur.simulated_full) {
            sdStorage.SetSimulatedFull(full);
        }
        uiCtx.musicPresenter.HandleStorageChanged();
        RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
        LogInfo("Storage.ToggleFault",
                std::string("SD -> ") +
                    player::platform::WindowsRemovableStorage::FormatHudStatus(sdStorage.GetInfo()));
    };
    hostBindings.onHeadphonesChanged = [&simDevice, &activeFeedback, &app](bool connected,
                                                                           bool pausedOnUnplug) {
        simDevice.headphonesConnected = connected;
        activeFeedback->ShowHeadphonesHud(
            connected,
            connected ? "Audio output switched"
                      : (pausedOnUnplug ? "Playback paused" : "Speaker active"),
            app.State().displayProfile);
        LogInfo("Device.Headphones", connected ? "Inserted" : "Removed");
    };
    hostBindings.onChargingChanged = [&simDevice, &power, &settingsManager, &activeFeedback,
                                      &app](bool charging, uint8_t batPct) {
        simDevice.batteryOverride = true;
        simDevice.batteryCharging = charging;
        if (charging && power.IsDisplayOn()) {
            activeFeedback->ShowChargingHud(batPct, settingsManager.Get().battery_saver_enabled,
                                            app.State().displayProfile);
        }
        LogInfo("Device.Charging", charging ? "Charging started" : "Charging stopped");
    };
    hostBindings.onBatteryChanged = [&simDevice](uint8_t batPct) {
        simDevice.batteryOverride = true;
        simDevice.batteryPercent = batPct;
        LogInfo("Device.Battery", std::to_string(batPct) + "%");
    };
    hostBindings.onLowBattery = [&power, &activeFeedback, &app](uint8_t batPct) {
        if (power.IsDisplayOn()) {
            activeFeedback->ShowLowBatteryHud(batPct, app.State().displayProfile);
        }
    };
    shellHost.Attach(std::move(hostBindings));

    uint64_t lastTickMs = clock.NowMs();
    uint64_t lastClockPollMs = lastTickMs;
    uint64_t lastBatteryPollMs = lastTickMs;

    while (true) {
        input.PumpSdlEvents();
        if (input.ConsumeQuitRequested()) {
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            workoutService.FlushCheckpoint();
            return;
        }

        if (pending.powerOff) {
            pending.powerOff = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            workoutService.FlushCheckpoint();
            playback.Stop();
            activeBar->SetPlaying(false);
            LogInfo("Power.State", "Powered OFF");
            fileSink.Flush();
        }
        if (pending.powerOn) {
            pending.powerOn = false;
            ExecutePowerOnSequence(clock, display, input, power, settingsManager, settingsPresenter,
                                   app, uiCtx, logCapture);
        }

        const bool isPoweredOff = (power.State() == player::platform::PowerState::Off);
        player::platform::StorageFaultToggle fault{};
        while (input.ConsumeStorageFaultToggle(fault)) {
            if (!isPoweredOff) {
                const auto cur = sdStorage.GetInfo();
                const uint64_t nowEv = clock.NowMs();
                if (fault == player::platform::StorageFaultToggle::ToggleMounted) {
                    player::core::events::RawHwEvent raw{};
                    raw.source = player::core::events::RawHwSource::SdCardDetect;
                    raw.value = cur.available ? 0 : 1;
                    raw.timestampMs = nowEv;
                    hwTranslator.Ingest(raw, sysBus);
                    hwTranslator.Tick(nowEv, sysBus);
                } else {
                    const bool nextRo =
                        (fault == player::platform::StorageFaultToggle::ToggleReadOnly)
                            ? !cur.read_only
                            : cur.read_only;
                    const bool nextFull =
                        (fault == player::platform::StorageFaultToggle::ToggleFull)
                            ? !cur.simulated_full
                            : cur.simulated_full;
                    player::core::events::RawHwEvent raw{};
                    raw.source = player::core::events::RawHwSource::SdFaultOverride;
                    raw.value = (nextRo ? 1 : 0) | (nextFull ? 2 : 0);
                    raw.timestampMs = nowEv;
                    hwTranslator.Ingest(raw, sysBus);
                    hwTranslator.Tick(nowEv, sysBus);
                    if (cur.available) {
                        if (fault == player::platform::StorageFaultToggle::ToggleReadOnly) {
                            activeFeedback->ShowSdHud(
                                nextRo ? "microSD Read-Only" : "microSD Writable",
                                nextRo ? "Exports paused" : "Ready for exports",
                                nextRo ? FeedbackKind::Warning : FeedbackKind::Success,
                                app.State().displayProfile);
                        } else {
                            activeFeedback->ShowSdHud(
                                nextFull ? "microSD Full" : "microSD Space OK",
                                nextFull ? "Free up space to export" : "Ready for exports",
                                nextFull ? FeedbackKind::Warning : FeedbackKind::Success,
                                app.State().displayProfile);
                        }
                    }
                }
                sysBus.DispatchPending();
                if (desktopBusCtx.pendingUnmount) {
                    desktopBusCtx.pendingUnmount = false;
                    sdStorage.SetMounted(false);
                    sysBus.PublishImmediate(player::core::events::SystemEvent::MakeSimple(
                        player::core::events::SystemEventKind::SdRemoved,
                        player::core::events::EventSeverity::Info, nowEv));
                }
                if (desktopBusCtx.pendingMount) {
                    desktopBusCtx.pendingMount = false;
                    sdStorage.SetMounted(true);
                    sysBus.PublishImmediate(player::core::events::SystemEvent::MakeSimple(
                        player::core::events::SystemEventKind::SdInserted,
                        player::core::events::EventSeverity::Info, nowEv));
                }
            }
        }

        player::platform::DeviceStateToggle devToggle{};
        while (input.ConsumeDeviceStateToggle(devToggle)) {
            if (!isPoweredOff) {
                const uint64_t nowEv = clock.NowMs();
                player::core::events::RawHwEvent raw{};
                raw.timestampMs = nowEv;
                if (devToggle == player::platform::DeviceStateToggle::ToggleHeadphones) {
                    raw.source = player::core::events::RawHwSource::HeadphoneDetect;
                    raw.value = simDevice.headphonesConnected ? 0 : 1;
                } else if (devToggle == player::platform::DeviceStateToggle::ToggleCharging) {
                    raw.source = player::core::events::RawHwSource::ChargeDetect;
                    raw.value = simDevice.batteryCharging ? 0 : 1;
                } else {
                    raw.source = player::core::events::RawHwSource::BatteryPercent;
                    raw.value = static_cast<int32_t>(NextBatteryLevel(simDevice.batteryPercent));
                }
                hwTranslator.Ingest(raw, sysBus);
                hwTranslator.Tick(nowEv, sysBus);
                sysBus.DispatchPending();
            }
        }

        const uint64_t dtMs = clock.NowMs() - lastTickMs;
        lastTickMs += dtMs;
        if (!isPoweredOff) {
            const auto& cfg = settingsManager.Get();
            const bool batterySaverActive =
                cfg.battery_saver_enabled && !simDevice.batteryCharging && simDevice.batteryPercent < 20U;
            power.SetBrightness(batterySaverActive ? std::min<uint8_t>(cfg.brightness, 40U)
                                                   : cfg.brightness);
            power.SetSleepTimeoutSeconds(
                (cfg.keep_awake_charging && simDevice.batteryCharging) ? 0U
                                                                       : cfg.sleep_timeout_seconds);
            states.workout.AdvanceMs(dtMs);
            workoutService.Tick(dtMs);
            power.Tick();
            const bool dispOnNow = power.IsDisplayOn();
            if (wasDisplayOn && !dispOnNow) {
                workoutService.FlushCheckpoint();
            }
            wasDisplayOn = dispOnNow;
            app.SetDisplayOn(dispOnNow);

            if (cfg.music_sleep_timer_min > 0U &&
                uiCtx.musicPresenter.PlaybackState() == player::core::PlaybackState::Playing) {
                sleepTimerAccumMs += dtMs;
                if (sleepTimerAccumMs >= static_cast<uint64_t>(cfg.music_sleep_timer_min) * 60000ULL) {
                    sleepTimerAccumMs = 0;
                    playback.Pause();
                    power.SetDisplayOn(false);
                    app.SetDisplayOn(false);
                    workoutService.FlushCheckpoint();
                    pending.wakeToast = "Sleep timer paused playback";
                }
            } else {
                sleepTimerAccumMs = 0;
            }
            // Active workout inhibits auto power-off during Display Sleep so rest timer survives.
            if (cfg.auto_power_off_min > 0U && !power.IsDisplayOn() &&
                !workoutService.HasActiveSession() &&
                uiCtx.musicPresenter.PlaybackState() != player::core::PlaybackState::Playing) {
                idleOffAccumMs += dtMs;
                if (idleOffAccumMs >= static_cast<uint64_t>(cfg.auto_power_off_min) * 60000ULL) {
                    idleOffAccumMs = 0;
                    power.RequestShutdown();
                    pending.powerOff = true;
                }
            } else {
                idleOffAccumMs = 0;
            }
        }

        if (pending.rebuildCache) {
            pending.rebuildCache = false;
            ExecuteCacheRebuild(display, app, uiCtx, *activeFeedback);
        }
        if (pending.clearCache) {
            pending.clearCache = false;
            ExecuteClearCache(musicLibrary, logCapture, *activeFeedback);
        }
        if (pending.exportLogs) {
            pending.exportLogs = false;
            ExecuteLogExport(display, app, sdStorage, logCapture, fileSink, *activeFeedback);
        }
        if (pending.clearLogs) {
            pending.clearLogs = false;
            ExecuteClearLogs(fileSink, *activeFeedback);
        }
        if (pending.cancelWorkoutExport) {
            pending.cancelWorkoutExport = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
                activeFeedback->ShowToast("Workout export cancelled", FeedbackKind::Info);
            }
        }
        if (pending.exportWorkoutJson || pending.exportWorkoutCsv) {
            const bool csv = pending.exportWorkoutCsv;
            pending.exportWorkoutJson = false;
            pending.exportWorkoutCsv = false;
            if (!workoutTransfer.IsExportActive()) {
                const auto nowUtc = MakeUtcWallClock();
                const uint64_t stamp = nowUtc.hasWallClock ? nowUtc.epochSecUtc : 0U;
                const auto begin = csv ? workoutTransfer.BeginExportCsv(
                                             stamp, workoutService.Prefs().useMetricUnits,
                                             workoutService.History())
                                       : workoutTransfer.BeginExportJson(
                                             stamp, workoutService.Exercises(),
                                             workoutService.Routines(),
                                             workoutService.History());
                if (!begin.ok) {
                    activeFeedback->ShowToast(
                        begin.errorMessage.empty()
                            ? player::core::WorkoutTransferService::FormatStorageFault(begin.error)
                            : begin.errorMessage,
                        FeedbackKind::Error);
                } else if (begin.done) {
                    activeFeedback->ShowToast("Exported: " + begin.outputPath,
                                              FeedbackKind::Success);
                } else {
                    loadingOverlay.ShowProgress(csv ? "Exporting CSV" : "Exporting Backup",
                                                "Writing to microSD...", begin.percent,
                                                app.State().displayProfile);
                }
            }
        }
        if (workoutTransfer.IsExportActive()) {
            const auto res = workoutTransfer.StepExport();
            loadingOverlay.UpdateProgress(res.percent, "Writing to microSD...");
            if (res.done) {
                loadingOverlay.Hide();
                if (res.ok) {
                    activeFeedback->ShowToast("Exported: " + res.outputPath,
                                              FeedbackKind::Success);
                } else {
                    activeFeedback->ShowToast(
                        res.errorMessage.empty()
                            ? player::core::WorkoutTransferService::FormatStorageFault(res.error)
                            : res.errorMessage,
                        FeedbackKind::Error);
                }
            }
        }
        if (pending.styleSwitch) {
            pending.styleSwitch = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            wbFeedback.HideToast();
            wbFeedback.HideVolumeHud();
            uiCtx.style = pending.requestedStyle;
            activeFeedback =
                (uiCtx.style == player::core::UiStyle::Modern) ? &wbFeedback : &nullFeedback;
            uiCtx.wbTheme.SetAccent(uiCtx.settingsState.accent);
            uiCtx.wbTheme.SetSurfaceStyle(uiCtx.settingsState.surfaceStyle);
            uiCtx.wbTheme.SetColorMode(uiCtx.settingsState.colorMode);
            uiCtx.wbTheme.SetLargeText(uiCtx.settingsState.largeText);
            uiCtx.wbTheme.ApplyLayout(app.State().displayProfile.layoutClass);
            uiCtx.classicTheme.SetColorMode(uiCtx.style == player::core::UiStyle::Modern
                                                ? uiCtx.settingsState.colorMode
                                                : player::core::ColorMode::Dark);
            uiCtx.classicTheme.SetLargeText(uiCtx.settingsState.largeText);
            uiCtx.wbTheme.SetStatusBarStyle(settingsManager.Get().status_bar_style);
            wbBar.SetAppearance(settingsManager.Get().status_bar_style,
                                settingsManager.Get().status_bar_tint);
            wbBar.RefreshThemeColors();
            activeBar = &ActivateUiChrome(uiCtx.style, classicBar, wbBar, navigator);
            activeBar->ApplyProfile(app.State().displayProfile);
            activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
            activeBar->SetBatteryCharging(simDevice.batteryCharging);
            activeBar->SetBatteryPercent(simDevice.batteryPercent);
            activeBar->SetRestTimerText(workoutService.RestTimerBarText(),
                                        workoutService.IsRestPaused());
            const bool motionOn = (uiCtx.style == player::core::UiStyle::Modern &&
                                   !settingsManager.Get().reduce_motion);
            motion::SetEnabled(motionOn);
            navigator.SetAnimationsEnabled(motionOn);
            navigator.ResetToRoot(MakeHomeRootScreen(navigator, uiCtx, appRegistry, settingsManager,
                                                     logCapture, simDevice, telemetryCache));
            LogInfo("UI.SwitchStyle",
                    std::string("Switched style -> ") + player::core::ToString(uiCtx.style));
        }

        uint16_t presetW = 0;
        uint16_t presetH = 0;
        if (input.ConsumeDisplayPreset(presetW, presetH)) {
            if (!isPoweredOff) {
                power.NotifyUserActivity();
                app.ApplyDisplayPreset(presetW, presetH);
                uiCtx.classicTheme.ApplyLayout(app.State().displayProfile.layoutClass);
                uiCtx.wbTheme.ApplyLayout(app.State().displayProfile.layoutClass);
                classicBar.ApplyProfile(app.State().displayProfile);
                wbBar.ApplyProfile(app.State().displayProfile);
                navigator.ResizeActive(app.State().displayProfile);
                LogInfo("Preset.Resize", std::to_string(app.State().displayProfile.width) + "x" +
                                             std::to_string(app.State().displayProfile.height) +
                                             " (" +
                                             player::core::DisplayProfile::LayoutClassName(
                                                 app.State().displayProfile.layoutClass) +
                                             ")");
            }
        }
        if (!pending.wakeToast.empty() && power.IsDisplayOn()) {
            const std::string msg = pending.wakeToast;
            pending.wakeToast.clear();
            activeFeedback->ShowToast(msg, FeedbackKind::Info);
        }

        const auto renderStart = std::chrono::steady_clock::now();
        const uint32_t nextWaitMs = display.RenderTickMs();
        const auto renderEnd = std::chrono::steady_clock::now();
        const double renderUs =
            std::chrono::duration<double, std::micro>(renderEnd - renderStart).count();
        static double s_emaRenderUs = 0.0;
        static uint64_t s_lastCpuUpdateMs = 0;
        s_emaRenderUs = (s_emaRenderUs == 0.0) ? renderUs : (s_emaRenderUs * 0.92 + renderUs * 0.08);
        const uint64_t nowMs = clock.NowMs();
        if (nowMs - lastClockPollMs >= 1000ULL) {
            lastClockPollMs = nowMs;
            const std::string clockText = FormatWallClockText(
                settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
                settingsManager.Get().clock_manual_offset_min);
            if (clockText != lastClockText) {
                lastClockText = clockText;
                telemetryCache.clockText = lastClockText;
                telemetryCache.dateText = FormatLocalDateShort();
                classicBar.SetClockText(lastClockText);
                wbBar.SetClockText(lastClockText);
            }
        }
        if (nowMs - lastBatteryPollMs >= 5000ULL) {
            lastBatteryPollMs = nowMs;
            RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
            if (!simDevice.batteryOverride) {
                const player::platform::PowerStatus pwr = power.Status();
                const bool becameCharging = (!simDevice.batteryCharging && pwr.isCharging);
                simDevice.batteryPercent = pwr.batteryPercent;
                simDevice.batteryCharging = pwr.isCharging;
                if (becameCharging && power.IsDisplayOn()) {
                    activeFeedback->ShowChargingHud(simDevice.batteryPercent,
                                                    settingsManager.Get().battery_saver_enabled,
                                                    app.State().displayProfile);
                }
            }
        }
        if (nowMs - s_lastCpuUpdateMs >= 500ULL) {
            s_lastCpuUpdateMs = nowMs;
            const double pct = std::min(100.0, (s_emaRenderUs / 16666.0) * 100.0);
            char cpuBuf[40]{};
            std::snprintf(cpuBuf, sizeof(cpuBuf), "%.0f%% (%.1f ms/f)", pct,
                          s_emaRenderUs / 1000.0);
            states.settings.cpuRenderText = cpuBuf;
        }
        navigator.FlushPending();
        uiCtx.musicPresenter.SyncFromPlayback();
        const bool batterySaverActive =
            settingsManager.Get().battery_saver_enabled && !simDevice.batteryCharging &&
            simDevice.batteryPercent < 20U;
        states.music.animatedArtworkEnabled =
            settingsManager.Get().animated_artwork_enabled && !batterySaverActive;
        states.music.displayAwake = power.IsDisplayOn();
        wbBar.SetDisplayAwake(power.IsDisplayOn());
        uiCtx.wbTheme.SetAccent(uiCtx.settingsState.accent);
        activeBar->SetPlaying(states.music.isPlaying);
        activeBar->SetSdMounted(states.music.sdAvailable);
        activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
        activeBar->SetBatteryCharging(simDevice.batteryCharging);
        activeBar->SetBatteryPercent(simDevice.batteryPercent);
        if (uiCtx.style == player::core::UiStyle::Modern) {
            const std::string curTitle =
                navigator.Current() != nullptr ? navigator.Current()->Title() : "";
            const bool isHome = (navigator.Depth() == 1U || curTitle == "Home");
            const bool isNp = (curTitle == "Now Playing");
            const bool homeHasDarkWallpaper =
                isHome && settingsManager.Get().home_wallpaper != player::core::HomeWallpaper::None &&
                settingsManager.Get().home_wallpaper != player::core::HomeWallpaper::CustomSd;
            const bool darkStage = (isNp && states.music.sdAvailable) || homeHasDarkWallpaper;
            wbBar.SetScreenBackdropContext(isHome || isNp, darkStage);
            wbBar.ApplyFloatingState(wbBar.IsFloatingOverlay());
        } else {
            wbBar.ApplyFloatingState(false);
        }
        activeBar->SetVolumePercent(app.State().volumePercent);
        activeBar->SetRestTimerText(workoutService.RestTimerBarText(),
                                    workoutService.IsRestPaused());
        navigator.SyncActive();

        // Capture Glass backdrop strip AFTER SyncActive() so wallpaper/artwork is already loaded.
        if (uiCtx.style == player::core::UiStyle::Modern && wbBar.IsFloatingOverlay() &&
            settingsManager.Get().status_bar_style == player::core::StatusBarStyle::Glass &&
            wbBar.Root() != nullptr) {
            const std::string curTitle =
                navigator.Current() != nullptr ? navigator.Current()->Title() : "";
            const bool isHome = (navigator.Depth() == 1U || curTitle == "Home");
            uint32_t sig = 2166136261U;
            auto mix = [&sig](uint32_t v) { sig = (sig ^ v) * 16777619U; };
            mix(static_cast<uint32_t>(isHome ? 1U : 2U));
            mix(static_cast<uint32_t>(settingsManager.Get().home_wallpaper));
            mix(static_cast<uint32_t>(settingsManager.Get().color_mode));
            mix(static_cast<uint32_t>(settingsManager.Get().surface_style));
            mix(static_cast<uint32_t>(settingsManager.Get().accent));
            mix(static_cast<uint32_t>(states.music.sdAvailable ? 1U : 0U));
            mix(static_cast<uint32_t>(app.State().displayProfile.width));
            mix(static_cast<uint32_t>(app.State().displayProfile.height));
            mix(static_cast<uint32_t>(settingsManager.Get().now_playing_layout));
            mix(static_cast<uint32_t>(states.music.animatedArtworkEnabled ? 1U : 0U));
            mix(static_cast<uint32_t>(states.music.displayAwake ? 1U : 0U));
            if (!isHome && states.music.HasAnyTracks()) {
                mix(states.music.CurrentTrack().id);
            }
            lv_obj_t* shellRoot = lv_obj_get_parent(wbBar.Root());
            lv_obj_t* contentHost = nullptr;
            if (shellRoot != nullptr) {
                const uint32_t n = lv_obj_get_child_count(shellRoot);
                for (uint32_t i = 0; i < n; ++i) {
                    lv_obj_t* ch = lv_obj_get_child(shellRoot, static_cast<int32_t>(i));
                    if (ch != wbBar.Root() && lv_obj_get_style_flex_grow(ch, LV_PART_MAIN) > 0) {
                        contentHost = ch;
                        break;
                    }
                }
            }
            if (contentHost != nullptr) {
                wbBar.CaptureGlassBackdrop(contentHost, sig);
            }
        }

        const std::string title =
            FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
        if (title != lastTitle) {
            lastTitle = title;
            display.SetTitle(lastTitle);
        }

        clock.SleepMs(std::clamp<uint32_t>(nextWaitMs, 1U, 5U));
    }
}

}  // namespace player::desktop
