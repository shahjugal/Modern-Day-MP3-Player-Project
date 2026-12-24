#include <gtest/gtest.h>
#include <lvgl.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "FrameImage.hpp"
#include "WindowsClock.hpp"
#include "WindowsDisplay.hpp"
#include "WindowsInput.hpp"
#include "WindowsInternalStorage.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#include "apps/WorkoutAppModule.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "platform/IAudioDecoder.hpp"
#include "platform/IAudioOutput.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchSettingsScreen.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutViewState.hpp"

namespace player::presentation {
namespace {

namespace fs = std::filesystem;

std::atomic<uint64_t> g_wf_seq{0};

class TempDirGuard {
public:
    TempDirGuard() {
        const uint64_t id = g_wf_seq.fetch_add(1U, std::memory_order_relaxed);
        path_ = fs::temp_directory_path() / ("modern_player_wf_" + std::to_string(id));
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

class SpyAudioOutput final : public platform::IAudioOutput {
public:
    bool Configure(uint32_t, uint8_t) override { return true; }
    void Start() override {}
    void Pause() override {}
    void Resume() override {}
    void Stop() override {}
    void ClearBuffer() override {}
    void Close() override {}
    std::size_t WriteSamples(const int16_t*, std::size_t sample_count) override {
        return sample_count;
    }
    std::size_t GetWritableSamples() const override { return 4096U; }
    void SetVolume(uint8_t v) override { vol_ = v; }
    uint8_t Volume() const override { return vol_; }
    void SetMuted(bool m) override { muted_ = m; }
    bool IsMuted() const override { return muted_; }
    void PlaySfx(platform::SfxKind kind) override { sfxEvents.push_back(kind); }

    std::vector<platform::SfxKind> sfxEvents;

private:
    uint8_t vol_ = 50U;
    bool muted_ = false;
};

class NullDecoder final : public platform::IAudioDecoder {
public:
    bool Open(platform::IByteStream&) override { return false; }
    std::size_t ReadPcmFrames(int16_t*, std::size_t) override { return 0U; }
    bool SeekToMs(uint64_t) override { return false; }
    platform::AudioFormat GetFormat() const override { return {}; }
    uint64_t GetPositionMs() const override { return 0U; }
    uint64_t GetDurationMs() const override { return 0U; }
    platform::StorageError LastStreamError() const override { return platform::StorageError::Ok; }
    void Close() override {}
};

struct FlowHarness {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal;
    platform::WindowsRemovableStorage sd;
    platform::WindowsClock clock;
    platform::WindowsDisplay display;
    platform::WindowsInput input;
    platform::WindowsPowerManager power;
    SpyAudioOutput audio;
    NullDecoder decoder;
    core::SettingsManager settingsMgr;
    core::MusicLibraryService musicLib;
    core::PlaybackService playback;
    core::WorkoutStore workoutStore;
    core::WorkoutTransferService transfer;
    core::WorkoutService workout;
    core::App app;
    Theme classicTheme;
    WorkbenchTheme wbTheme;
    lv_obj_t* root = nullptr;
    lv_obj_t* host = nullptr;
    std::unique_ptr<WorkbenchStatusBar> bar;
    std::unique_ptr<WorkbenchToast> toast;
    std::unique_ptr<WorkbenchLoadingOverlay> loading;
    MusicViewState musicState;
    WorkoutViewState workoutState;
    SettingsViewState settingsState;
    MusicPresenter musicPresenter;
    SettingsPresenter settingsPresenter;
    std::unique_ptr<UiFactoryContext> uiCtxPtr;
    uint64_t nowEpoch = 1766500000ULL;

    FlowHarness(uint16_t w = 480, uint16_t h = 320)
        : internal(tmp.Path() / "internal", 32ULL * 1024ULL * 1024ULL),
          sd(tmp.Path() / "sdcard"),
          display(clock, w, h, "WF", /*headless=*/true),
          input(clock),
          power(clock, display),
          settingsMgr(internal),
          musicLib(sd, internal),
          playback(sd, musicLib, decoder, audio, clock),
          workoutStore(internal),
          transfer(workoutStore, sd),
          workout(workoutStore, [this]() { return core::WallClockTime{true, nowEpoch}; },
                  [this](platform::SfxKind k) { audio.PlaySfx(k); }),
          app(clock, display),
          classicTheme(app.State().displayProfile.layoutClass, AccentColor::Cyan),
          wbTheme(app.State().displayProfile.layoutClass, AccentColor::Cyan),
          musicPresenter(musicLib, playback, sd, musicState),
          settingsPresenter(settingsMgr, power, internal, sd, app, classicTheme, musicState,
                            settingsState) {
        settingsMgr.Load();
        workout.Init();
        lv_obj_t* scr = lv_screen_active();
        lv_obj_add_style(scr, wbTheme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(scr, false);
        root = lv_obj_create(scr);
        lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
        lv_obj_add_style(root, wbTheme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(root, false);
        bar = std::make_unique<WorkbenchStatusBar>(root, wbTheme, app.State().displayProfile);
        host = lv_obj_create(root);
        lv_obj_set_width(host, LV_PCT(100));
        lv_obj_set_flex_grow(host, 1);
        lv_obj_add_style(host, wbTheme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(host, false);
        lv_obj_move_to_index(host, 1);
        toast = std::make_unique<WorkbenchToast>(scr, wbTheme);
        loading = std::make_unique<WorkbenchLoadingOverlay>(scr, wbTheme);
        uiCtxPtr = std::make_unique<UiFactoryContext>(
            UiFactoryContext{core::UiStyle::Modern,
                             app,
                             classicTheme,
                             wbTheme,
                             *toast,
                             musicState,
                             workoutState,
                             settingsState,
                             musicPresenter,
                             settingsPresenter,
                             {},
                             {},
                             {},
                             {},
                             {},
                             loading.get()});
        bar->SetClockText("12:34");
        bar->SetBatteryPercent(82U);
        bar->SetHeadphonesConnected(true);
        bar->SetSdMounted(true);
    }

    UiFactoryContext& uiCtx() { return *uiCtxPtr; }

    ~FlowHarness() {
        uiCtxPtr.reset();
        loading.reset();
        toast.reset();
        bar.reset();
        if (root != nullptr && lv_is_initialized()) {
            lv_obj_delete(root);
        }
    }

    void Resize(uint16_t w, uint16_t h) {
        app.ApplyDisplayPreset(w, h);
        const auto prof = app.State().displayProfile;
        wbTheme.ApplyLayout(prof.layoutClass);
        classicTheme.ApplyLayout(prof.layoutClass);
        bar->ApplyProfile(prof);
        lv_obj_set_size(root, w, h);
        lv_obj_update_layout(root);
    }

    void Pump(int ticks = 3) {
        for (int i = 0; i < ticks; ++i) {
            clock.SleepMs(16);
            display.RenderTick();
        }
    }

    void Capture(const std::string& fileName) {
        fs::create_directories(PLAYER_SCREENSHOT_DIR);
        Pump(4);
        display.ForceRefresh();
        const platform::Rgb888Image img = display.CaptureFrame();
        ASSERT_FALSE(img.Empty()) << fileName;
        const fs::path outPath = fs::path(PLAYER_SCREENSHOT_DIR) / fileName;
        ASSERT_TRUE(platform::WriteBmp24(outPath.string(), img)) << outPath.string();
    }
};

void CollectTexts(lv_obj_t* obj, std::vector<std::string>& out) {
    if (obj == nullptr || lv_obj_is_hidden(obj)) {
        return;
    }
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* t = lv_label_get_text(obj);
        if (t != nullptr && t[0] != '\0') {
            out.emplace_back(t);
        }
    }
    const uint32_t cnt = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < cnt; ++i) {
        CollectTexts(lv_obj_get_child(obj, i), out);
    }
}

bool HasText(lv_obj_t* obj, const std::string& needle) {
    std::vector<std::string> texts;
    CollectTexts(obj, texts);
    for (const auto& t : texts) {
        if (t.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

TEST(WorkoutFlowTest, RealCompositionEndToEndSfxCoexistenceAndChunkedTransfer) {
    FlowHarness h(320, 240);
    // Simulate key_click_sound == Off: SFX mixer stays active for Workout cues.
    {
        auto cfg = h.settingsMgr.Get();
        cfg.key_click_sound = core::KeyClickSound::Off;
        h.settingsMgr.Update(cfg);
    }
    core::WorkoutPrefs prefs{};
    prefs.defaultRestSec = 5U;
    prefs.autoStartRest = true;
    prefs.restCuesEnabled = true;
    h.workout.SetPrefs(prefs);

    Navigator nav(h.app, h.input, h.classicTheme, *h.bar, h.host);
    // 1. Hub -> 40/60 v4 buttons (Idle)
    auto hub = MakeWorkbenchWorkoutHubScreen(h.uiCtx(), h.workout, {});
    nav.Push(std::move(hub));
    h.Pump();
    ASSERT_TRUE(HasText(h.host, "Start Routine"));
    ASSERT_TRUE(HasText(h.host, "Create Routine"));
    ASSERT_TRUE(HasText(h.host, "Start Empty"));
    ASSERT_TRUE(HasText(h.host, "Exercise Library"));
    ASSERT_TRUE(HasText(h.host, "Workout History"));
    ASSERT_TRUE(h.workout.StartFromRoutine("r_push"));

    // 2. Active v4 72/28 drill-in: Row -> Cell (Wt edit) -> Back exits edit -> Back exits cell -> Back pops;
    //    HandleSelectLong reveals red Trash icon; + opens paginated 2x3 Body-Part popup!
    auto active = MakeWorkbenchWorkoutActiveScreen(h.uiCtx(), h.workout, {});
    IScreen* activePtr = active.get();
    nav.ResetToRoot(std::move(active));
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "Finish"));
    EXPECT_TRUE(HasText(h.host, "Pause"));
    EXPECT_TRUE(HasText(h.host, "+ Add New Set"));

    // Focus first set row (after +, > buttons) and reveal Trash via HandleSelectLong().
    lv_obj_t* setRow = nullptr;
    for (uint32_t i = 0; i < lv_group_get_obj_count(activePtr->Group()); ++i) {
        lv_obj_t* obj = lv_group_get_obj_by_index(activePtr->Group(), i);
        if (HasText(obj, "N") && HasText(obj, "8")) {
            setRow = obj;
            break;
        }
    }
    ASSERT_NE(setRow, nullptr);
    lv_group_focus_obj(setRow);
    EXPECT_TRUE(activePtr->HandleSelectLong());
    nav.SyncActive();
    // Back hides Trash first (does not delete or pop!).
    EXPECT_TRUE(activePtr->HandleBack());
    nav.SyncActive();

    // Enter Cell Mode on row 0 -> group_ is scoped strictly to the 4 cells (Type, Wt, Reps, ✓).
    lv_obj_t* rowAgain = nullptr;
    for (uint32_t i = 0; i < lv_group_get_obj_count(activePtr->Group()); ++i) {
        lv_obj_t* obj = lv_group_get_obj_by_index(activePtr->Group(), i);
        if (HasText(obj, "N") && HasText(obj, "8")) {
            rowAgain = obj;
            break;
        }
    }
    ASSERT_NE(rowAgain, nullptr);
    lv_obj_send_event(rowAgain, LV_EVENT_CLICKED, nullptr);
    nav.SyncActive();
    ASSERT_EQ(lv_group_get_obj_count(activePtr->Group()), 4U);
    lv_obj_t* wtCell = lv_group_get_obj_by_index(activePtr->Group(), 1);
    lv_obj_send_event(wtCell, LV_EVENT_CLICKED, nullptr);
    nav.SyncActive();
    EXPECT_TRUE(activePtr->HandleBack());  // exit Wt edit
    nav.SyncActive();
    EXPECT_TRUE(activePtr->HandleBack());  // exit Cell Mode
    nav.SyncActive();
    EXPECT_FALSE(activePtr->HandleBack()); // now Back pops to Hub

    // 2b. Create Routine Template Mode does NOT auto-pop when idle (verify after discard below).

    // 3. Complete set -> r_push bench_press_barbell rest override (120s) auto-starts -> verify R 2:00, then 5s beeps
    h.workout.ToggleSetComplete(0U, 0U);
    ASSERT_TRUE(h.workout.IsRestActive());
    h.bar->SetRestTimerText(h.workout.RestTimerBarText(), h.workout.IsRestPaused());
    h.Pump();
    EXPECT_TRUE(HasText(h.bar->Root(), "R 2:00"));

    h.workout.StartRest(5U);
    h.bar->SetRestTimerText(h.workout.RestTimerBarText(), h.workout.IsRestPaused());
    h.Pump();
    EXPECT_TRUE(HasText(h.bar->Root(), "R 0:05"));

    h.audio.sfxEvents.clear();
    h.workout.Tick(2100);  // -> ~2.9s (fires 3s BeepShort)
    h.workout.Tick(1000);  // -> ~1.9s (fires 2s BeepShort)
    h.workout.Tick(1000);  // -> ~0.9s (fires 1s BeepShort)
    h.workout.Tick(1000);  // -> 0s (fires BeepDouble)
    int shorts = 0;
    int doubles = 0;
    for (auto k : h.audio.sfxEvents) {
        if (k == platform::SfxKind::BeepShort) {
            ++shorts;
        } else if (k == platform::SfxKind::BeepDouble) {
            ++doubles;
        }
    }
    EXPECT_EQ(shorts, 3);
    EXPECT_EQ(doubles, 1);

    // 4. Finish session -> ChimeComplete emitted even with key_click_sound == Off
    h.audio.sfxEvents.clear();
    core::WorkoutSession saved{};
    std::vector<std::string> prs;
    ASSERT_TRUE(h.workout.FinishSession(saved, prs));
    ASSERT_EQ(h.audio.sfxEvents.size(), 1U);
    EXPECT_EQ(h.audio.sfxEvents[0], platform::SfxKind::ChimeComplete);
    EXPECT_EQ(h.workout.History().size(), 1U);

    // 5. History screen uses SentinelRing (bounded pool even for many sessions)
    auto hist = MakeWorkbenchWorkoutHistoryScreen(h.uiCtx(), h.workout, {});
    nav.ResetToRoot(std::move(hist));
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "Push"));

    // 6. Import-only SD screen aborts any active streaming export cleanly on DestroyView.
    auto xfer = MakeWorkbenchWorkoutTransferScreen(h.uiCtx(), h.workout, h.transfer, {});
    nav.ResetToRoot(std::move(xfer));
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "Refresh List"));
    auto begin = h.transfer.BeginExportJson(h.nowEpoch, h.workout.Exercises(),
                                            h.workout.Routines(), h.workout.History());
    ASSERT_TRUE(begin.ok);
    ASSERT_TRUE(h.transfer.IsExportActive());

