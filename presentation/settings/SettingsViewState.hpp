#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "common/theme/ThemeTokens.hpp"

namespace player::presentation {

enum class SettingsCategory {
    Display,
    Power,
    Audio,
    Appearance,
    Storage,
    DeviceInfo,
};

// Pure non-LVGL mock settings state (persistence lands in Phase 3).
struct SettingsViewState {
    uint8_t brightnessPercent = 80;
    std::size_t sleepTimeoutIndex = 1;  // "1m"
    bool displayOn = true;
    uint8_t volumePercent = 65;

    AccentColor accent = AccentColor::Cyan;
    bool animatedArtworkEnabled = true;
    core::UiStyle uiStyle = core::UiStyle::Classic;
    core::LogCaptureLevel logCaptureLevel = core::LogCaptureLevel::Info;
    core::HomeWallpaper homeWallpaper = core::HomeWallpaper::None;
    core::SurfaceStyle surfaceStyle = core::SurfaceStyle::Solid;
    core::ColorMode colorMode = core::ColorMode::Dark;
    core::StatusBarStyle statusBarStyle = core::StatusBarStyle::Solid;
    core::StatusBarTint statusBarTint = core::StatusBarTint::Blue;
    core::NowPlayingLayout nowPlayingLayout = core::NowPlayingLayout::BottomDock;
    bool experimentalGaussianBlur = false;
    bool experimentalListThumbnails = false;
    bool clock24h = true;
    core::ClockTimezone clockTimezone = core::ClockTimezone::Local;
    int16_t clockManualOffsetMin = 0;

    bool largeText = false;
    bool reduceMotion = false;
    bool screenRotated = false;
    bool showStatusBatteryPct = true;
    bool showStatusSd = true;
    bool showStatusVolume = true;

    uint8_t maxVolumeCap = 100;
    uint8_t volumeStep = 5;
    core::EqPreset eqPreset = core::EqPreset::Flat;
    int8_t audioBalance = 0;
    bool monoAudio = false;
    core::KeyClickSound keyClickSound = core::KeyClickSound::Off;

    bool batterySaverEnabled = false;
    bool keepAwakeCharging = false;
    uint8_t musicSleepTimerMin = 0;
    uint8_t autoPowerOffMin = 0;
    uint16_t longPressMs = 600;
    bool pocketKeyLock = false;

    core::StartupScreen startupScreen = core::StartupScreen::Home;
    bool logAutoPrune = true;

    uint8_t musicSeekStepSeconds = 5;
    bool musicAutoPlayHeadphones = false;
    bool musicPauseOnUnplug = true;
    uint8_t musicCrossfadeSec = 0;
    uint16_t workoutRestSeconds = 60;
    uint16_t workoutRestAdjustStepSec = 5;
    bool workoutUnitMetric = true;
    core::WorkoutExportFormat workoutExportFormat = core::WorkoutExportFormat::Json;
    bool workoutAutoStartRest = true;
    bool workoutRestCuesEnabled = true;
    uint16_t workoutWeightStepKgX10 = 25;
    uint16_t workoutWeightStepLbX10 = 50;
    bool showDeveloperCategory = false;

    uint16_t internalFlashUsedMb = 4;
    uint16_t internalFlashTotalMb = 16;
    uint16_t sdUsedGb = 14;
    uint16_t sdTotalGb = 64;

    std::string targetName = "ESP32-S3 N16R8";
    std::string firmwareVersion = "0.3.0-dev";
    std::string sdStatusText = "Inserted";
    std::string settingsLoadStatus = "Loaded";
    std::string saveToast;
    bool usingLiveStorage = false;
    uint32_t internalUsedKb = 0;
    uint32_t internalTotalKb = 16 * 1024;
    uint32_t sdUsedKb = 0;
    uint32_t sdTotalKb = 64 * 1024 * 1024;
    std::string internalUsageText;
    std::string sdUsageText;
    std::string cpuRenderText = "Measuring...";
    std::string internalRamText = "512 KB (ESP32 target)";
    std::string psramText = "8 MB (ESP32 target)";
    std::string processRamText = "N/A";
    std::string hostRamText = "N/A";
    std::string processCpuText = "N/A";
    std::string gpuUsageText = "N/A (No GPU)";
    bool hasLiveHardwareStats = false;
    std::string audioHealthText;
    std::string taskStacksText;
    std::string resetReasonText;

    static const std::array<SettingsCategory, 6>& AllCategories();
    static const char* CategoryTitle(SettingsCategory category);
    static const char* ShortCategoryTitle(SettingsCategory category);

    uint16_t SleepTimeoutSeconds() const;
    void SetSleepTimeoutSeconds(uint16_t seconds);
    const char* SleepTimeoutLabel() const;
    void AdjustBrightness(int delta);
    void CycleSleepTimeout();
    void ToggleDisplayPower();
    void CycleAccent();
    void ToggleAnimatedArtwork();
    void CycleUiStyle();
    void CycleLogCaptureLevel();
    const char* LogCaptureLevelText() const;
    void CycleHomeWallpaper();
    const char* HomeWallpaperText() const;
    void ToggleSurfaceStyle();
    const char* SurfaceStyleText() const;
    void ToggleColorMode();
    const char* ColorModeText() const;
    void CycleStatusBarStyle();
    const char* StatusBarStyleText() const;
    void CycleStatusBarTint();
    const char* StatusBarTintText() const;
    void CycleNowPlayingLayout();
    const char* NowPlayingLayoutText() const;
    void ToggleExperimentalGaussianBlur();
    void ToggleExperimentalListThumbnails();
    void ToggleClock24h();
    const char* ClockFormatText() const;
    void CycleClockTimezone();
    const char* ClockTimezoneText() const;
    void StepClockManualOffset();
    std::string ClockManualOffsetText() const;

    void ToggleLargeText();
    void ToggleReduceMotion();
    void ToggleScreenRotated();
    void ToggleShowStatusBatteryPct();
    void ToggleShowStatusSd();
    void ToggleShowStatusVolume();

    void CycleMaxVolumeCap();
    void CycleVolumeStep();
    void CycleEqPreset();
    void StepAudioBalance();
    std::string AudioBalanceText() const;
    void ToggleMonoAudio();
    void CycleKeyClickSound();

    void ToggleBatterySaver();
    void ToggleKeepAwakeCharging();
    void CycleMusicSleepTimer();
    const char* MusicSleepTimerText() const;
    void CycleAutoPowerOff();
    const char* AutoPowerOffText() const;
    void CycleLongPressMs();
    void TogglePocketKeyLock();

    void CycleStartupScreen();
    void ToggleLogAutoPrune();
    void ToggleMusicPauseOnUnplug();
    void CycleMusicCrossfade();
    const char* MusicCrossfadeText() const;
    void CycleMusicSeekStep();
    void ToggleMusicAutoPlayHeadphones();
    void CycleWorkoutRestSeconds();
    void CycleWorkoutRestAdjustStep();
    void ToggleWorkoutUnit();
    void ToggleWorkoutExportFormat();
    void ToggleWorkoutAutoStartRest();
    void ToggleWorkoutRestCues();
    void CycleWorkoutWeightStepKg();
    void CycleWorkoutWeightStepLb();
    std::string WorkoutWeightStepKgText() const;
    std::string WorkoutWeightStepLbText() const;
    static const std::array<AccentColor, 5>& AllAccents();
};

}  // namespace player::presentation
