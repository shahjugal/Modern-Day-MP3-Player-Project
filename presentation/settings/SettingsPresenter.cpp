#include "settings/SettingsPresenter.hpp"

#include <algorithm>
#include <cstdio>

namespace player::presentation {

SettingsPresenter::SettingsPresenter(core::SettingsManager& manager, platform::IPowerManager& power,
                                     platform::IInternalStorage& internalStorage,
                                     platform::IRemovableStorage& removableStorage, core::App& app,
                                     Theme& theme, MusicViewState& musicState,
                                     SettingsViewState& viewState)
    : manager_(manager),
      power_(power),
      internalStorage_(internalStorage),
      removableStorage_(removableStorage),
      app_(app),
      theme_(theme),
      musicState_(musicState),
      viewState_(viewState) {}

void SettingsPresenter::ApplyLoadedSettings() {
    const core::UserSettings& s = manager_.Get();
    power_.SetBrightness(s.brightness);
    power_.SetSleepTimeoutSeconds(s.sleep_timeout_seconds);
    app_.SetVolume(s.volume);
    theme_.SetAccent(s.accent);
    musicState_.animatedArtworkEnabled = s.animated_artwork_enabled;

    viewState_.brightnessPercent = s.brightness;
    viewState_.volumePercent = s.volume;
    viewState_.SetSleepTimeoutSeconds(s.sleep_timeout_seconds);
    viewState_.displayOn = power_.IsDisplayOn();
    viewState_.accent = s.accent;
    viewState_.animatedArtworkEnabled = s.animated_artwork_enabled;
    viewState_.uiStyle = s.ui_style;
    viewState_.logCaptureLevel = s.log_capture_level;
    viewState_.homeWallpaper = s.home_wallpaper;
    viewState_.surfaceStyle = s.surface_style;
    viewState_.colorMode = s.color_mode;
    viewState_.statusBarStyle = s.status_bar_style;
    viewState_.statusBarTint = s.status_bar_tint;
    viewState_.nowPlayingLayout = s.now_playing_layout;
    viewState_.experimentalGaussianBlur = s.experimental_gaussian_blur;
    viewState_.experimentalListThumbnails = s.experimental_list_thumbnails;
    musicState_.experimentalListThumbnails = s.experimental_list_thumbnails;
    viewState_.clock24h = s.clock_24h;
    viewState_.clockTimezone = s.clock_timezone;
    viewState_.clockManualOffsetMin = s.clock_manual_offset_min;
    viewState_.largeText = s.large_text;
    viewState_.reduceMotion = s.reduce_motion;
    viewState_.screenRotated = s.screen_rotated;
    viewState_.showStatusBatteryPct = s.show_status_battery_pct;
    viewState_.showStatusSd = s.show_status_sd;
    viewState_.showStatusVolume = s.show_status_volume;
    viewState_.maxVolumeCap = s.max_volume_cap;
    viewState_.volumeStep = s.volume_step;
    viewState_.eqPreset = s.eq_preset;
    viewState_.audioBalance = s.audio_balance;
    viewState_.monoAudio = s.mono_audio;
    viewState_.keyClickSound = s.key_click_sound;
    viewState_.batterySaverEnabled = s.battery_saver_enabled;
    viewState_.keepAwakeCharging = s.keep_awake_charging;
    viewState_.musicSleepTimerMin = s.music_sleep_timer_min;
    viewState_.autoPowerOffMin = s.auto_power_off_min;
    viewState_.longPressMs = s.long_press_ms;
    viewState_.pocketKeyLock = s.pocket_key_lock;
    viewState_.startupScreen = s.startup_screen;
    viewState_.logAutoPrune = s.log_auto_prune;
    viewState_.musicSeekStepSeconds = s.music_seek_step_seconds;
    viewState_.musicAutoPlayHeadphones = s.music_autoplay_on_headphones;
    viewState_.musicPauseOnUnplug = s.music_pause_on_unplug;
    viewState_.musicCrossfadeSec = s.music_crossfade_sec;
    viewState_.workoutRestSeconds = s.workout_rest_seconds;
    viewState_.workoutRestAdjustStepSec = s.workout_rest_adjust_step_sec;
    viewState_.workoutUnitMetric = s.workout_unit_metric;
    viewState_.workoutExportFormat = s.workout_export_format;
    viewState_.workoutAutoStartRest = s.workout_auto_start_rest;
    viewState_.workoutRestCuesEnabled = s.workout_rest_cues_enabled;
    viewState_.workoutWeightStepKgX10 = s.workout_weight_step_kg_x10;
    viewState_.workoutWeightStepLbX10 = s.workout_weight_step_lb_x10;
    if (observer_ != nullptr) {
        observer_->OnLogCaptureLevelChanged(s.log_capture_level);
        observer_->OnHomeWallpaperChanged(s.home_wallpaper);
        observer_->OnSurfaceStyleChanged(s.surface_style);
        observer_->OnColorModeChanged(s.color_mode);
        observer_->OnUiStyleChanged(s.ui_style);
        observer_->OnClockSettingsChanged();
        observer_->OnStatusOptionsChanged();
        observer_->OnPolicySettingsChanged();
    }
#if defined(PLAYER_ENABLE_DEV_SETTINGS) && PLAYER_ENABLE_DEV_SETTINGS
    viewState_.showDeveloperCategory = true;
#else
    viewState_.showDeveloperCategory = false;
#endif
    viewState_.settingsLoadStatus = core::ToString(manager_.LastLoadStatus());
    viewState_.usingLiveStorage = true;
    viewState_.saveToast.clear();

    RefreshLiveTelemetry();
    if (observer_ != nullptr) {
        observer_->OnVolumeApplied(s.volume);
    }
}

void SettingsPresenter::OnBrightnessChanged(uint8_t percent) {
    core::UserSettings next = manager_.Get();
    next.brightness = std::clamp<uint8_t>(percent, 10, 100);
    manager_.Update(next);
    power_.SetBrightness(next.brightness);
    viewState_.brightnessPercent = next.brightness;
    PersistAndRecordToast();
}

void SettingsPresenter::OnVolumeChanged(uint8_t percent) {
    core::UserSettings next = manager_.Get();
    next.volume = std::clamp<uint8_t>(percent, 0, next.max_volume_cap);
    manager_.Update(next);
    app_.SetVolume(next.volume);
    viewState_.volumePercent = next.volume;
    if (observer_ != nullptr) {
        observer_->OnVolumeApplied(next.volume);
    }
    PersistAndRecordToast();
}

void SettingsPresenter::OnExternalVolumeChanged(uint8_t percent) {
    const uint8_t cap = manager_.Get().max_volume_cap;
    const uint8_t clamped = std::clamp<uint8_t>(percent, 0, cap);
    if (clamped != percent) {
        app_.SetVolume(clamped);
    }
    if (observer_ != nullptr) {
        observer_->OnVolumeApplied(clamped);
    }
    if (manager_.Get().volume == clamped) {
        return;
    }
    core::UserSettings next = manager_.Get();
    next.volume = clamped;
    manager_.Update(next);
    viewState_.volumePercent = clamped;
    PersistAndRecordToast();
}

void SettingsPresenter::OnSleepTimeoutCycled() {
    viewState_.CycleSleepTimeout();
    core::UserSettings next = manager_.Get();
    next.sleep_timeout_seconds = viewState_.SleepTimeoutSeconds();
    manager_.Update(next);
    power_.SetSleepTimeoutSeconds(next.sleep_timeout_seconds);
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleDisplayPower() {
    power_.ToggleDisplay();
    viewState_.displayOn = power_.IsDisplayOn();
    app_.SetDisplayOn(viewState_.displayOn);
}

void SettingsPresenter::OnCycleAccent() {
    viewState_.CycleAccent();
    OnSetAccent(viewState_.accent);
}

void SettingsPresenter::OnSetAccent(AccentColor accent) {
    viewState_.accent = accent;
    core::UserSettings next = manager_.Get();
    next.accent = accent;
    manager_.Update(next);
    theme_.SetAccent(next.accent);
    if (observer_ != nullptr) {
        observer_->OnAccentChanged(next.accent);
    }
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleAnimatedArtwork() {
    viewState_.ToggleAnimatedArtwork();
    core::UserSettings next = manager_.Get();
    next.animated_artwork_enabled = viewState_.animatedArtworkEnabled;
    manager_.Update(next);
    musicState_.animatedArtworkEnabled = next.animated_artwork_enabled;
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleUiStyle() {
    viewState_.CycleUiStyle();
    core::UserSettings next = manager_.Get();
    next.ui_style = viewState_.uiStyle;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnToast(std::string("UI Style: ") + core::ToString(next.ui_style), 0);
        observer_->OnUiStyleChanged(next.ui_style);
    }
}

void SettingsPresenter::OnCycleLogCaptureLevel() {
    viewState_.CycleLogCaptureLevel();
    core::UserSettings next = manager_.Get();
    next.log_capture_level = viewState_.logCaptureLevel;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnLogCaptureLevelChanged(next.log_capture_level);
    }
}

void SettingsPresenter::OnCycleHomeWallpaper() {
    viewState_.CycleHomeWallpaper();
    core::UserSettings next = manager_.Get();
    next.home_wallpaper = viewState_.homeWallpaper;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnHomeWallpaperChanged(next.home_wallpaper);
    }
}

void SettingsPresenter::OnToggleSurfaceStyle() {
    viewState_.ToggleSurfaceStyle();
    core::UserSettings next = manager_.Get();
    next.surface_style = viewState_.surfaceStyle;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnSurfaceStyleChanged(next.surface_style);
    }
}