    // Destroy via ResetToRoot into Template Mode (Create Routine) while idle -> must NOT auto-pop!
    bool poppedTpl = false;
    WorkoutScreenCallbacks tplCbs{};
    tplCbs.onBack = [&]() { poppedTpl = true; };
    nav.ResetToRoot(MakeWorkbenchWorkoutCreateRoutineScreen(h.uiCtx(), h.workout, tplCbs));
    h.Pump();
    nav.SyncActive();
    EXPECT_FALSE(h.transfer.IsExportActive());
    EXPECT_FALSE(h.loading->IsVisible());
    EXPECT_FALSE(poppedTpl);
    EXPECT_TRUE(HasText(h.host, "Save"));
    EXPECT_TRUE(HasText(h.host, "Cancel"));

    // Main Settings -> Workout renders Rest Adjust Step + SD Export/Import rows.
    nav.ResetToRoot(std::make_unique<WorkbenchSettingsScreen>(
        h.app, h.wbTheme, h.settingsState, h.musicState, h.settingsPresenter, &h.musicPresenter,
        h.toast.get()));
    static_cast<WorkbenchSettingsScreen*>(nav.Current())->SelectCategory(7U);
    nav.SyncActive();
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "Default Rest Timer"));
    EXPECT_TRUE(HasText(h.host, "Rest Adjust Step"));
    EXPECT_TRUE(HasText(h.host, "Export JSON (SD)"));
    EXPECT_TRUE(HasText(h.host, "Export CSV (SD)"));
    EXPECT_TRUE(HasText(h.host, "Import from SD"));
}

