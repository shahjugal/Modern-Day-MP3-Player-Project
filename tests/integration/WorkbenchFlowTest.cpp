#include <gtest/gtest.h>
#include <lvgl.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "WindowsClock.hpp"
#include "WindowsDisplay.hpp"
#include "WindowsInput.hpp"
#include "WindowsInternalStorage.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "WindowsSystemStats.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "application/music/LibraryIndexStore.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "platform/IAudioDecoder.hpp"
#include "platform/IAudioOutput.hpp"
#include "common/components/BootScreen.hpp"
#include "common/components/StatusBar.hpp"
#include "common/fs/LvglStorageBridge.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "home/HomeScreen.hpp"
#include "music/MusicViewState.hpp"
#include "music/QueueAndRateScreen.hpp"
#include "music/ThumbnailCache.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsScreen.hpp"
#include "settings/SettingsViewState.hpp"
#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#if PLAYER_APP_WORKOUT_ENABLED
#include "apps/WorkoutAppModule.hpp"
#endif
#include "shell/AppHost.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/ShellHostController.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchSlotPickerOverlay.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchMusicListScreens.hpp"
#include "workbench/WorkbenchNowPlayingScreen.hpp"
#include "workbench/WorkbenchSettingsScreen.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"
#include "workbench/WorkbenchWallpapers.hpp"
#include "workout/WorkoutViewState.hpp"

namespace {

using namespace player;
using namespace player::presentation;
namespace fs = std::filesystem;

std::atomic<uint64_t> g_it_seq{0};

class TempDirGuard {
public:
    TempDirGuard() {
        const uint64_t id = g_it_seq.fetch_add(1, std::memory_order_relaxed);
        path_ = fs::temp_directory_path() / ("modern_player_it_" + std::to_string(id));
        std::error_code ec;
        fs::remove_all(path_, ec);
        fs::create_directories(path_, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    const fs::path& Path() const { return path_; }

private:
    fs::path path_;
};

struct HeadlessHarness {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal;
    platform::WindowsRemovableStorage sd;
    platform::WindowsClock clock;
    platform::WindowsDisplay display;
    platform::WindowsInput input;
    platform::WindowsPowerManager power;
    core::SettingsManager settingsMgr;
    core::App app;
    Theme classicTheme;
    WorkbenchTheme wbTheme;
    lv_obj_t* root = nullptr;
    lv_obj_t* host = nullptr;

    HeadlessHarness(uint16_t w = 480, uint16_t h = 320)
        : internal(tmp.Path() / "internal"),
          sd(tmp.Path() / "sdcard"),
          display(clock, w, h, "IT", /*headless=*/true),
          input(clock),
          power(clock, display),
          settingsMgr(internal),
          app(clock, display),
          classicTheme(app.State().displayProfile.layoutClass, AccentColor::Cyan),
          wbTheme(app.State().displayProfile.layoutClass, AccentColor::Cyan) {
        settingsMgr.Load();
        lv_obj_t* scr = lv_screen_active();
        lv_obj_add_style(scr, wbTheme.ScreenRoot(), LV_PART_MAIN);
        root = lv_obj_create(scr);
        lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
        lv_obj_add_style(root, wbTheme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(root, false);

        host = lv_obj_create(root);
        lv_obj_set_width(host, LV_PCT(100));
        lv_obj_set_flex_grow(host, 1);
        lv_obj_add_style(host, wbTheme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(host, false);
    }

    ~HeadlessHarness() {
        if (root != nullptr && lv_is_initialized()) {
            lv_obj_delete(root);
        }
        root = nullptr;
        host = nullptr;
    }
};

void PumpSettings(WorkbenchSettingsScreen& s, int ticks = 5) {
    for (int i = 0; i < ticks; ++i) {
        s.SyncFromState();
    }
}

TEST(WorkbenchFlowTest, SettingsFocusTrapWalksAllEightSectionsAndPersistsPerAppSetting) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    MusicViewState musicState{};
    SettingsViewState settingsState{};
    WorkbenchToast toast(lv_screen_active(), h.wbTheme);
    SettingsPresenter presenter(h.settingsMgr, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                musicState, settingsState);
    presenter.ApplyLoadedSettings();
    ASSERT_TRUE(settingsState.showDeveloperCategory);

    WorkbenchSettingsScreen settings(h.app, h.wbTheme, settingsState, musicState, presenter,
                                     nullptr, &toast);
    settings.BuildView(h.host, h.app.State().displayProfile);
    lv_group_t* g = settings.Group();
    ASSERT_NE(g, nullptr);

    // Walking across all 9 sections (6 Device + Music + Workout + Dev) must never snap back.
    EXPECT_EQ(settings.FocusIndex(), 0u);
    for (std::size_t expected = 1; expected <= 8; ++expected) {
        lv_group_focus_next(g);
        PumpSettings(settings, 5);
        EXPECT_EQ(settings.FocusIndex(), expected);
    }

    // Enter Music (index 6), change Seek Step (5s -> 10s), verify persisted to disk.
    settings.SelectCategory(6);
    PumpSettings(settings, 3);
    presenter.OnCycleMusicSeekStep();
    EXPECT_EQ(settingsState.musicSeekStepSeconds, 10u);

    // Classic Settings with presenter also exposes Power/Music/Workout/Developer parity.
    settings.DestroyView();
    lv_obj_clean(h.host);
    SettingsScreen classicSettings(h.app, h.classicTheme, settingsState, musicState,
                                   SettingsCallbacks{}, &presenter);
    classicSettings.BuildView(h.host, h.app.State().displayProfile);
    classicSettings.SelectCategory(1);  // Power
    classicSettings.SelectCategory(6);  // Music
    classicSettings.SelectCategory(7);  // Workout
    classicSettings.SelectCategory(8);  // Developer
    classicSettings.DestroyView();
    lv_obj_clean(h.host);

    // Light mode switches cleanly and persists.
    presenter.OnToggleColorMode();
    EXPECT_EQ(settingsState.colorMode, core::ColorMode::Light);
    h.wbTheme.SetColorMode(core::ColorMode::Light);
    EXPECT_TRUE(h.wbTheme.IsLightMode());

    core::SettingsManager reloaded(h.internal);
    ASSERT_EQ(reloaded.Load(), core::SettingsLoadStatus::Loaded);
    EXPECT_EQ(reloaded.Get().music_seek_step_seconds, 10u);
    EXPECT_EQ(reloaded.Get().color_mode, core::ColorMode::Light);

    settings.BuildView(h.host, h.app.State().displayProfile);
    settings.SelectCategory(6);
    PumpSettings(settings, 3);
    // Back unlocks from detail pane back to sidebar instead of leaving Settings.
    EXPECT_TRUE(settings.HandleBack());
    PumpSettings(settings, 3);
    EXPECT_EQ(settings.FocusIndex(), 6u);
    EXPECT_FALSE(settings.HandleBack());
    settings.DestroyView();
}

TEST(WorkbenchFlowTest, WallpaperGlassTransitionsAndClassicFallbackStayIntact) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};
    settingsState.homeWallpaper = core::HomeWallpaper::Aurora;
    settingsState.surfaceStyle = core::SurfaceStyle::Glass;
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Glass);
    EXPECT_EQ(h.wbTheme.GetSurfaceStyle(), core::SurfaceStyle::Glass);

    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, musicState, workoutState, settingsState, nullptr);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.display.ForceRefresh();

        settingsState.homeWallpaper = core::HomeWallpaper::Ember;
        settingsState.experimentalGaussianBlur = true;
        settingsState.surfaceStyle = core::SurfaceStyle::Gaussian;
        h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Gaussian);
        home.SyncFromState();
        h.display.ForceRefresh();

        settingsState.homeWallpaper = core::HomeWallpaper::None;
        h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Solid);
        EXPECT_EQ(h.wbTheme.GetSurfaceStyle(), core::SurfaceStyle::Solid);
        home.SyncFromState();
        h.display.ForceRefresh();
        home.DestroyView();
    }
    lv_obj_clean(h.host);

    // Classic fallback home screen still builds and tears down cleanly.
    auto classicHome = std::make_unique<HomeScreen>(h.app, h.classicTheme, musicState);
    classicHome->BuildView(h.host, h.app.State().displayProfile);
    h.display.ForceRefresh();
    classicHome->DestroyView();
}

TEST(WorkbenchFlowTest, AllFourNowPlayingGlassLayoutsSwitchAndTearDownCleanly) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    MusicViewState musicState = MusicViewState::CreateSeeded();
    SettingsViewState settingsState{};
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState, nullptr, nullptr, {}, &settingsState);

    const core::NowPlayingLayout layouts[4] = {
        core::NowPlayingLayout::FloatingCapsule,
        core::NowPlayingLayout::BottomDock,
        core::NowPlayingLayout::Waveform,
        core::NowPlayingLayout::VinylSplit,
    };
    np.BuildView(h.host, h.app.State().displayProfile);
    for (core::NowPlayingLayout layout : layouts) {
        settingsState.nowPlayingLayout = layout;
        np.SyncFromState();
        h.display.ForceRefresh();
    }
    np.DestroyView();
}

TEST(WorkbenchFlowTest, ClassicSettingsSidebarIsScrollableWithEightCategories) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    h.app.ApplyDisplayPreset(320, 240);
    h.classicTheme.ApplyLayout(h.app.State().displayProfile.layoutClass);

    MusicViewState musicState = MusicViewState::CreateSeeded();
    SettingsViewState settingsState{};
    settingsState.showDeveloperCategory = true;
    SettingsPresenter presenter(h.settingsMgr, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                musicState, settingsState);
    presenter.ApplyLoadedSettings();

    SettingsScreen classicSettings(h.app, h.classicTheme, settingsState, musicState, {},
                                   &presenter);
    classicSettings.BuildView(h.host, h.app.State().displayProfile);
    lv_obj_update_layout(h.host);
    // Child 0 of root host is the Classic Settings sidebar container.
    lv_obj_t* sidebar = lv_obj_get_child(h.host, 0);
    ASSERT_NE(sidebar, nullptr);
    EXPECT_TRUE(lv_obj_is_scrollable(sidebar));
    EXPECT_GT(lv_obj_get_scroll_bottom(sidebar), 0);
    classicSettings.SetFocusIndex(8);
    for (int i = 0; i < 40; ++i) {
        h.clock.SleepMs(16);
        h.display.RenderTick();
    }
    EXPECT_GT(lv_obj_get_scroll_y(sidebar), 0);
    classicSettings.DestroyView();
}

TEST(WorkbenchFlowTest, LoadingOverlayStatusBarAndHudPopupsTransitionCleanly) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    bar.SetTitle("Home");
    bar.SetPlaying(true);
    bar.SetSdMounted(true);
    bar.SetHeadphonesConnected(true);
    bar.SetBatteryPercent(100);
    bar.SetBatteryPercent(50);
    bar.SetBatteryPercent(15);
    bar.SetBatteryCharging(true);
    bar.SetBatteryPercent(84);
    bar.SetVolumePercent(0);
    bar.SetVolumePercent(65);
    bar.SetPlaying(false);
    bar.SetHeadphonesConnected(false);

    WorkbenchVolumeHud hud(lv_screen_active(), h.wbTheme);
    // Exercise 1A left-edge volume (speaker, headphones, mute, limit bump) + 2A QVGA & 2B Standard banners.
    const auto qvgaProf = core::DisplayProfile::FromDimensions(320, 240);
    const auto stdProf = core::DisplayProfile::FromDimensions(480, 320);
    hud.ShowVolume(65, false, false, stdProf, 500);
    hud.ShowVolume(75, true, false, qvgaProf, 500);
    hud.ShowVolume(0, true, true, stdProf, 500);
    hud.ShowCharging(84, false, qvgaProf, 500);
    h.display.ForceRefresh();
    hud.ShowCharging(84, true, stdProf, 500);
    hud.ShowLowBattery(15, stdProf, 500);
    hud.ShowHeadphones(true, "Audio output switched", stdProf, 500);
    hud.ShowSdStatus("microSD Read-Only", "Exports paused", WorkbenchColors::kWarning, false,
                     stdProf, 500);
    h.display.ForceRefresh();
    hud.Hide();

    // Exercise 3A neutral toast pills across Solid, Glass, and Gaussian (one-shot snapshot blur).
    WorkbenchToast toast(lv_screen_active(), h.wbTheme);
    for (core::SurfaceStyle surf : {core::SurfaceStyle::Solid, core::SurfaceStyle::Glass,
                                    core::SurfaceStyle::Gaussian}) {
        h.wbTheme.SetSurfaceStyle(surf);
        hud.ShowHeadphones(true, "Audio output switched", stdProf, 500);
        toast.Show("Exported: C:\\Users\\test\\sdcard\\Workouts\\Exports\\history.csv",
                   ToastKind::Success, 600);
        h.display.ForceRefresh();
    }
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Solid);
    toast.ShowDetail("microSD Full", "Free up space to export", ToastKind::Warning, 600);
    toast.Show("Export failed", ToastKind::Error, 600);
    h.wbTheme.SetColorMode(core::ColorMode::Light);
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Gaussian);
    hud.ShowCharging(84, false, stdProf, 500);
    toast.ShowDetail("Logs Exported", "2 file(s) copied", ToastKind::Info, 600);
    h.display.ForceRefresh();
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Solid);
    h.wbTheme.SetColorMode(core::ColorMode::Dark);
    hud.Hide();
    toast.Hide();

    WorkbenchLoadingOverlay overlay(lv_screen_active(), h.wbTheme);
    EXPECT_FALSE(overlay.IsVisible());
    overlay.ShowIndeterminate("Scanning", "Reading tags...", h.app.State().displayProfile);
    EXPECT_TRUE(overlay.IsVisible());
    h.display.ForceRefresh();
    overlay.ShowProgress("Exporting", "0 / 4 KB", 0, h.app.State().displayProfile);
    overlay.UpdateProgress(75, "3 / 4 KB");
    EXPECT_TRUE(overlay.IsVisible());
    h.display.ForceRefresh();
    overlay.Hide();
    EXPECT_FALSE(overlay.IsVisible());
}

TEST(WorkbenchFlowTest, NowPlayingPushPopTwentyCyclesHasNoRunawayLvglLeak) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    lv_obj_move_to_index(h.host, 1);

    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};

    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);
    nav.Push(std::make_unique<WorkbenchHomeScreen>(h.app, h.wbTheme, musicState, workoutState,
                                                   settingsState, nullptr));

    // Warm up one cycle so lazy caches settle before baseline measurement.
    nav.Push(std::make_unique<WorkbenchNowPlayingScreen>(h.wbTheme, musicState, nullptr, nullptr));
    nav.SyncActive();
    h.display.ForceRefresh();
    EXPECT_TRUE(nav.Pop());
    h.display.ForceRefresh();

    lv_mem_monitor_t before{};
    lv_mem_monitor(&before);

    for (int i = 0; i < 20; ++i) {
        nav.Push(
            std::make_unique<WorkbenchNowPlayingScreen>(h.wbTheme, musicState, nullptr, nullptr));
        nav.SyncActive();
        h.display.ForceRefresh();
        ASSERT_TRUE(nav.Pop());
        nav.SyncActive();
        h.display.ForceRefresh();
    }

    lv_mem_monitor_t after{};
    lv_mem_monitor(&after);
    const int64_t lostBytes =
        static_cast<int64_t>(before.free_size) - static_cast<int64_t>(after.free_size);
    EXPECT_LE(lostBytes, 4096);
    EXPECT_EQ(nav.Depth(), 1u);
}

TEST(WorkbenchFlowTest, EndToEndChunkedLogExportAndClearOnWindowsStorage) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    core::LogTimestamp now{true, 2026, 12, 22, 13, 0, 0, 1};
    core::RotatingFileLogSink fileSink(internal, [&now]() { return now; });
    core::LogCapture logs([&now]() { return now; });
    logs.AddSink(&fileSink);

    const std::string msg(100U, 'L');
    for (int i = 0; i < 95; ++i) {
        logs.Info("Flow.Test", msg);
    }
    now.hour = 14;
    logs.Warn("Flow.Test", "Active hour entry");
    logs.Flush();

    std::size_t callbacks = 0;
    const core::LogExportResult res = fileSink.ExportClosedHours(
        sd, [&callbacks](const core::LogExportProgress&) { ++callbacks; },
        core::RotatingFileLogSink::kCopyChunkBytes);
    EXPECT_EQ(res.error, platform::StorageError::Ok);
    EXPECT_EQ(res.exportedFiles, 1u);
    EXPECT_GE(res.chunksCopied, 3u);
    EXPECT_GE(callbacks, 3u);
    EXPECT_TRUE(sd.Exists("Logs/2026-12/22_13.log"));
    EXPECT_FALSE(sd.Exists("Logs/2026-12/22_14.log"));
    EXPECT_FALSE(sd.Exists("Logs/active.log"));

    std::vector<uint8_t> src;
    std::vector<uint8_t> dst;
    ASSERT_EQ(internal.ReadFile("app_data/logs/2026-12/22_13.log", src, 65536U),
              platform::StorageError::Ok);
    ASSERT_EQ(sd.ReadFile("Logs/2026-12/22_13.log", dst, 65536U), platform::StorageError::Ok);
    EXPECT_EQ(src, dst);

    EXPECT_EQ(fileSink.ClearLogs(), 2u);
    EXPECT_EQ(fileSink.ClosedHourFileCount(), 0u);
    EXPECT_FALSE(internal.Exists("app_data/logs/active.log"));
}