void SettingsPresenter::OnToggleColorMode() {
    viewState_.ToggleColorMode();
    core::UserSettings next = manager_.Get();
    next.color_mode = viewState_.colorMode;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnColorModeChanged(next.color_mode);
    }
}

void SettingsPresenter::OnCycleStatusBarStyle() {
    viewState_.CycleStatusBarStyle();
    core::UserSettings next = manager_.Get();
    next.status_bar_style = viewState_.statusBarStyle;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnStatusOptionsChanged();
    }
}

void SettingsPresenter::OnCycleStatusBarTint() {
    viewState_.CycleStatusBarTint();
    core::UserSettings next = manager_.Get();
    next.status_bar_tint = viewState_.statusBarTint;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnStatusOptionsChanged();
    }
}

void SettingsPresenter::OnCycleNowPlayingLayout() {
    viewState_.CycleNowPlayingLayout();
    core::UserSettings next = manager_.Get();
    next.now_playing_layout = viewState_.nowPlayingLayout;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleExperimentalGaussianBlur() {
    viewState_.ToggleExperimentalGaussianBlur();
    core::UserSettings next = manager_.Get();
    next.experimental_gaussian_blur = viewState_.experimentalGaussianBlur;
    next.surface_style = viewState_.surfaceStyle;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnSurfaceStyleChanged(next.surface_style);
    }
}