TEST(WorkoutFlowTest, LivePillThreeStatesFocusKeyLargeTextAndDeferredExit) {
    FlowHarness h(320, 240);
    core::UserSettings cfg = h.settingsMgr.Get();
    cfg.home_slot_pill_wide_0 = "workout.live_pill";
    cfg.large_text = true;
    h.wbTheme.SetLargeText(true);
    h.settingsState.largeText = true;
    h.settingsMgr.Update(cfg);

    WorkoutModuleCallbacks modCbs{};
    WorkoutRoute lastRoute = WorkoutRoute::Hub;
    modCbs.onNavigate = [&](WorkoutRoute r) { lastRoute = r; };
    WorkoutAppModule workoutMod(h.uiCtx(), std::move(modCbs), &h.workout, &h.transfer);
    MusicAppModule musicMod(h.uiCtx(), {});
    SettingsAppModule settingsMod(h.uiCtx());
    SystemSlotProviders sysProviders(h.wbTheme);

    AppRegistry reg;
    reg.RegisterModule(&musicMod);
    reg.RegisterModule(&workoutMod);
    reg.RegisterModule(&settingsMod);
    for (IHomeSlotProvider* p : sysProviders.All()) {
        reg.RegisterSystemSlotProvider(p);
    }

    // Preview mode must expose zero controls.
    IHomeSlotProvider* liveProvider = reg.FindSlotProviderById("workout.live_pill");
    ASSERT_NE(liveProvider, nullptr);
    HomeSlotRenderContext previewCtx{};
    previewCtx.profile = h.app.State().displayProfile;
    previewCtx.previewMode = true;
    auto previewInst = liveProvider->Build(h.host, HomeSlotSize::PillWide, previewCtx);
    EXPECT_TRUE(previewInst->Controls().empty());
    previewInst.reset();
    lv_obj_clean(h.host);

    WorkbenchHomeCallbacks homeCbs{};
    homeCbs.onGetSlotProviderId = [&](HomeSlotKey k) { return GetConfiguredSlotId(cfg, k); };
    WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                             &h.musicPresenter, std::move(homeCbs), &reg);
    home.BuildView(h.host, h.app.State().displayProfile);
    h.Pump();

    // State 1: Idle (Flame + weekly streak, zero "No ongoing workout" text)
    EXPECT_TRUE(HasText(h.host, "wk streak"));

    // State 2: Active (no rest): exercise name + HH:MM:SS + Pause icon (NO "PAUSE" word, NO cancel!)
    ASSERT_TRUE(h.workout.StartFromRoutine("r_push"));
    home.SyncFromState();
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "Bench Press"));
    EXPECT_TRUE(HasText(h.host, "00:00:00"));
    EXPECT_FALSE(HasText(h.host, "PAUSE"));
    EXPECT_FALSE(HasText(h.host, "Cancel"));

    // State 3: Rest ongoing -> drill in -> verify LV_STATE_FOCUS_KEY uses theme ring, not #2196F3
    h.workout.StartRest(45U);
    home.SyncFromState();
    h.Pump();
    EXPECT_TRUE(HasText(h.host, "-5"));
    EXPECT_TRUE(HasText(h.host, "+5"));

    home.SetFocusIndex(3U);  // Bottom PillWide slot
    lv_obj_send_event(lv_group_get_focused(home.Group()), LV_EVENT_CLICKED, nullptr);
    home.SyncFromState();
    ASSERT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::SlotControls);
    ASSERT_EQ(lv_group_get_obj_count(home.Group()), 3U);

    lv_obj_t* minusBtn = lv_group_get_obj_by_index(home.Group(), 0);
    lv_obj_add_state(minusBtn, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
    const uint32_t ring =
        lv_color_to_u32(lv_obj_get_style_outline_color(minusBtn, LV_PART_MAIN)) & 0xFFFFFFU;
    EXPECT_NE(ring, 0x2196F3U);

    // Click Skip (index 1: -5 | Skip | +5) -> next SyncFromState() exits back to HomeTop!
    lv_obj_t* skipBtn = lv_group_get_obj_by_index(home.Group(), 1);
    lv_obj_send_event(skipBtn, LV_EVENT_CLICKED, nullptr);
    EXPECT_FALSE(h.workout.IsRestActive());
    home.SyncFromState();
    EXPECT_EQ(home.ActiveFocusMode(), WorkbenchHomeScreen::FocusMode::HomeTop);
    EXPECT_TRUE(HasText(h.host, "00:00:00"));
}