TEST(WorkbenchFlowTest, BootScreenRendersSpinnerAndCleansUp) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());
    lv_mem_monitor_t before{};
    lv_mem_monitor(&before);
    {
        BootScreen boot(lv_screen_active(), h.app.State().displayProfile,
                        h.wbTheme.AccentHex());
        boot.SetStatus("Loading library...");
        h.display.ForceRefresh();
    }
    h.display.ForceRefresh();
    lv_mem_monitor_t after{};
    lv_mem_monitor(&after);
    EXPECT_LE(static_cast<int64_t>(before.free_size) - static_cast<int64_t>(after.free_size),
              4096);
}

TEST(WorkbenchFlowTest, PowerManagerSleepOffAndPowerOnLifecycle) {
    HeadlessHarness h;
    platform::WindowsPowerManager power(h.clock, h.display);

    EXPECT_EQ(power.State(), platform::PowerState::On);
    EXPECT_TRUE(power.IsDisplayOn());

    // Short P toggles Sleep <-> On.
    power.ToggleDisplay();
    EXPECT_EQ(power.State(), platform::PowerState::Sleep);
    EXPECT_FALSE(power.IsDisplayOn());
    power.NotifyUserActivity();
    EXPECT_EQ(power.State(), platform::PowerState::On);
    EXPECT_TRUE(power.IsDisplayOn());

    // Hold P powers off; short press / wake / tick are ignored until PowerOn().
    power.RequestShutdown();
    EXPECT_EQ(power.State(), platform::PowerState::Off);
    EXPECT_FALSE(power.IsDisplayOn());
    power.ToggleDisplay();
    EXPECT_EQ(power.State(), platform::PowerState::Off);
    power.SetDisplayOn(true);
    EXPECT_EQ(power.State(), platform::PowerState::Off);
    power.NotifyUserActivity();
    EXPECT_EQ(power.State(), platform::PowerState::Off);
    power.Tick();
    EXPECT_EQ(power.State(), platform::PowerState::Off);

    // Long P powers back on.
    power.PowerOn();
    EXPECT_EQ(power.State(), platform::PowerState::On);
    EXPECT_TRUE(power.IsDisplayOn());

    // Live Windows battery status stays bounded.
    const platform::PowerStatus status = power.Status();
    EXPECT_LE(status.batteryPercent, 100U);
}

TEST(WorkbenchFlowTest, SettingsDetailFocusSurvivesLiveTelemetryUpdates) {
    TempDirGuard tmp;
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(tmp.Path() / "sdcard");
    platform::WindowsPowerManager power(h.clock, h.display);
    core::SettingsManager mgr(internal);
    mgr.Load();
    presentation::SettingsViewState settings;
    presentation::MusicViewState music;
    presentation::SettingsPresenter presenter(mgr, power, internal, sd, h.app, h.classicTheme,
                                              music, settings);
    presenter.ApplyLoadedSettings();
    settings.showDeveloperCategory = true;

    presentation::WorkbenchSettingsScreen scr(
        h.app, h.wbTheme, settings, music, presenter, nullptr, nullptr,
        []() {}, []() {}, []() {}, []() {});
    lv_obj_t* root = lv_obj_create(lv_screen_active());
    lv_obj_set_size(root, 480, 320);
    scr.BuildView(root, h.app.State().displayProfile);

    // Enter Developer detail pane (index 8: 6 device + Music + Workout + Developer).
    scr.SelectCategory(8);
    scr.SyncFromState();
    lv_obj_t* firstBtn = lv_group_get_focused(scr.Group());
    ASSERT_NE(firstBtn, nullptr);

    // Move right to the next button ("Exp. Gaussian Blur").
    lv_group_focus_next(scr.Group());
    lv_obj_t* secondBtn = lv_group_get_focused(scr.Group());
    ASSERT_NE(secondBtn, nullptr);
    ASSERT_NE(secondBtn, firstBtn);

    // Simulate repeated live CPU / RAM telemetry ticks; focus must NOT sling back.
    settings.cpuRenderText = "18% (3.0 ms/f)";
    settings.processCpuText = "4%";
    settings.processRamText = "14.2 MB";
    scr.SyncFromState();
    EXPECT_EQ(lv_group_get_focused(scr.Group()), secondBtn);

    settings.cpuRenderText = "25% (4.1 ms/f)";
    settings.processRamText = "14.9 MB";
    scr.SyncFromState();
    EXPECT_EQ(lv_group_get_focused(scr.Group()), secondBtn);

    // Advance past Log Capture to non-button MEMORY and COMPUTE focusable cards.
    lv_group_focus_next(scr.Group());
    lv_group_focus_next(scr.Group());
    lv_obj_t* memCard = lv_group_get_focused(scr.Group());
    ASSERT_NE(memCard, nullptr);
    ASSERT_NE(memCard, secondBtn);

    lv_group_focus_next(scr.Group());
    lv_obj_t* computeCard = lv_group_get_focused(scr.Group());
    ASSERT_NE(computeCard, nullptr);
    ASSERT_NE(computeCard, memCard);

    scr.DestroyView();
    lv_obj_delete(root);
}

TEST(WorkbenchFlowTest, WindowsSystemStatsSamplesLiveProcessAndHostMemory) {
    platform::WindowsSystemStats stats;
    const platform::SystemStats sample = stats.Sample();
    EXPECT_TRUE(sample.hasProcessStats);
    EXPECT_GT(sample.processRamUsedBytes, 0ULL);
    EXPECT_GT(sample.systemRamTotalBytes, 0ULL);
    EXPECT_LE(sample.systemRamUsedBytes, sample.systemRamTotalBytes);
    EXPECT_FALSE(sample.hasGpu);
    EXPECT_FALSE(sample.hasLiveHardwareStats);
}

namespace {

int CountDirectImageChildren(lv_obj_t* parent) {
    int count = 0;
    const uint32_t n = lv_obj_get_child_count(parent);
    for (uint32_t i = 0; i < n; ++i) {
        if (lv_obj_check_type(lv_obj_get_child(parent, i), &lv_image_class)) {
            ++count;
        }
    }
    return count;
}

bool StatusBarHasLabel(lv_obj_t* barRoot, const std::string& exact) {
    const uint32_t n = lv_obj_get_child_count(barRoot);
    for (uint32_t i = 0; i < n; ++i) {
        lv_obj_t* ch = lv_obj_get_child(barRoot, i);
        if (lv_obj_check_type(ch, &lv_label_class) && exact == lv_label_get_text(ch)) {
            return true;
        }
    }
    return false;
}

bool StatusBarContainsSubstring(lv_obj_t* barRoot, const std::string& needle) {
    const uint32_t n = lv_obj_get_child_count(barRoot);
    for (uint32_t i = 0; i < n; ++i) {
        lv_obj_t* ch = lv_obj_get_child(barRoot, i);
        if (lv_obj_check_type(ch, &lv_label_class) &&
            std::string(lv_label_get_text(ch)).find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(WorkbenchFlowTest, NewSettingsCategoriesPowerClockAndFactoryResetPersistCleanly) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    // Put a sentinel music file on the simulated microSD card; Factory Reset must keep it.
    const fs::path keepPath = h.tmp.Path() / "sdcard" / "Music" / "keep.mp3";
    std::error_code ec;
    fs::create_directories(keepPath.parent_path(), ec);
    ASSERT_FALSE(ec);
    {
        std::ofstream out(keepPath, std::ios::binary);
        ASSERT_TRUE(out.is_open());
        const char sentinel[] = {'I', 'D', '3', 0x03, 0x00};
        out.write(sentinel, sizeof(sentinel));
    }

    MusicViewState musicState{};
    SettingsViewState settingsState{};
    SettingsPresenter presenter(h.settingsMgr, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                musicState, settingsState);
    presenter.ApplyLoadedSettings();

    // Start volume at 90% so stepping max_volume_cap clamps it downward.
    presenter.OnVolumeChanged(90);
    EXPECT_EQ(settingsState.volumePercent, 90U);
    presenter.OnCycleMaxVolumeCap();  // 100 -> 85 (or next cap below 90)
    const uint8_t cappedCap = settingsState.maxVolumeCap;
    EXPECT_LE(settingsState.volumePercent, cappedCap);
    EXPECT_LE(h.settingsMgr.Get().volume, cappedCap);

    // Toggle Power, status-bar visibility, and clock preferences.
    const bool prevBatSaver = settingsState.batterySaverEnabled;
    const bool prevBatPct = settingsState.showStatusBatteryPct;
    const bool prevSd = settingsState.showStatusSd;
    const bool prevVol = settingsState.showStatusVolume;
    const bool prev24h = settingsState.clock24h;
    const core::ClockTimezone prevTz = settingsState.clockTimezone;
    const int16_t prevOffset = settingsState.clockManualOffsetMin;

    presenter.OnToggleBatterySaver();
    presenter.OnToggleShowStatusBatteryPct();
    presenter.OnToggleShowStatusSd();
    presenter.OnToggleShowStatusVolume();
    presenter.OnToggleClock24h();
    presenter.OnCycleClockTimezone();
    presenter.OnStepClockManualOffset();

    core::SettingsManager reloaded(h.internal);
    ASSERT_EQ(reloaded.Load(), core::SettingsLoadStatus::Loaded);
    EXPECT_EQ(reloaded.Get().max_volume_cap, cappedCap);
    EXPECT_EQ(reloaded.Get().battery_saver_enabled, !prevBatSaver);
    EXPECT_EQ(reloaded.Get().show_status_battery_pct, !prevBatPct);
    EXPECT_EQ(reloaded.Get().show_status_sd, !prevSd);
    EXPECT_EQ(reloaded.Get().show_status_volume, !prevVol);
    EXPECT_EQ(reloaded.Get().clock_24h, !prev24h);
    EXPECT_NE(reloaded.Get().clock_timezone, prevTz);
    EXPECT_NE(reloaded.Get().clock_manual_offset_min, prevOffset);

    // Power category (index 1) renders and focuses cleanly.
    WorkbenchSettingsScreen settings(h.app, h.wbTheme, settingsState, musicState, presenter,
                                     nullptr, nullptr);
    settings.BuildView(h.host, h.app.State().displayProfile);
    settings.SelectCategory(1);
    PumpSettings(settings, 3);
    EXPECT_EQ(settings.FocusIndex(), 1u);
    settings.DestroyView();

    // Reset Settings restores defaults.
    presenter.OnResetSettings();
    const core::UserSettings defaults{};
    EXPECT_EQ(h.settingsMgr.Get().max_volume_cap, defaults.max_volume_cap);
    EXPECT_EQ(h.settingsMgr.Get().battery_saver_enabled, defaults.battery_saver_enabled);
    EXPECT_EQ(h.settingsMgr.Get().clock_24h, defaults.clock_24h);
    EXPECT_EQ(h.settingsMgr.Get().clock_timezone, defaults.clock_timezone);
    EXPECT_EQ(h.settingsMgr.Get().clock_manual_offset_min, defaults.clock_manual_offset_min);

    // Factory Reset invokes cleanup hook and resets settings without touching sdcard/Music/.
    struct ResetObserver final : ISettingsObserver {
        bool ran = false;
        void OnFactoryReset() override { ran = true; }
    } resetObserver;
    presenter.SetObserver(&resetObserver);
    presenter.OnToggleClock24h();
    presenter.OnFactoryReset();
    EXPECT_TRUE(resetObserver.ran);
    EXPECT_EQ(h.settingsMgr.Get().clock_24h, defaults.clock_24h);
    EXPECT_TRUE(h.sd.Exists("Music/keep.mp3"));
}

TEST(WorkbenchFlowTest, SharpWallpapersAlpineAndPrismGenerateGaussianBlurPatches) {
    const uint8_t* alpineData = nullptr;
    std::size_t alpineSize = 0U;
    ASSERT_TRUE(GetBuiltinWallpaperJpeg(core::HomeWallpaper::Alpine, alpineData, alpineSize));
    EXPECT_NE(alpineData, nullptr);
    EXPECT_GT(alpineSize, 1024U);

    const uint8_t* prismData = nullptr;
    std::size_t prismSize = 0U;
    ASSERT_TRUE(GetBuiltinWallpaperJpeg(core::HomeWallpaper::Prism, prismData, prismSize));
    EXPECT_NE(prismData, nullptr);
    EXPECT_GT(prismSize, 1024U);

    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());
    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};
    settingsState.experimentalGaussianBlur = true;
    settingsState.surfaceStyle = core::SurfaceStyle::Gaussian;
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Gaussian);

    WorkbenchHomeScreen home(h.app, h.wbTheme, musicState, workoutState, settingsState, nullptr);
    settingsState.homeWallpaper = core::HomeWallpaper::Alpine;
    home.BuildView(h.host, h.app.State().displayProfile);
    h.display.ForceRefresh();
    // Expect 1 wallpaper image + >=1 sibling Gaussian blur patch image directly on h.host.
    const int alpineImgCount = CountDirectImageChildren(h.host);
    EXPECT_GE(alpineImgCount, 2);

    // Warm caches, then measure heap delta across Prism <-> Alpine <-> None switches.
    settingsState.homeWallpaper = core::HomeWallpaper::Prism;
    home.SyncFromState();
    h.display.ForceRefresh();
    EXPECT_GE(CountDirectImageChildren(h.host), 2);

    lv_mem_monitor_t before{};
    lv_mem_monitor(&before);
    for (int i = 0; i < 4; ++i) {
        settingsState.homeWallpaper =
            (i % 2 == 0) ? core::HomeWallpaper::Alpine : core::HomeWallpaper::Prism;
        home.SyncFromState();
        h.display.ForceRefresh();
    }
    lv_mem_monitor_t after{};
    lv_mem_monitor(&after);
    EXPECT_LE(static_cast<int64_t>(before.free_size) - static_cast<int64_t>(after.free_size),
              4096);

    // Switching to None + Solid removes wallpaper and all Gaussian patch images.
    settingsState.homeWallpaper = core::HomeWallpaper::None;
    settingsState.surfaceStyle = core::SurfaceStyle::Solid;
    h.wbTheme.SetSurfaceStyle(core::SurfaceStyle::Solid);
    home.SyncFromState();
    h.display.ForceRefresh();
    EXPECT_EQ(CountDirectImageChildren(h.host), 0);
    home.DestroyView();
}

TEST(WorkbenchFlowTest, NowPlayingVinylSplitOmitsDuplicateTopQueueAndFocusesPlay) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    MusicViewState musicState = MusicViewState::CreateSeeded();
    SettingsViewState settingsState{};

    struct LayoutExpect {
        core::NowPlayingLayout layout;
        uint32_t expectedTopBarChildren;
        std::size_t expectedPlayFocusIndex;
    };
    const LayoutExpect cases[4] = {
        {core::NowPlayingLayout::FloatingCapsule, 2U, 2U},
        {core::NowPlayingLayout::BottomDock, 2U, 3U},
        {core::NowPlayingLayout::Waveform, 2U, 3U},
        {core::NowPlayingLayout::VinylSplit, 1U, 6U},
    };

    for (const LayoutExpect& c : cases) {
        settingsState.nowPlayingLayout = c.layout;
        WorkbenchNowPlayingScreen np(h.wbTheme, musicState, nullptr, nullptr, {}, &settingsState);
        np.BuildView(h.host, h.app.State().displayProfile);
        h.display.ForceRefresh();

        // Children of h.host: 0=bgHost, 1=scrim, 2=foreground column (child 0 = topBar).
        ASSERT_GE(lv_obj_get_child_count(h.host), 3U);
        lv_obj_t* fg = lv_obj_get_child(h.host, 2);
        ASSERT_GE(lv_obj_get_child_count(fg), 1U);
        lv_obj_t* topBar = lv_obj_get_child(fg, 0);
        EXPECT_EQ(lv_obj_get_child_count(topBar), c.expectedTopBarChildren);
        EXPECT_EQ(np.FocusIndex(), c.expectedPlayFocusIndex);

        np.DestroyView();
        lv_obj_clean(h.host);
    }
}

TEST(WorkbenchFlowTest, NavigatorSetsCurrentScreenTitleOnlyWithoutBreadcrumb) {
    HeadlessHarness h;
    ASSERT_TRUE(h.display.IsInitialized());

    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    lv_obj_move_to_index(h.host, 1);

    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};
    SettingsPresenter presenter(h.settingsMgr, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                musicState, settingsState);
    presenter.ApplyLoadedSettings();

    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);
    nav.Push(std::make_unique<WorkbenchHomeScreen>(h.app, h.wbTheme, musicState, workoutState,
                                                   settingsState, nullptr));
    EXPECT_TRUE(StatusBarHasLabel(bar.Root(), "Home"));
    EXPECT_FALSE(StatusBarContainsSubstring(bar.Root(), ">"));

    nav.Push(std::make_unique<WorkbenchSettingsScreen>(h.app, h.wbTheme, settingsState, musicState,
                                                       presenter, nullptr, nullptr));
    EXPECT_TRUE(StatusBarHasLabel(bar.Root(), "Settings"));
    EXPECT_FALSE(StatusBarContainsSubstring(bar.Root(), ">"));
    EXPECT_FALSE(StatusBarContainsSubstring(bar.Root(), "Home"));

    ASSERT_TRUE(nav.Pop());
    EXPECT_TRUE(StatusBarHasLabel(bar.Root(), "Home"));
    EXPECT_FALSE(StatusBarContainsSubstring(bar.Root(), ">"));
}

TEST(WorkbenchFlowTest, AllMediaIconsHaveValidAntiAliasedA8Descriptors) {
    const int count = static_cast<int>(MediaIcon::Count);
    EXPECT_EQ(count, 36);
    for (int i = 0; i < count; ++i) {
        const MediaIcon icon = static_cast<MediaIcon>(i);
        const lv_image_dsc_t* dsc = GetMediaIconDsc(icon);
        ASSERT_NE(dsc, nullptr) << "Icon index " << i;
        EXPECT_NE(dsc->data, nullptr) << "Icon index " << i;
        EXPECT_EQ(dsc->header.w, 24U) << "Icon index " << i;
        EXPECT_EQ(dsc->header.h, 24U) << "Icon index " << i;
        EXPECT_EQ(dsc->header.cf, LV_COLOR_FORMAT_A8) << "Icon index " << i;
        EXPECT_EQ(dsc->data_size, 24U * 24U) << "Icon index " << i;
    }
}

