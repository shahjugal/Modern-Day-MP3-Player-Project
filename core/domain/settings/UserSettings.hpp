#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "domain/settings/UserSettingsTypes.hpp"

namespace player::core {

struct UserSettings {
    static constexpr uint8_t kMinBrightness = 10;
    static constexpr uint8_t kMaxBrightness = 100;
    static constexpr uint8_t kMinVolume = 0;
    static constexpr uint8_t kMaxVolume = 100;
    static constexpr uint16_t kDefaultSleepTimeoutSeconds = 60;
    static constexpr std::array<uint16_t, 5> kValidSleepTimeouts{0, 30, 60, 120, 300};
    static constexpr std::array<uint8_t, 4> kValidSeekSteps{5, 10, 15, 30};
    static constexpr std::array<uint16_t, 4> kValidRestSeconds{30, 60, 90, 120};
    static constexpr std::array<uint16_t, 3> kValidRestAdjustSteps{5, 10, 15};
    static constexpr std::array<uint16_t, 4> kValidWeightStepKgX10{5, 10, 25, 50};
    static constexpr std::array<uint16_t, 3> kValidWeightStepLbX10{10, 25, 50};
    static constexpr std::array<uint8_t, 3> kValidVolumeCaps{70, 85, 100};
    static constexpr std::array<uint8_t, 3> kValidVolumeSteps{2, 5, 10};
    static constexpr std::array<uint16_t, 3> kValidLongPressMs{400, 600, 1000};
    static constexpr std::array<uint8_t, 5> kValidMusicSleepMin{0, 15, 30, 45, 60};
    static constexpr std::array<uint8_t, 4> kValidAutoOffMin{0, 15, 30, 60};
    static constexpr std::array<uint8_t, 3> kValidCrossfadeSec{0, 1, 2};

    uint8_t brightness = 80;
    uint8_t volume = 65;
    uint16_t sleep_timeout_seconds = kDefaultSleepTimeoutSeconds;
    AccentColor accent = AccentColor::Orange;
    bool animated_artwork_enabled = true;
    UiStyle ui_style = UiStyle::Classic;
    LogCaptureLevel log_capture_level = LogCaptureLevel::Info;
    HomeWallpaper home_wallpaper = HomeWallpaper::None;
    SurfaceStyle surface_style = SurfaceStyle::Solid;
    ColorMode color_mode = ColorMode::Dark;
    StatusBarStyle status_bar_style = StatusBarStyle::Solid;
    StatusBarTint status_bar_tint = StatusBarTint::Blue;
    NowPlayingLayout now_playing_layout = NowPlayingLayout::BottomDock;
    bool experimental_gaussian_blur = false;
    bool experimental_list_thumbnails = false;
    bool clock_24h = true;
    ClockTimezone clock_timezone = ClockTimezone::Local;
    int16_t clock_manual_offset_min = 0;

    // Display & Usability
    bool large_text = false;
    bool reduce_motion = false;
    bool screen_rotated = false;
    bool show_status_battery_pct = true;
    bool show_status_sd = true;
    bool show_status_volume = true;

    // Audio & Controls
    uint8_t max_volume_cap = 100;
    uint8_t volume_step = 5;
    EqPreset eq_preset = EqPreset::Flat;
    int8_t audio_balance = 0;  // -100..+100 (L..R)
    bool mono_audio = false;
    KeyClickSound key_click_sound = KeyClickSound::Off;

    // Power & Bedtime
    bool battery_saver_enabled = false;
    bool keep_awake_charging = false;
    uint8_t music_sleep_timer_min = 0;
    uint8_t auto_power_off_min = 0;
    uint16_t long_press_ms = 600;
    bool pocket_key_lock = false;

    // System & Maintenance
    StartupScreen startup_screen = StartupScreen::Home;
    bool log_auto_prune = true;

    // Per-app preferences (shown under Settings -> Music / Workout).
    uint8_t music_seek_step_seconds = 5;
    bool music_autoplay_on_headphones = false;
    bool music_pause_on_unplug = true;
    uint8_t music_crossfade_sec = 0;
    uint16_t workout_rest_seconds = 60;
    uint16_t workout_rest_adjust_step_sec = 5;
    bool workout_unit_metric = true;  // true = kg, false = lbs
    WorkoutExportFormat workout_export_format = WorkoutExportFormat::Json;
    bool workout_auto_start_rest = true;
    bool workout_rest_cues_enabled = true;
    uint16_t workout_weight_step_kg_x10 = 25;  // 2.5 kg
    uint16_t workout_weight_step_lb_x10 = 50;  // 5 lb

