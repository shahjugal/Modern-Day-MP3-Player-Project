#include "settings/SettingsViewState.hpp"

#include <algorithm>

namespace player::presentation {

namespace {

constexpr std::array<const char*, 5> kSleepTimeouts{"30s", "1m", "2m", "5m", "Never"};
constexpr std::array<uint16_t, 5> kSleepTimeoutSeconds{30, 60, 120, 300, 0};

constexpr std::array<AccentColor, 5> kAccentOrder{
    AccentColor::Orange,
    AccentColor::Cyan,
    AccentColor::Mint,
    AccentColor::Rose,
    AccentColor::Violet,
};

}  // namespace

const std::array<AccentColor, 5>& SettingsViewState::AllAccents() {
    return kAccentOrder;
}

const std::array<SettingsCategory, 6>& SettingsViewState::AllCategories() {
    static const std::array<SettingsCategory, 6> kCategories{
        SettingsCategory::Display,    SettingsCategory::Power,   SettingsCategory::Audio,
        SettingsCategory::Appearance, SettingsCategory::Storage, SettingsCategory::DeviceInfo,
    };
    return kCategories;
}

const char* SettingsViewState::CategoryTitle(SettingsCategory category) {
    switch (category) {
        case SettingsCategory::Display:
            return "Display";
        case SettingsCategory::Power:
            return "Power";
        case SettingsCategory::Audio:
            return "Audio";
        case SettingsCategory::Appearance:
            return "Appearance";
        case SettingsCategory::Storage:
            return "Storage";
        case SettingsCategory::DeviceInfo:
            return "Device Info";
    }
    return "Display";
}

const char* SettingsViewState::ShortCategoryTitle(SettingsCategory category) {
    switch (category) {
        case SettingsCategory::Display:
            return "Display";
        case SettingsCategory::Power:
            return "Power";
        case SettingsCategory::Audio:
            return "Audio";
        case SettingsCategory::Appearance:
            return "Theme";
        case SettingsCategory::Storage:
            return "Storage";
        case SettingsCategory::DeviceInfo:
            return "Info";
    }
    return "Display";
}

uint16_t SettingsViewState::SleepTimeoutSeconds() const {
    return kSleepTimeoutSeconds[sleepTimeoutIndex % kSleepTimeoutSeconds.size()];
}

void SettingsViewState::SetSleepTimeoutSeconds(uint16_t seconds) {
    for (std::size_t i = 0; i < kSleepTimeoutSeconds.size(); ++i) {
        if (kSleepTimeoutSeconds[i] == seconds) {
            sleepTimeoutIndex = i;
            return;
        }
    }
    sleepTimeoutIndex = 1;  // Default 60s ("1m")
}

const char* SettingsViewState::SleepTimeoutLabel() const {
    return kSleepTimeouts[sleepTimeoutIndex % kSleepTimeouts.size()];
}

void SettingsViewState::AdjustBrightness(int delta) {
    const int next = std::clamp(static_cast<int>(brightnessPercent) + delta, 10, 100);
    brightnessPercent = static_cast<uint8_t>(next);
}

void SettingsViewState::CycleSleepTimeout() {
    sleepTimeoutIndex = (sleepTimeoutIndex + 1) % kSleepTimeouts.size();
}

void SettingsViewState::ToggleDisplayPower() {
    displayOn = !displayOn;
}

void SettingsViewState::CycleAccent() {
    const auto it = std::find(kAccentOrder.begin(), kAccentOrder.end(), accent);
    const std::size_t idx = (it == kAccentOrder.end())
                                ? 0
                                : static_cast<std::size_t>(it - kAccentOrder.begin());
    accent = kAccentOrder[(idx + 1) % kAccentOrder.size()];
}

void SettingsViewState::ToggleAnimatedArtwork() {
    animatedArtworkEnabled = !animatedArtworkEnabled;
}

void SettingsViewState::CycleUiStyle() {
    uiStyle = (uiStyle == core::UiStyle::Classic) ? core::UiStyle::Modern : core::UiStyle::Classic;
}

void SettingsViewState::CycleLogCaptureLevel() {
    using core::LogCaptureLevel;
    switch (logCaptureLevel) {
        case LogCaptureLevel::None:
            logCaptureLevel = LogCaptureLevel::Error;
            return;
        case LogCaptureLevel::Error:
            logCaptureLevel = LogCaptureLevel::Warn;
            return;
        case LogCaptureLevel::Warn:
            logCaptureLevel = LogCaptureLevel::Info;
            return;
        case LogCaptureLevel::Info:
            logCaptureLevel = LogCaptureLevel::None;
            return;
    }
    logCaptureLevel = LogCaptureLevel::Info;
}

const char* SettingsViewState::LogCaptureLevelText() const {
    return core::LogCaptureLevelLabel(logCaptureLevel);
}

void SettingsViewState::CycleHomeWallpaper() {
    using core::HomeWallpaper;
    switch (homeWallpaper) {
        case HomeWallpaper::None:
            homeWallpaper = HomeWallpaper::Aurora;
            return;
        case HomeWallpaper::Aurora:
            homeWallpaper = HomeWallpaper::Ember;
            return;
        case HomeWallpaper::Ember:
            homeWallpaper = HomeWallpaper::Midnight;
            return;
        case HomeWallpaper::Midnight:
            homeWallpaper = HomeWallpaper::Alpine;
            return;
        case HomeWallpaper::Alpine:
            homeWallpaper = HomeWallpaper::Prism;
            return;
        case HomeWallpaper::Prism:
            homeWallpaper = HomeWallpaper::CustomSd;
            return;
        case HomeWallpaper::CustomSd:
            homeWallpaper = HomeWallpaper::None;
            return;
    }
    homeWallpaper = HomeWallpaper::None;
}

const char* SettingsViewState::HomeWallpaperText() const {
    return core::HomeWallpaperLabel(homeWallpaper);
}

void SettingsViewState::ToggleSurfaceStyle() {
    if (surfaceStyle == core::SurfaceStyle::Solid) {
        surfaceStyle = core::SurfaceStyle::Glass;
        return;
    }
    if (surfaceStyle == core::SurfaceStyle::Glass && experimentalGaussianBlur) {
        surfaceStyle = core::SurfaceStyle::Gaussian;
        return;
    }
    surfaceStyle = core::SurfaceStyle::Solid;
}

const char* SettingsViewState::SurfaceStyleText() const {
    return core::ToString(surfaceStyle);
}

void SettingsViewState::ToggleColorMode() {
    colorMode = (colorMode == core::ColorMode::Dark) ? core::ColorMode::Light
                                                     : core::ColorMode::Dark;
}

const char* SettingsViewState::ColorModeText() const {
    return core::ToString(colorMode);
}

void SettingsViewState::CycleStatusBarStyle() {
    using core::StatusBarStyle;
    switch (statusBarStyle) {
        case StatusBarStyle::Solid:
            statusBarStyle = StatusBarStyle::Glass;
            return;
        case StatusBarStyle::Glass:
            statusBarStyle = StatusBarStyle::Transparent;
            return;
        case StatusBarStyle::Transparent:
            statusBarStyle = StatusBarStyle::Tinted;
            return;
        case StatusBarStyle::Tinted:
            statusBarStyle = StatusBarStyle::Solid;
            return;
    }
    statusBarStyle = StatusBarStyle::Solid;
}

const char* SettingsViewState::StatusBarStyleText() const {
    return core::ToString(statusBarStyle);
}

void SettingsViewState::CycleStatusBarTint() {
    using core::StatusBarTint;
    switch (statusBarTint) {
        case StatusBarTint::Blue:
            statusBarTint = StatusBarTint::Accent;
            return;
        case StatusBarTint::Accent:
            statusBarTint = StatusBarTint::Neutral;
            return;
        case StatusBarTint::Neutral:
            statusBarTint = StatusBarTint::Blue;
            return;
    }
    statusBarTint = StatusBarTint::Blue;
}

const char* SettingsViewState::StatusBarTintText() const {
    return core::ToString(statusBarTint);
}

void SettingsViewState::CycleNowPlayingLayout() {
    using core::NowPlayingLayout;
    switch (nowPlayingLayout) {
        case NowPlayingLayout::FloatingCapsule:
            nowPlayingLayout = NowPlayingLayout::BottomDock;
            return;
        case NowPlayingLayout::BottomDock:
            nowPlayingLayout = NowPlayingLayout::Waveform;
            return;
        case NowPlayingLayout::Waveform:
            nowPlayingLayout = NowPlayingLayout::VinylSplit;
            return;
        case NowPlayingLayout::VinylSplit:
            nowPlayingLayout = NowPlayingLayout::FloatingCapsule;
            return;
    }
    nowPlayingLayout = NowPlayingLayout::BottomDock;
}

const char* SettingsViewState::NowPlayingLayoutText() const {
    return core::NowPlayingLayoutLabel(nowPlayingLayout);
}

void SettingsViewState::ToggleExperimentalGaussianBlur() {
    experimentalGaussianBlur = !experimentalGaussianBlur;
    if (!experimentalGaussianBlur && surfaceStyle == core::SurfaceStyle::Gaussian) {
        surfaceStyle = core::SurfaceStyle::Glass;
    }
}

void SettingsViewState::ToggleExperimentalListThumbnails() {
    experimentalListThumbnails = !experimentalListThumbnails;
}

void SettingsViewState::ToggleClock24h() {
    clock24h = !clock24h;
}

const char* SettingsViewState::ClockFormatText() const {
    return clock24h ? "24-Hour" : "AM / PM";
}

void SettingsViewState::CycleClockTimezone() {
    static constexpr std::array<core::ClockTimezone, 11> kOrder{
        core::ClockTimezone::Local, core::ClockTimezone::Utc, core::ClockTimezone::Ist,
        core::ClockTimezone::Gmt,   core::ClockTimezone::Cet, core::ClockTimezone::Est,
        core::ClockTimezone::Cst,   core::ClockTimezone::Mst, core::ClockTimezone::Pst,
        core::ClockTimezone::Jst,   core::ClockTimezone::Aest,
    };
    const auto it = std::find(kOrder.begin(), kOrder.end(), clockTimezone);
    const std::size_t idx = (it == kOrder.end()) ? 0U : static_cast<std::size_t>(it - kOrder.begin());
    clockTimezone = kOrder[(idx + 1U) % kOrder.size()];
}

const char* SettingsViewState::ClockTimezoneText() const {
    return core::ClockTimezoneLabel(clockTimezone);
}

void SettingsViewState::StepClockManualOffset() {
    int next = static_cast<int>(clockManualOffsetMin) + 30;
    if (next > 720) {
        next = -720;
    }
    clockManualOffsetMin = static_cast<int16_t>(next);
}

std::string SettingsViewState::ClockManualOffsetText() const {
    if (clockManualOffsetMin == 0) {
        return "Auto (0m)";
    }
    const int absMin = std::abs(static_cast<int>(clockManualOffsetMin));
    const int h = absMin / 60;
    const int m = absMin % 60;
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%s%dh%02dm", clockManualOffsetMin > 0 ? "+" : "-", h, m);
    return buf;
}

void SettingsViewState::ToggleLargeText() { largeText = !largeText; }
void SettingsViewState::ToggleReduceMotion() { reduceMotion = !reduceMotion; }
void SettingsViewState::ToggleScreenRotated() { screenRotated = !screenRotated; }
void SettingsViewState::ToggleShowStatusBatteryPct() {
    showStatusBatteryPct = !showStatusBatteryPct;
}
void SettingsViewState::ToggleShowStatusSd() { showStatusSd = !showStatusSd; }
void SettingsViewState::ToggleShowStatusVolume() { showStatusVolume = !showStatusVolume; }

void SettingsViewState::CycleMaxVolumeCap() {
    const auto& caps = core::UserSettings::kValidVolumeCaps;
    const auto it = std::find(caps.begin(), caps.end(), maxVolumeCap);
    const std::size_t idx = (it == caps.end()) ? 2U : static_cast<std::size_t>(it - caps.begin());
    maxVolumeCap = caps[(idx + 1U) % caps.size()];
    volumePercent = std::min(volumePercent, maxVolumeCap);
}

void SettingsViewState::CycleVolumeStep() {
    const auto& steps = core::UserSettings::kValidVolumeSteps;
    const auto it = std::find(steps.begin(), steps.end(), volumeStep);
    const std::size_t idx = (it == steps.end()) ? 1U : static_cast<std::size_t>(it - steps.begin());
    volumeStep = steps[(idx + 1U) % steps.size()];
}

void SettingsViewState::CycleEqPreset() {
    using core::EqPreset;
    switch (eqPreset) {
        case EqPreset::Flat: eqPreset = EqPreset::BassBoost; return;
        case EqPreset::BassBoost: eqPreset = EqPreset::Vocal; return;
        case EqPreset::Vocal: eqPreset = EqPreset::Rock; return;
        case EqPreset::Rock: eqPreset = EqPreset::Jazz; return;
        case EqPreset::Jazz: eqPreset = EqPreset::Flat; return;
    }
    eqPreset = EqPreset::Flat;
}

void SettingsViewState::StepAudioBalance() {
    int next = static_cast<int>(audioBalance) + 25;
    if (next > 100) {
        next = -100;
    }
    audioBalance = static_cast<int8_t>(next);
}

std::string SettingsViewState::AudioBalanceText() const {
    if (audioBalance == 0) {
        return "Center";
    }
    if (audioBalance < 0) {
        return "L " + std::to_string(-static_cast<int>(audioBalance)) + "%";
    }
    return "R " + std::to_string(static_cast<int>(audioBalance)) + "%";
}

void SettingsViewState::ToggleMonoAudio() { monoAudio = !monoAudio; }

void SettingsViewState::CycleKeyClickSound() {
    using core::KeyClickSound;
    switch (keyClickSound) {
        case KeyClickSound::Off: keyClickSound = KeyClickSound::Subtle; return;
        case KeyClickSound::Subtle: keyClickSound = KeyClickSound::Loud; return;
        case KeyClickSound::Loud: keyClickSound = KeyClickSound::Off; return;
    }
    keyClickSound = KeyClickSound::Off;
}

void SettingsViewState::ToggleBatterySaver() { batterySaverEnabled = !batterySaverEnabled; }
void SettingsViewState::ToggleKeepAwakeCharging() { keepAwakeCharging = !keepAwakeCharging; }

void SettingsViewState::CycleMusicSleepTimer() {
    const auto& vals = core::UserSettings::kValidMusicSleepMin;
    const auto it = std::find(vals.begin(), vals.end(), musicSleepTimerMin);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    musicSleepTimerMin = vals[(idx + 1U) % vals.size()];
}

const char* SettingsViewState::MusicSleepTimerText() const {
    switch (musicSleepTimerMin) {
        case 15: return "15m";
        case 30: return "30m";
        case 45: return "45m";
        case 60: return "60m";
        default: return "Off";
    }
}

void SettingsViewState::CycleAutoPowerOff() {
    const auto& vals = core::UserSettings::kValidAutoOffMin;
    const auto it = std::find(vals.begin(), vals.end(), autoPowerOffMin);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    autoPowerOffMin = vals[(idx + 1U) % vals.size()];
}

const char* SettingsViewState::AutoPowerOffText() const {
    switch (autoPowerOffMin) {
        case 15: return "15m";
        case 30: return "30m";
        case 60: return "60m";
        default: return "Never";
    }
}

void SettingsViewState::CycleLongPressMs() {
    const auto& vals = core::UserSettings::kValidLongPressMs;
    const auto it = std::find(vals.begin(), vals.end(), longPressMs);
    const std::size_t idx = (it == vals.end()) ? 1U : static_cast<std::size_t>(it - vals.begin());
    longPressMs = vals[(idx + 1U) % vals.size()];
}

void SettingsViewState::TogglePocketKeyLock() { pocketKeyLock = !pocketKeyLock; }

void SettingsViewState::CycleStartupScreen() {
    using core::StartupScreen;
    switch (startupScreen) {
        case StartupScreen::Home: startupScreen = StartupScreen::NowPlaying; return;
        case StartupScreen::NowPlaying: startupScreen = StartupScreen::Last; return;
        case StartupScreen::Last: startupScreen = StartupScreen::Home; return;
    }
    startupScreen = StartupScreen::Home;
}

void SettingsViewState::ToggleLogAutoPrune() { logAutoPrune = !logAutoPrune; }
void SettingsViewState::ToggleMusicPauseOnUnplug() { musicPauseOnUnplug = !musicPauseOnUnplug; }

void SettingsViewState::CycleMusicCrossfade() {
    const auto& vals = core::UserSettings::kValidCrossfadeSec;
    const auto it = std::find(vals.begin(), vals.end(), musicCrossfadeSec);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    musicCrossfadeSec = vals[(idx + 1U) % vals.size()];
}

const char* SettingsViewState::MusicCrossfadeText() const {
    switch (musicCrossfadeSec) {
        case 1: return "1s";
        case 2: return "2s";
        default: return "Off";
    }
}

void SettingsViewState::CycleMusicSeekStep() {
    const auto& steps = core::UserSettings::kValidSeekSteps;
    const auto it = std::find(steps.begin(), steps.end(), musicSeekStepSeconds);
    const std::size_t idx = (it == steps.end()) ? 0U : static_cast<std::size_t>(it - steps.begin());
    musicSeekStepSeconds = steps[(idx + 1U) % steps.size()];
}

void SettingsViewState::ToggleMusicAutoPlayHeadphones() {
    musicAutoPlayHeadphones = !musicAutoPlayHeadphones;
}

void SettingsViewState::CycleWorkoutRestSeconds() {
    const auto& vals = core::UserSettings::kValidRestSeconds;
    const auto it = std::find(vals.begin(), vals.end(), workoutRestSeconds);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    workoutRestSeconds = vals[(idx + 1U) % vals.size()];
}

void SettingsViewState::CycleWorkoutRestAdjustStep() {
    const auto& vals = core::UserSettings::kValidRestAdjustSteps;
    const auto it = std::find(vals.begin(), vals.end(), workoutRestAdjustStepSec);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    workoutRestAdjustStepSec = vals[(idx + 1U) % vals.size()];
}

void SettingsViewState::ToggleWorkoutUnit() {
    workoutUnitMetric = !workoutUnitMetric;
}

void SettingsViewState::ToggleWorkoutExportFormat() {
    workoutExportFormat = (workoutExportFormat == core::WorkoutExportFormat::Json)
                              ? core::WorkoutExportFormat::Csv
                              : core::WorkoutExportFormat::Json;
}

void SettingsViewState::ToggleWorkoutAutoStartRest() {
    workoutAutoStartRest = !workoutAutoStartRest;
}

void SettingsViewState::ToggleWorkoutRestCues() {
    workoutRestCuesEnabled = !workoutRestCuesEnabled;
}

void SettingsViewState::CycleWorkoutWeightStepKg() {
    const auto& vals = core::UserSettings::kValidWeightStepKgX10;
    const auto it = std::find(vals.begin(), vals.end(), workoutWeightStepKgX10);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    workoutWeightStepKgX10 = vals[(idx + 1U) % vals.size()];
}

void SettingsViewState::CycleWorkoutWeightStepLb() {
    const auto& vals = core::UserSettings::kValidWeightStepLbX10;
    const auto it = std::find(vals.begin(), vals.end(), workoutWeightStepLbX10);
    const std::size_t idx = (it == vals.end()) ? 0U : static_cast<std::size_t>(it - vals.begin());
    workoutWeightStepLbX10 = vals[(idx + 1U) % vals.size()];
}

std::string SettingsViewState::WorkoutWeightStepKgText() const {
    if ((workoutWeightStepKgX10 % 10U) == 0U) {
        return std::to_string(workoutWeightStepKgX10 / 10U) + " kg";
    }
    return std::to_string(workoutWeightStepKgX10 / 10U) + "." +
           std::to_string(workoutWeightStepKgX10 % 10U) + " kg";
}

std::string SettingsViewState::WorkoutWeightStepLbText() const {
    if ((workoutWeightStepLbX10 % 10U) == 0U) {
        return std::to_string(workoutWeightStepLbX10 / 10U) + " lb";
    }
    return std::to_string(workoutWeightStepLbX10 / 10U) + "." +
           std::to_string(workoutWeightStepLbX10 % 10U) + " lb";
}

}  // namespace player::presentation