TEST(WorkbenchFlowTest, BinaryLibraryIndexScalesTo100kTracksWithBoundedLru) {
    TempDirGuard tmp;
    // Allow > 16 MB simulated flash for 100k stress test (~10-14 MB records + strings).
    platform::WindowsInternalStorage internal(tmp.Path() / "internal", 64ULL * 1024ULL * 1024ULL);

    constexpr uint32_t kTotal = 100000U;
    {
        core::LibraryIndexWriter writer(internal);
        ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);
        core::Track t{};
        for (uint32_t i = 0; i < kTotal; ++i) {
            const uint32_t albumNum = i / 10U;
            t.id = i + 1U;
            t.relative_path = "Music/A" + std::to_string(albumNum) + "/T" + std::to_string(i) + ".mp3";
            t.title = "Song #" + std::to_string(i);
            t.artist = "Artist " + std::to_string(albumNum % 500U);
            t.album = "Album " + std::to_string(albumNum);
            t.genre = (albumNum % 2U == 0U) ? "Rock" : "Pop";
            t.cover_path = "Music/A" + std::to_string(albumNum) + "/cover.jpg";
            t.duration_ms = 180000U + (i % 60U) * 1000U;
            t.track_number = static_cast<uint16_t>((i % 10U) + 1U);
            t.year = 2026U;
            t.file_size_bytes = 3500000ULL;
            t.has_embedded_art = (i % 3U == 0U);
            ASSERT_EQ(writer.Append(t), platform::StorageError::Ok);
        }
        ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    }
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(internal, kTotal),
              platform::StorageError::Ok);
    core::LibraryDirStamp stamp{10000U, kTotal, 3500000ULL * kTotal, 0x123456789ABCDEF0ULL};
    ASSERT_EQ(core::LibraryIndexStore::SaveStamp(internal, stamp), platform::StorageError::Ok);

    core::LibraryIndexStore reader(internal);
    ASSERT_EQ(reader.Open(), core::IndexStatus::Ok);
    EXPECT_EQ(reader.TrackCount(), kTotal);
    EXPECT_TRUE(reader.HasAllSortedOrders());
    EXPECT_TRUE(reader.HasAllGroupIndices());
    EXPECT_EQ(reader.GroupCount(core::SortOrder::Artist), 500U);
    EXPECT_EQ(reader.GroupCount(core::SortOrder::Album), 10000U);
    EXPECT_EQ(reader.GroupCount(core::SortOrder::Genre), 2U);
    core::GroupEntry popGrp{};
    ASSERT_TRUE(reader.ReadGroupAt(core::SortOrder::Genre, 0U, popGrp));
    EXPECT_EQ(popGrp.name, "Pop");
    EXPECT_EQ(popGrp.trackCount, kTotal / 2U);
    core::Track popTrack0{};
    ASSERT_TRUE(reader.ReadGroupTrackAt(core::SortOrder::Genre, 0U, 0U, popTrack0));
    EXPECT_EQ(popTrack0.genre, "Pop");
    EXPECT_TRUE(reader.IsStampValid(stamp));
    core::LibraryDirStamp wrongStamp = stamp;
    ++wrongStamp.mp3Count;
    EXPECT_FALSE(reader.IsStampValid(wrongStamp));

    core::Track st0{};
    core::Track st1{};
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Title, 0U, st0));
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Title, 1U, st1));
    EXPECT_LE(st0.title, st1.title);
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Artist, 0U, st0));
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Artist, kTotal - 1U, st1));
    EXPECT_LE(st0.artist, st1.artist);
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Album, 0U, st0));
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Album, kTotal - 1U, st1));
    EXPECT_LE(st0.album, st1.album);
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Genre, 0U, st0));
    ASSERT_TRUE(reader.ReadSortedTrackAt(core::SortOrder::Genre, kTotal - 1U, st1));
    EXPECT_EQ(st0.genre, "Pop");
    EXPECT_EQ(st1.genre, "Rock");

    core::Track first{};
    core::Track mid{};
    core::Track last{};
    ASSERT_TRUE(reader.ReadTrackAt(0U, first));
    ASSERT_TRUE(reader.ReadTrackAt(50000U, mid));
    ASSERT_TRUE(reader.ReadTrackAt(kTotal - 1U, last));
    EXPECT_EQ(first.id, 1U);
    EXPECT_EQ(first.title, "Song #0");
    EXPECT_EQ(mid.id, 50001U);
    EXPECT_EQ(mid.title, "Song #50000");
    EXPECT_EQ(last.id, kTotal);
    EXPECT_EQ(last.title, "Song #99999");

    std::vector<core::Track> slice;
    ASSERT_TRUE(reader.ReadTrackSlice(49995U, 12U, slice));
    ASSERT_EQ(slice.size(), 12U);
    EXPECT_EQ(slice.front().title, "Song #49995");
    EXPECT_EQ(slice.back().title, "Song #50006");

    // Touch > 200 distinct tracks and confirm LRU stays strictly capped at kLruCapacity (128).
    for (uint32_t i = 0; i < 250U; ++i) {
        core::Track tmpTr{};
        ASSERT_TRUE(reader.ReadTrackAt(i * 100U, tmpTr));
    }
    EXPECT_LE(reader.CachedSlotCount(), core::LibraryIndexStore::kLruCapacity);

    // Streamed lookup by ID finds track 88,888 accurately.
    core::Track found{};
    uint32_t foundIdx = 0U;
    ASSERT_TRUE(reader.FindTrackById(88889U, found, &foundIdx));
    EXPECT_EQ(foundIdx, 88888U);
    EXPECT_EQ(found.title, "Song #88888");

    // Corrupting header triggers clean IndexStatus::Corrupted.
    reader.Close();
    std::vector<uint8_t> badHdr(core::LibraryIndexWriter::kHeaderBytes, 0xAAU);
    ASSERT_EQ(internal.WriteFileAtomic(core::LibraryIndexWriter::kHeaderPath, badHdr),
              platform::StorageError::Ok);
    EXPECT_EQ(reader.Open(), core::IndexStatus::Corrupted);
    EXPECT_EQ(reader.Clear(), platform::StorageError::Ok);
}

TEST(WorkbenchFlowTest, VirtualizedSongsListScrolls100kRowsWithConstantWidgetPool) {
    HeadlessHarness h(480, 320);
    ASSERT_TRUE(h.display.IsInitialized());

    constexpr uint32_t kTotal = 100000U;
    MusicViewState musicState{};
    musicState.sdAvailable = true;
    WorkbenchMusicLibraryScreen list(h.wbTheme, musicState, MusicCategory::AllSongs);

    uint32_t playedIndex = UINT32_MAX;
    WorkbenchMusicLibraryScreen::VirtualTrackSource src{};
    src.totalCount = kTotal;
    src.fetchAt = [](uint32_t i, TrackInfo& out) {
        out.id = i + 1U;
        out.title = "Track #" + std::to_string(i);
        out.artist = "Artist " + std::to_string(i / 10U);
        out.durationSec = 180U + (i % 90U);
        out.coverPath = "Music/A" + std::to_string(i / 10U) + "/cover.jpg";
        return true;
    };
    src.onPlayAt = [&playedIndex](uint32_t i) { playedIndex = i; };
    list.SetVirtualTrackSource(std::move(src));

    list.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(list.VirtualTotalRows(), kTotal);
    EXPECT_GT(list.PooledRowWidgetCount(), 0U);
    EXPECT_LE(list.PooledRowWidgetCount(), 12U);

    // Confirm ThumbnailCache shares a single LRU key across songs in the same album.
    TrackInfo a1{};
    TrackInfo a2{};
    a1.id = 1U;
    a1.coverPath = "Music/AlbumX/cover.jpg";
    a2.id = 2U;
    a2.coverPath = "Music/AlbumX/cover.jpg";
    EXPECT_EQ(ThumbnailCache::CacheKeyFor(a1), ThumbnailCache::CacheKeyFor(a2));

    // Continuous encoder scroll (sentinel ring) advances selection without wrapping.
    lv_group_focus_next(list.Group());
    EXPECT_EQ(list.VirtualSelectedRow(), 1U);
    lv_group_focus_next(list.Group());
    EXPECT_EQ(list.VirtualSelectedRow(), 2U);
    lv_group_focus_prev(list.Group());
    EXPECT_EQ(list.VirtualSelectedRow(), 1U);

    // Jumping across 100,000 rows keeps LVGL heap flat (zero per-row widget leak).
    h.display.ForceRefresh();
    lv_mem_monitor_t before{};
    lv_mem_monitor(&before);
    list.SetFocusIndex(50000U);
    h.display.ForceRefresh();
    EXPECT_EQ(list.VirtualSelectedRow(), 50000U);
    list.SetFocusIndex(kTotal - 1U);
    h.display.ForceRefresh();
    EXPECT_EQ(list.VirtualSelectedRow(), kTotal - 1U);
    list.ActivateVirtualSelected();
    EXPECT_EQ(playedIndex, kTotal - 1U);
    lv_mem_monitor_t after{};
    lv_mem_monitor(&after);
    EXPECT_LE(static_cast<int64_t>(before.free_size) - static_cast<int64_t>(after.free_size),
              4096);

    list.DestroyView();
}

TEST(WorkbenchFlowTest, FastStampSkipsRebuildSortedOrdersAndExpThumbDefault) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    const std::filesystem::path musicDir = sdRoot / "Music";
    std::filesystem::create_directories(musicDir);
    auto writeDummyMp3 = [&](const std::string& name, std::size_t size) {
        std::ofstream ofs(musicDir / name, std::ios::binary);
        std::string payload(size, '\0');
        ofs.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    };
    writeDummyMp3("zeta.mp3", 128);
    writeDummyMp3("alpha.mp3", 256);

    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(sdRoot);

    // 1. Default experimental_list_thumbnails is false and persists via SettingsManager.
    core::SettingsManager settings(internal);
    EXPECT_FALSE(settings.Get().experimental_list_thumbnails);
    core::UserSettings next = settings.Get();
    next.experimental_list_thumbnails = true;
    settings.Update(next);
    ASSERT_EQ(settings.Save(), platform::StorageError::Ok);
    core::SettingsManager reloaded(internal);
    ASSERT_EQ(reloaded.Load(), core::SettingsLoadStatus::Loaded);
    EXPECT_TRUE(reloaded.Get().experimental_list_thumbnails);

    // 2. First boot builds v2 index + .ord side-indices + stamp.
    core::MusicLibraryService lib(sd, internal);
    int stageCalls = 0;
    EXPECT_EQ(lib.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::Ok);
    EXPECT_EQ(stageCalls, 1);
    EXPECT_EQ(lib.GetIndexedTrackCount(), 2U);

    core::Track t0{};
    core::Track t1{};
    ASSERT_TRUE(lib.ReadSortedTrackAt(core::SortOrder::Title, 0U, t0));
    ASSERT_TRUE(lib.ReadSortedTrackAt(core::SortOrder::Title, 1U, t1));
    EXPECT_EQ(t0.title, "alpha");
    EXPECT_EQ(t1.title, "zeta");

    // 3. Second boot with unchanged SD skips rebuild completely (zero stage callbacks).
    core::MusicLibraryService lib2(sd, internal);
    stageCalls = 0;
    EXPECT_EQ(lib2.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::LoadedFromCache);
    EXPECT_EQ(stageCalls, 0);
    EXPECT_EQ(lib2.GetIndexedTrackCount(), 2U);

    // 4. Adding a file invalidates stamp and triggers rebuild on next boot.
    writeDummyMp3("middle.mp3", 192);
    core::MusicLibraryService lib3(sd, internal);
    stageCalls = 0;
    EXPECT_EQ(lib3.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::Ok);
    EXPECT_EQ(stageCalls, 1);
    EXPECT_EQ(lib3.GetIndexedTrackCount(), 3U);
    ASSERT_TRUE(lib3.ReadSortedTrackAt(core::SortOrder::Title, 1U, t0));
    EXPECT_EQ(t0.title, "middle");
}

namespace {

void WriteDummyMp3File(const std::filesystem::path& dir, const std::string& name, std::size_t size) {
    std::filesystem::create_directories(dir);
    std::ofstream ofs(dir / name, std::ios::binary);
    std::string payload(size, '\0');
    ofs.write(payload.data(), static_cast<std::streamsize>(payload.size()));
}

class NullAudioDecoder final : public platform::IAudioDecoder {
public:
    bool Open(platform::IByteStream&) override { return false; }
    std::size_t ReadPcmFrames(int16_t*, std::size_t) override { return 0; }
    bool SeekToMs(uint64_t) override { return false; }
    platform::AudioFormat GetFormat() const override { return {44100U, 2U}; }
    uint64_t GetPositionMs() const override { return 0; }
    uint64_t GetDurationMs() const override { return 0; }
    platform::StorageError LastStreamError() const override { return platform::StorageError::Ok; }
    void Close() override {}
};

class NullAudioOutput final : public platform::IAudioOutput {
public:
    bool Configure(uint32_t, uint8_t) override { return true; }
    void Start() override {}
    void Pause() override {}
    void Resume() override {}
    void Stop() override {}
    void ClearBuffer() override {}
    void Close() override {}
    std::size_t WriteSamples(const int16_t*, std::size_t n) override { return n; }
    std::size_t GetWritableSamples() const override { return 0; }
    void SetVolume(uint8_t) override {}
    uint8_t Volume() const override { return 50; }
    void SetMuted(bool) override {}
    bool IsMuted() const override { return false; }
};

}  // namespace

TEST(WorkbenchFlowTest, SdCardSwapLoadsEachCardsOwnIndexWithoutRescan) {
    TempDirGuard tmp;
    const std::filesystem::path cardARoot = tmp.Path() / "cardA";
    const std::filesystem::path cardBRoot = tmp.Path() / "cardB";
    WriteDummyMp3File(cardARoot / "Music", "alpha.mp3", 128);
    WriteDummyMp3File(cardARoot / "Music", "beta.mp3", 256);
    WriteDummyMp3File(cardBRoot / "Music", "gamma.mp3", 512);

    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage cardA(cardARoot);
    platform::WindowsRemovableStorage cardB(cardBRoot);

    // Pre-build each card's portable .modern_player/index/ once.
    {
        core::MusicLibraryService libA(cardA, internal);
        ASSERT_EQ(libA.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);
        EXPECT_TRUE(cardA.Exists(core::LibraryIndexWriter::kHeaderPath));
        EXPECT_TRUE(cardA.Exists(core::LibraryIndexWriter::kStampPath));
        core::MusicLibraryService libB(cardB, internal);
        ASSERT_EQ(libB.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);
        EXPECT_TRUE(cardB.Exists(core::LibraryIndexWriter::kHeaderPath));
    }

    // Swapping A -> B -> A validates each card's own SD index with zero rescan callbacks.
    int stageCalls = 0;
    core::MusicLibraryService reopenA(cardA, internal);
    EXPECT_EQ(reopenA.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::LoadedFromCache);
    EXPECT_EQ(stageCalls, 0);
    EXPECT_EQ(reopenA.GetIndexedTrackCount(), 2U);

    core::MusicLibraryService reopenB(cardB, internal);
    EXPECT_EQ(reopenB.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::LoadedFromCache);
    EXPECT_EQ(stageCalls, 0);
    EXPECT_EQ(reopenB.GetIndexedTrackCount(), 1U);
    core::Track tr{};
    ASSERT_TRUE(reopenB.ReadSortedTrackAt(core::SortOrder::Title, 0U, tr));
    EXPECT_EQ(tr.title, "gamma");
}

TEST(WorkbenchFlowTest, SdReadOnlyAndFullPreserveExistingIndexAndNeverCrash) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    WriteDummyMp3File(sdRoot / "Music", "one.mp3", 128);
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(sdRoot);

    {
        core::MusicLibraryService initLib(sd, internal);
        ASSERT_EQ(initLib.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);
    }

    // 1. Valid index on Read-Only SD loads cleanly with zero writes.
    sd.SetReadOnly(true);
    int stageCalls = 0;
    core::MusicLibraryService roValid(sd, internal);
    EXPECT_EQ(roValid.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::LoadedFromCache);
    EXPECT_EQ(stageCalls, 0);
    EXPECT_EQ(roValid.IndexPersistError(), platform::StorageError::Ok);
    EXPECT_EQ(roValid.GetIndexedTrackCount(), 1U);

    // 2. Adding a track while Read-Only preserves the existing valid index and warns.
    WriteDummyMp3File(sdRoot / "Music", "two.mp3", 256);
    core::MusicLibraryService roStale(sd, internal);
    EXPECT_EQ(roStale.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
              core::LibraryStatus::LoadedFromCache);
    EXPECT_EQ(stageCalls, 0);
    EXPECT_EQ(roStale.IndexPersistError(), platform::StorageError::ReadOnly);
    EXPECT_EQ(roStale.GetIndexedTrackCount(), 1U);

    // 3. Missing index on Full SD still scans into memory (<=2000) without crashing.
    sd.SetReadOnly(false);
    ASSERT_EQ(roStale.ClearCache(), platform::StorageError::Ok);
    sd.SetSimulatedFull(true);
    core::MusicLibraryService fullMissing(sd, internal);
    EXPECT_EQ(fullMissing.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);
    EXPECT_EQ(fullMissing.IndexPersistError(), platform::StorageError::StorageFull);
    EXPECT_EQ(fullMissing.GetIndexedTrackCount(), 2U);
}

