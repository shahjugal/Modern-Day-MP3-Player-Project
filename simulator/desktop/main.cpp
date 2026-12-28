#include <lvgl.h>

#include <filesystem>
#include <memory>
#include <string>

#include "DesktopEventLoop.hpp"
#include "DesktopInputPolicy.hpp"
#include "DesktopMaintenance.hpp"
#include "DesktopNavRouting.hpp"
#include "DesktopShellHelpers.hpp"
#include "LocalDirectoryStorage.hpp"
#include "WindowsAudio.hpp"
#include "WindowsSystemStats.hpp"
#include "shell/ShellHostController.hpp"
#include "application/logging/ConsoleLogSink.hpp"
#include "application/music/MultiCodecDecoder.hpp"
#include "application/workout/WorkoutStore.hpp"
#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#include "apps/WorkoutAppModule.hpp"
#include "common/fs/LvglStorageBridge.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace {
using namespace player::desktop;
using namespace player::presentation;

void RunSimulator(player::platform::WindowsClock& clock, player::platform::WindowsDisplay& display,
                  player::platform::WindowsInput& input,
                  player::platform::WindowsPowerManager& power,
                  player::platform::WindowsInternalStorage& internalStorage,
                  player::platform::WindowsRemovableStorage& sdStorage,
                  player::core::LogCapture& logCapture,
                  player::core::RotatingFileLogSink& fileSink,
                  player::core::SettingsManager& settingsManager,
                  player::core::MusicLibraryService& musicLibrary,
                  player::core::PlaybackService& playback,
                  player::platform::WindowsAudio& audioOutput, player::core::App& app,
                  Theme& classicTheme, WorkbenchTheme& wbTheme, lv_obj_t* root,
                  lv_obj_t* contentHost, std::unique_ptr<BootScreen> boot) {
    AnimateBootStage(boot.get(), clock, display, &input, "Preparing interface...");
    StatusBar classicBar(root, classicTheme, app.State().displayProfile);
    WorkbenchStatusBar wbBar(root, wbTheme, app.State().displayProfile);
    lv_obj_move_to_index(contentHost, 2);
    WorkbenchToast toast(lv_screen_active(), wbTheme);
    WorkbenchVolumeHud volHud(lv_screen_active(), wbTheme);
    WorkbenchLoadingOverlay loadingOverlay(lv_screen_active(), wbTheme);
    WorkbenchUiFeedback wbFeedback(toast, volHud, loadingOverlay);
    NullUiFeedback nullFeedback;

    LiveStates states;
    SimDeviceState simDevice;
    player::platform::WindowsSystemStats sysStats;
    // Declare Workout services before WorkoutAppModule & Navigator for safe reverse destruction.
    player::core::WorkoutStore workoutStore(internalStorage);
    player::core::WorkoutTransferService workoutTransfer(workoutStore, sdStorage);
    player::core::WorkoutService workoutService(
        workoutStore, &MakeUtcWallClock,
        [&audioOutput](player::platform::SfxKind k) { audioOutput.PlaySfx(k); });
    workoutService.Init();
    if (workoutService.CorruptCheckpointQuarantined()) {
        LogInfo("Workout.Recovery", "Quarantined corrupt active session checkpoint");
    }
    MusicPresenter musicPresenter(musicLibrary, playback, sdStorage, states.music);
    SettingsPresenter settingsPresenter(settingsManager, power, internalStorage, sdStorage, app,
                                        classicTheme, states.music, states.settings);
    settingsPresenter.SetSystemStats(&sysStats);

    Navigator* navPtr = nullptr;
    auto prevClickSound = std::make_shared<player::core::KeyClickSound>(
        settingsManager.Get().key_click_sound);
    auto applyPolicySettings = [&settingsManager, &input, &wbTheme, &classicTheme, &playback,
                                &fileSink, &states, &audioOutput, &workoutService, &navPtr,
                                prevClickSound]() {
        const auto& cfg = settingsManager.Get();
        input.SetLongPressThresholdMs(cfg.long_press_ms);
        wbTheme.SetLargeText(cfg.large_text);
        classicTheme.SetLargeText(cfg.large_text);
        const bool motionOn = (cfg.ui_style == player::core::UiStyle::Modern && !cfg.reduce_motion);
        motion::SetEnabled(motionOn);
        if (navPtr != nullptr) {
            navPtr->SetAnimationsEnabled(motionOn);
        }
        lv_display_t* disp = lv_display_get_default();
        if (disp != nullptr) {
            lv_display_set_rotation(disp, cfg.screen_rotated ? LV_DISPLAY_ROTATION_180
                                                             : LV_DISPLAY_ROTATION_0);
        }
        playback.SetAudioOptions(cfg.eq_preset, cfg.audio_balance, cfg.mono_audio,
                                 cfg.music_crossfade_sec);
        // Never call SetSfxEnabled(false) here — toggling any policy setting while key clicks
        // are Off must not call ResetVoicesUnsafe() and kill active Workout beeps/chimes.
        const bool keyClickOn = (cfg.key_click_sound != player::core::KeyClickSound::Off);
        if (cfg.key_click_sound != *prevClickSound && keyClickOn) {
            audioOutput.PlayKeyClick(static_cast<uint8_t>(cfg.key_click_sound));
        }
        *prevClickSound = cfg.key_click_sound;
        fileSink.SetAutoPrune(cfg.log_auto_prune);
        states.music.experimentalListThumbnails = cfg.experimental_list_thumbnails;
        states.workout.defaultRestSec = cfg.workout_rest_seconds;
        states.workout.useMetricUnits = cfg.workout_unit_metric;
        states.workout.preferCsvExport =
            (cfg.workout_export_format == player::core::WorkoutExportFormat::Csv);
        SyncWorkoutPrefsFromSettings(cfg, workoutService);
    };

    PendingUiTasks pending;
    struct ShellSettingsObserver final : ISettingsObserver {
        MusicPresenter& musicPresenter;
        player::core::LogCapture& logCapture;
        player::core::SettingsManager& settingsManager;
        player::core::MusicLibraryService& musicLibrary;
        player::core::RotatingFileLogSink& fileSink;
        player::platform::WindowsInternalStorage& internalStorage;
        WorkbenchTheme& wbTheme;
        Theme& classicTheme;
        WorkbenchStatusBar& wbBar;
        StatusBar& classicBar;
        IUiFeedback& wbFeedback;
        PendingUiTasks& pending;
        std::function<void()> applyPolicy;

        ShellSettingsObserver(MusicPresenter& mp, player::core::LogCapture& lc,
                              player::core::SettingsManager& sm,
                              player::core::MusicLibraryService& ml,
                              player::core::RotatingFileLogSink& fs,
                              player::platform::WindowsInternalStorage& is, WorkbenchTheme& wt,
                              Theme& ct, WorkbenchStatusBar& wb, StatusBar& cb, IUiFeedback& fb,
                              PendingUiTasks& p, std::function<void()> ap)
            : musicPresenter(mp),
              logCapture(lc),
              settingsManager(sm),
              musicLibrary(ml),
              fileSink(fs),
              internalStorage(is),
              wbTheme(wt),
              classicTheme(ct),
              wbBar(wb),
              classicBar(cb),
              wbFeedback(fb),
              pending(p),
              applyPolicy(std::move(ap)) {}

        void OnVolumeApplied(uint8_t volume) override { musicPresenter.SetVolume(volume); }
        void OnUiStyleChanged(player::core::UiStyle nextStyle) override {
            pending.requestedStyle = nextStyle;
            pending.styleSwitch = true;
        }
        void OnLogCaptureLevelChanged(player::core::LogCaptureLevel level) override {
            logCapture.SetCaptureLevel(level);
            LogInfo("Settings.LogLevel",
                    std::string("Capture level -> ") + player::core::ToString(level));
        }
        void OnHomeWallpaperChanged(player::core::HomeWallpaper wp) override {
            LogInfo("Settings.Wallpaper",
                    std::string("Wallpaper -> ") + player::core::ToString(wp));
        }
        void OnSurfaceStyleChanged(player::core::SurfaceStyle style) override {
            wbTheme.SetSurfaceStyle(style);
            LogInfo("Settings.Surface",
                    std::string("Surface -> ") + player::core::ToString(style));
        }
        void OnColorModeChanged(player::core::ColorMode mode) override {
            wbTheme.SetColorMode(mode);
            classicTheme.SetColorMode(settingsManager.Get().ui_style ==
                                              player::core::UiStyle::Modern
                                          ? mode
                                          : player::core::ColorMode::Dark);
            wbBar.RefreshThemeColors();
            LogInfo("Settings.ColorMode",
                    std::string("Mode -> ") + player::core::ToString(mode));
        }
        void OnAccentChanged(player::core::AccentColor) override {
            wbBar.RefreshThemeColors();
        }
        void OnClockSettingsChanged() override {
            const std::string text = FormatWallClockText(
                settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
                settingsManager.Get().clock_manual_offset_min);
            classicBar.SetClockText(text);
            wbBar.SetClockText(text);
        }
        void OnStatusOptionsChanged() override {
            const auto& cfg = settingsManager.Get();
            wbTheme.SetStatusBarStyle(cfg.status_bar_style);
            wbBar.SetAppearance(cfg.status_bar_style, cfg.status_bar_tint);
            wbBar.SetStatusVisibility(cfg.show_status_battery_pct, cfg.show_status_sd,
                                      cfg.show_status_volume);
            classicBar.SetStatusVisibility(cfg.show_status_sd);
        }
        void OnPolicySettingsChanged() override {
            if (applyPolicy) {
                applyPolicy();
            }
        }
        void OnFactoryReset() override {
            musicLibrary.ClearCache();
            fileSink.ClearLogs();
            internalStorage.RemoveFile(kUiStatePath);
        }
        void OnToast(const std::string& msg, int kind) override {
            if (settingsManager.Get().ui_style == player::core::UiStyle::Modern) {
                wbFeedback.ShowToast(msg, kind == 1 ? FeedbackKind::Success : FeedbackKind::Info);
            }
        }
        void OnSaveError(const std::string& msg) override {
            logCapture.Error("Settings.Save", msg);
        }
    } settingsObserver(musicPresenter, logCapture, settingsManager, musicLibrary, fileSink,
                       internalStorage, wbTheme, classicTheme, wbBar, classicBar, wbFeedback,
                       pending, applyPolicySettings);

    settingsPresenter.SetObserver(&settingsObserver);
    settingsPresenter.ApplyLoadedSettings();
    applyPolicySettings();
    wbTheme.SetSurfaceStyle(settingsManager.Get().surface_style);
    wbTheme.SetColorMode(settingsManager.Get().color_mode);
    classicTheme.SetColorMode(settingsManager.Get().ui_style == player::core::UiStyle::Modern
                                  ? settingsManager.Get().color_mode
                                  : player::core::ColorMode::Dark);
    wbTheme.SetStatusBarStyle(settingsManager.Get().status_bar_style);
    wbBar.SetAppearance(settingsManager.Get().status_bar_style,
                        settingsManager.Get().status_bar_tint);
    wbBar.RefreshThemeColors();
    pending.requestedStyle = settingsManager.Get().ui_style;
    pending.styleSwitch = false;

    AnimateBootStage(boot.get(), clock, display, &input, "Validating library...");
    const player::core::LibraryStatus musicStatus =
        musicPresenter.Initialize([&boot, &clock, &display, &input](const char* stage) {
            AnimateBootStage(boot.get(), clock, display, &input, stage);
        });
    LogInfo("Settings.Load",
            std::string("Load: ") + player::core::ToString(settingsManager.LastLoadStatus()) +
                " | Accent: " + player::core::ToString(settingsManager.Get().accent) +
                " | Bright: " + std::to_string(settingsManager.Get().brightness) +
                "% | Vol: " + std::to_string(settingsManager.Get().volume) +
                "% | GIF: " + (settingsManager.Get().animated_artwork_enabled ? "ON" : "OFF") +
                " | UI: " + player::core::ToString(settingsManager.Get().ui_style) +
                " | Log: " + player::core::ToString(settingsManager.Get().log_capture_level) +
                " | WP: " + player::core::ToString(settingsManager.Get().home_wallpaper) +
                " | Surface: " + player::core::ToString(settingsManager.Get().surface_style));
    LogInfo("Music.Init", std::string("Status: ") + player::core::ToString(musicStatus) +
                              " | Tracks: " + std::to_string(musicPresenter.TotalTrackCount()) +
                              " | Paged: " + (musicPresenter.IsPagedLibrary() ? "YES" : "NO") +
                              " | Playlists: " + std::to_string(states.music.playlists.size()));

    UiFactoryContext uiCtx{settingsManager.Get().ui_style,
                           app,
                           classicTheme,
                           wbTheme,
                           toast,
                           states.music,
                           states.workout,
                           states.settings,
                           musicPresenter,
                           settingsPresenter,
                           [&pending]() { pending.rebuildCache = true; },
                           [&pending]() { pending.exportLogs = true; },
                           [&pending]() { pending.clearCache = true; },
                           [&pending]() { pending.clearLogs = true; },
                           [&sdStorage](std::vector<uint8_t>& outBytes) {
                               constexpr std::size_t kMaxBytes = 1024U * 1024U;
                               if (sdStorage.ReadFile("Wallpapers/wallpaper.jpg", outBytes,
                                                      kMaxBytes) ==
                                   player::platform::StorageError::Ok) {
                                   return true;
                               }
                               return sdStorage.ReadFile("Wallpapers/wallpaper.png", outBytes,
                                                         kMaxBytes) ==
                                      player::platform::StorageError::Ok;
                           },
                           &loadingOverlay,
                           [&pending]() { pending.exportWorkoutJson = true; },
                           [&pending]() { pending.exportWorkoutCsv = true; },
                           {},
                           &GetLocalUtcOffsetMinutes};

    // Declare router, registry, modules, and system providers BEFORE Navigator so reverse stack
    // destruction always destroys active WorkbenchHomeScreen views before any module/provider.
    HomeTelemetryCache telemetryCache{};
    MediaSessionRouter mediaRouter;
    AppRegistry appRegistry;
    MusicModuleCallbacks musicModCbs{};
    musicModCbs.onOpenNowPlaying = [&navPtr, &uiCtx]() {
        if (navPtr != nullptr) {
            QueueNowPlaying(*navPtr, uiCtx);
        }
    };
    musicModCbs.onShuffleSongs = [&navPtr, &uiCtx]() {
        uiCtx.musicPresenter.ShuffleAll();
        if (navPtr != nullptr) {
            QueueNowPlaying(*navPtr, uiCtx);
        }
    };
    musicModCbs.onMenuAction = [&navPtr, &uiCtx](MusicMenuAction action) {
        if (navPtr != nullptr) {
            HandleMusicMenuAction(action, *navPtr, uiCtx);
        }
    };
    WorkoutModuleCallbacks workoutModCbs{};
    workoutModCbs.onOpenWorkout = [&navPtr, &uiCtx, &appRegistry]() {
        if (navPtr != nullptr) {
            QueueAppById("workout", appRegistry, *navPtr, uiCtx);
        }
    };
    workoutModCbs.onMenuAction = [&navPtr, &uiCtx](WorkoutMenuAction action) {
        if (navPtr != nullptr) {
            HandleWorkoutMenuAction(action, *navPtr, uiCtx.classicTheme, uiCtx.workoutState);
        }
    };
    workoutModCbs.onNavigate = [&navPtr, &uiCtx, &workoutService, &workoutTransfer,
                                &appRegistry](WorkoutRoute route) {
        if (navPtr != nullptr) {
            QueueWorkoutRoute(route, false, *navPtr, uiCtx, workoutService, workoutTransfer,
                              appRegistry);
        }
    };
    MusicAppModule musicModule(uiCtx, std::move(musicModCbs));
    WorkoutAppModule workoutModule(uiCtx, std::move(workoutModCbs), &workoutService,
                                   &workoutTransfer);
    SettingsAppModule settingsModule(uiCtx);
    SystemSlotProviders systemProviders(wbTheme);
    appRegistry.RegisterModule(&musicModule);
    appRegistry.RegisterModule(&workoutModule);
    appRegistry.RegisterModule(&settingsModule);
    for (IHomeSlotProvider* p : systemProviders.All()) {
        appRegistry.RegisterSystemSlotProvider(p);
    }
    mediaRouter.RegisterDefault(musicModule.MediaSession());
    uiCtx.onOpenWorkoutImport = [&navPtr, &uiCtx, &workoutService, &workoutTransfer,
                                 &appRegistry]() {
        if (navPtr != nullptr) {
            QueueWorkoutRoute(WorkoutRoute::Transfer, false, *navPtr, uiCtx, workoutService,
                              workoutTransfer, appRegistry);
        }
    };

    IStatusBar& initialBar =
        (uiCtx.style == player::core::UiStyle::Modern) ? static_cast<IStatusBar&>(wbBar)
                                                       : static_cast<IStatusBar&>(classicBar);
    Navigator navigator(app, input, classicTheme, initialBar, contentHost);
    navPtr = &navigator;
    {
        const bool motionOn = (uiCtx.style == player::core::UiStyle::Modern &&
                               !settingsManager.Get().reduce_motion);
        motion::SetEnabled(motionOn);
        navigator.SetAnimationsEnabled(motionOn);
    }
    navigator.SetInputInterceptCallback([&power, &app, &loadingOverlay, &settingsManager,
                                         &workoutTransfer,
                                         &pending](player::platform::InputEvent ev) {
        if (workoutTransfer.IsExportActive() && ev == player::platform::InputEvent::Back) {
            pending.cancelWorkoutExport = true;
            return true;
        }
        if (loadingOverlay.IsVisible() &&
            (IsWakeNavigationKey(ev) || IsTransportOrVolumeEvent(ev))) {
            return true;
        }
        const bool locked = settingsManager.Get().pocket_key_lock;
        return InterceptPowerAndWake(ev, power, app, locked, pending);
    });
    navigator.SetEventLogCallback(
        [&app, &power, &pending, &mediaRouter, &settingsManager, &classicBar, &wbBar, &volHud,
         &uiCtx, &settingsPresenter, &audioOutput, &simDevice](player::platform::InputEvent ev) {
            if (power.State() == player::platform::PowerState::Off || pending.powerOff) {
                return;
            }
            const bool lockedPocket =
                !power.IsDisplayOn() && settingsManager.Get().pocket_key_lock;
            if (!lockedPocket) {
                // Decouple key-click toggle from SetSfxEnabled(false) so disabling key clicks
                // never silences active app chimes or Workout beeps.
                const bool keyClickOn =
                    settingsManager.Get().key_click_sound != player::core::KeyClickSound::Off;
                if (IsWakeNavigationKey(ev) && keyClickOn) {
                    audioOutput.PlayKeyClick(
                        static_cast<uint8_t>(settingsManager.Get().key_click_sound));
                }
                IStatusBar& bar = (uiCtx.style == player::core::UiStyle::Modern)
                                      ? static_cast<IStatusBar&>(wbBar)
                                      : static_cast<IStatusBar&>(classicBar);
                HandleGlobalTransport(ev, mediaRouter, settingsManager, bar);
                auto handleVolumeChange = [&]() {
                    const uint8_t step = settingsManager.Get().volume_step;
                    const uint8_t cap = settingsManager.Get().max_volume_cap;
                    const uint8_t prevVol = settingsManager.Get().volume;
                    uint8_t nextVol = app.State().volumePercent;
                    const bool customStep = (step != 5U ||
                                             ev == player::platform::InputEvent::VolUpLong ||
                                             ev == player::platform::InputEvent::VolDownLong);
                    if (customStep) {
                        const bool isLong = (ev == player::platform::InputEvent::VolUpLong ||
                                             ev == player::platform::InputEvent::VolDownLong);
                        const bool isUp = (ev == player::platform::InputEvent::VolUp ||
                                           ev == player::platform::InputEvent::VolUpLong);
                        const int magnitude = static_cast<int>(step) * (isLong ? 2 : 1);
                        const int delta = isUp ? magnitude : -magnitude;
                        nextVol = static_cast<uint8_t>(
                            std::clamp(static_cast<int>(prevVol) + delta, 0, static_cast<int>(cap)));
                    } else {
                        nextVol = std::min(nextVol, cap);
                    }
                    const bool atLimit = (nextVol == prevVol);
                    app.SetVolume(nextVol);
                    settingsPresenter.OnExternalVolumeChanged(nextVol);
                    if (uiCtx.style == player::core::UiStyle::Modern && power.IsDisplayOn()) {
                        volHud.ShowVolume(app.State().volumePercent, simDevice.headphonesConnected,
                                          atLimit, app.State().displayProfile);
                    }
                };
                if (IsVolumeEvent(ev)) {
                    handleVolumeChange();
                }
            }
            LogInfo("Input.Event", std::string(player::core::App::InputEventName(ev)) +
                                       " | Display: " + (power.IsDisplayOn() ? "ON" : "SLEEP") +
                                       " | Vol: " + std::to_string(app.State().volumePercent) +
                                       "%");
        });
    navigator.SetErrorCallback([&logCapture, &wbFeedback, &settingsManager](const std::string& msg) {
        logCapture.Error("UI.Recovery", msg);
        if (settingsManager.Get().ui_style == player::core::UiStyle::Modern) {
            wbFeedback.ShowToast("Recovered from screen error", FeedbackKind::Error);
        }
    });
    navigator.SetNavigationLogCallback([&internalStorage](const std::string& msg) {
        LogInfo("Nav.Transition", msg);
        if (msg.find("Now Playing") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "NowPlaying");
        } else if (msg.find("Workout Settings") != std::string::npos ||
                   msg.find("Active Workout") != std::string::npos ||
                   msg.find("Workout Summary") != std::string::npos ||
                   msg.find("Workout Options") != std::string::npos ||
                   msg.find("Discard Workout") != std::string::npos ||
                   msg.find("Routines") != std::string::npos ||
                   msg.find("Create Routine") != std::string::npos ||
                   msg.find("New Routine") != std::string::npos ||
                   msg.find("Edit Routine") != std::string::npos ||
                   msg.find("Exercise Library") != std::string::npos ||
                   msg.find("Exercises") != std::string::npos ||
                   msg.find("Exercise PRs") != std::string::npos ||
                   msg.find("Session Detail") != std::string::npos ||
                   msg.find("Import from SD") != std::string::npos ||
                   msg.find("Import / Export") != std::string::npos ||
                   msg.find("Workout") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Workout");
        } else if (msg.find("Settings") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Settings");
        } else if (msg.find("Music") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Music");
        } else if (msg.find("Home") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Home");
        }
    });
    wbBar.SetEqClickCallback([&navigator, &uiCtx]() {
        if (uiCtx.musicState.isPlaying) {
            QueueNowPlaying(navigator, uiCtx);
        }
    });
    // Keep SFX mixer enabled from boot regardless of key_click_sound (key clicks are gated
    // at their call site so Workout beeps and chimes are never silenced on startup).
    audioOutput.SetSfxEnabled(true);

    AnimateBootStage(boot.get(), clock, display, &input, "Preloading home screen...");
    RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
    telemetryCache.clockText = FormatWallClockText(
        settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
        settingsManager.Get().clock_manual_offset_min);
    telemetryCache.dateText = FormatLocalDateShort();
    navigator.Push(MakeHomeRootScreen(navigator, uiCtx, appRegistry, settingsManager, logCapture,
                                      simDevice, telemetryCache));
    const player::core::StartupScreen startup = settingsManager.Get().startup_screen;
    if (startup == player::core::StartupScreen::NowPlaying && uiCtx.musicState.sdAvailable &&
        uiCtx.musicState.HasAnyTracks()) {
        QueueNowPlaying(navigator, uiCtx);
        navigator.FlushPending();
    } else if (startup == player::core::StartupScreen::Last) {
        const std::string lastScreen = LoadLastTopScreen(internalStorage);
        if (lastScreen == "NowPlaying" && uiCtx.musicState.sdAvailable &&
            uiCtx.musicState.HasAnyTracks()) {
            QueueNowPlaying(navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Music" && uiCtx.musicState.sdAvailable) {
            QueueAppById("music", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Workout") {
            QueueAppById("workout", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Settings") {
            QueueAppById("settings", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        }
    }
    if (boot != nullptr) {
        display.RenderTick();
        // Destroying BootScreen reveals the already-rendered Home screen with zero flash.
        boot.reset();
        input.ClearPendingInput();
    }
    RunEventLoop(clock, display, input, power, internalStorage, sdStorage, musicLibrary, playback,
                 workoutService, workoutTransfer, loadingOverlay, settingsManager,
                 settingsPresenter, logCapture, fileSink, app, classicBar, wbBar, wbFeedback,
                 nullFeedback, navigator, states, simDevice, uiCtx, pending, appRegistry,
                 telemetryCache);
}

}  // namespace

int main() {
    player::platform::WindowsInput::PrintKeymap();

    const std::filesystem::path storageRoot =
        player::platform::LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot();
    player::platform::WindowsInternalStorage internalStorage(storageRoot / "internal");
    player::platform::WindowsRemovableStorage sdStorage(storageRoot / "sdcard");
    player::core::ConsoleLogSink consoleSink;
    player::core::RotatingFileLogSink fileSink(internalStorage, &MakeWallClockTimestamp);
    player::core::LogCapture logCapture(&MakeWallClockTimestamp);
    logCapture.AddSink(&consoleSink);
    logCapture.AddSink(&fileSink);
    SetLogCapture(&logCapture);
    lv_log_register_print_cb(&LvglLogPrintCb);

    player::core::SettingsManager settingsManager(internalStorage);
    player::platform::WindowsClock clock;
    player::core::MusicLibraryService musicLibrary(sdStorage, internalStorage);
    player::core::MultiCodecDecoder audioDecoder;
    player::platform::WindowsAudio audioOutput;
    player::core::PlaybackService playback(sdStorage, musicLibrary, audioDecoder, audioOutput,
                                           clock);

    player::platform::WindowsDisplay display(clock, 480, 320, "Modern Player");
    if (!display.IsInitialized()) {
        logCapture.Error("Display.Init", "Failed to initialize WindowsDisplay.");
        SetLogCapture(nullptr);
        return 1;
    }

    player::platform::WindowsInput input(clock);
    // Boot splash wraps real initialization work.
    auto boot = std::make_unique<BootScreen>(
        lv_screen_active(), player::core::DisplayProfile::FromDimensions(480, 320),
        ThemeTokens::ResolveAccent(AccentColor::Orange).primary);
    AnimateBootStage(boot.get(), clock, display, &input, "Booting...");
    AnimateBootStage(boot.get(), clock, display, &input, "Loading configuration...");

    settingsManager.Load();
    logCapture.SetCaptureLevel(settingsManager.Get().log_capture_level);
    logCapture.Info("Storage.Root", storageRoot.u8string());

    AnimateBootStage(boot.get(), clock, display, &input, "Mounting storage...");
    LvglStorageBridge sdBridge(sdStorage);
    sdBridge.Register();

    AnimateBootStage(boot.get(), clock, display, &input, "Determining display size...");
    player::platform::WindowsPowerManager power(clock, display);
    player::core::App app(clock, display);
    Theme classicTheme(app.State().displayProfile.layoutClass, settingsManager.Get().accent);
    WorkbenchTheme wbTheme(app.State().displayProfile.layoutClass, settingsManager.Get().accent);

    lv_obj_t* root = nullptr;
    lv_obj_t* contentHost = nullptr;
    BuildRootShell(classicTheme, root, contentHost);

    try {
        RunSimulator(clock, display, input, power, internalStorage, sdStorage, logCapture, fileSink,
                     settingsManager, musicLibrary, playback, audioOutput, app, classicTheme,
                     wbTheme, root, contentHost, std::move(boot));
    } catch (const std::exception& ex) {
        logCapture.Error("Shell.Fatal", std::string("Unhandled exception: ") + ex.what());
        fileSink.Flush();
        lv_obj_delete(root);
        SetLogCapture(nullptr);
        return 1;
    } catch (...) {
        logCapture.Error("Shell.Fatal", "Unhandled unknown exception");
        fileSink.Flush();
        lv_obj_delete(root);
        SetLogCapture(nullptr);
        return 1;
    }

    lv_obj_delete(root);
    SetLogCapture(nullptr);
    return 0;
}