    // Modern Home slot assignments (shared across layouts; "none" = empty placeholder).
    static constexpr const char* kEmptyHomeSlotId = "none";
    static constexpr std::size_t kMaxHomeSlotIdLen = 48U;
    std::string home_slot_pill_wide_0 = "music.now_playing";
    std::string home_slot_widget_large_0 = "music.now_playing";
    std::string home_slot_widget_medium_0 = "workout.summary";  // Backend-reserved (not shown yet).
    std::string home_slot_pill_small_0 = "workout.status";
    std::string home_slot_pill_small_1 = "system.storage";

    static bool IsValidHomeSlotId(const std::string& id) {
        if (id.empty() || id.size() > kMaxHomeSlotIdLen) {
            return false;
        }
        for (char c : id) {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                            c == '_' || c == '-';
            if (!ok) {
                return false;
            }
        }
        return true;
    }

    static bool IsValidSleepTimeout(uint16_t seconds) {
        return std::find(kValidSleepTimeouts.begin(), kValidSleepTimeouts.end(), seconds) !=
               kValidSleepTimeouts.end();
    }

    static bool IsValidSeekStep(uint8_t seconds) {
        return std::find(kValidSeekSteps.begin(), kValidSeekSteps.end(), seconds) !=
               kValidSeekSteps.end();
    }

    static bool IsValidRestSeconds(uint16_t seconds) {
        return std::find(kValidRestSeconds.begin(), kValidRestSeconds.end(), seconds) !=
               kValidRestSeconds.end();
    }

    void Clamp() {
        brightness = std::clamp(brightness, kMinBrightness, kMaxBrightness);
        volume = std::clamp(volume, kMinVolume, kMaxVolume);
        if (!IsValidSleepTimeout(sleep_timeout_seconds)) {
            sleep_timeout_seconds = kDefaultSleepTimeoutSeconds;
        }
        if (!IsValidSeekStep(music_seek_step_seconds)) {
            music_seek_step_seconds = 5;
        }
        if (!IsValidRestSeconds(workout_rest_seconds)) {
            workout_rest_seconds = 60;
        }
        if (std::find(kValidRestAdjustSteps.begin(), kValidRestAdjustSteps.end(),
                      workout_rest_adjust_step_sec) == kValidRestAdjustSteps.end()) {
            workout_rest_adjust_step_sec = 5;
        }
        if (std::find(kValidWeightStepKgX10.begin(), kValidWeightStepKgX10.end(),
                      workout_weight_step_kg_x10) == kValidWeightStepKgX10.end()) {
            workout_weight_step_kg_x10 = 25;
        }
        if (std::find(kValidWeightStepLbX10.begin(), kValidWeightStepLbX10.end(),
                      workout_weight_step_lb_x10) == kValidWeightStepLbX10.end()) {
            workout_weight_step_lb_x10 = 50;
        }
        if (!experimental_gaussian_blur && surface_style == SurfaceStyle::Gaussian) {
            surface_style = SurfaceStyle::Glass;
        }
        clock_manual_offset_min = std::clamp<int16_t>(clock_manual_offset_min, -720, 720);
        if (std::find(kValidVolumeCaps.begin(), kValidVolumeCaps.end(), max_volume_cap) ==
            kValidVolumeCaps.end()) {
            max_volume_cap = 100;
        }
        if (std::find(kValidVolumeSteps.begin(), kValidVolumeSteps.end(), volume_step) ==
            kValidVolumeSteps.end()) {
            volume_step = 5;
        }
        audio_balance = std::clamp<int8_t>(audio_balance, -100, 100);
        if (std::find(kValidLongPressMs.begin(), kValidLongPressMs.end(), long_press_ms) ==
            kValidLongPressMs.end()) {
            long_press_ms = 600;
        }
        if (std::find(kValidMusicSleepMin.begin(), kValidMusicSleepMin.end(),
                      music_sleep_timer_min) == kValidMusicSleepMin.end()) {
            music_sleep_timer_min = 0;
        }
        if (std::find(kValidAutoOffMin.begin(), kValidAutoOffMin.end(), auto_power_off_min) ==
            kValidAutoOffMin.end()) {
            auto_power_off_min = 0;
        }
        if (std::find(kValidCrossfadeSec.begin(), kValidCrossfadeSec.end(), music_crossfade_sec) ==
            kValidCrossfadeSec.end()) {
            music_crossfade_sec = 0;
        }
        volume = std::min(volume, max_volume_cap);
        if (!IsValidHomeSlotId(home_slot_pill_wide_0)) {
            home_slot_pill_wide_0 = "music.now_playing";
        }
        if (!IsValidHomeSlotId(home_slot_widget_large_0)) {
            home_slot_widget_large_0 = "music.now_playing";
        }
        if (!IsValidHomeSlotId(home_slot_widget_medium_0)) {
            home_slot_widget_medium_0 = "workout.summary";
        }
        if (!IsValidHomeSlotId(home_slot_pill_small_0)) {
            home_slot_pill_small_0 = "workout.status";
        }
        if (!IsValidHomeSlotId(home_slot_pill_small_1)) {
            home_slot_pill_small_1 = "system.storage";
        }
    }