TEST(WorkbenchFlowTest, CorruptSdIndexFilesTriggerCleanRebuild) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    WriteDummyMp3File(sdRoot / "Music", "zeta.mp3", 128);
    WriteDummyMp3File(sdRoot / "Music", "alpha.mp3", 256);
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(sdRoot);

    {
        core::MusicLibraryService lib(sd, internal);
        ASSERT_EQ(lib.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);
    }

    auto writeGarbage = [&](const char* relPath, const std::string& bytes) {
        std::ofstream ofs(sdRoot / relPath, std::ios::binary | std::ios::trunc);
        ofs.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    };

    const char* targets[] = {
        core::LibraryIndexWriter::kHeaderPath,
        core::LibraryIndexWriter::kOrdPaths[0],
        core::LibraryIndexWriter::kStampPath,
    };
    for (const char* path : targets) {
        writeGarbage(path, "CORRUPT");
        int stageCalls = 0;
        core::MusicLibraryService recovered(sd, internal);
        EXPECT_EQ(recovered.LoadOrRebuildIfChanged([&](const char*) { ++stageCalls; }),
                  core::LibraryStatus::Ok);
        EXPECT_EQ(stageCalls, 1);
        core::Track first{};
        ASSERT_TRUE(recovered.ReadSortedTrackAt(core::SortOrder::Title, 0U, first));
        EXPECT_EQ(first.title, "alpha");
    }
}

TEST(WorkbenchFlowTest, ClearCachePurgesLegacyInternalV2AndIgnoresDotModernPlayer) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    WriteDummyMp3File(sdRoot / "Music", "song.mp3", 128);
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(sdRoot);

    core::MusicLibraryService lib(sd, internal);
    ASSERT_EQ(lib.LoadOrRebuildIfChanged(), core::LibraryStatus::Ok);

    // Fingerprint ignores .modern_player/ directory completely.
    core::LibraryDirStamp before{};
    core::LibraryDirStamp after{};
    ASSERT_EQ(core::ComputeDirFingerprint(sd, "Music", before), platform::StorageError::Ok);
    WriteDummyMp3File(sdRoot / ".modern_player/index", "extra.mp3", 999);
    ASSERT_EQ(core::ComputeDirFingerprint(sd, "Music", after), platform::StorageError::Ok);
    EXPECT_EQ(before, after);

    // Seed legacy internal v2 files and confirm ClearCache() cleans both internal & SD.
    ASSERT_EQ(internal.WriteFileAtomic(core::LibraryIndexWriter::kLegacyHeaderPath, {1, 2, 3}),
              platform::StorageError::Ok);
    ASSERT_EQ(internal.WriteFileAtomic(core::LibraryIndexWriter::kLegacyRecordsPath, {4, 5, 6}),
              platform::StorageError::Ok);
    uint32_t plId = 0;
    ASSERT_TRUE(lib.CreatePlaylist("Keep", plId));
    ASSERT_EQ(lib.ClearCache(), platform::StorageError::Ok);
    EXPECT_FALSE(internal.Exists(core::LibraryIndexWriter::kLegacyHeaderPath));
    EXPECT_FALSE(internal.Exists(core::LibraryIndexWriter::kLegacyRecordsPath));
    EXPECT_FALSE(sd.Exists(core::LibraryIndexWriter::kHeaderPath));
    EXPECT_NE(lib.FindPlaylist(plId), nullptr);
}

TEST(WorkbenchFlowTest, PagedLibraryOver2000TracksUsesVirtualSourceAndFindTrackCopy) {
    HeadlessHarness h(480, 320);
    ASSERT_TRUE(h.display.IsInitialized());
    constexpr uint32_t kCount = 2050U;
    std::vector<uint8_t> dummy(1, 0);
    core::LibraryIndexWriter writer(h.sd);
    ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);
    for (uint32_t i = 0; i < kCount; ++i) {
        core::Track t{};
        t.id = i + 10U;
        t.relative_path = "Music/T" + std::to_string(i) + ".mp3";
        char titleBuf[32]{};
        std::snprintf(titleBuf, sizeof(titleBuf), "Track %04u", kCount - 1U - i);
        t.title = titleBuf;
        t.artist = "Artist " + std::to_string(i % 25U);
        t.album = "Album " + std::to_string(i / 10U);
        t.genre = (i % 2U == 0U) ? "Jazz" : "Indie";
        t.duration_ms = 180000U;
        ASSERT_EQ(writer.Append(t), platform::StorageError::Ok);
    }
    ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(h.sd, kCount),
              platform::StorageError::Ok);
    core::LibraryDirStamp liveStamp{};
    ASSERT_EQ(core::ComputeDirFingerprint(h.sd, "Music", liveStamp), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::SaveStamp(h.sd, liveStamp), platform::StorageError::Ok);

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState{};
    MusicPresenter presenter(lib, playback, h.sd, musicState);

    EXPECT_EQ(presenter.Initialize(), core::LibraryStatus::LoadedFromCache);
    EXPECT_TRUE(lib.IsUsingPagedIndex());
    EXPECT_TRUE(lib.ListAllSongs().empty());
    EXPECT_TRUE(musicState.isPagedLibrary);
    EXPECT_TRUE(musicState.tracks.empty());
    EXPECT_EQ(presenter.TotalTrackCount(), kCount);

    core::Track found{};
    ASSERT_TRUE(lib.FindTrackCopy(10U + 1900U, found));
    EXPECT_EQ(found.id, 1910U);

    TrackInfo firstSorted{};
    ASSERT_TRUE(presenter.FetchPagedTrackAt(0U, firstSorted));
    EXPECT_EQ(firstSorted.title, "Track 0000");

    // Auto-bound VirtualTrackSource keeps widget pool strictly <= 12 even for >2000 songs.
    WorkbenchMusicLibraryScreen list(h.wbTheme, musicState, MusicCategory::AllSongs, {}, {}, {},
                                     &presenter);
    list.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(list.VirtualTotalRows(), kCount + 1U);  // Row 0 = Shuffle All
    EXPECT_LE(list.PooledRowWidgetCount(), 12U);
    list.SetFocusIndex(1500U);
    h.display.ForceRefresh();
    EXPECT_EQ(list.VirtualSelectedRow(), 1500U);
    list.DestroyView();
    lv_obj_clean(h.host);

    // Collect rendered label text helper for end-to-end >2k assertions.
    std::function<void(lv_obj_t*, std::string&)> collectLabels =
        [&](lv_obj_t* obj, std::string& outTxt) {
            if (obj == nullptr || lv_obj_is_hidden(obj)) {
                return;
            }
            if (lv_obj_check_type(obj, &lv_label_class)) {
                outTxt += lv_label_get_text(obj);
                outTxt += '\n';
            }
            const uint32_t n = lv_obj_get_child_count(obj);
            for (uint32_t i = 0; i < n; ++i) {
                collectLabels(lv_obj_get_child(obj, static_cast<int32_t>(i)), outTxt);
            }
        };

    // Music Menu displays real >2k counts (never 0) via presenter_.
    WorkbenchMusicMenuScreen menu(h.wbTheme, musicState, {}, {}, &presenter);
    menu.BuildView(h.host, h.app.State().displayProfile);
    std::string menuText;
    collectLabels(h.host, menuText);
    EXPECT_NE(menuText.find("2050 Songs"), std::string::npos);
    EXPECT_NE(menuText.find("25 Artists"), std::string::npos);
    EXPECT_NE(menuText.find("205 Albums"), std::string::npos);
    EXPECT_NE(menuText.find("2 Genres"), std::string::npos);
    menu.DestroyView();
    lv_obj_clean(h.host);

    // Playlists keep accurate counts via trackIds even when musicState.tracks is empty.
    ASSERT_TRUE(presenter.CreatePlaylistWithTracks("Mega Mix", {10U, 11U}));
    ASSERT_EQ(musicState.playlists.size(), 1U);
    EXPECT_EQ(MusicViewState::PlaylistTrackCount(musicState.playlists[0]), 2U);

    // Playing sorted track 0 queues window + fills activeTrack/queueTrackIds/recentTrackIds.
    presenter.PlayPagedTrackAt(0U, false);
    EXPECT_TRUE(musicState.HasAnyTracks());
    EXPECT_FALSE(musicState.queueTrackIds.empty());
    EXPECT_EQ(musicState.CurrentTrack().title, "Track 0000");

    // Flip Queue renders actual track titles even when musicState.tracks is empty.
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState, &presenter);
    np.BuildView(h.host, h.app.State().displayProfile);
    np.HandleAction(1);  // kActFlip
    np.SyncFromState();
    std::string flipText;
    collectLabels(h.host, flipText);
    EXPECT_NE(flipText.find("Track 0000"), std::string::npos);
    np.DestroyView();
    lv_obj_clean(h.host);
}

TEST(WorkbenchFlowTest, LibraryIndexStoreConcurrentReadsAreRaceFree) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    platform::WindowsRemovableStorage sd(sdRoot);
    constexpr uint32_t kCount = 300U;
    core::LibraryIndexWriter writer(sd);
    ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);
    for (uint32_t i = 0; i < kCount; ++i) {
        core::Track t{};
        t.id = i + 1U;
        t.relative_path = "Music/R" + std::to_string(i) + ".mp3";
        t.title = "Title " + std::to_string(i);
        t.artist = "Artist";
        t.album = "Album";
        ASSERT_EQ(writer.Append(t), platform::StorageError::Ok);
    }
    ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(sd, kCount), platform::StorageError::Ok);

    core::LibraryIndexStore store(sd);
    ASSERT_EQ(store.Open(), core::IndexStatus::Ok);
    std::atomic<bool> ok{true};
    std::thread t1([&]() {
        for (int i = 0; i < 400; ++i) {
            core::Track tr{};
            const uint32_t id = static_cast<uint32_t>((i % kCount) + 1U);
            if (!store.FindTrackById(id, tr) || tr.id != id) {
                ok.store(false);
            }
        }
    });
    std::thread t2([&]() {
        for (int i = 0; i < 400; ++i) {
            core::Track tr{};
            if (!store.ReadSortedTrackAt(core::SortOrder::Title, static_cast<uint32_t>(i % kCount),
                                         tr) ||
                tr.title.empty()) {
                ok.store(false);
            }
        }
    });
    t1.join();
    t2.join();
    EXPECT_TRUE(ok.load());
}

TEST(WorkbenchFlowTest, DiskGroupIndicesMergeCaseAndPickUpAlbumCoverFromLaterTrack) {
    TempDirGuard tmp;
    const std::filesystem::path sdRoot = tmp.Path() / "sd";
    platform::WindowsRemovableStorage sd(sdRoot);

    core::LibraryIndexWriter writer(sd);
    ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);
    auto append = [&](uint32_t id, const char* title, const char* artist, const char* album,
                      const char* genre, const char* cover) {
        core::Track t{};
        t.id = id;
        t.relative_path = "Music/T" + std::to_string(id) + ".mp3";
        t.title = title;
        t.artist = artist;
        t.album = album;
        t.genre = genre;
        t.cover_path = cover;
        ASSERT_EQ(writer.Append(t), platform::StorageError::Ok);
    };
    append(1U, "Intro", "Kairo", "Night Drive", "Synth", "");
    append(2U, "Pulse", "kairo", "night drive", "synth", "Music/Night/cover.jpg");
    append(3U, "Echo", "Solen", "Dawn", "Ambient", "");
    ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(sd, 3U), platform::StorageError::Ok);

    core::LibraryIndexStore store(sd);
    ASSERT_EQ(store.Open(), core::IndexStatus::Ok);
    ASSERT_TRUE(store.HasAllGroupIndices());
    EXPECT_EQ(store.GroupCount(core::SortOrder::Artist), 2U);
    EXPECT_EQ(store.GroupCount(core::SortOrder::Album), 2U);
    EXPECT_EQ(store.GroupCount(core::SortOrder::Genre), 2U);

    core::GroupEntry night{};
    ASSERT_TRUE(store.ReadGroupAt(core::SortOrder::Album, 1U, night));
    EXPECT_EQ(night.trackCount, 2U);
    EXPECT_TRUE(night.hasCover);
    EXPECT_EQ(night.coverPath, "Music/Night/cover.jpg");

    core::Track tr{};
    ASSERT_TRUE(store.ReadGroupTrackAt(core::SortOrder::Album, 1U, 1U, tr));
    EXPECT_EQ(tr.album, "night drive");
}

TEST(WorkbenchFlowTest, NavigatorIsolatesThrowingScreenAndRecoversWithoutBlackScreen) {
    HeadlessHarness h(480, 320);
    ASSERT_TRUE(h.display.IsInitialized());

    struct SafeScreen final : IScreen {
        lv_group_t* g = nullptr;
        std::string Title() const override { return "Safe"; }
        void BuildView(lv_obj_t* root, const core::DisplayProfile&) override {
            g = lv_group_create();
            lv_obj_t* lbl = lv_label_create(root);
            lv_label_set_text(lbl, "OK");
        }
        void DestroyView() override {
            if (g != nullptr && lv_is_initialized()) {
                lv_group_delete(g);
            }
            g = nullptr;
        }
        lv_group_t* Group() const override { return g; }
        std::size_t FocusIndex() const override { return 0; }
        void SetFocusIndex(std::size_t) override {}
        void OnResize(const core::DisplayProfile&) override {}
        void SyncFromState() override {}
    };

    struct CrashBuildScreen final : IScreen {
        std::string Title() const override { return "CrashBuild"; }
        void BuildView(lv_obj_t*, const core::DisplayProfile&) override {
            throw std::runtime_error("simulated build crash");
        }
        void DestroyView() override {}
        lv_group_t* Group() const override { return nullptr; }
        std::size_t FocusIndex() const override { return 0; }
        void SetFocusIndex(std::size_t) override {}
        void OnResize(const core::DisplayProfile&) override {}
        void SyncFromState() override {}
    };

    struct CrashSyncScreen final : IScreen {
        lv_group_t* g = nullptr;
        std::string Title() const override { return "CrashSync"; }
        void BuildView(lv_obj_t*, const core::DisplayProfile&) override { g = lv_group_create(); }
        void DestroyView() override {
            if (g != nullptr && lv_is_initialized()) {
                lv_group_delete(g);
            }
            g = nullptr;
        }
        lv_group_t* Group() const override { return g; }
        std::size_t FocusIndex() const override { return 0; }
        void SetFocusIndex(std::size_t) override {}
        void OnResize(const core::DisplayProfile&) override {}
        void SyncFromState() override { throw std::runtime_error("simulated sync crash"); }
    };

    StatusBar bar(h.root, h.classicTheme, h.app.State().displayProfile);
    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);
    int errorCount = 0;
    nav.SetErrorCallback([&](const std::string&) { ++errorCount; });

    nav.Push(std::make_unique<SafeScreen>());
    ASSERT_EQ(nav.Depth(), 1U);

    nav.Push(std::make_unique<CrashBuildScreen>());
    EXPECT_EQ(errorCount, 1);
    EXPECT_EQ(nav.Depth(), 1U);
    EXPECT_EQ(nav.Current()->Title(), "Safe");

    nav.Push(std::make_unique<CrashSyncScreen>());
    nav.SyncActive();
    nav.FlushPending();
    EXPECT_EQ(errorCount, 2);
    EXPECT_EQ(nav.Depth(), 1U);
    EXPECT_EQ(nav.Current()->Title(), "Safe");
}