void SettingsPresenter::OnToggleExperimentalListThumbnails() {
    viewState_.ToggleExperimentalListThumbnails();
    core::UserSettings next = manager_.Get();
    next.experimental_list_thumbnails = viewState_.experimentalListThumbnails;
    manager_.Update(next);
    musicState_.experimentalListThumbnails = next.experimental_list_thumbnails;
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleClock24h() {
    viewState_.ToggleClock24h();
    core::UserSettings next = manager_.Get();
    next.clock_24h = viewState_.clock24h;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnClockSettingsChanged();
    }
}

void SettingsPresenter::OnCycleClockTimezone() {
    viewState_.CycleClockTimezone();
    core::UserSettings next = manager_.Get();
    next.clock_timezone = viewState_.clockTimezone;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnClockSettingsChanged();
    }
}

void SettingsPresenter::OnStepClockManualOffset() {
    viewState_.StepClockManualOffset();
    core::UserSettings next = manager_.Get();
    next.clock_manual_offset_min = viewState_.clockManualOffsetMin;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnClockSettingsChanged();
    }
}

void SettingsPresenter::OnToggleLargeText() {
    viewState_.ToggleLargeText();
    core::UserSettings next = manager_.Get();
    next.large_text = viewState_.largeText;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleReduceMotion() {
    viewState_.ToggleReduceMotion();
    core::UserSettings next = manager_.Get();
    next.reduce_motion = viewState_.reduceMotion;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleScreenRotated() {
    viewState_.ToggleScreenRotated();
    core::UserSettings next = manager_.Get();
    next.screen_rotated = viewState_.screenRotated;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleShowStatusBatteryPct() {
    viewState_.ToggleShowStatusBatteryPct();
    core::UserSettings next = manager_.Get();
    next.show_status_battery_pct = viewState_.showStatusBatteryPct;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnStatusOptionsChanged();
    }
}

void SettingsPresenter::OnToggleShowStatusSd() {
    viewState_.ToggleShowStatusSd();
    core::UserSettings next = manager_.Get();
    next.show_status_sd = viewState_.showStatusSd;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnStatusOptionsChanged();
    }
}

void SettingsPresenter::OnToggleShowStatusVolume() {
    viewState_.ToggleShowStatusVolume();
    core::UserSettings next = manager_.Get();
    next.show_status_volume = viewState_.showStatusVolume;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnStatusOptionsChanged();
    }
}