    bool operator==(const UserSettings& other) const {
        return brightness == other.brightness && volume == other.volume &&
               sleep_timeout_seconds == other.sleep_timeout_seconds && accent == other.accent &&
               animated_artwork_enabled == other.animated_artwork_enabled &&
               ui_style == other.ui_style &&
               log_capture_level == other.log_capture_level &&
               home_wallpaper == other.home_wallpaper &&
               surface_style == other.surface_style &&
               color_mode == other.color_mode &&
               status_bar_style == other.status_bar_style &&
               status_bar_tint == other.status_bar_tint &&
               now_playing_layout == other.now_playing_layout &&
               experimental_gaussian_blur == other.experimental_gaussian_blur &&
               experimental_list_thumbnails == other.experimental_list_thumbnails &&
               clock_24h == other.clock_24h &&
               clock_timezone == other.clock_timezone &&
               clock_manual_offset_min == other.clock_manual_offset_min &&
               large_text == other.large_text &&
               reduce_motion == other.reduce_motion &&
               screen_rotated == other.screen_rotated &&
               show_status_battery_pct == other.show_status_battery_pct &&
               show_status_sd == other.show_status_sd &&
               show_status_volume == other.show_status_volume &&
               max_volume_cap == other.max_volume_cap &&
               volume_step == other.volume_step &&
               eq_preset == other.eq_preset &&
               audio_balance == other.audio_balance &&
               mono_audio == other.mono_audio &&
               key_click_sound == other.key_click_sound &&
               battery_saver_enabled == other.battery_saver_enabled &&
               keep_awake_charging == other.keep_awake_charging &&
               music_sleep_timer_min == other.music_sleep_timer_min &&
               auto_power_off_min == other.auto_power_off_min &&
               long_press_ms == other.long_press_ms &&
               pocket_key_lock == other.pocket_key_lock &&
               startup_screen == other.startup_screen &&
               log_auto_prune == other.log_auto_prune &&
               music_seek_step_seconds == other.music_seek_step_seconds &&
               music_autoplay_on_headphones == other.music_autoplay_on_headphones &&
               music_pause_on_unplug == other.music_pause_on_unplug &&
               music_crossfade_sec == other.music_crossfade_sec &&
               workout_rest_seconds == other.workout_rest_seconds &&
               workout_rest_adjust_step_sec == other.workout_rest_adjust_step_sec &&
               workout_unit_metric == other.workout_unit_metric &&
               workout_export_format == other.workout_export_format &&
               workout_auto_start_rest == other.workout_auto_start_rest &&
               workout_rest_cues_enabled == other.workout_rest_cues_enabled &&
               workout_weight_step_kg_x10 == other.workout_weight_step_kg_x10 &&
               workout_weight_step_lb_x10 == other.workout_weight_step_lb_x10 &&
               home_slot_pill_wide_0 == other.home_slot_pill_wide_0 &&
               home_slot_widget_large_0 == other.home_slot_widget_large_0 &&
               home_slot_widget_medium_0 == other.home_slot_widget_medium_0 &&
               home_slot_pill_small_0 == other.home_slot_pill_small_0 &&
               home_slot_pill_small_1 == other.home_slot_pill_small_1;
    }

    bool operator!=(const UserSettings& other) const { return !(*this == other); }
};

}  // namespace player::core