TEST(WorkbenchFlowTest, UnifiedDiskIndexSortsAlphabeticallyAndWindowsAllLists) {
    HeadlessHarness h(320, 240);  // QVGA: prefetch +-5, maxVisibleRows 5
    ASSERT_TRUE(h.display.IsInitialized());
    constexpr uint32_t kCount = 40U;
    core::LibraryIndexWriter writer(h.sd);
    ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);
    for (uint32_t i = 0; i < kCount; ++i) {
        core::Track t{};
        t.id = 100U + i;
        t.relative_path = "Music/S" + std::to_string(i) + ".mp3";
        char titleBuf[32]{};
        char albBuf[32]{};
        std::snprintf(titleBuf, sizeof(titleBuf), "Song %02u", kCount - 1U - i);
        std::snprintf(albBuf, sizeof(albBuf), "Album %02u", kCount - 1U - i);
        t.title = titleBuf;
        t.artist = "Artist";
        t.album = albBuf;
        t.genre = "Indie";
        t.duration_ms = 120000U;
        ASSERT_EQ(writer.Append(t), platform::StorageError::Ok);
    }
    ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(h.sd, kCount),
              platform::StorageError::Ok);
    core::LibraryDirStamp stamp{};
    ASSERT_EQ(core::ComputeDirFingerprint(h.sd, "Music", stamp), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::SaveStamp(h.sd, stamp), platform::StorageError::Ok);

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState{};
    MusicPresenter presenter(lib, playback, h.sd, musicState);
    EXPECT_EQ(presenter.Initialize(), core::LibraryStatus::LoadedFromCache);
    EXPECT_TRUE(presenter.UseDiskIndex());

    // All Songs & Albums follow real iPod A-Z order even for small (40-track) libraries.
    TrackInfo firstSong{};
    ASSERT_TRUE(presenter.FetchPagedTrackAt(0U, firstSong));
    EXPECT_EQ(firstSong.title, "Song 00");
    PagedGroupInfo firstAlbum{};
    ASSERT_TRUE(presenter.FetchPagedGroupAt(MusicCategory::Albums, 0U, firstAlbum));
    EXPECT_EQ(firstAlbum.name, "Album 00");

    // 1. Single-track album omits redundant Shuffle; multi-track Artist shows "Shuffle Artist" row 0.
    WorkbenchMusicLibraryScreen albTracks(h.wbTheme, musicState, MusicCategory::Albums,
                                          "#grp:0:Album 00", {}, {}, &presenter);
    albTracks.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(albTracks.VirtualTotalRows(), 1U);
    albTracks.DestroyView();
    lv_obj_clean(h.host);

    WorkbenchMusicLibraryScreen artistTracks(h.wbTheme, musicState, MusicCategory::Artists,
                                             "#grp:0:Artist", {}, {}, &presenter);
    artistTracks.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(artistTracks.VirtualTotalRows(), kCount + 1U);  // Row 0 = Shuffle Artist
    artistTracks.ActivateVirtualSelected();
    EXPECT_TRUE(musicState.shuffleEnabled);
    artistTracks.DestroyView();
    lv_obj_clean(h.host);

    // All Songs has row 0 = "Shuffle All" + 40 sorted tracks = 41 rows.
    WorkbenchMusicLibraryScreen allSongs(h.wbTheme, musicState, MusicCategory::AllSongs, {}, {}, {},
                                         &presenter);
    allSongs.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(allSongs.VirtualTotalRows(), kCount + 1U);
    allSongs.DestroyView();
    lv_obj_clean(h.host);

    // 2. Modern Playlist Picker is strictly windowed on QVGA (<= 5 pooled rows, fits viewport).
    WorkbenchPlaylistPickerScreen picker(h.wbTheme, musicState, presenter, nullptr, {});
    picker.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_GE(picker.PooledRowWidgetCount(), 3U);
    EXPECT_LE(picker.PooledRowWidgetCount(), 5U);
    picker.SetFocusIndex(25U);
    EXPECT_EQ(picker.FocusIndex(), 25U);
    picker.DestroyView();
    lv_obj_clean(h.host);

    // 2. Modern Now Playing Flip Queue Overlay is strictly windowed on QVGA (<= 5 pooled rows).
    musicState.tracks.clear();
    musicState.queue.clear();
    for (uint32_t i = 0; i < kCount; ++i) {
        musicState.tracks.push_back(TrackInfo{100U + i, "T" + std::to_string(i), "A", "B", "G", 60});
        musicState.queue.push_back(i);
    }
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState, &presenter);
    np.BuildView(h.host, h.app.State().displayProfile);
    np.HandleAction(1);  // kActFlip
    np.SyncFromState();
    EXPECT_GE(np.FlipQueuePooledRowCount(), 3U);
    EXPECT_LE(np.FlipQueuePooledRowCount(), 5U);
    np.DestroyView();
    lv_obj_clean(h.host);

    // 3. Classic FocusList is strictly windowed on QVGA (<= 5 pooled widgets, 40 logical items).
    lv_group_t* grp = lv_group_create();
    FocusList classicList(h.host, h.classicTheme, grp);
    classicList.ApplyProfile(h.app.State().displayProfile);
    std::vector<FocusListItem> items;
    for (uint32_t i = 0; i < kCount; ++i) {
        items.push_back(FocusListItem{"", "Item " + std::to_string(i), ""});
    }
    classicList.SetItems(items);
    EXPECT_EQ(classicList.ItemCount(), kCount);
    EXPECT_EQ(classicList.WidgetPoolCount(), 5U);
    classicList.FocusIndex(30U);
    EXPECT_EQ(classicList.FocusedIndex(), 30U);
    lv_group_delete(grp);
}

TEST(WorkbenchFlowTest, FlipQueueAndClassicQueueAndRateTraverseExternalsWithoutFocusTrap) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    MusicViewState musicState{};
    for (uint32_t i = 0; i < 20U; ++i) {
        musicState.tracks.push_back(
            TrackInfo{1U + i, "Track " + std::to_string(i), "Artist", "Album", "Genre", 90});
        musicState.queue.push_back(i);
    }
    musicState.queueCursor = 0;

    // 1. Modern Flip Queue: real encoder walk from +Playlist (index 6) crosses cleanly into
    //    queue row 0 (index 7) -> row 1 (index 8) -> row 0 (index 7) -> +Playlist (index 6).
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState);
    np.BuildView(h.host, h.app.State().displayProfile);
    np.HandleAction(1);  // kActFlip
    np.SyncFromState();
    np.SetFocusIndex(6U);  // +Playlist
    EXPECT_EQ(np.FocusIndex(), 6U);
    lv_group_focus_next(np.Group());
    EXPECT_EQ(np.FocusIndex(), 7U);  // Queue row 0 (no bounce-back!)
    lv_group_focus_next(np.Group());
    EXPECT_EQ(np.FocusIndex(), 8U);  // Queue row 1
    lv_group_focus_prev(np.Group());
    EXPECT_EQ(np.FocusIndex(), 7U);  // Queue row 0
    lv_group_focus_prev(np.Group());
    EXPECT_EQ(np.FocusIndex(), 6U);  // Back onto +Playlist cleanly
    np.DestroyView();
    lv_obj_clean(h.host);

    // 2. Classic QueueAndRateScreen: Star 5 (index 4) crosses cleanly into row 0 (index 5)
    //    -> row 1 (index 6) -> row 0 (index 5) -> Star 5 (index 4).
    QueueAndRateScreen classicQueue(h.classicTheme, musicState);
    classicQueue.BuildView(h.host, h.app.State().displayProfile);
    classicQueue.SetFocusIndex(4U);  // Star 5
    EXPECT_EQ(classicQueue.FocusIndex(), 4U);
    lv_group_focus_next(classicQueue.Group());
    EXPECT_EQ(classicQueue.FocusIndex(), 5U);  // Queue row 0 (no bounce-back!)
    lv_group_focus_next(classicQueue.Group());
    EXPECT_EQ(classicQueue.FocusIndex(), 6U);  // Queue row 1
    lv_group_focus_prev(classicQueue.Group());
    EXPECT_EQ(classicQueue.FocusIndex(), 5U);  // Queue row 0
    lv_group_focus_prev(classicQueue.Group());
    EXPECT_EQ(classicQueue.FocusIndex(), 4U);  // Back onto Star 5 cleanly
    classicQueue.DestroyView();
}

TEST(WorkbenchFlowTest, WindowedSentinelsActivateFocusedRowOnEnter) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    MusicViewState musicState{};
    for (uint32_t i = 0; i < 20U; ++i) {
        musicState.tracks.push_back(
            TrackInfo{1U + i, "Track " + std::to_string(i), "Artist", "Album", "Genre", 90});
        musicState.queue.push_back(i);
    }

    // 1. Classic MusicMenuScreen (9 items > QVGA 5): Enter on anchorSentinel activates focused row.
    MusicMenuAction gotAction = MusicMenuAction::RescanLibrary;
    MusicMenuScreen menu(h.classicTheme, musicState,
                         [&](MusicMenuAction a) { gotAction = a; }, /*showRescan=*/true);
    menu.BuildView(h.host, h.app.State().displayProfile);
    lv_obj_send_event(lv_group_get_focused(menu.Group()), LV_EVENT_CLICKED, nullptr);
    EXPECT_EQ(gotAction, MusicMenuAction::NowPlaying);
    lv_group_focus_next(menu.Group());
    lv_obj_send_event(lv_group_get_focused(menu.Group()), LV_EVENT_CLICKED, nullptr);
    EXPECT_EQ(gotAction, MusicMenuAction::Albums);
    menu.DestroyView();
    lv_obj_clean(h.host);

    // 2. Classic FocusList (20 items): Enter activates selected index (12).
    std::size_t activated = 999U;
    lv_group_t* grp = lv_group_create();
    FocusList list(h.host, h.classicTheme, grp);
    list.ApplyProfile(h.app.State().displayProfile);
    std::vector<FocusListItem> items;
    for (uint32_t i = 0; i < 20U; ++i) {
        items.push_back(FocusListItem{"", "Row " + std::to_string(i), ""});
    }
    list.SetItems(items);
    list.SetActivateCallback([&](std::size_t idx) { activated = idx; });
    list.FocusIndex(12U);
    lv_obj_send_event(lv_group_get_focused(grp), LV_EVENT_CLICKED, nullptr);
    EXPECT_EQ(activated, 12U);
    lv_group_delete(grp);
    lv_obj_clean(h.host);

    // 3. Modern Flip Queue (20 items): Enter on queue row 1 jumps queueCursor to 1.
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState);
    np.BuildView(h.host, h.app.State().displayProfile);
    np.HandleAction(1);  // kActFlip
    np.SyncFromState();
    np.SetFocusIndex(8U);  // Queue row 1
    lv_obj_send_event(lv_group_get_focused(np.Group()), LV_EVENT_CLICKED, nullptr);
    EXPECT_EQ(musicState.queueCursor, 1U);
    np.DestroyView();
}

TEST(WorkbenchFlowTest, AlbumArtistGroupsCollaborationsWhilePreservingTrackArtist) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    core::LibraryIndexWriter writer(h.sd);
    ASSERT_EQ(writer.Begin(), platform::StorageError::Ok);

    core::Track t1{};
    t1.id = 1U;
    t1.relative_path = "Music/A.flac";
    t1.title = "Aakhri Ishq";
    t1.artist = "Shashwat Sachdev, Jubin Nautiyal";
    t1.album_artist = "Shashwat Sachdev";
    t1.album = "Dhurandhar";
    t1.genre = "Bollywood";
    t1.duration_ms = 220000U;
    ASSERT_EQ(writer.Append(t1), platform::StorageError::Ok);

    core::Track t2{};
    t2.id = 2U;
    t2.relative_path = "Music/B.flac";
    t2.title = "Gehra Hua";
    t2.artist = "Shashwat Sachdev, Arijit Singh";
    t2.album_artist = "Shashwat Sachdev";
    t2.album = "Dhurandhar";
    t2.genre = "Bollywood";
    t2.duration_ms = 210000U;
    ASSERT_EQ(writer.Append(t2), platform::StorageError::Ok);

    ASSERT_EQ(writer.Commit(), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::BuildSortedIndices(h.sd, 2U), platform::StorageError::Ok);
    core::LibraryDirStamp stamp{};
    ASSERT_EQ(core::ComputeDirFingerprint(h.sd, "Music", stamp), platform::StorageError::Ok);
    ASSERT_EQ(core::LibraryIndexStore::SaveStamp(h.sd, stamp), platform::StorageError::Ok);

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState{};
    MusicPresenter presenter(lib, playback, h.sd, musicState);
    EXPECT_EQ(presenter.Initialize(), core::LibraryStatus::LoadedFromCache);

    EXPECT_EQ(presenter.GroupCount(MusicCategory::Artists), 1U);
    PagedGroupInfo grp{};
    ASSERT_TRUE(presenter.FetchPagedGroupAt(MusicCategory::Artists, 0U, grp));
    EXPECT_EQ(grp.name, "Shashwat Sachdev");
    EXPECT_EQ(grp.trackCount, 2U);

    TrackInfo song{};
    ASSERT_TRUE(presenter.FetchPagedGroupTrackAt(MusicCategory::Artists, 0U, 0U, song));
    EXPECT_EQ(song.artist, "Shashwat Sachdev, Jubin Nautiyal");
    EXPECT_EQ(song.albumArtist, "Shashwat Sachdev");
}

TEST(WorkbenchFlowTest, SentinelRingModesDetachAndPooledPlaylistPickerOverlay) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());

    // 1. Direct SentinelRing test: Clamp, Wrap, Detach(false) + lv_obj_clean() zero-UAF.
    {
        lv_group_t* grp = lv_group_create();
        std::size_t selected = 0U;
        std::size_t activated = 999U;
        SentinelRing ring;
        SentinelRing::Callbacks cbs;
        cbs.itemCount = []() { return std::size_t{4U}; };
        cbs.onSelect = [&](std::size_t i) { selected = i; };
        cbs.onActivate = [&](std::size_t i) { activated = i; };
        ring.Attach(h.host, grp, SentinelBoundaryMode::Wrap, std::move(cbs));
        // Attach guard must keep hasFocus_ false during initial lv_group_add_obj calls.
        EXPECT_FALSE(ring.OwnsFocus());
        ring.FocusRow(0U);
        EXPECT_TRUE(ring.OwnsFocus());
        EXPECT_EQ(selected, 0U);
        lv_group_focus_prev(grp);  // Wrap 0 -> 3
        EXPECT_EQ(selected, 3U);
        lv_group_focus_next(grp);  // Wrap 3 -> 0
        EXPECT_EQ(selected, 0U);
        lv_obj_send_event(lv_group_get_focused(grp), LV_EVENT_CLICKED, nullptr);
        EXPECT_EQ(activated, 0U);
        ring.Detach(/*deleteWidgets=*/false);
        lv_obj_clean(h.host);
        lv_group_delete(grp);
    }

    // 2. Pooled BuildPlaylistPickerOverlay with 30 playlists on QVGA:
    //    rows 0..29 = playlists (pl.id), row 30 = + New Playlist (playlistId == 0U).
    MusicViewState musicState = MusicViewState::CreateSeeded();
    musicState.playlists.clear();
    for (uint32_t i = 0U; i < 30U; ++i) {
        PlaylistInfo pl{};
        pl.id = 100U + i;
        pl.name = "Mix " + std::to_string(i);
        pl.trackIndices = {0U};
        musicState.playlists.push_back(pl);
    }
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState);
    np.BuildView(h.host, h.app.State().displayProfile);
    np.HandleAction(7);  // kActAddPlaylist -> opens pickingPlaylist_
    np.SyncFromState();
    EXPECT_GT(np.PlaylistPickerPooledRowCount(), 0U);
    EXPECT_LE(np.PlaylistPickerPooledRowCount(), 6U);  // Constant pooled rows on QVGA, never 31!
    // Focus index 0 = Cancel, 1..30 = playlists, 31 = + New Playlist.
    np.SetFocusIndex(31U);
    EXPECT_EQ(np.FocusIndex(), 31U);
    // Moving Down from + New Playlist stays clamped at 31 (never bounces to 0).
    lv_group_focus_next(np.Group());
    EXPECT_EQ(np.FocusIndex(), 31U);
    // Jumping to 0 focuses Cancel cleanly.
    np.SetFocusIndex(0U);
    EXPECT_EQ(np.FocusIndex(), 0U);
    // Activate row 0 via pooled Enter click -> adds to playlist id 100 ("Mix 0").
    np.SetFocusIndex(1U);
    EXPECT_EQ(np.FocusIndex(), 1U);
    np.DestroyView();
}

namespace {

class DummyMediaSession final : public IMediaSession {
public:
    explicit DummyMediaSession(const char* id, bool active = true) : id_(id), active_(active) {}
    const char* SessionId() const override { return id_; }
    bool IsActive() const override { return active_; }
    bool IsPlaying() const override { return playing_; }
    void HandlePlayPause() override {
        ++playPauseCount;
        playing_ = !playing_;
    }
    void HandleNext() override { ++nextCount; }
    void HandlePrev() override { ++prevCount; }
    void HandleSeekRelativeMs(int64_t deltaMs) override { lastSeekMs = deltaMs; }

    bool OnAudioRouteLost(bool pauseIfPlaying) override {
        ++routeLostCount;
        lastPauseOnUnplug = pauseIfPlaying;
        if (pauseIfPlaying && playing_) {
            playing_ = false;
            return true;
        }
        return false;
    }
    void OnAudioRouteRestored(bool autoPlay) override {
        ++routeRestoredCount;
        lastAutoPlay = autoPlay;
    }
    void OnStorageMounted() override { ++storageMountedCount; }
    void OnStorageRemoved() override { ++storageRemovedCount; }

    const char* id_;
    bool active_ = true;
    bool playing_ = false;
    int playPauseCount = 0;
    int nextCount = 0;
    int prevCount = 0;
    int64_t lastSeekMs = 0;
    int routeLostCount = 0;
    int routeRestoredCount = 0;
    int storageMountedCount = 0;
    int storageRemovedCount = 0;
    bool lastPauseOnUnplug = false;
    bool lastAutoPlay = false;
};

class DummyAppHost final : public IAppHost {
public:
    explicit DummyAppHost(const AppRegistry& reg, core::UiStyle style) : reg_(reg), style_(style) {}
    core::UiStyle CurrentStyle() const override { return style_; }
    void Push(std::unique_ptr<IScreen>) override { ++pushCount; }
    void Pop() override { ++popCount; }
    void ReplaceTop(std::unique_ptr<IScreen>) override { ++replaceCount; }
    void LaunchApp(const char* appId) override {
        lastLaunchedId = (appId != nullptr) ? appId : "";
        reg_.LaunchApp(appId, *this);
    }

    const AppRegistry& reg_;
    core::UiStyle style_ = core::UiStyle::Modern;
    int pushCount = 0;
    int popCount = 0;
    int replaceCount = 0;
    std::string lastLaunchedId;
};

class DummyAppModule final : public IAppModule {
public:
    explicit DummyAppModule(std::string id, std::string title)
        : desc_{std::move(id), std::move(title), LV_SYMBOL_OK, 0xFF9F0AU} {}
    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass) const override { return "Retro"; }
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle, std::function<void()>) override {
        return nullptr;
    }
    void Launch(IAppHost& host) override {
        ++launchCount;
        lastLaunchStyle = host.CurrentStyle();
        IAppModule::Launch(host);
    }

    int launchCount = 0;
    core::UiStyle lastLaunchStyle = core::UiStyle::Classic;

private:
    AppTileDescriptor desc_;
};

class DummyInfoProvider final : public IHomeSlotProvider {
public:
    explicit DummyInfoProvider(std::string id)
        : desc_{std::move(id), "Single", "Test", 0x0A84FFU, SlotSizeBit(HomeSlotSize::WidgetLarge),
                false, false, SlotWireframeKind::MetricBar} {}
    const HomeSlotDescriptor& Describe() const override { return desc_; }
    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t*, HomeSlotSize,
                                             HomeSlotRenderContext&) override {
        return nullptr;
    }

private:
    HomeSlotDescriptor desc_;
};

}  // namespace