TEST(WorkoutFlowTest, RenderFourPresetWorkoutScreenshots) {
    struct Preset {
        const char* tag;
        uint16_t w;
        uint16_t h;
    };
    const Preset presets[4] = {
        {"qvga", 320, 240},
        {"compact", 320, 480},
        {"standard", 480, 320},
        {"wide", 800, 480},
    };

    FlowHarness h(480, 320);
    h.wbTheme.SetAccent(AccentColor::Mint);
    h.settingsState.accent = AccentColor::Mint;
    h.musicState.isPlaying = true;
    h.bar->SetPlaying(true);

    // Seed 1 completed workout for History Detail & PRs.
    ASSERT_TRUE(h.workout.StartFromRoutine("r_push"));
    h.workout.StepSetWeight(0U, 0U, 24, false);  // 60 kg
    h.workout.StepSetReps(0U, 0U, 8);
    h.workout.ToggleSetComplete(0U, 0U);
    h.workout.Tick(125000);
    core::WorkoutSession saved{};
    std::vector<std::string> prs;
    ASSERT_TRUE(h.workout.FinishSession(saved, prs));

    // Start an active session with rest running for Hub / Active / LivePill shots.
    ASSERT_TRUE(h.workout.StartFromRoutine("r_push"));
    h.workout.StepSetWeight(0U, 0U, 25, false);  // 62.5 kg PR!
    h.workout.StepSetReps(0U, 0U, 8);
    h.workout.ToggleSetComplete(0U, 0U);
    h.workout.StartRest(45U);
    h.bar->SetRestTimerText(h.workout.RestTimerBarText(), false);

    // Hub + Active across all 4 presets
    for (const Preset& p : presets) {
        h.Resize(p.w, p.h);
        lv_obj_clean(h.host);
        auto hub = MakeWorkbenchWorkoutHubScreen(h.uiCtx(), h.workout, {});
        hub->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Workout");
        h.Capture(std::string("workout_hub_") + p.tag + ".bmp");
        hub->DestroyView();

        lv_obj_clean(h.host);
        auto active = MakeWorkbenchWorkoutActiveScreen(h.uiCtx(), h.workout, {});
        active->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Active Workout");
        h.Capture(std::string("workout_active_") + p.tag + ".bmp");
        active->DestroyView();
    }

    // Light mode spot-check on QVGA Active Workout
    h.Resize(320, 240);
    h.wbTheme.SetColorMode(core::ColorMode::Light);
    h.bar->RefreshThemeColors();
    lv_obj_clean(h.host);
    {
        auto activeLight = MakeWorkbenchWorkoutActiveScreen(h.uiCtx(), h.workout, {});
        activeLight->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Active Workout");
        h.Capture("workout_active_qvga_light.bmp");
        activeLight->DestroyView();
    }
    h.wbTheme.SetColorMode(core::ColorMode::Dark);
    h.bar->RefreshThemeColors();

    // Create Routine (Template Mode) + Body-Part Picker (QVGA & Wide) + Routines + History + Import
    h.Resize(320, 240);
    {
        lv_obj_clean(h.host);
        core::Routine tplDraft = h.workout.Routines().front();
        auto s = MakeWorkbenchWorkoutCreateRoutineScreen(h.uiCtx(), h.workout, {}, &tplDraft);
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Create Routine");
        h.Capture("workout_create_routine_qvga.bmp");
        s->DestroyView();
    }
    {
        lv_obj_clean(h.host);
        auto s = MakeWorkbenchWorkoutExercisesScreen(h.uiCtx(), h.workout, false, {});
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Exercise Library");
        h.Capture("workout_bodyparts_qvga.bmp");
        s->DestroyView();
    }
    h.Resize(480, 320);
    {
        lv_obj_clean(h.host);
        auto s = MakeWorkbenchWorkoutRoutinesScreen(h.uiCtx(), h.workout, {});
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Routines");
        h.Capture("workout_routines_standard.bmp");
        s->DestroyView();
    }
    {
        lv_obj_clean(h.host);
        auto s = MakeWorkbenchWorkoutExercisesScreen(h.uiCtx(), h.workout, false, {});
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Exercise Library");
        h.Capture("workout_exercises_standard.bmp");
        s->DestroyView();
    }
    {
        lv_obj_clean(h.host);
        auto s = MakeWorkbenchWorkoutHistoryScreen(h.uiCtx(), h.workout, {});
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("History");
        h.Capture("workout_history_standard.bmp");
        s->DestroyView();
    }
    {
        lv_obj_clean(h.host);
        auto s = MakeWorkbenchWorkoutTransferScreen(h.uiCtx(), h.workout, h.transfer, {});
        s->BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Import from SD");
        h.Capture("workout_transfer_standard.bmp");
        s->DestroyView();
    }
    {
        lv_obj_clean(h.host);
        WorkbenchSettingsScreen s(h.app, h.wbTheme, h.settingsState, h.musicState,
                                  h.settingsPresenter, &h.musicPresenter, h.toast.get());
        s.BuildView(h.host, h.app.State().displayProfile);
        s.SelectCategory(7U);
        s.SyncFromState();
        h.bar->SetTitle("Settings");
        h.Capture("workout_settings_unified_standard.bmp");
        s.DestroyView();
    }

    // Home screen Dumbbell badge + live_pill across 3 states & Compact Large Text
    core::UserSettings cfg = h.settingsMgr.Get();
    cfg.home_slot_pill_wide_0 = "workout.live_pill";
    cfg.home_slot_widget_large_0 = "workout.live_pill";
    WorkoutAppModule workoutMod(h.uiCtx(), {}, &h.workout, &h.transfer);
    MusicAppModule musicMod(h.uiCtx(), {});
    SettingsAppModule settingsMod(h.uiCtx());
    SystemSlotProviders sysProviders(h.wbTheme);
    AppRegistry reg;
    reg.RegisterModule(&musicMod);
    reg.RegisterModule(&workoutMod);
    reg.RegisterModule(&settingsMod);
    for (IHomeSlotProvider* p : sysProviders.All()) {
        reg.RegisterSystemSlotProvider(p);
    }
    WorkbenchHomeCallbacks homeCbs{};
    homeCbs.onGetSlotProviderId = [&](HomeSlotKey k) { return GetConfiguredSlotId(cfg, k); };

    // QVGA Rest live_pill
    h.Resize(320, 240);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_livepill_rest_qvga.bmp");
        home.DestroyView();
    }
    // Compact Rest live_pill + Large Text ON
    h.Resize(320, 480);
    h.wbTheme.SetLargeText(true);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_livepill_rest_compact_lg.bmp");
        home.DestroyView();
    }
    h.wbTheme.SetLargeText(false);
    // Wide Rest Hero Widget (lv_arc)
    h.Resize(800, 480);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_hero_rest_wide.bmp");
        home.DestroyView();
    }
    // Wide Active Hero Widget
    h.workout.SkipRest();
    h.bar->SetRestTimerText("", false);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_hero_active_wide.bmp");
        home.DestroyView();
    }
    // Standard Active live_pill
    h.Resize(480, 320);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_livepill_active_standard.bmp");
        home.DestroyView();
    }
    // Wide Idle live_pill
    h.workout.DiscardSession();
    h.Resize(800, 480);
    lv_obj_clean(h.host);
    {
        WorkbenchHomeScreen home(h.app, h.wbTheme, h.musicState, h.workoutState, h.settingsState,
                                 &h.musicPresenter, homeCbs, &reg);
        home.BuildView(h.host, h.app.State().displayProfile);
        h.bar->SetTitle("Home");
        h.Capture("workout_livepill_idle_wide.bmp");
        home.DestroyView();
    }
}

}  // namespace
}  // namespace player::presentation
