#include <lvgl.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

#include "FrameImage.hpp"
#include "WindowsDisplay.hpp"
#include "common/components/StatusBar.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "home/HomeScreen.hpp"
#include "music/MusicViewState.hpp"
#include "music/NowPlayingScreen.hpp"
#include "platform/IClock.hpp"
#include "platform/IInput.hpp"
#include "settings/SettingsScreen.hpp"
#include "settings/SettingsViewState.hpp"
#include "workout/WorkoutSessionScreen.hpp"
#include "workout/WorkoutViewState.hpp"

namespace fs = std::filesystem;

namespace {

using namespace player;
using namespace player::presentation;

class DeterministicClock final : public platform::IClock {
public:
    uint64_t NowMs() const override { return nowMs_; }
    void SleepMs(uint32_t ms) override { nowMs_ += ms; }

private:
    uint64_t nowMs_ = 0;
};

class NullInput final : public platform::IInput {
public:
    bool PollEvent(platform::InputEvent&) override { return false; }
};

struct PresetSpec {
    const char* name;
    uint16_t width;
    uint16_t height;
};

struct VisualOptions {
    bool updateGolden = false;
    fs::path goldenDir = PLAYER_GOLDEN_DIR;
    fs::path outputDir = PLAYER_SCREENSHOT_DIR;
};

struct VisualContext {
    DeterministicClock clock;
    platform::WindowsDisplay display;
    NullInput input;
    core::App app;
    Theme theme;
    lv_obj_t* root = nullptr;
    lv_obj_t* contentHost = nullptr;
    std::unique_ptr<StatusBar> statusBar;
    std::unique_ptr<Navigator> navigator;
    MusicViewState music = MusicViewState::CreateSeeded();
    WorkoutViewState workout = WorkoutViewState::CreateSeeded();
    SettingsViewState settings{};