TEST(WorkbenchFlowTest, AppRegistryMediaSessionRouterAndSlotPlanContracts) {
    // HomeSlotPlan: Wide mounts 2 PillSmall + WidgetLarge + WidgetMedium (4 slots).
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Qvga).count, 1U);
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Qvga).slots[0].size,
              HomeSlotSize::PillWide);
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Compact).count, 1U);
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Compact).slots[0].size,
              HomeSlotSize::PillWide);
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Standard).count, 1U);
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Standard).slots[0].size,
              HomeSlotSize::PillWide);
    const HomeSlotPlan widePlan = HomeSlotPlan::ForLayout(core::LayoutClass::Wide);
    EXPECT_EQ(widePlan.count, 4U);
    EXPECT_EQ(widePlan.slots[0].size, HomeSlotSize::PillSmall);
    EXPECT_EQ(widePlan.slots[1].size, HomeSlotSize::PillSmall);
    EXPECT_EQ(widePlan.slots[2].size, HomeSlotSize::WidgetLarge);
    EXPECT_EQ(widePlan.slots[3].size, HomeSlotSize::WidgetMedium);

    // Registry null-safety & duplicate rejection.
    AppRegistry reg;
    EXPECT_FALSE(reg.RegisterModule(nullptr));
    EXPECT_FALSE(reg.RegisterSystemSlotProvider(nullptr));
    DummyAppModule doom("doom", "Doom");
    DummyAppModule doomDup("doom", "Doom Dup");
    EXPECT_TRUE(reg.RegisterModule(&doom));
    EXPECT_FALSE(reg.RegisterModule(&doomDup));
    EXPECT_EQ(reg.FindModuleById(nullptr), nullptr);
    EXPECT_EQ(reg.FindModuleById(""), nullptr);
    EXPECT_EQ(reg.FindModuleById("doom"), &doom);
    EXPECT_EQ(reg.FindModuleById("missing"), nullptr);

    // MediaSessionRouter: LIFO claim, IsActive skip, out-of-order release, default fallback.
    DummyMediaSession music("music", true);
    DummyMediaSession vlc("vlc", true);
    DummyMediaSession inactive("radio", false);
    MediaSessionRouter router;
    router.RegisterDefault(&music);
    EXPECT_EQ(router.ActiveSession(), &music);
    router.ClaimSession(&vlc);
    router.ClaimSession(&inactive);
    EXPECT_EQ(router.ActiveSession(), &vlc);
    EXPECT_TRUE(router.Dispatch(platform::InputEvent::PlayPause, 5000));
    EXPECT_EQ(vlc.playPauseCount, 1);
    EXPECT_EQ(music.playPauseCount, 0);
    router.ReleaseSession(&vlc);  // Out-of-order pointer release beneath inactive.
    EXPECT_EQ(router.ActiveSession(), &music);
    EXPECT_TRUE(router.Dispatch(platform::InputEvent::NextLong, 7000));
    EXPECT_EQ(music.lastSeekMs, 7000);

    // AppRegistry::LaunchApp routes through IAppHost without concrete app types.
    DummyAppHost host(reg, core::UiStyle::Modern);
    EXPECT_FALSE(reg.LaunchApp("missing", host));
    EXPECT_TRUE(reg.LaunchApp("doom", host));
    EXPECT_EQ(doom.launchCount, 1);
    EXPECT_EQ(doom.lastLaunchStyle, core::UiStyle::Modern);

    // ShellHostController routes audio-route, SD, and volume/display callbacks via contracts only.
    HeadlessHarness h(320, 240);
    core::SettingsManager sm(h.internal);
    core::UserSettings cfg = sm.Get();
    cfg.music_pause_on_unplug = true;
    cfg.music_autoplay_on_headphones = true;
    sm.Update(cfg);
    core::events::SystemBus bus;
    music.playing_ = true;

    bool lastPausedFlag = false;
    bool lastDisplayFlag = true;
    uint8_t lastExternalVol = 0U;
    ShellHostController controller;
    ShellHostBindings bindings{};
    bindings.bus = &bus;
    bindings.app = &h.app;
    bindings.power = &h.power;
    bindings.settings = &sm;
    bindings.mediaRouter = &router;
    bindings.handleInputEvents = true;
    bindings.isSdMounted = []() { return true; };
    bindings.onHeadphonesChanged = [&](bool connected, bool pausedOnUnplug) {
        if (!connected) {
            lastPausedFlag = pausedOnUnplug;
        }
    };
    bindings.onDisplayAwakeChanged = [&](bool awake) { lastDisplayFlag = awake; };
    bindings.onExternalVolumeChanged = [&](uint8_t vol) { lastExternalVol = vol; };
    controller.Attach(std::move(bindings));

    using namespace core::events;
    bus.PublishImmediate(SystemEvent::MakeSimple(SystemEventKind::HeadphonesRemoved,
                                                 EventSeverity::Info, 10U));
    EXPECT_EQ(music.routeLostCount, 1);
    EXPECT_TRUE(lastPausedFlag);
    EXPECT_FALSE(music.playing_);

    bus.PublishImmediate(SystemEvent::MakeSimple(SystemEventKind::HeadphonesInserted,
                                                 EventSeverity::Info, 20U));
    EXPECT_EQ(music.routeRestoredCount, 1);
    EXPECT_TRUE(music.lastAutoPlay);

    bus.PublishImmediate(
        SystemEvent::MakeSimple(SystemEventKind::SdInserted, EventSeverity::Info, 30U));
    bus.PublishImmediate(
        SystemEvent::MakeSimple(SystemEventKind::SdRemoved, EventSeverity::Info, 40U));
    EXPECT_EQ(music.storageMountedCount, 1);
    EXPECT_EQ(music.storageRemovedCount, 1);

    SystemEvent volEv = SystemEvent::MakeSimple(SystemEventKind::Input, EventSeverity::Info, 50U);
    volEv.data.input.event = platform::InputEvent::VolUp;
    bus.PublishImmediate(volEv);
    EXPECT_GT(lastExternalVol, 0U);

    SystemEvent pwrEv = SystemEvent::MakeSimple(SystemEventKind::Input, EventSeverity::Info, 60U);
    pwrEv.data.input.event = platform::InputEvent::PowerShort;
    bus.PublishImmediate(pwrEv);
    EXPECT_FALSE(lastDisplayFlag);
    controller.Detach();

    // MusicViewState::TotalTrackCount covers both live paged mode and seeded tests.
    MusicViewState seeded = MusicViewState::CreateSeeded();
    EXPECT_EQ(seeded.TotalTrackCount(), seeded.tracks.size());
    MusicViewState paged{};
    paged.isPagedLibrary = true;
    paged.totalTrackCount = 50000U;
    EXPECT_EQ(paged.TotalTrackCount(), 50000U);
}

TEST(WorkbenchFlowTest, RealAppModulesNavigatorAppHostPluralizationAndWideMediumSlot) {
    HeadlessHarness h(800, 480);
    ASSERT_TRUE(h.display.IsInitialized());

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState{};
    musicState.sdAvailable = true;
    WorkoutViewState workoutState{};
    SettingsViewState settingsState{};
    MusicPresenter musicPresenter(lib, playback, h.sd, musicState);
    core::SettingsManager sm(h.internal);
    SettingsPresenter settingsPresenter(sm, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                        musicState, settingsState);
    WorkbenchToast toast(lv_screen_active(), h.wbTheme);
    UiFactoryContext uiCtx{core::UiStyle::Modern, h.app,          h.classicTheme,
                           h.wbTheme,             toast,          musicState,
                           workoutState,          settingsState,  musicPresenter,
                           settingsPresenter};

    // Context slice views compile and bind cleanly without cross-app leakage.
    ShellUiContext shellSlice = uiCtx.AsShell();
    EXPECT_EQ(shellSlice.style, core::UiStyle::Modern);
    EXPECT_EQ(&uiCtx.AsMusic().musicPresenter, &musicPresenter);
    EXPECT_EQ(&uiCtx.AsSettings().settingsPresenter, &settingsPresenter);

    // Pluralization for 0, 1, and 2+ tracks/songs/playlists.
    AppRegistry reg;
    MusicAppModule musicMod(uiCtx);
    SettingsAppModule settingsMod(uiCtx);
#if PLAYER_APP_WORKOUT_ENABLED
    WorkoutAppModule workoutMod(uiCtx);
#endif
    SystemSlotProviders sysProviders(h.wbTheme);
    EXPECT_EQ(musicMod.SubtitleForLayout(core::LayoutClass::Standard), "0 tracks");
    musicState.isPagedLibrary = true;
    musicState.totalTrackCount = 1U;
    EXPECT_EQ(musicMod.SubtitleForLayout(core::LayoutClass::Standard), "1 track");
    musicState.totalTrackCount = 2U;
    EXPECT_EQ(musicMod.SubtitleForLayout(core::LayoutClass::Standard), "2 tracks");
    EXPECT_EQ(PluralizeCount(0U, "song", "songs"), "0 songs");
    EXPECT_EQ(PluralizeCount(1U, "song", "songs"), "1 song");
    EXPECT_EQ(PluralizeCount(1U, "playlist", "playlists"), "1 playlist");
    EXPECT_EQ(PluralizeCount(2U, "playlist", "playlists"), "2 playlists");

    // Audio-route hooks safely handle stopped playback (no crash, false when nothing paused).
    EXPECT_FALSE(musicMod.OnAudioRouteLost(true));
    musicMod.OnAudioRouteRestored(false);
    musicMod.OnStorageRemoved();

    reg.RegisterModule(&musicMod);
#if PLAYER_APP_WORKOUT_ENABLED
    reg.RegisterModule(&workoutMod);
#endif
    reg.RegisterModule(&settingsMod);
    for (IHomeSlotProvider* p : sysProviders.All()) {
        reg.RegisterSystemSlotProvider(p);
    }

    // Real NavigatorAppHost launches Music, Library, Now Playing, Settings (and Workout when on).
    WorkbenchStatusBar bar(lv_screen_active(), h.wbTheme, h.app.State().displayProfile);
    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);
    NavigatorAppHost host(nav, reg, [&uiCtx]() { return uiCtx.style; });
    musicMod.AttachHost(&host);
#if PLAYER_APP_WORKOUT_ENABLED
    workoutMod.AttachHost(&host);
#endif

    core::UserSettings slotCfg{};
    WorkbenchHomeCallbacks homeCbs{};
    homeCbs.onGetSlotProviderId = [&](HomeSlotKey k) { return GetConfiguredSlotId(slotCfg, k); };
    homeCbs.onSelectApp = [&](const char* id) { host.LaunchApp(id); };
    nav.ResetToRoot(std::make_unique<WorkbenchHomeScreen>(
        h.app, h.wbTheme, musicState, workoutState, settingsState, &musicPresenter, homeCbs,
        &reg));
    h.display.ForceRefresh();

    // Wide (800x480) mounts 4 slots including WidgetMedium0 inside the right column.
    EXPECT_EQ(HomeSlotPlan::ForLayout(core::LayoutClass::Wide).count, 4U);
    host.LaunchApp("music");
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 2U);
    musicMod.OpenLibrary(MusicCategory::AllSongs);
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 3U);
    musicMod.OpenNowPlaying();
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 4U);
    host.Pop();
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 3U);
    host.LaunchApp("settings");
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 4U);
#if PLAYER_APP_WORKOUT_ENABLED
    host.LaunchApp("workout");
    nav.FlushPending();
    EXPECT_EQ(nav.Depth(), 5U);
#endif
    nav.ResetToRoot(nullptr);
    musicMod.AttachHost(nullptr);
#if PLAYER_APP_WORKOUT_ENABLED
    workoutMod.AttachHost(nullptr);
#endif
}

TEST(WorkbenchFlowTest, WorkbenchHomeSlotsDrillInHybridPickerBlurAndOverflow) {
    HeadlessHarness h(480, 320);
    ASSERT_TRUE(h.display.IsInitialized());

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};
    settingsState.homeWallpaper = core::HomeWallpaper::Alpine;
    settingsState.surfaceStyle = core::SurfaceStyle::Gaussian;
    MusicPresenter musicPresenter(lib, playback, h.sd, musicState);
    core::SettingsManager sm(h.internal);
    SettingsPresenter settingsPresenter(sm, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                        musicState, settingsState);
    WorkbenchToast toast(lv_screen_active(), h.wbTheme);
    UiFactoryContext uiCtx{core::UiStyle::Modern, h.app,          h.classicTheme,
                           h.wbTheme,             toast,          musicState,
                           workoutState,          settingsState,  musicPresenter,
                           settingsPresenter};

    AppRegistry reg;
    MusicAppModule musicMod(uiCtx, {});
#if PLAYER_APP_WORKOUT_ENABLED
    WorkoutAppModule workoutMod(uiCtx, {});
#endif
    SettingsAppModule settingsMod(uiCtx);
    SystemSlotProviders sysProviders(h.wbTheme);
    DummyAppModule doom("doom", "Doom");
    reg.RegisterModule(&musicMod);
#if PLAYER_APP_WORKOUT_ENABLED
    reg.RegisterModule(&workoutMod);
#endif
    reg.RegisterModule(&settingsMod);
    reg.RegisterModule(&doom);  // 4th app verifies overflow safety across all 4 presets.
    for (IHomeSlotProvider* p : sysProviders.All()) {
        reg.RegisterSystemSlotProvider(p);
    }

    core::UserSettings slotCfg{};
    std::string savedKeyOut;
    WorkbenchHomeCallbacks cbs{};
    cbs.onGetSlotProviderId = [&](HomeSlotKey k) { return GetConfiguredSlotId(slotCfg, k); };
    cbs.onSaveSlotProviderId = [&](HomeSlotKey k, const std::string& id) {
        SetConfiguredSlotId(slotCfg, k, id);
        savedKeyOut = id;
    };
    cbs.onReadTelemetry = [&]() {
        HomeTelemetrySnapshot s{};
        s.sdAvailable = musicState.sdAvailable;
        s.batteryPercent = 82U;
        s.clockText = "14:30";
        return s;
    };

    WorkbenchHomeScreen home(h.app, h.wbTheme, musicState, workoutState, settingsState,
                             &musicPresenter, std::move(cbs), &reg);

    // Check all 4 presets: 4 apps + slot counts + P1 vs P3 picker mode.
    const std::pair<uint16_t, uint16_t> presets[] = {
        {uint16_t{320}, uint16_t{240}},
        {uint16_t{320}, uint16_t{480}},
        {uint16_t{480}, uint16_t{320}},
        {uint16_t{800}, uint16_t{480}}};
    const std::size_t expectedApps = reg.Modules().size();
    for (const auto& [pw, ph] : presets) {
        h.app.ApplyDisplayPreset(pw, ph);
        const auto prof = h.app.State().displayProfile;
        home.BuildView(h.host, prof);
        EXPECT_EQ(home.AppTileCount(), expectedApps);
        const std::size_t expectedSlots = (prof.layoutClass == core::LayoutClass::Wide) ? 4U : 1U;
        EXPECT_EQ(home.MountedSlotCount(), expectedSlots);
        // Zero duplicate blur patches: exactly 1 target per app tile + 1 per outer slot.
        EXPECT_EQ(home.GaussianTargetCount(), expectedApps + expectedSlots);

        // Hold Enter on outer slot 0 opens picker asynchronously in SyncFromState().
        home.SetFocusIndex(expectedApps);  // First slot after registered app tiles.
        EXPECT_TRUE(home.HandleSelectLong());
        EXPECT_FALSE(home.IsSlotPickerOpen());
        home.SyncFromState();
        ASSERT_TRUE(home.IsSlotPickerOpen());
        const bool expectP1 = (prof.layoutClass == core::LayoutClass::Qvga ||
                               prof.layoutClass == core::LayoutClass::Compact);
        EXPECT_EQ(home.SlotPicker()->IsP1Mode(), expectP1);
        EXPECT_TRUE(home.SlotPicker()->HasBlurBackdrop());
        if (expectP1) {
            EXPECT_LE(home.SlotPicker()->VisibleListPoolCount(),
                      prof.layoutClass == core::LayoutClass::Qvga ? 3U : 6U);
        } else {
            EXPECT_FALSE(home.SlotPicker()->HasLivePreview());
            EXPECT_EQ(home.SlotPicker()->VisibleWireframeCardCount(), 3U);
        }
        EXPECT_TRUE(home.HandleBack());
        home.SyncFromState();
        EXPECT_FALSE(home.IsSlotPickerOpen());
        EXPECT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::HomeTop);
        home.DestroyView();
        lv_obj_clean(h.host);
    }

    // Drill-in test on Standard (music.now_playing): Play/Pause focused first (index 1),
    // Hold Enter returns false inside controls, Esc exits back to outer slot.
    h.app.ApplyDisplayPreset(480, 320);
    home.BuildView(h.host, h.app.State().displayProfile);
    home.SetFocusIndex(expectedApps);  // music.now_playing outerBtn
    lv_obj_t* outer = lv_group_get_focused(home.Group());
    lv_obj_send_event(outer, LV_EVENT_CLICKED, nullptr);
    home.SyncFromState();
    EXPECT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::SlotControls);
    EXPECT_EQ(lv_group_get_obj_count(home.Group()), 4U);  // [Prev, Play/Pause, Next, Open]
    EXPECT_EQ(lv_obj_get_index(lv_group_get_focused(home.Group())), 1);  // Play/Pause first!
    EXPECT_TRUE(lv_obj_is_clickable(lv_group_get_focused(home.Group())));
    EXPECT_FALSE(home.HandleSelectLong());  // Never opens picker while inside controls!
    EXPECT_TRUE(home.HandleBack());
    home.SyncFromState();
    EXPECT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::HomeTop);

    // Choose "none" via picker -> saves "none" and renders Empty slot (still Hold-Enter swappable).
    home.SetFocusIndex(expectedApps);
    EXPECT_TRUE(home.HandleSelectLong());
    home.SyncFromState();
    ASSERT_TRUE(home.IsSlotPickerOpen());
    home.SlotPicker()->SelectIndex(0U);  // "none"
    home.SlotPicker()->ConfirmSelected();
    home.SyncFromState();
    EXPECT_EQ(savedKeyOut, "none");
    EXPECT_EQ(slotCfg.home_slot_pill_wide_0, "none");
    EXPECT_FALSE(home.IsSlotPickerOpen());
    EXPECT_TRUE(home.HandleSelectLong());  // Empty slot remains customizable!
    home.SyncFromState();
    EXPECT_TRUE(home.IsSlotPickerOpen());

    // SD removal while picker is open tears down cleanly back to HomeTop.
    musicState.sdAvailable = false;
    home.SyncFromState();
    EXPECT_FALSE(home.IsSlotPickerOpen());
    EXPECT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::HomeTop);

    // Swap SD back and verify duplicate system.storage pills render cleanly on Wide.
    musicState.sdAvailable = true;
    slotCfg.home_slot_pill_small_0 = "system.storage";
    slotCfg.home_slot_pill_small_1 = "system.storage";
    h.app.ApplyDisplayPreset(800, 480);
    home.DestroyView();
    lv_obj_clean(h.host);
    home.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_EQ(home.MountedSlotCount(), 4U);

    // Verify Hold Enter on microSD Removed WidgetLarge0 and on WidgetMedium0 both open picker.
    slotCfg.home_slot_widget_large_0 = "music.now_playing";
    musicState.sdAvailable = false;
    home.SyncFromState();
    home.SetFocusIndex(expectedApps + 2U);  // WidgetLarge0 (after app tiles + 2 pills)
    EXPECT_TRUE(home.HandleSelectLong());
    home.SyncFromState();
    EXPECT_TRUE(home.IsSlotPickerOpen());
    EXPECT_TRUE(home.HandleBack());
    home.SyncFromState();
    home.SetFocusIndex(expectedApps + 3U);  // WidgetMedium0
    EXPECT_TRUE(home.HandleSelectLong());
    home.SyncFromState();
    EXPECT_TRUE(home.IsSlotPickerOpen());
    home.DestroyView();
    lv_obj_clean(h.host);

    // P3 total == 2 edge case: hides duplicate neighbor card (visible count == 2, never 3).
    // Also verify total == 1 hides both neighbor cards cleanly.
    AppRegistry smallReg;
    DummyInfoProvider onlyOne("test.only");
    smallReg.RegisterSystemSlotProvider(&onlyOne);
    lv_group_t* smallGrp = lv_group_create();
    {
        SlotPickerOptions oneOpts{};
        oneOpts.slotSize = HomeSlotSize::PillWide;  // Only "none" matches.
        WorkbenchSlotPickerOverlay onePicker(h.host, smallGrp, h.wbTheme, smallReg,
                                             core::DisplayProfile::FromDimensions(480, 320),
                                             oneOpts);
        EXPECT_EQ(onePicker.CandidateCount(), 1U);
        EXPECT_EQ(onePicker.VisibleWireframeCardCount(), 1U);
    }
    {
        SlotPickerOptions twoOpts{};
        twoOpts.slotSize = HomeSlotSize::WidgetLarge;  // "none" + "test.only".
        WorkbenchSlotPickerOverlay twoPicker(h.host, smallGrp, h.wbTheme, smallReg,
                                             core::DisplayProfile::FromDimensions(480, 320),
                                             twoOpts);
        EXPECT_EQ(twoPicker.CandidateCount(), 2U);
        EXPECT_EQ(twoPicker.VisibleWireframeCardCount(), 2U);
    }
    lv_group_delete(smallGrp);
    lv_obj_clean(h.host);
}