void SettingsPresenter::OnCycleMaxVolumeCap() {
    viewState_.CycleMaxVolumeCap();
    core::UserSettings next = manager_.Get();
    next.max_volume_cap = viewState_.maxVolumeCap;
    next.volume = std::min(next.volume, next.max_volume_cap);
    manager_.Update(next);
    app_.SetVolume(next.volume);
    viewState_.volumePercent = next.volume;
    if (observer_ != nullptr) {
        observer_->OnVolumeApplied(next.volume);
    }
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleVolumeStep() {
    viewState_.CycleVolumeStep();
    core::UserSettings next = manager_.Get();
    next.volume_step = viewState_.volumeStep;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleEqPreset() {
    viewState_.CycleEqPreset();
    core::UserSettings next = manager_.Get();
    next.eq_preset = viewState_.eqPreset;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnStepAudioBalance() {
    viewState_.StepAudioBalance();
    core::UserSettings next = manager_.Get();
    next.audio_balance = viewState_.audioBalance;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleMonoAudio() {
    viewState_.ToggleMonoAudio();
    core::UserSettings next = manager_.Get();
    next.mono_audio = viewState_.monoAudio;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleKeyClickSound() {
    viewState_.CycleKeyClickSound();
    core::UserSettings next = manager_.Get();
    next.key_click_sound = viewState_.keyClickSound;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleBatterySaver() {
    viewState_.ToggleBatterySaver();
    core::UserSettings next = manager_.Get();
    next.battery_saver_enabled = viewState_.batterySaverEnabled;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleKeepAwakeCharging() {
    viewState_.ToggleKeepAwakeCharging();
    core::UserSettings next = manager_.Get();
    next.keep_awake_charging = viewState_.keepAwakeCharging;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleMusicSleepTimer() {
    viewState_.CycleMusicSleepTimer();
    core::UserSettings next = manager_.Get();
    next.music_sleep_timer_min = viewState_.musicSleepTimerMin;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleAutoPowerOff() {
    viewState_.CycleAutoPowerOff();
    core::UserSettings next = manager_.Get();
    next.auto_power_off_min = viewState_.autoPowerOffMin;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleLongPressMs() {
    viewState_.CycleLongPressMs();
    core::UserSettings next = manager_.Get();
    next.long_press_ms = viewState_.longPressMs;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnTogglePocketKeyLock() {
    viewState_.TogglePocketKeyLock();
    core::UserSettings next = manager_.Get();
    next.pocket_key_lock = viewState_.pocketKeyLock;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleStartupScreen() {
    viewState_.CycleStartupScreen();
    core::UserSettings next = manager_.Get();
    next.startup_screen = viewState_.startupScreen;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleLogAutoPrune() {
    viewState_.ToggleLogAutoPrune();
    core::UserSettings next = manager_.Get();
    next.log_auto_prune = viewState_.logAutoPrune;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleMusicPauseOnUnplug() {
    viewState_.ToggleMusicPauseOnUnplug();
    core::UserSettings next = manager_.Get();
    next.music_pause_on_unplug = viewState_.musicPauseOnUnplug;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleMusicCrossfade() {
    viewState_.CycleMusicCrossfade();
    core::UserSettings next = manager_.Get();
    next.music_crossfade_sec = viewState_.musicCrossfadeSec;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnResetSettings() {
    manager_.ResetToDefaults();
    ApplyLoadedSettings();
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnToast("Settings reset to defaults", 1);
    }
}

void SettingsPresenter::OnFactoryReset() {
    if (observer_ != nullptr) {
        observer_->OnFactoryReset();
    }
    manager_.ResetToDefaults();
    ApplyLoadedSettings();
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnToast("Factory reset complete", 1);
    }
}

void SettingsPresenter::OnCycleMusicSeekStep() {
    viewState_.CycleMusicSeekStep();
    core::UserSettings next = manager_.Get();
    next.music_seek_step_seconds = viewState_.musicSeekStepSeconds;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleMusicAutoPlayHeadphones() {
    viewState_.ToggleMusicAutoPlayHeadphones();
    core::UserSettings next = manager_.Get();
    next.music_autoplay_on_headphones = viewState_.musicAutoPlayHeadphones;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleWorkoutRestSeconds() {
    viewState_.CycleWorkoutRestSeconds();
    core::UserSettings next = manager_.Get();
    next.workout_rest_seconds = viewState_.workoutRestSeconds;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutRestAdjustStep() {
    viewState_.CycleWorkoutRestAdjustStep();
    core::UserSettings next = manager_.Get();
    next.workout_rest_adjust_step_sec = viewState_.workoutRestAdjustStepSec;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutUnit() {
    viewState_.ToggleWorkoutUnit();
    core::UserSettings next = manager_.Get();
    next.workout_unit_metric = viewState_.workoutUnitMetric;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutExportFormat() {
    viewState_.ToggleWorkoutExportFormat();
    core::UserSettings next = manager_.Get();
    next.workout_export_format = viewState_.workoutExportFormat;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutAutoStartRest() {
    viewState_.ToggleWorkoutAutoStartRest();
    core::UserSettings next = manager_.Get();
    next.workout_auto_start_rest = viewState_.workoutAutoStartRest;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutRestCues() {
    viewState_.ToggleWorkoutRestCues();
    core::UserSettings next = manager_.Get();
    next.workout_rest_cues_enabled = viewState_.workoutRestCuesEnabled;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutWeightStepKg() {
    viewState_.CycleWorkoutWeightStepKg();
    core::UserSettings next = manager_.Get();
    next.workout_weight_step_kg_x10 = viewState_.workoutWeightStepKgX10;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutWeightStepLb() {
    viewState_.CycleWorkoutWeightStepLb();
    core::UserSettings next = manager_.Get();
    next.workout_weight_step_lb_x10 = viewState_.workoutWeightStepLbX10;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

bool SettingsPresenter::RefreshLiveTelemetry() {
    const platform::StorageInfo internal = internalStorage_.GetInfo();
    const platform::StorageInfo sd = removableStorage_.GetInfo();

    viewState_.usingLiveStorage = true;
    viewState_.internalUsedKb = static_cast<uint32_t>(internal.used_bytes / 1024ULL);
    viewState_.internalTotalKb = static_cast<uint32_t>(std::max<uint64_t>(1, internal.total_bytes / 1024ULL));
    viewState_.sdUsedKb = static_cast<uint32_t>(sd.used_bytes / 1024ULL);
    viewState_.sdTotalKb = static_cast<uint32_t>(std::max<uint64_t>(1, sd.total_bytes / 1024ULL));
    viewState_.sdStatusText = FormatSdStatus(sd);
    viewState_.internalUsageText = FormatBytesPair(internal.used_bytes, internal.total_bytes);
    viewState_.sdUsageText =
        sd.available ? FormatBytesPair(sd.used_bytes, sd.total_bytes) : "Not inserted";
    viewState_.settingsLoadStatus = core::ToString(manager_.LastLoadStatus());

    if (systemStats_ != nullptr) {
        const platform::SystemStats sys = systemStats_->Sample();
        viewState_.hasLiveHardwareStats = sys.hasLiveHardwareStats;
        if (sys.hasLiveHardwareStats) {
            viewState_.internalRamText =
                FormatBytesPair(sys.internalRamUsedBytes, sys.internalRamTotalBytes);
            viewState_.psramText = FormatBytesPair(sys.psramUsedBytes, sys.psramTotalBytes);
            char audioBuf[64]{};
            std::snprintf(audioBuf, sizeof(audioBuf), "%u underruns | %.1f ms max",
                          static_cast<unsigned>(sys.audioUnderruns),
                          static_cast<double>(sys.audioPumpMaxUs) / 1000.0);
            viewState_.audioHealthText = audioBuf;
            char stackBuf[64]{};
            std::snprintf(stackBuf, sizeof(stackBuf), "UI %uK | Aud %uK | IO %uK",
                          static_cast<unsigned>(sys.uiTaskStackFreeBytes / 1024U),
                          static_cast<unsigned>(sys.audioTaskStackFreeBytes / 1024U),
                          static_cast<unsigned>(sys.ioTaskStackFreeBytes / 1024U));
            viewState_.taskStacksText = stackBuf;
            viewState_.resetReasonText =
                (sys.resetReason != nullptr && sys.resetReason[0] != '\0') ? sys.resetReason
                                                                           : "Unknown";
        } else {
            viewState_.internalRamText = "512 KB (ESP32 target)";
            viewState_.psramText = "8 MB (ESP32 target)";
            viewState_.audioHealthText.clear();
            viewState_.taskStacksText.clear();
            viewState_.resetReasonText.clear();
        }
        if (sys.hasProcessStats) {
            char procBuf[32]{};
            std::snprintf(procBuf, sizeof(procBuf), "%.1f MB",
                          static_cast<double>(sys.processRamUsedBytes) / (1024.0 * 1024.0));
            viewState_.processRamText = procBuf;
            viewState_.hostRamText =
                FormatBytesPair(sys.systemRamUsedBytes, sys.systemRamTotalBytes);
            viewState_.processCpuText = std::to_string(sys.cpuUsagePercent) + "%";
        }
        viewState_.gpuUsageText =
            sys.hasGpu ? (std::to_string(sys.gpuUsagePercent) + "%") : "N/A (No GPU)";
    }

    const std::string key = viewState_.internalUsageText + "|" + viewState_.sdUsageText + "|" +
                            viewState_.sdStatusText + "|" + viewState_.settingsLoadStatus + "|" +
                            viewState_.internalRamText + "|" + viewState_.psramText + "|" +
                            viewState_.processRamText + "|" + viewState_.hostRamText + "|" +
                            viewState_.processCpuText + "|" + viewState_.gpuUsageText + "|" +
                            viewState_.audioHealthText + "|" + viewState_.taskStacksText + "|" +
                            viewState_.resetReasonText + "|" + viewState_.saveToast;
    if (key == lastSnapshotKey_) {
        return false;
    }
    lastSnapshotKey_ = key;
    return true;
}

void SettingsPresenter::PersistAndRecordToast() {
    const platform::StorageError err = manager_.Save();
    if (err == platform::StorageError::Ok) {
        viewState_.saveToast.clear();
        return;
    }
    viewState_.saveToast = std::string("Save failed: ") + platform::ToString(err);
    if (observer_ != nullptr) {
        observer_->OnSaveError(viewState_.saveToast);
    } else {
        std::printf("[Settings] %s\n", viewState_.saveToast.c_str());
        std::fflush(stdout);
    }
}

std::string SettingsPresenter::FormatBytesPair(uint64_t used, uint64_t total) {
    char buf[64]{};
    constexpr uint64_t kMb = 1024ULL * 1024ULL;
    constexpr uint64_t kGb = 1024ULL * 1024ULL * 1024ULL;
    if (total >= kGb) {
        const double usedGb = static_cast<double>(used) / static_cast<double>(kGb);
        const double totalGb = static_cast<double>(total) / static_cast<double>(kGb);
        std::snprintf(buf, sizeof(buf), "%.1f / %.0f GB", usedGb, totalGb);
        return buf;
    }
    const double usedMb = static_cast<double>(used) / static_cast<double>(kMb);
    const double totalMb = static_cast<double>(total) / static_cast<double>(kMb);
    std::snprintf(buf, sizeof(buf), "%.2f / %.0f MB", usedMb, totalMb);
    return buf;
}

const char* SettingsPresenter::FormatSdStatus(const platform::StorageInfo& info) {
    if (!info.available) {
        return "Removed";
    }
    if (info.read_only && info.simulated_full) {
        return "Read-Only / Full";
    }
    if (info.read_only) {
        return "Read-Only";
    }
    if (info.simulated_full) {
        return "Full";
    }
    return "Inserted";
}

}  // namespace player::presentation