    VisualContext()
        : display(clock, 480, 320, "Modern Player Visual Test", /*headless=*/true),
          app(clock, display),
          theme(app.State().displayProfile.layoutClass) {
        workout.StartOrResume();
        if (!display.IsInitialized()) {
            return;
        }
        lv_obj_t* screen = lv_screen_active();
        lv_obj_add_style(screen, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(screen, false);

        root = lv_obj_create(screen);
        lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
        lv_obj_add_style(root, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(root, false);

        contentHost = lv_obj_create(root);
        lv_obj_set_width(contentHost, LV_PCT(100));
        lv_obj_set_flex_grow(contentHost, 1);
        lv_obj_add_style(contentHost, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(contentHost, false);

        statusBar = std::make_unique<StatusBar>(root, theme, app.State().displayProfile);
        lv_obj_move_to_index(contentHost, 1);
        navigator = std::make_unique<Navigator>(app, input, theme, *statusBar, contentHost);
    }

    ~VisualContext() {
        navigator.reset();
        statusBar.reset();
        if (root != nullptr && lv_is_initialized()) {
            lv_obj_delete(root);
            root = nullptr;
        }
    }
};

VisualOptions ParseArgs(int argc, char** argv) {
    VisualOptions opts;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--update-golden") {
            opts.updateGolden = true;
        } else if (arg == "--golden-dir" && i + 1 < argc) {
            opts.goldenDir = argv[++i];
        } else if (arg == "--output-dir" && i + 1 < argc) {
            opts.outputDir = argv[++i];
        }
    }
    return opts;
}

std::unique_ptr<IScreen> CreateScreenByKey(VisualContext& ctx, const std::string& key) {
    if (key == "home") {
        return std::make_unique<HomeScreen>(ctx.app, ctx.theme, ctx.music);
    }
    if (key == "music_now_playing") {
        return std::make_unique<NowPlayingScreen>(ctx.theme, ctx.music, nullptr);
    }
    if (key == "workout_active") {
        return std::make_unique<WorkoutSessionScreen>(ctx.theme, ctx.workout, nullptr);
    }
    return std::make_unique<SettingsScreen>(ctx.app, ctx.theme, ctx.settings, ctx.music);
}

bool CheckOrUpdateImage(const VisualOptions& opts, const std::string& baseName,
                        const platform::Rgb888Image& actual) {
    const fs::path actualPath = opts.outputDir / (baseName + ".bmp");
    const fs::path goldenPath = opts.goldenDir / (baseName + ".bmp");

    if (!platform::WriteBmp24(actualPath.string(), actual)) {
        std::fprintf(stderr, "[FAIL] %s: failed to write %s\n", baseName.c_str(),
                     actualPath.string().c_str());
        return false;
    }

    if (opts.updateGolden) {
        if (!platform::WriteBmp24(goldenPath.string(), actual)) {
            std::fprintf(stderr, "[FAIL] %s: failed to write golden %s\n", baseName.c_str(),
                         goldenPath.string().c_str());
            return false;
        }
        std::printf("[GOLDEN] %s (%ux%u)\n", baseName.c_str(), actual.width, actual.height);
        return true;
    }

    platform::Rgb888Image golden;
    if (!platform::ReadBmp24(goldenPath.string(), golden)) {
        std::fprintf(stderr, "[FAIL] %s: missing/unreadable golden %s (run with --update-golden)\n",
                     baseName.c_str(), goldenPath.string().c_str());
        return false;
    }

    const platform::FrameDiffResult diff = platform::CompareImages(actual, golden, 0);
    if (!diff.dimensionsMatch) {
        std::fprintf(stderr, "[FAIL] %s: dimension mismatch actual=%ux%u golden=%ux%u\n",
                     baseName.c_str(), actual.width, actual.height, golden.width, golden.height);
        return false;
    }

    if (diff.mismatchPixels > 0) {
        const fs::path diffPath = opts.outputDir / (baseName + "_diff.bmp");
        platform::WriteBmp24(diffPath.string(), diff.diffImage);
        std::fprintf(stderr, "[FAIL] %s: %zu / %zu pixels differ (diff: %s)\n", baseName.c_str(),
                     diff.mismatchPixels, diff.totalPixels, diffPath.string().c_str());
        return false;
    }

    std::printf("[PASS] %s (%ux%u)\n", baseName.c_str(), actual.width, actual.height);
    return true;
}

bool RenderAndVerifyPreset(VisualContext& ctx, const VisualOptions& opts, const PresetSpec& preset,
                           const std::string& screenKey) {
    ctx.app.ApplyDisplayPreset(preset.width, preset.height);
    ctx.theme.ApplyLayout(ctx.app.State().displayProfile.layoutClass);
    ctx.statusBar->ApplyProfile(ctx.app.State().displayProfile);
    ctx.navigator->ResizeActive(ctx.app.State().displayProfile);
    ctx.statusBar->SetPlaying(ctx.music.isPlaying);
    ctx.navigator->SyncActive();
    ctx.display.ForceRefresh();

    const std::string baseName = screenKey + "_" + preset.name;
    return CheckOrUpdateImage(opts, baseName, ctx.display.CaptureFrame());
}

}  // namespace

int main(int argc, char** argv) {
    const VisualOptions opts = ParseArgs(argc, argv);
    fs::create_directories(opts.outputDir);
    if (opts.updateGolden) {
        fs::create_directories(opts.goldenDir);
    }

    VisualContext ctx;
    if (!ctx.display.IsInitialized()) {
        std::fprintf(stderr, "VisualRegressionTests: failed to initialize headless display.\n");
        return 1;
    }

    constexpr std::array<PresetSpec, 4> kPresets{{
        {"320x240_qvga", 320, 240},
        {"320x480_compact", 320, 480},
        {"480x320_standard", 480, 320},
        {"800x480_wide", 800, 480},
    }};
    constexpr std::array<const char*, 4> kScreens{{
        "home",
        "music_now_playing",
        "workout_active",
        "settings",
    }};

    int passed = 0;
    int total = 0;
    for (const char* screenKey : kScreens) {
        ctx.navigator->Push(CreateScreenByKey(ctx, screenKey));
        for (const PresetSpec& preset : kPresets) {
            ++total;
            if (RenderAndVerifyPreset(ctx, opts, preset, screenKey)) {
                ++passed;
            }
        }
        ctx.navigator->PopToRoot();
    }

    std::printf("VisualRegressionTests: %d / %d %s.\n", passed, total,
                opts.updateGolden ? "goldens updated" : "matched");
    return passed == total ? 0 : 1;
}
