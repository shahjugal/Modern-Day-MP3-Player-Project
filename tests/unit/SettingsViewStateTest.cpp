#include "settings/SettingsViewState.hpp"

#include <gtest/gtest.h>

namespace player::presentation {
namespace {

TEST(SettingsViewStateTest, PreservesAllFiveCategoriesAndCyclesControls) {
    EXPECT_EQ(SettingsViewState::AllCategories().size(), 6u);

    SettingsViewState state;
    const AccentColor initialAccent = state.accent;
    state.CycleAccent();
    EXPECT_NE(state.accent, initialAccent);

    EXPECT_TRUE(state.animatedArtworkEnabled);
    state.ToggleAnimatedArtwork();
    EXPECT_FALSE(state.animatedArtworkEnabled);

    const std::string firstTimeout = state.SleepTimeoutLabel();
    state.CycleSleepTimeout();
    EXPECT_NE(std::string(state.SleepTimeoutLabel()), firstTimeout);
}

TEST(SettingsViewStateTest, ClampsBrightnessAndTogglesDisplayPower) {
    SettingsViewState state;
    state.AdjustBrightness(50);
    EXPECT_EQ(state.brightnessPercent, 100u);

    state.AdjustBrightness(-120);
    EXPECT_EQ(state.brightnessPercent, 10u);

    state.ToggleDisplayPower();
    EXPECT_FALSE(state.displayOn);
}

TEST(SettingsViewStateTest, CyclesWallpaperSurfaceLogLevelAndPerAppControls) {
    SettingsViewState state;

    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::None);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::Aurora);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::Ember);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::Midnight);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::Alpine);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::Prism);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::CustomSd);
    state.CycleHomeWallpaper();
    EXPECT_EQ(state.homeWallpaper, core::HomeWallpaper::None);

    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Solid);
    state.ToggleSurfaceStyle();
    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Glass);
    state.ToggleSurfaceStyle();
    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Solid);

    // Enabling experimental Gaussian unlocks 3-state Surface toggle.
    state.ToggleExperimentalGaussianBlur();
    EXPECT_TRUE(state.experimentalGaussianBlur);
    state.ToggleSurfaceStyle();
    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Glass);
    state.ToggleSurfaceStyle();
    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Gaussian);
    // Turning experimental flag off demotes Gaussian safely to Glass.
    state.ToggleExperimentalGaussianBlur();
    EXPECT_EQ(state.surfaceStyle, core::SurfaceStyle::Glass);

    EXPECT_EQ(state.nowPlayingLayout, core::NowPlayingLayout::BottomDock);
    state.CycleNowPlayingLayout();
    EXPECT_EQ(state.nowPlayingLayout, core::NowPlayingLayout::Waveform);
    state.CycleNowPlayingLayout();
    EXPECT_EQ(state.nowPlayingLayout, core::NowPlayingLayout::VinylSplit);
    state.CycleNowPlayingLayout();
    EXPECT_EQ(state.nowPlayingLayout, core::NowPlayingLayout::FloatingCapsule);
    state.CycleNowPlayingLayout();
    EXPECT_EQ(state.nowPlayingLayout, core::NowPlayingLayout::BottomDock);

    EXPECT_TRUE(state.clock24h);
    state.ToggleClock24h();
    EXPECT_FALSE(state.clock24h);
    EXPECT_STREQ(state.ClockFormatText(), "AM / PM");
    EXPECT_EQ(state.clockTimezone, core::ClockTimezone::Local);
    state.CycleClockTimezone();
    EXPECT_EQ(state.clockTimezone, core::ClockTimezone::Utc);
    state.CycleClockTimezone();
    EXPECT_EQ(state.clockTimezone, core::ClockTimezone::Ist);

    EXPECT_FALSE(state.reduceMotion);
    state.ToggleReduceMotion();
    EXPECT_TRUE(state.reduceMotion);
    state.CycleMaxVolumeCap();
    EXPECT_EQ(state.maxVolumeCap, 70u);
    state.volumePercent = 90;
    state.CycleMaxVolumeCap();
    EXPECT_EQ(state.maxVolumeCap, 85u);
    EXPECT_EQ(state.volumePercent, 85u);
    state.CycleVolumeStep();
    EXPECT_EQ(state.volumeStep, 10u);
    state.CycleEqPreset();
    EXPECT_EQ(state.eqPreset, core::EqPreset::BassBoost);
    state.StepAudioBalance();
    EXPECT_EQ(state.audioBalance, 25);
    state.ToggleBatterySaver();
    EXPECT_TRUE(state.batterySaverEnabled);
    state.CycleMusicSleepTimer();
    EXPECT_EQ(state.musicSleepTimerMin, 15u);
    state.CycleLongPressMs();
    EXPECT_EQ(state.longPressMs, 1000u);
    state.CycleStartupScreen();
    EXPECT_EQ(state.startupScreen, core::StartupScreen::NowPlaying);

    EXPECT_EQ(state.colorMode, core::ColorMode::Dark);
    state.ToggleColorMode();
    EXPECT_EQ(state.colorMode, core::ColorMode::Light);
    EXPECT_STREQ(state.ColorModeText(), "Light");
    state.ToggleColorMode();
    EXPECT_EQ(state.colorMode, core::ColorMode::Dark);

    EXPECT_EQ(state.statusBarStyle, core::StatusBarStyle::Solid);
    state.CycleStatusBarStyle();
    EXPECT_EQ(state.statusBarStyle, core::StatusBarStyle::Glass);
    state.CycleStatusBarStyle();
    EXPECT_EQ(state.statusBarStyle, core::StatusBarStyle::Transparent);
    state.CycleStatusBarStyle();
    EXPECT_EQ(state.statusBarStyle, core::StatusBarStyle::Tinted);
    state.CycleStatusBarStyle();
    EXPECT_EQ(state.statusBarStyle, core::StatusBarStyle::Solid);
    EXPECT_EQ(state.statusBarTint, core::StatusBarTint::Blue);
    state.CycleStatusBarTint();
    EXPECT_EQ(state.statusBarTint, core::StatusBarTint::Accent);
    state.CycleStatusBarTint();
    EXPECT_EQ(state.statusBarTint, core::StatusBarTint::Neutral);
    state.CycleStatusBarTint();
    EXPECT_EQ(state.statusBarTint, core::StatusBarTint::Blue);

    EXPECT_EQ(state.logCaptureLevel, core::LogCaptureLevel::Info);
    state.CycleLogCaptureLevel();
    EXPECT_EQ(state.logCaptureLevel, core::LogCaptureLevel::None);
    state.CycleLogCaptureLevel();
    EXPECT_EQ(state.logCaptureLevel, core::LogCaptureLevel::Error);
    state.CycleLogCaptureLevel();
    EXPECT_EQ(state.logCaptureLevel, core::LogCaptureLevel::Warn);
    state.CycleLogCaptureLevel();
    EXPECT_EQ(state.logCaptureLevel, core::LogCaptureLevel::Info);

    EXPECT_EQ(state.musicSeekStepSeconds, 5u);
    state.CycleMusicSeekStep();
    EXPECT_EQ(state.musicSeekStepSeconds, 10u);
    EXPECT_FALSE(state.musicAutoPlayHeadphones);
    state.ToggleMusicAutoPlayHeadphones();
    EXPECT_TRUE(state.musicAutoPlayHeadphones);

    EXPECT_EQ(state.workoutRestSeconds, 60u);
    state.CycleWorkoutRestSeconds();
    EXPECT_EQ(state.workoutRestSeconds, 90u);
    EXPECT_EQ(state.workoutRestAdjustStepSec, 5u);
    state.CycleWorkoutRestAdjustStep();
    EXPECT_EQ(state.workoutRestAdjustStepSec, 10u);
    state.CycleWorkoutRestAdjustStep();
    EXPECT_EQ(state.workoutRestAdjustStepSec, 15u);
    state.CycleWorkoutRestAdjustStep();
    EXPECT_EQ(state.workoutRestAdjustStepSec, 5u);
    EXPECT_TRUE(state.workoutUnitMetric);
    state.ToggleWorkoutUnit();
    EXPECT_FALSE(state.workoutUnitMetric);
    EXPECT_EQ(state.workoutExportFormat, core::WorkoutExportFormat::Json);
    state.ToggleWorkoutExportFormat();
    EXPECT_EQ(state.workoutExportFormat, core::WorkoutExportFormat::Csv);
}

}  // namespace
}  // namespace player::presentation
