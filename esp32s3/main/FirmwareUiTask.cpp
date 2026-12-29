#include "FirmwareNavRouting.hpp"
#include "FirmwareShellHost.hpp"
#include "FirmwareClockHelpers.hpp"
#include "FirmwareContext.hpp"
#include "FirmwareEventPump.hpp"
#include "FirmwareSettingsObserver.hpp"
#include "FirmwareTasks.hpp"
#include "QemuDebugBridge.hpp"

#include <lvgl.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#include "apps/WorkoutAppModule.hpp"
#include "board_config.hpp"
#include "common/components/StatusBar.hpp"
#include "common/fs/LvglStorageBridge.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "home/HomeScreen.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/ShellHostController.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "soc/uart_reg.h"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchUiFeedback.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutViewState.hpp"

namespace player::firmware {
namespace {
using namespace player::platform;
using namespace player::presentation;
constexpr const char* kTag = "ModernPlayer";
}  // namespace

void UiTask(void* arg) {
    auto* ctx = static_cast<FirmwareContext*>(arg);
    ctx->sysStats.RecordUiTaskStackHwm();
    RegisterTaskWdt();

    if (!ctx->display.Initialize()) {
        ESP_LOGE(kTag, "Display initialization failed; aborting UI task");
        ctx->sysStats.ClearUiTaskStackHwm();
        esp_task_wdt_delete(nullptr);
        vTaskDelete(nullptr);
        return;
    }
    ctx->input.Initialize();
    ctx->hwTranslator.SeedPowerHeldAtBoot(ctx->input.ReadInitialPowerHeld());
    {
        const auto pwrSt = ctx->power.Status();
        const bool sdInit = ctx->sdStorage.IsMounted();
        const bool hpInit = ctx->input.IsHeadphonesConnected();
        ctx->hwTranslator.SeedDetectStates(sdInit, hpInit, pwrSt.isCharging, pwrSt.batteryPercent);
        core::events::SystemStateSnapshot initSnap{};
        initSnap.sdMounted = sdInit;
        initSnap.headphonesConnected = hpInit;
        initSnap.charging = pwrSt.isCharging;
        initSnap.batteryPercent = pwrSt.batteryPercent;
        initSnap.displayAwake = ctx->power.IsDisplayOn();
        ctx->sysBus.SeedState(initSnap);
    }
#if PLAYER_BOARD_PROFILE_QEMU
    if (board::kSdCardDetectPin < 0 && board::kHeadphoneDetectPin < 0 &&
        board::kChargeDetectPin < 0) {
        ctx->hwTranslator.SetDetectDebounceMs(0U);
    }
    ESP_LOGI(kTag, "QEMU UART0 FIFO poller ready (j/k/e/b/Space/[/]/-+=/p/h/c/v/d/r)");
#endif
    ctx->power.ConfigurePowerManagement();

    {
    LvglStorageBridge sdBridge(ctx->sdStorage);
    sdBridge.Register();

    core::App app(ctx->clock, ctx->display);
    app.ApplyDisplayPreset(board::kDisplayWidth, board::kDisplayHeight);

    Theme classicTheme(app.State().displayProfile.layoutClass, core::AccentColor::Cyan);
    WorkbenchTheme wbTheme(app.State().displayProfile.layoutClass, core::AccentColor::Cyan);

    lv_obj_t* screen = lv_screen_active();
    lv_obj_add_style(screen, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(screen, false);

    lv_obj_t* root = lv_obj_create(screen);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(root, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(root, false);

    StatusBar classicBar(root, classicTheme, app.State().displayProfile);
    WorkbenchStatusBar wbBar(root, wbTheme, app.State().displayProfile);

    lv_obj_t* contentHost = lv_obj_create(root);
    lv_obj_set_width(contentHost, LV_PCT(100));
    lv_obj_set_flex_grow(contentHost, 1);
    lv_obj_add_style(contentHost, classicTheme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(contentHost, true, LV_PART_MAIN);
    lv_obj_set_scrollable(contentHost, false);

    WorkbenchToast toast(screen, wbTheme);
    WorkbenchVolumeHud volHud(screen, wbTheme);
    WorkbenchLoadingOverlay loadingOverlay(screen, wbTheme);

    MusicViewState musicState;
    WorkoutViewState workoutState;
    SettingsViewState settingsState;
    MusicPresenter musicPresenter(*ctx->musicLibrary, *ctx->playback, ctx->sdStorage, musicState);
    const core::LibraryStatus libStatus = musicPresenter.Initialize();
    ESP_LOGI(kTag, "MUSIC_LIB: status=%s tracks=%u sd=%d", core::ToString(libStatus),
             static_cast<unsigned>(musicPresenter.TotalTrackCount()),
             ctx->sdStorage.IsMounted() ? 1 : 0);
    SettingsPresenter settingsPresenter(*ctx->settingsManager, ctx->power, ctx->internalStorage,
                                        ctx->sdStorage, app, classicTheme, musicState,
                                        settingsState);
    settingsPresenter.SetSystemStats(&ctx->sysStats);
    settingsPresenter.ApplyLoadedSettings();

    const core::UserSettings& loaded = ctx->settingsManager->Get();
    const bool hasPsram = (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0U);
    wbTheme.SetAccent(loaded.accent);
    wbTheme.SetSurfaceStyle(ctx->bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                              : loaded.surface_style);
    wbTheme.SetColorMode(loaded.color_mode);
    wbTheme.SetStatusBarStyle(loaded.status_bar_style);
    wbTheme.SetLargeText(loaded.large_text);
    wbBar.SetAppearance(loaded.status_bar_style, loaded.status_bar_tint);
    wbBar.SetStatusVisibility(loaded.show_status_battery_pct, loaded.show_status_sd,
                              loaded.show_status_volume);
    wbBar.RefreshThemeColors();
    if (ctx->bootDiag.safeModeRecommended || !hasPsram) {
        musicState.animatedArtworkEnabled = false;
    }
    musicState.displayAwake = ctx->power.IsDisplayOn();
    wbBar.SetDisplayAwake(ctx->power.IsDisplayOn());
    SyncWorkoutPrefsFromSettings(loaded, *ctx->workoutService);

    bool useModern = (loaded.ui_style == core::UiStyle::Modern) &&
                     !ctx->bootDiag.safeModeRecommended;
    bool styleSwitchPending = false;
    core::UiStyle requestedUiStyle = useModern ? core::UiStyle::Modern : core::UiStyle::Classic;
    classicBar.SetVisible(!useModern);
    wbBar.SetVisible(useModern);

    UiFactoryContext uiCtx{useModern ? core::UiStyle::Modern : core::UiStyle::Classic,
                           app,
                           classicTheme,
                           wbTheme,
                           toast,
                           musicState,
                           workoutState,
                           settingsState,
                           musicPresenter,
                           settingsPresenter};
    uiCtx.loadingOverlay = &loadingOverlay;
    uiCtx.getLocalTzOffsetMin = &GetLocalUtcOffsetMinutes;
    uiCtx.onExportLogs = [ctx, &toast]() {
        const IoCmd cmd = IoCmd::ExportLogs;
        if (ctx->ioQueue == nullptr || xQueueSend(ctx->ioQueue, &cmd, 0) != pdTRUE) {
            ctx->logCapture.Warn("IO", "Log export skipped: queue unavailable or full");
            toast.Show("Export busy", ToastKind::Error);
        }
    };
    uiCtx.onRebuildCache = [ctx]() {
        ctx->rebuildCacheRequested.store(true, std::memory_order_release);
    };
    uiCtx.onClearCache = [ctx, &toast]() {
        if (ctx->playback) ctx->playback->Stop();
        const auto err = ctx->musicLibrary->ClearCache();
        toast.Show(err == StorageError::Ok ? "Cache cleared" : ToString(err),
                   err == StorageError::Ok ? ToastKind::Success : ToastKind::Error);
    };
    uiCtx.onClearLogs = [ctx, &toast]() {
        if (ctx->fileSink) {
            ctx->fileSink->ClearLogs();
            toast.Show("Logs cleared", ToastKind::Success);
        }
    };

    AppRegistry registry;
    MediaSessionRouter mediaRouter;
    IStatusBar* activeBar =
        useModern ? static_cast<IStatusBar*>(&wbBar) : static_cast<IStatusBar*>(&classicBar);
    Navigator navigator(app, ctx->input, classicTheme, *activeBar, contentHost);
    motion::SetEnabled(useModern && !loaded.reduce_motion);
    navigator.SetAnimationsEnabled(useModern && !loaded.reduce_motion);
    navigator.SetErrorCallback([ctx, &toast](const std::string& msg) {
        ctx->logCapture.Error("UI.Recovery", msg);
        toast.Show("Recovered from screen error", ToastKind::Error);
    });

    FirmwareSettingsObserver fwSettingsObserver(*ctx, wbTheme, classicTheme, wbBar, classicBar, toast, navigator,
                                                  musicState, hasPsram, useModern, styleSwitchPending,
                                                  requestedUiStyle, &FormatClockText);
    settingsPresenter.SetObserver(&fwSettingsObserver);

    auto openNowPlaying = [&]() { OpenFirmwareNowPlaying(navigator, uiCtx); };
    std::function<void(MusicCategory, const std::string&)> openMusicCategory;
    openMusicCategory = [&](MusicCategory cat, const std::string& filter) {
        navigator.QueuePush(UiScreenFactory::MakeMusicLibrary(
            uiCtx, cat, filter, openNowPlaying,
            [&openMusicCategory, cat](const std::string& sub) { openMusicCategory(cat, sub); },
            [&]() {
                navigator.QueuePush(
                    UiScreenFactory::MakePlaylistPicker(uiCtx, [&]() { navigator.QueuePop(); }));
            },
            [&]() { navigator.QueuePop(); }));
    };
    auto openAppById = [&](const char* appId) {
        OpenFirmwareAppById(appId, registry, navigator, uiCtx);
    };
    auto openWorkoutRoute = [&](WorkoutRoute route, bool pickForActive) {
        OpenFirmwareWorkoutRoute(route, pickForActive, ctx, navigator, uiCtx, registry, kTag);
    };

    MusicModuleCallbacks musicCbs{};
    musicCbs.onOpenNowPlaying = openNowPlaying;
    musicCbs.onShuffleSongs = [&]() {
        musicPresenter.ShuffleAll();
        openNowPlaying();
    };
    musicCbs.onMenuAction = [&](MusicMenuAction action) {
        switch (action) {
            case MusicMenuAction::NowPlaying: openNowPlaying(); return;
            case MusicMenuAction::Albums: openMusicCategory(MusicCategory::Albums, {}); return;
            case MusicMenuAction::Artists: openMusicCategory(MusicCategory::Artists, {}); return;
            case MusicMenuAction::Genres: openMusicCategory(MusicCategory::Genres, {}); return;
            case MusicMenuAction::AllSongs: openMusicCategory(MusicCategory::AllSongs, {}); return;
            case MusicMenuAction::RecentlyPlayed:
                openMusicCategory(MusicCategory::RecentlyPlayed, {});
                return;
            case MusicMenuAction::Playlists: openMusicCategory(MusicCategory::Playlists, {}); return;
            case MusicMenuAction::ShuffleAll:
                musicPresenter.ShuffleAll();
                openNowPlaying();
                return;
            case MusicMenuAction::RescanLibrary:
                musicPresenter.RescanLibrary();
                return;
        }
    };
    WorkoutModuleCallbacks workoutCbs{};
    workoutCbs.onOpenWorkout = [&]() { openAppById("workout"); };
    workoutCbs.onNavigate = [&](WorkoutRoute route) { openWorkoutRoute(route, false); };

    auto runWorkoutExport = [ctx, &toast](bool csv) {
        const auto nowUtc = MakeUtcWallClock();
        const uint64_t stamp = nowUtc.hasWallClock ? nowUtc.epochSecUtc : 0U;
        const auto res = csv ? ctx->workoutTransfer->ExportCsvSync(
                                   stamp, ctx->workoutService->Prefs().useMetricUnits,
                                   ctx->workoutService->History())
                             : ctx->workoutTransfer->ExportJsonSync(
                                   stamp, ctx->workoutService->Exercises(),
                                   ctx->workoutService->Routines(),
                                   ctx->workoutService->History());
        ESP_LOGI(kTag, "WKOUT_EXPORT: kind=%s err=%s path=%s", csv ? "csv" : "json",
                 ToString(res.error), res.outputPath.c_str());
        toast.Show(res.error == StorageError::Ok ? (csv ? "CSV exported" : "JSON exported")
                                                 : ToString(res.error),
                   res.error == StorageError::Ok ? ToastKind::Success : ToastKind::Error);
    };
    uiCtx.onExportWorkoutJson = [runWorkoutExport]() { runWorkoutExport(false); };
    uiCtx.onExportWorkoutCsv = [runWorkoutExport]() { runWorkoutExport(true); };
    uiCtx.onOpenWorkoutImport = [&openWorkoutRoute]() {
        openWorkoutRoute(WorkoutRoute::Transfer, false);
    };

    MusicAppModule musicModule(uiCtx, std::move(musicCbs));
    WorkoutAppModule workoutModule(uiCtx, std::move(workoutCbs), ctx->workoutService.get(),
                                   ctx->workoutTransfer.get());
    SettingsAppModule settingsModule(uiCtx);
    SystemSlotProviders systemProviders(wbTheme);
    registry.RegisterModule(&musicModule);
    registry.RegisterModule(&workoutModule);
    registry.RegisterModule(&settingsModule);
    for (IHomeSlotProvider* p : systemProviders.All()) {
        registry.RegisterSystemSlotProvider(p);
    }
    mediaRouter.RegisterDefault(musicModule.MediaSession());

    WorkbenchHomeCallbacks homeCbs{};
    homeCbs.onSelectApp = openAppById;
    homeCbs.onSelectEntry = [&](core::ShellEntry entry) {
        const char* id = (entry == core::ShellEntry::Music)
                             ? "music"
                             : ((entry == core::ShellEntry::Workout) ? "workout" : "settings");
        openAppById(id);
    };
#if PLAYER_BOARD_PROFILE_QEMU
    navigator.SetNavigationLogCallback(
        [](const std::string& msg) { ESP_LOGI(kTag, "NAV: %s", msg.c_str()); });
    navigator.SetEventLogCallback([](InputEvent ev) {
        ESP_LOGI(kTag, "EVT: %s", core::App::InputEventName(ev));
    });
#endif
    FwBusFlags busCtx{};
    ShellHostController shellHost;
    AttachFirmwareShellHost(shellHost, ctx, app, musicPresenter, musicState, mediaRouter,
                            settingsPresenter, activeBar, wbBar, classicBar, volHud, busCtx, kTag);

    navigator.SetInputInterceptCallback([](InputEvent) -> bool { return false; });
    homeCbs.onOpenNowPlaying = [&]() {
        navigator.QueuePush(UiScreenFactory::MakeNowPlaying(
            uiCtx, [&]() { navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx)); },
            [&navigator]() { navigator.QueuePop(); }));
    };
    homeCbs.onShuffleSongs = [&]() {
        musicPresenter.ShuffleAll();
        homeCbs.onOpenNowPlaying();
    };
    homeCbs.onGetSlotProviderId = [ctx](HomeSlotKey key) {
        return GetConfiguredSlotId(ctx->settingsManager->Get(), key);
    };
    homeCbs.onSaveSlotProviderId = [ctx](HomeSlotKey key, const std::string& id) {
        core::UserSettings next = ctx->settingsManager->Get();
        SetConfiguredSlotId(next, key, id);
        ctx->settingsManager->Update(next);
        ctx->settingsManager->Save();
    };
    auto makeHomeScreen = [&]() -> std::unique_ptr<IScreen> {
        if (useModern) {
            return std::make_unique<WorkbenchHomeScreen>(
                app, wbTheme, musicState, workoutState, settingsState, &musicPresenter, homeCbs,
                &registry);
        }
        auto classicHome = std::make_unique<HomeScreen>(app, classicTheme, musicState);
        classicHome->SetEntrySelectedCallback(homeCbs.onSelectEntry);
        return classicHome;
    };
    navigator.ResetToRoot(makeHomeScreen());

    uint64_t lastTickMs = ctx->clock.NowMs();
    uint64_t lastTelemetryMs = lastTickMs;
    uint64_t lastHeartbeatMs = lastTickMs;
    uint64_t idleOffAccumMs = 0ULL;
    uint64_t bootStartMs = lastTickMs;
#if PLAYER_BOARD_PROFILE_QEMU
    InitQemuHostBridge(kTag);
#endif
    ESP_LOGI(kTag, "UiTask loop started | FreeSRAM=%uB | MinSRAM=%uB",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));

    while (!ctx->shutdownRequested.load(std::memory_order_acquire)) {
        const uint64_t nowMs = ctx->clock.NowMs();
        const uint64_t dtMs = (nowMs >= lastTickMs) ? (nowMs - lastTickMs) : 0ULL;
        lastTickMs = nowMs;

#if PLAYER_BOARD_PROFILE_QEMU
        PollQemuConsoleKeys(*ctx, kTag);
        PollQemuHostBridge(*ctx, kTag);
#endif
        PollFirmwareInputs(*ctx, nowMs);
        ctx->sysBus.DispatchPending();
        if (busCtx.pendingSdUnmount) {
            busCtx.pendingSdUnmount = false;
            ctx->sdStorage.Unmount();
            ctx->sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
                core::events::SystemEventKind::SdRemoved, core::events::EventSeverity::Info,
                nowMs));
            ESP_LOGI(kTag, "SD_STATE: mounted=0");
        }
        auto handlePendingSdMount = [&]() {
            busCtx.pendingSdMount = false;
            const bool mounted = ctx->sdStorage.TryMount();
            if (mounted) {
                ctx->sysBus.PublishImmediate(core::events::SystemEvent::MakeSimple(
                    core::events::SystemEventKind::SdInserted, core::events::EventSeverity::Info,
                    nowMs));
            } else {
                volHud.ShowSdStatus("SD Card", "Not found", 0xFF9F0AU, false,
                                    app.State().displayProfile);
            }
            ESP_LOGI(kTag, "SD_STATE: mounted=%d tracks=%u", mounted ? 1 : 0,
                     static_cast<unsigned>(musicPresenter.TotalTrackCount()));
        };
        if (busCtx.pendingSdMount) {
            handlePendingSdMount();
        }
        if (ctx->rebuildCacheRequested.exchange(false, std::memory_order_acq_rel)) {
            ctx->playback->Stop();
            const auto st = musicPresenter.RescanLibrary();
            toast.Show(st == core::LibraryStatus::Ok ? "Cache rebuilt" : "Cache rebuild failed",
                       st == core::LibraryStatus::Ok ? ToastKind::Success : ToastKind::Error);
        }
        ctx->workoutService->Tick(dtMs);
        ctx->power.Tick();
        const bool dispOnNow = ctx->power.IsDisplayOn();
        app.SetDisplayOn(dispOnNow);
        musicState.displayAwake = dispOnNow;
        wbBar.SetDisplayAwake(dispOnNow);
        ctx->sysBus.SetDisplayAwake(dispOnNow);
        BootDiagnostics::MarkHealthyIfReady(nowMs - bootStartMs);
        if (ctx->shutdownRequested.load(std::memory_order_acquire)) {
            break;
        }

        const auto& cfg = ctx->settingsManager->Get();
        const bool batterySaverLow = cfg.battery_saver_enabled && !ctx->power.Status().isCharging &&
                                     ctx->power.Status().batteryPercent < 20U;
        musicState.animatedArtworkEnabled =
            cfg.animated_artwork_enabled && !batterySaverLow && hasPsram &&
            !ctx->bootDiag.safeModeRecommended;
        const bool canAutoPowerOff =
            cfg.auto_power_off_min > 0U && !ctx->power.IsDisplayOn() &&
            !ctx->workoutService->HasActiveSession() &&
            musicPresenter.PlaybackState() != core::PlaybackState::Playing;
        idleOffAccumMs = canAutoPowerOff ? (idleOffAccumMs + dtMs) : 0ULL;
        const bool idleExpired =
            canAutoPowerOff &&
            idleOffAccumMs >= static_cast<uint64_t>(cfg.auto_power_off_min) * 60000ULL;
        if (idleExpired) {
            ctx->shutdownRequested.store(true, std::memory_order_release);
            break;
        }

        if (styleSwitchPending) {
            styleSwitchPending = false;
            const auto& scfg = ctx->settingsManager->Get();
            useModern = (requestedUiStyle == core::UiStyle::Modern) &&
                        !ctx->bootDiag.safeModeRecommended;
            uiCtx.style = useModern ? core::UiStyle::Modern : core::UiStyle::Classic;
            wbTheme.SetAccent(scfg.accent);
            wbTheme.SetSurfaceStyle(ctx->bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                                      : scfg.surface_style);
            wbTheme.SetColorMode(scfg.color_mode);
            wbTheme.SetLargeText(scfg.large_text);
            wbTheme.SetStatusBarStyle(scfg.status_bar_style);
            classicTheme.SetColorMode(useModern ? scfg.color_mode : core::ColorMode::Dark);
            classicTheme.SetLargeText(scfg.large_text);
            wbBar.SetAppearance(scfg.status_bar_style, scfg.status_bar_tint);
            wbBar.RefreshThemeColors();
            classicBar.SetVisible(!useModern);
            wbBar.SetVisible(useModern);
            activeBar = useModern ? static_cast<IStatusBar*>(&wbBar)
                                  : static_cast<IStatusBar*>(&classicBar);
            navigator.SetStatusBar(*activeBar);
            const std::string clk = FormatClockText(scfg);
            activeBar->SetClockText(clk);
            SyncStatusBarFromSystemState(ctx->sysBus.State(), *activeBar);
            activeBar->SetPlaying(musicState.isPlaying);
            activeBar->SetVolumePercent(app.State().volumePercent);
            activeBar->SetRestTimerText(ctx->workoutService->RestTimerBarText(),
                                        ctx->workoutService->IsRestPaused());
            motion::SetEnabled(useModern && !scfg.reduce_motion);
            navigator.SetAnimationsEnabled(useModern && !scfg.reduce_motion);
            navigator.ResetToRoot(makeHomeScreen());
            ESP_LOGI(kTag, "UI_STYLE: %s", core::ToString(uiCtx.style));
        }

        const uint32_t nextWaitMs = ctx->display.RenderTickMs();
        navigator.FlushPending();
        musicPresenter.SyncFromPlayback();
        activeBar->SetSdMounted(musicState.sdAvailable);
        activeBar->SetPlaying(musicState.isPlaying);
        activeBar->SetVolumePercent(app.State().volumePercent);
        activeBar->SetRestTimerText(ctx->workoutService->RestTimerBarText(),
                                    ctx->workoutService->IsRestPaused());
        navigator.SyncActive();

#if PLAYER_BOARD_PROFILE_QEMU
        {
            static core::PlaybackState s_lastPb = core::PlaybackState::Stopped;
            static std::string s_lastTrack;
            static std::string s_lastStatusMsg;
            static int s_lastWkActive = -1;
            static int s_lastWkSaveErr = -1;
            static std::size_t s_lastWkHist = 999999U;
            const auto pbSt = musicPresenter.PlaybackState();
            const std::string curTitle =
                musicState.hasActiveTrack ? musicState.activeTrack.title : std::string{};
            if (pbSt != s_lastPb || curTitle != s_lastTrack) {
                s_lastPb = pbSt;
                s_lastTrack = curTitle;
                ESP_LOGI(kTag, "MEDIA: state=%s track=%s vol=%u", core::ToString(pbSt),
                         s_lastTrack.c_str(), static_cast<unsigned>(app.State().volumePercent));
            }
            const bool statusChanged = (musicState.statusMessage != s_lastStatusMsg);
            if (statusChanged) {
                s_lastStatusMsg = musicState.statusMessage;
            }
            if (statusChanged && !s_lastStatusMsg.empty()) {
                ESP_LOGI(kTag, "MEDIA_ERR: %s (FreeSRAM=%uB Largest=%uB)", s_lastStatusMsg.c_str(),
                         static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                         static_cast<unsigned>(
                             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
            }
            const int wkActive = ctx->workoutService->HasActiveSession() ? 1 : 0;
            const int wkSaveErr = ctx->workoutService->SaveFailed() ? 1 : 0;
            const std::size_t wkHist = ctx->workoutService->History().size();
            if (wkActive != s_lastWkActive || wkSaveErr != s_lastWkSaveErr ||
                wkHist != s_lastWkHist) {
                s_lastWkActive = wkActive;
                s_lastWkSaveErr = wkSaveErr;
                s_lastWkHist = wkHist;
                ESP_LOGI(kTag, "WKOUT_STATE: active=%d unsaved=%d saveErr=%d history=%u",
                         wkActive, ctx->workoutService->HasUnsavedChanges() ? 1 : 0, wkSaveErr,
                         static_cast<unsigned>(wkHist));
            }
        }
#endif

        if (!ctx->shutdownRequested.load(std::memory_order_acquire) &&
            (nowMs - lastTelemetryMs) >= 1000ULL) {
            lastTelemetryMs = nowMs;
            const std::string clk = FormatClockText(cfg);
            wbBar.SetClockText(clk);
            classicBar.SetClockText(clk);
            settingsPresenter.RefreshLiveTelemetry();
        }
        if (!ctx->shutdownRequested.load(std::memory_order_acquire) &&
            (nowMs - lastHeartbeatMs) >= 10000ULL) {
            lastHeartbeatMs = nowMs;
            const SystemStats s = ctx->sysStats.Sample();
            ESP_LOGI(kTag,
                     "HB | Reset=%s | SRAM=%u/%uKB | PSRAM=%u/%uKB | CPU=%u%% | Underruns=%u | "
                     "StackFree UI=%uB Aud=%uB IO=%uB | U0=%u",
                     s.resetReason,
                     static_cast<unsigned>(s.internalRamUsedBytes / 1024U),
                     static_cast<unsigned>(s.internalRamTotalBytes / 1024U),
                     static_cast<unsigned>(s.psramUsedBytes / 1024U),
                     static_cast<unsigned>(s.psramTotalBytes / 1024U),
                     static_cast<unsigned>(s.cpuUsagePercent),
                     static_cast<unsigned>(s.audioUnderruns),
                     static_cast<unsigned>(s.uiTaskStackFreeBytes),
                     static_cast<unsigned>(s.audioTaskStackFreeBytes),
                     static_cast<unsigned>(s.ioTaskStackFreeBytes),
                     static_cast<unsigned>(REG_READ(UART_STATUS_REG(0)) & UART_RXFIFO_CNT_M));
        }

        ctx->sysStats.RecordUiTaskStackHwm();
        esp_task_wdt_reset();
        ctx->clock.SleepMs(std::clamp<uint32_t>(nextWaitMs, 1U, 16U));
    }
    settingsPresenter.SetObserver(nullptr);
    }

    // Wait for Core-0 audio/IO tasks to finish cleanly (feeding TWDT) before flushing storage
    // so we never race an active SD export or cut power mid-write.
    ctx->shutdownRequested.store(true, std::memory_order_release);
    bool core0Clean = false;
    for (int i = 0; i < 400; ++i) {  // Up to 10s for blocking SD export / I2S teardown.
        if (ctx->audioTaskExited.load(std::memory_order_acquire) &&
            ctx->ioTaskExited.load(std::memory_order_acquire)) {
            core0Clean = true;
            break;
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    if (!core0Clean) {
        ESP_LOGW(kTag, "Core-0 tasks did not exit within 10s; forcing audio power-down");
        ctx->audioOutput.PowerDownForSleep();
    }

    // Orderly flush before entering Deep Sleep.
    ctx->workoutService->FlushCheckpoint();
    ctx->settingsManager->Save();
    if (ctx->fileSink) {
        ctx->fileSink->Flush();
    }
    ctx->sysStats.ClearUiTaskStackHwm();
    ctx->power.EnterDeepSleepNow();
    esp_task_wdt_delete(nullptr);
    vTaskDelete(nullptr);
}

}  // namespace player::firmware