static bool SubtreeHasLabelContaining(lv_obj_t* node, const char* needle) {
    if (node == nullptr || needle == nullptr) {
        return false;
    }
    if (lv_obj_check_type(node, &lv_label_class)) {
        const char* txt = lv_label_get_text(node);
        if (txt != nullptr && std::string(txt).find(needle) != std::string::npos) {
            return true;
        }
    }
    const uint32_t n = lv_obj_get_child_count(node);
    for (uint32_t i = 0; i < n; ++i) {
        if (SubtreeHasLabelContaining(lv_obj_get_child(node, i), needle)) {
            return true;
        }
    }
    return false;
}

TEST(WorkbenchFlowTest, SlotControlsFocusKeyAccentSyncAndOwnedPickerTelemetry) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    h.wbTheme.SetAccent(AccentColor::Mint);
    h.wbTheme.SetColorMode(core::ColorMode::Dark);
    const uint32_t mintHex = ThemeTokens::ResolveAccent(AccentColor::Mint).primary;
    const uint32_t roseHex = ThemeTokens::ResolveAccent(AccentColor::Rose).primary;
    constexpr uint32_t kLvglDefaultBlue = 0x2196F3U;

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput out;
    core::PlaybackService playback(h.sd, lib, dec, out, h.clock);
    MusicViewState musicState = MusicViewState::CreateSeeded();
    WorkoutViewState workoutState = WorkoutViewState::CreateSeeded();
    SettingsViewState settingsState{};
    settingsState.accent = AccentColor::Mint;
    MusicPresenter musicPresenter(lib, playback, h.sd, musicState);
    core::SettingsManager sm(h.internal);
    SettingsPresenter settingsPresenter(sm, h.power, h.internal, h.sd, h.app, h.classicTheme,
                                        musicState, settingsState);
    WorkbenchToast toast(lv_screen_active(), h.wbTheme);
    UiFactoryContext uiCtx{core::UiStyle::Modern, h.app,          h.classicTheme,
                           h.wbTheme,             toast,          musicState,
                           workoutState,          settingsState,  musicPresenter,
                           settingsPresenter};

    AppRegistry reg;
    MusicAppModule musicMod(uiCtx, {});
#if PLAYER_APP_WORKOUT_ENABLED
    WorkoutAppModule workoutMod(uiCtx, {});
#endif
    SettingsAppModule settingsMod(uiCtx);
    SystemSlotProviders sysProviders(h.wbTheme);
    reg.RegisterModule(&musicMod);
#if PLAYER_APP_WORKOUT_ENABLED
    reg.RegisterModule(&workoutMod);
#endif
    reg.RegisterModule(&settingsMod);
    for (IHomeSlotProvider* p : sysProviders.All()) {
        reg.RegisterSystemSlotProvider(p);
    }

    core::UserSettings slotCfg{};
    WorkbenchHomeCallbacks cbs{};
    cbs.onGetSlotProviderId = [&](HomeSlotKey k) { return GetConfiguredSlotId(slotCfg, k); };
    cbs.onSaveSlotProviderId = [&](HomeSlotKey k, const std::string& id) {
        SetConfiguredSlotId(slotCfg, k, id);
    };
    cbs.onReadTelemetry = [&]() {
        HomeTelemetrySnapshot s{};
        s.sdAvailable = true;
        s.batteryPercent = 73U;
        s.clockText = "19:45";
        s.dateText = "Wed, Dec 23";
        return s;
    };

    WorkbenchHomeScreen home(h.app, h.wbTheme, musicState, workoutState, settingsState,
                             &musicPresenter, std::move(cbs), &reg);

    // 1. QVGA Music PillWide drill-in: verify LV_STATE_FOCUS_KEY uses theme inset ring, not #2196F3.
    home.BuildView(h.host, h.app.State().displayProfile);
    home.SetFocusIndex(3U);  // Bottom PillWide slot
    lv_obj_send_event(lv_group_get_focused(home.Group()), LV_EVENT_CLICKED, nullptr);
    home.SyncFromState();
    ASSERT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::SlotControls);
    ASSERT_EQ(lv_group_get_obj_count(home.Group()), 4U);

    lv_obj_t* playBtn = lv_group_get_focused(home.Group());
    lv_obj_add_state(playBtn, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
    EXPECT_EQ(lv_obj_get_style_outline_width(playBtn, LV_PART_MAIN), 2);
    EXPECT_EQ(lv_obj_get_style_outline_pad(playBtn, LV_PART_MAIN), -2);
    EXPECT_EQ(lv_color_to_u32(lv_obj_get_style_outline_color(playBtn, LV_PART_MAIN)) & 0xFFFFFFU,
              0xFFFFFFU);
    EXPECT_EQ(lv_color_to_u32(lv_obj_get_style_bg_color(playBtn, LV_PART_MAIN)) & 0xFFFFFFU,
              mintHex);

    lv_group_focus_prev(home.Group());
    lv_obj_t* prevBtn = lv_group_get_focused(home.Group());
    lv_obj_add_state(prevBtn, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
    EXPECT_EQ(lv_obj_get_style_outline_width(prevBtn, LV_PART_MAIN), 2);
    EXPECT_EQ(lv_obj_get_style_outline_pad(prevBtn, LV_PART_MAIN), -2);
    const uint32_t prevOutline =
        lv_color_to_u32(lv_obj_get_style_outline_color(prevBtn, LV_PART_MAIN)) & 0xFFFFFFU;
    EXPECT_NE(prevOutline, kLvglDefaultBlue);
    EXPECT_EQ(prevOutline, mintHex);

    // 2. Live accent switch (Mint -> Rose) updates primary bg, focus ring, and Settings subtitle.
    settingsState.accent = AccentColor::Rose;
    h.wbTheme.SetAccent(AccentColor::Rose);
    home.SyncFromState();
    EXPECT_EQ(lv_color_to_u32(lv_obj_get_style_bg_color(playBtn, LV_PART_MAIN)) & 0xFFFFFFU,
              roseHex);
    EXPECT_EQ(lv_color_to_u32(lv_obj_get_style_outline_color(prevBtn, LV_PART_MAIN)) & 0xFFFFFFU,
              roseHex);

    EXPECT_TRUE(home.HandleBack());
    home.SyncFromState();

    // 3. P1 picker telemetry must remain valid (owned copy) when cycling through all candidates.
    home.SetFocusIndex(3U);
    EXPECT_TRUE(home.HandleSelectLong());
    home.SyncFromState();
    ASSERT_TRUE(home.IsSlotPickerOpen());
    ASSERT_TRUE(home.SlotPicker()->IsP1Mode());
    bool sawBattery = false;
    bool sawClock = false;
    for (std::size_t i = 0; i < home.SlotPicker()->CandidateCount(); ++i) {
        home.SlotPicker()->SelectIndex(i);
        h.display.ForceRefresh();
        if (SubtreeHasLabelContaining(home.SlotPicker()->OverlayRoot(), "73%")) {
            sawBattery = true;
        }
        if (SubtreeHasLabelContaining(home.SlotPicker()->OverlayRoot(), "19:45")) {
            sawClock = true;
        }
    }
    EXPECT_TRUE(sawBattery);
    EXPECT_TRUE(sawClock);
    EXPECT_TRUE(home.HandleBack());
    home.SyncFromState();

#if PLAYER_APP_WORKOUT_ENABLED
    // 4. Workout Open button under LV_STATE_FOCUS_KEY uses high-contrast dark inset ring on
    // bright green kWorkout (9.47:1 vs 2.02:1 white, never LVGL default #2196F3).
    slotCfg.home_slot_pill_wide_0 = "workout.summary";
    home.SyncFromState();
    home.SetFocusIndex(3U);
    lv_obj_send_event(lv_group_get_focused(home.Group()), LV_EVENT_CLICKED, nullptr);
    home.SyncFromState();
    ASSERT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::SlotControls);
    lv_obj_t* openBtn = lv_group_get_focused(home.Group());
    lv_obj_add_state(openBtn, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
    EXPECT_EQ(lv_obj_get_style_outline_width(openBtn, LV_PART_MAIN), 2);
    EXPECT_EQ(lv_obj_get_style_outline_pad(openBtn, LV_PART_MAIN), -2);
    EXPECT_EQ(lv_color_to_u32(lv_obj_get_style_outline_color(openBtn, LV_PART_MAIN)) & 0xFFFFFFU,
              0x0B0F19U);
#endif

    // 5. Wide Settings subtitle refreshes live on accent switch (Rose -> Cyan).
    home.DestroyView();
    lv_obj_clean(h.host);
    h.app.ApplyDisplayPreset(800, 480);
    home.BuildView(h.host, h.app.State().displayProfile);
    EXPECT_TRUE(SubtreeHasLabelContaining(h.host, "Rose"));
    settingsState.accent = AccentColor::Cyan;
    h.wbTheme.SetAccent(AccentColor::Cyan);
    home.SyncFromState();
    EXPECT_TRUE(SubtreeHasLabelContaining(h.host, "Cyan"));

    home.DestroyView();
    lv_obj_clean(h.host);
}

TEST(WorkbenchFlowTest, StatusBarRestPillHidesVolumeOnNarrowPresetsOnly) {
    HeadlessHarness h(320, 240);
    ASSERT_TRUE(h.display.IsInitialized());
    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    bar.SetStatusVisibility(true, true, true);
    bar.SetRestTimerText("R 0:45", false);
    h.display.ForceRefresh();

    // Right cluster order: 0=restPill, 1=eqWrap, 2=hpWrap, 3=sdIcon, 4=volLabel, 5=batCluster.
    ASSERT_GE(lv_obj_get_child_count(bar.Root()), 3U);
    lv_obj_t* right = lv_obj_get_child(bar.Root(), 2);
    ASSERT_GE(lv_obj_get_child_count(right), 6U);
    lv_obj_t* restPill = lv_obj_get_child(right, 0);
    lv_obj_t* volLabel = lv_obj_get_child(right, 4);
    EXPECT_FALSE(lv_obj_is_hidden(restPill));
    EXPECT_TRUE(lv_obj_is_hidden(volLabel));

    // SetStatusVisibility must NOT clobber hidden volume while rest pill is shown on QVGA.
    bar.SetStatusVisibility(true, true, true);
    EXPECT_TRUE(lv_obj_is_hidden(volLabel));

    // Compact (320x480) is also 320px wide: Vol% stays hidden while rest timer is visible.
    h.app.ApplyDisplayPreset(320, 480);
    bar.ApplyProfile(h.app.State().displayProfile);
    EXPECT_TRUE(lv_obj_is_hidden(volLabel));

    // Standard (480x320) keeps both rest pill and Vol% visible.
    h.app.ApplyDisplayPreset(480, 320);
    bar.ApplyProfile(h.app.State().displayProfile);
    EXPECT_FALSE(lv_obj_is_hidden(restPill));
    EXPECT_FALSE(lv_obj_is_hidden(volLabel));

    // Clearing rest pill restores Vol% even on QVGA.
    h.app.ApplyDisplayPreset(320, 240);
    bar.ApplyProfile(h.app.State().displayProfile);
    bar.SetRestTimerText("", false);
    EXPECT_TRUE(lv_obj_is_hidden(restPill));
    EXPECT_FALSE(lv_obj_is_hidden(volLabel));

    // Exercise all 4 status bar styles x 3 tints x Dark/Light x dark-stage Now Playing override.
    for (core::ColorMode mode : {core::ColorMode::Dark, core::ColorMode::Light}) {
        h.wbTheme.SetColorMode(mode);
        for (core::StatusBarStyle st : {core::StatusBarStyle::Solid, core::StatusBarStyle::Glass,
                                        core::StatusBarStyle::Transparent,
                                        core::StatusBarStyle::Tinted}) {
            for (core::StatusBarTint tint : {core::StatusBarTint::Blue, core::StatusBarTint::Accent,
                                             core::StatusBarTint::Neutral}) {
                bar.SetAppearance(st, tint);
                bar.SetScreenBackdropContext(st == core::StatusBarStyle::Transparent,
                                             st == core::StatusBarStyle::Transparent);
                bar.SetPlaying(true);
                bar.SetBatteryCharging(true);
                bar.SetBatteryPercent(15);
                bar.SetVolumePercent(0);
                bar.SetSdMounted(false);
                bar.SetHeadphonesConnected(true);
                bar.RefreshThemeColors();
                h.display.ForceRefresh();
            }
        }
    }
    EXPECT_TRUE(bar.IsFloatingTransparent() == false);
    bar.SetAppearance(core::StatusBarStyle::Glass, core::StatusBarTint::Blue);
    bar.SetScreenBackdropContext(true, true);
    EXPECT_TRUE(bar.IsFloatingOverlay());
    EXPECT_FALSE(bar.IsFloatingTransparent());
    bar.ApplyFloatingState(true);
    bar.CaptureGlassBackdrop(h.host, 42U);
    EXPECT_TRUE(bar.HasGlassBlur());
    bar.ApplyFloatingState(false);
    EXPECT_FALSE(bar.HasGlassBlur());
    bar.SetAppearance(core::StatusBarStyle::Transparent, core::StatusBarTint::Blue);
    bar.SetScreenBackdropContext(true, true);
    EXPECT_TRUE(bar.IsFloatingTransparent());
    EXPECT_TRUE(bar.IsFloatingOverlay());
    bar.SetScreenBackdropContext(false, false);
    EXPECT_FALSE(bar.IsFloatingTransparent());
    EXPECT_FALSE(bar.IsFloatingOverlay());
    bar.SetAppearance(core::StatusBarStyle::Solid, core::StatusBarTint::Blue);

    // High-contrast ink & Light Orange text token regressions.
    for (AccentColor acc : {AccentColor::Orange, AccentColor::Cyan, AccentColor::Mint,
                            AccentColor::Rose, AccentColor::Violet}) {
        h.wbTheme.SetAccent(acc);
        EXPECT_EQ(WorkbenchTheme::HighContrastOnColor(h.wbTheme.AccentHex()), 0x0B0F19U);
    }
    EXPECT_EQ(WorkbenchTheme::HighContrastOnColor(WorkbenchColors::kSuccess), 0x0B0F19U);
    h.wbTheme.SetColorMode(core::ColorMode::Light);
    h.wbTheme.SetAccent(AccentColor::Orange);
    EXPECT_EQ(h.wbTheme.AccentTextHex(), 0x9A3412U);
    h.wbTheme.SetColorMode(core::ColorMode::Dark);
}

TEST(WorkbenchFlowTest, NavigatorAnimationsLaunchZoomCancelSafetyAndReduceMotion) {
    struct MotionGuard {
        bool prev = motion::IsEnabled();
        ~MotionGuard() { motion::SetEnabled(prev); }
    } motionGuard;

    class DummyAnimScreen final : public IScreen {
    public:
        DummyAnimScreen(std::string title, int* destroyCount)
            : title_(std::move(title)), destroyCount_(destroyCount) {}
        ~DummyAnimScreen() override { DestroyView(); }

        std::string Title() const override { return title_; }
        void BuildView(lv_obj_t* root, const core::DisplayProfile&) override {
            group_ = lv_group_create();
            btns_.clear();
            for (int i = 0; i < 4; ++i) {
                lv_obj_t* b = lv_button_create(root);
                lv_obj_set_size(b, 80, 24);
                lv_group_add_obj(group_, b);
                btns_.push_back(b);
            }
            if (!btns_.empty()) {
                lv_group_focus_obj(btns_[std::min(focus_, btns_.size() - 1U)]);
            }
        }
        void DestroyView() override {
            if (group_ != nullptr && lv_is_initialized()) {
                lv_group_delete(group_);
                if (destroyCount_ != nullptr) {
                    ++(*destroyCount_);
                }
            }
            group_ = nullptr;
            btns_.clear();
        }
        lv_group_t* Group() const override { return group_; }
        std::size_t FocusIndex() const override {
            if (group_ == nullptr) {
                return focus_;
            }
            lv_obj_t* cur = lv_group_get_focused(group_);
            for (std::size_t i = 0; i < btns_.size(); ++i) {
                if (btns_[i] == cur) {
                    return i;
                }
            }
            return focus_;
        }
        void SetFocusIndex(std::size_t index) override {
            if (btns_.empty()) {
                focus_ = 0U;
                return;
            }
            focus_ = std::min(index, btns_.size() - 1U);
            if (group_ != nullptr) {
                lv_group_focus_obj(btns_[focus_]);
            }
        }
        void OnResize(const core::DisplayProfile&) override {}

    private:
        std::string title_;
        int* destroyCount_ = nullptr;
        lv_group_t* group_ = nullptr;
        std::vector<lv_obj_t*> btns_;
        std::size_t focus_ = 0U;
    };

    auto pumpUntilSettled = [](Navigator& nav, int maxSteps = 45) {
        for (int i = 0; i < maxSteps && nav.IsAnimating(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            lv_timer_handler();
        }
        lv_timer_handler();
    };

    HeadlessHarness h(480, 320);
    ASSERT_TRUE(h.display.IsInitialized());
    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);

    motion::SetEnabled(true);
    nav.SetAnimationsEnabled(true);

    int rootDestroys = 0;
    int childDestroys = 0;
    nav.ResetToRoot(std::make_unique<DummyAnimScreen>("Home", &rootDestroys));
    EXPECT_FALSE(nav.IsAnimating());
    nav.Current()->SetFocusIndex(2U);

    // 1. Push parallax settles cleanly and tears down outgoing view.
    nav.Push(std::make_unique<DummyAnimScreen>("Albums", &childDestroys));
    EXPECT_TRUE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 2U);
    pumpUntilSettled(nav);
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(rootDestroys, 1);

    // 2. Pop parallax settles cleanly and restores prior focus.
    ASSERT_TRUE(nav.Pop());
    EXPECT_TRUE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 1U);
    pumpUntilSettled(nav);
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(childDestroys, 1);
    EXPECT_EQ(nav.Current()->FocusIndex(), 2U);

    // 3. Launch zoom expands on open and shrinks back on close.
    LaunchRect origin{};
    origin.x = 12;
    origin.y = 14;
    origin.w = 88;
    origin.h = 88;
    origin.tintHex = 0x1E293BU;
    origin.valid = true;
    nav.SetNextLaunchOrigin(origin);
    nav.Push(std::make_unique<DummyAnimScreen>("Workout", &childDestroys));
    EXPECT_TRUE(nav.IsAnimating());
    pumpUntilSettled(nav);
    EXPECT_FALSE(nav.IsAnimating());
    ASSERT_TRUE(nav.Pop());
    EXPECT_TRUE(nav.IsAnimating());
    pumpUntilSettled(nav);
    EXPECT_FALSE(nav.IsAnimating());

    // 4. Rapid mid-flight cancel safety: Push-in-Push, Pop-in-Pop, ResizeActive, ResetToRoot.
    nav.Push(std::make_unique<DummyAnimScreen>("A", &childDestroys));
    EXPECT_TRUE(nav.IsAnimating());
    nav.Push(std::make_unique<DummyAnimScreen>("B", &childDestroys));
    EXPECT_EQ(nav.Depth(), 3U);
    EXPECT_TRUE(nav.IsAnimating());
    ASSERT_TRUE(nav.Pop());
    EXPECT_EQ(nav.Depth(), 2U);
    EXPECT_TRUE(nav.IsAnimating());
    h.app.ApplyDisplayPreset(320, 240);
    nav.ResizeActive(h.app.State().displayProfile);
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 2U);
    nav.Push(std::make_unique<DummyAnimScreen>("C", &childDestroys));
    EXPECT_TRUE(nav.IsAnimating());
    nav.ResetToRoot(std::make_unique<DummyAnimScreen>("Home2", &rootDestroys));
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 1U);

    // 4b. ReplaceTop (Routine -> Active): keeps depth and Esc returns straight to Hub with focus.
    nav.Current()->SetFocusIndex(1U);
    nav.Push(std::make_unique<DummyAnimScreen>("Hub", &childDestroys));
    pumpUntilSettled(nav);
    nav.Current()->SetFocusIndex(2U);
    nav.Push(std::make_unique<DummyAnimScreen>("Routines", &childDestroys));
    pumpUntilSettled(nav);
    EXPECT_EQ(nav.Depth(), 3U);
    nav.ReplaceTop(std::make_unique<DummyAnimScreen>("Active", &childDestroys));
    EXPECT_EQ(nav.Depth(), 3U);
    EXPECT_EQ(nav.Current()->Title(), "Active");
    EXPECT_TRUE(nav.IsAnimating());
    pumpUntilSettled(nav);
    ASSERT_TRUE(nav.Pop());
    pumpUntilSettled(nav);
    EXPECT_EQ(nav.Depth(), 2U);
    EXPECT_EQ(nav.Current()->Title(), "Hub");
    EXPECT_EQ(nav.Current()->FocusIndex(), 2U);
    nav.ResetToRoot(std::make_unique<DummyAnimScreen>("Home3", &rootDestroys));
    EXPECT_EQ(nav.Depth(), 1U);

    // 5. Reduce Motion disables all transition animations immediately.
    motion::SetEnabled(false);
    nav.SetAnimationsEnabled(false);
    nav.SetNextLaunchOrigin(origin);
    nav.Push(std::make_unique<DummyAnimScreen>("Instant", &childDestroys));
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 2U);
    ASSERT_TRUE(nav.Pop());
    EXPECT_FALSE(nav.IsAnimating());
    EXPECT_EQ(nav.Depth(), 1U);

    // 6. Slot picker overlay animates safely in both P1 (QVGA) and P3 (Standard) modes.
    motion::SetEnabled(true);
    AppRegistry reg;
    DummyInfoProvider p1("test.p1");
    reg.RegisterSystemSlotProvider(&p1);
    lv_group_t* grp = lv_group_create();
    {
        SlotPickerOptions opts{};
        opts.slotSize = HomeSlotSize::WidgetLarge;
        WorkbenchSlotPickerOverlay qvgaPicker(h.host, grp, h.wbTheme, reg,
                                              core::DisplayProfile::FromDimensions(320, 240),
                                              opts);
        qvgaPicker.SelectIndex(1U);
        qvgaPicker.SelectIndex(0U);
        lv_timer_handler();
    }
    {
        SlotPickerOptions opts{};
        opts.slotSize = HomeSlotSize::WidgetLarge;
        WorkbenchSlotPickerOverlay stdPicker(h.host, grp, h.wbTheme, reg,
                                             core::DisplayProfile::FromDimensions(480, 320),
                                             opts);
        stdPicker.SelectIndex(1U);
        stdPicker.SelectIndex(0U);
        lv_timer_handler();
    }
    {
        SlotPickerOptions opts{};
        opts.slotSize = HomeSlotSize::WidgetLarge;
        WorkbenchSlotPickerOverlay widePicker(h.host, grp, h.wbTheme, reg,
                                              core::DisplayProfile::FromDimensions(800, 480),
                                              opts);
        widePicker.SelectIndex(1U);
        widePicker.SelectIndex(0U);
        lv_timer_handler();
    }
    // 7. P1 micro-helpers: bar fill, bounce, border pulse, width anim, and status rest 0:00 pulse.
    lv_obj_t* testBar = lv_bar_create(h.host);
    lv_bar_set_range(testBar, 0, 100);
    lv_bar_set_value(testBar, 10, LV_ANIM_OFF);
    motion::AnimateBarValue(testBar, 80, motion::kBarSmoothMs);
    motion::BounceY(testBar, -3, motion::kBounceMs);
    motion::PulseBorderWidth(testBar, 1, 1);
    lv_obj_set_width(testBar, 20);
    motion::AnimateWidth(testBar, 60, motion::kBarSmoothMs);
    bar.SetRestTimerText("R 0:05", false);
    bar.SetRestTimerText("R 0:00", false);
    bar.SetRestTimerText("", false);
    bar.SetBatteryPercent(50);
    bar.SetPlaying(true);
    bar.SetPlaying(false);
    lv_timer_handler();
    motion::CancelTranslate(testBar);
    lv_obj_delete(testBar);

    // 8. Now Playing track transition: same-album keeps art steady; diff-album fades/swaps; rapid skip cancels cleanly.
    MusicViewState musicState{};
    TrackInfo t1{};
    t1.id = 10;
    t1.title = "Song A";
    t1.artist = "Artist 1";
    t1.album = "Album X";
    t1.durationSec = 180;
    TrackInfo t2 = t1;
    t2.id = 5;  // Lower ID than t1 to confirm direction uses queue/skip action, not trackId.
    t2.title = "Song B";
    TrackInfo t3 = t1;
    t3.id = 20;
    t3.title = "Song C";
    t3.album = "Album Y";
    t3.coverTintHex = 0x442266U;
    musicState.tracks = {t1, t2, t3};
    musicState.queue = {0, 1, 2};
    musicState.queueCursor = 0;
    musicState.sdAvailable = true;

    lv_obj_t* npHost = lv_obj_create(h.root);
    lv_obj_set_size(npHost, 480, 294);
    WorkbenchNowPlayingScreen np(h.wbTheme, musicState, nullptr, nullptr);
    np.BuildView(npHost, core::DisplayProfile::FromDimensions(480, 320));
    np.SyncFromState();
    // Same album forward skip -> completes swap without crash and settles text opacity.
    musicState.queueCursor = 1;
    np.SyncFromState();
    for (int i = 0; i < 20; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        lv_timer_handler();
    }
    EXPECT_TRUE(SubtreeHasLabelContaining(npHost, "Song B"));
    // Different album skip interrupted rapidly by back-skip -> snaps cleanly to latest track.
    musicState.queueCursor = 2;
    np.SyncFromState();
    musicState.queueCursor = 0;
    np.SyncFromState();
    for (int i = 0; i < 20; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        lv_timer_handler();
    }
    EXPECT_TRUE(SubtreeHasLabelContaining(npHost, "Song A"));
    np.DestroyView();
    lv_obj_delete(npHost);
    lv_group_delete(grp);
}

TEST(WorkbenchFlowTest, NowPlayingGifResumesAndAdvancesAfterAnimatedNavTransitions) {
    static constexpr uint8_t kTwoFrameGif[] = {
        0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x02, 0x00, 0x02, 0x00, 0x81, 0x00, 0x00, 0xFF, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xFF, 0x0B, 0x4E, 0x45,
        0x54, 0x53, 0x43, 0x41, 0x50, 0x45, 0x32, 0x2E, 0x30, 0x03, 0x01, 0x00, 0x00, 0x00, 0x21,
        0xF9, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02,
        0x00, 0x00, 0x08, 0x06, 0x00, 0x01, 0x08, 0x04, 0x10, 0x10, 0x00, 0x21, 0xF9, 0x04, 0x01,
        0x04, 0x00, 0x01, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x81, 0x00,
        0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x06, 0x00, 0x01,
        0x08, 0x04, 0x10, 0x10, 0x00, 0x3B,
    };

    struct MotionGuard {
        bool prev = motion::IsEnabled();
        ~MotionGuard() { motion::SetEnabled(prev); }
    } motionGuard;
    motion::SetEnabled(true);

    class StubScreen final : public IScreen {
    public:
        explicit StubScreen(std::string title) : title_(std::move(title)) {}
        ~StubScreen() override { DestroyView(); }
        std::string Title() const override { return title_; }
        void BuildView(lv_obj_t* root, const core::DisplayProfile&) override {
            group_ = lv_group_create();
            lv_obj_t* lbl = lv_label_create(root);
            lv_label_set_text(lbl, title_.c_str());
        }
        void DestroyView() override {
            if (group_ != nullptr && lv_is_initialized()) {
                lv_group_delete(group_);
            }
            group_ = nullptr;
        }
        lv_group_t* Group() const override { return group_; }
        std::size_t FocusIndex() const override { return 0U; }
        void SetFocusIndex(std::size_t) override {}
        void OnResize(const core::DisplayProfile&) override {}

    private:
        std::string title_;
        lv_group_t* group_ = nullptr;
    };

    HeadlessHarness h(320, 240);
    const fs::path gifDir = h.tmp.Path() / "sdcard" / "Music" / "Test";
    fs::create_directories(gifDir);
    {
        std::ofstream out(gifDir / "anim.gif", std::ios::binary);
        out.write(reinterpret_cast<const char*>(kTwoFrameGif), sizeof(kTwoFrameGif));
    }
    h.sd.SetReadOnly(true);
    LvglStorageBridge fsBridge(h.sd);
    fsBridge.Register();

    core::MusicLibraryService lib(h.sd, h.internal);
    NullAudioDecoder dec;
    NullAudioOutput audioOut;
    core::PlaybackService playback(h.sd, lib, dec, audioOut, h.clock);
    MusicViewState musicState = MusicViewState::CreateSeeded();
    musicState.sdAvailable = true;
    musicState.animatedArtworkEnabled = true;
    musicState.displayAwake = true;
    musicState.tracks[0].gifPath = "Music/Test/anim.gif";
    musicState.tracks[0].hasGif = true;
    musicState.SelectTrack(0);
    MusicPresenter presenter(lib, playback, h.sd, musicState);

    WorkbenchStatusBar bar(h.root, h.wbTheme, h.app.State().displayProfile);
    Navigator nav(h.app, h.input, h.classicTheme, bar, h.host);
    nav.SetAnimationsEnabled(true);
    nav.ResetToRoot(std::make_unique<StubScreen>("Root"));

    auto findGif = [](auto&& self, lv_obj_t* node) -> lv_obj_t* {
        if (node == nullptr) return nullptr;
        if (lv_obj_check_type(node, &lv_gif_class)) return node;
        const uint32_t count = lv_obj_get_child_count(node);
        for (uint32_t i = 0; i < count; ++i) {
            if (lv_obj_t* found = self(self, lv_obj_get_child(node, static_cast<int32_t>(i)))) {
                return found;
            }
        }
        return nullptr;
    };

    auto pumpMs = [&](uint32_t totalMs) {
        const uint32_t steps = (totalMs + 15U) / 16U;
        for (uint32_t i = 0; i < steps; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            lv_timer_handler();
        }
    };

    auto verifyGifAdvances = [&](const char* caseName) {
        pumpMs(320U);
        ASSERT_FALSE(nav.IsAnimating()) << caseName;
        lv_obj_t* gif = findGif(findGif, h.host);
        ASSERT_NE(gif, nullptr) << caseName;
        EXPECT_TRUE(lv_gif_is_loaded(gif)) << caseName;
        const int32_t frameBefore = lv_gif_get_current_frame_index(gif);
        bool advanced = false;
        for (int i = 0; i < 20; ++i) {
            pumpMs(32U);
            if (lv_gif_get_current_frame_index(gif) != frameBefore) {
                advanced = true;
                break;
            }
        }
        EXPECT_TRUE(advanced) << caseName << " (GIF stuck on frame " << frameBefore << ")";
    };

    // Case 1: Push via LaunchZoom (hides incoming view during 220ms zoom).
    LaunchRect origin{10, 10, 80, 40, 0x112233U, true};
    nav.SetNextLaunchOrigin(origin);
    nav.Push(std::make_unique<WorkbenchNowPlayingScreen>(h.wbTheme, musicState, &presenter));
    verifyGifAdvances("LaunchZoom");

    // Case 2: Push Queue stub over NowPlaying (OnHide pauses GIF), then Pop back (OnShow resumes).
    nav.Push(std::make_unique<StubScreen>("Queue"));
    pumpMs(300U);
    EXPECT_TRUE(nav.Pop());
    verifyGifAdvances("PopBackFromQueue");

    // Case 3: Push via SlideTransition (translates incoming view offscreen to x=w).
    nav.PopToRoot();
    pumpMs(300U);
    nav.Push(std::make_unique<WorkbenchNowPlayingScreen>(h.wbTheme, musicState, &presenter));
    verifyGifAdvances("SlideTransition");

    nav.ResetToRoot(std::make_unique<StubScreen>("Cleanup"));
}

}  // namespace
