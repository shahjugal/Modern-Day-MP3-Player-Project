#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "domain/logging/LogTypes.hpp"

namespace player::core {

enum class AccentColor {
    Orange,
    Cyan,
    Mint,
    Rose,
    Violet,
};

enum class UiStyle {
    Classic,
    Modern,
};

enum class HomeWallpaper {
    None,
    Aurora,
    Ember,
    Midnight,
    Alpine,
    Prism,
    CustomSd,
};

enum class SurfaceStyle {
    Solid,
    Glass,
    Gaussian,
};

enum class NowPlayingLayout {
    FloatingCapsule,
    BottomDock,
    Waveform,
    VinylSplit,
};

enum class ClockTimezone {
    Local,
    Utc,
    Ist,
    Gmt,
    Cet,
    Est,
    Cst,
    Mst,
    Pst,
    Jst,
    Aest,
};

enum class ColorMode {
    Dark,
    Light,
};

enum class StatusBarStyle {
    Solid,
    Glass,
    Transparent,
    Tinted,
};

enum class StatusBarTint {
    Blue,
    Accent,
    Neutral,
};

enum class WorkoutExportFormat {
    Json,
    Csv,
};

enum class EqPreset {
    Flat,
    BassBoost,
    Vocal,
    Rock,
    Jazz,
};

enum class KeyClickSound {
    Off,
    Subtle,
    Loud,
};

enum class StartupScreen {
    Home,
    NowPlaying,
    Last,
};

inline const char* ToString(AccentColor accent) {
    switch (accent) {
        case AccentColor::Orange:
            return "Orange";
        case AccentColor::Cyan:
            return "Cyan";
        case AccentColor::Mint:
            return "Mint";
        case AccentColor::Rose:
            return "Rose";
        case AccentColor::Violet:
            return "Violet";
    }
    return "Orange";
}

inline bool ParseAccentColor(const std::string& raw, AccentColor& out) {
    if (raw == "Orange" || raw == "orange") {
        out = AccentColor::Orange;
        return true;
    }
    if (raw == "Cyan" || raw == "cyan" || raw == "Blue" || raw == "blue") {
        out = AccentColor::Cyan;
        return true;
    }
    if (raw == "Mint" || raw == "mint" || raw == "Green" || raw == "green") {
        out = AccentColor::Mint;
        return true;
    }
    if (raw == "Rose" || raw == "rose") {
        out = AccentColor::Rose;
        return true;
    }
    if (raw == "Violet" || raw == "violet" || raw == "Purple" || raw == "purple") {
        out = AccentColor::Violet;
        return true;
    }
    return false;
}

inline const char* ToString(UiStyle style) {
    return (style == UiStyle::Modern) ? "Modern" : "Classic";
}

inline bool ParseUiStyle(const std::string& raw, UiStyle& out) {
    if (raw == "Classic" || raw == "classic") {
        out = UiStyle::Classic;
        return true;
    }
    if (raw == "Modern" || raw == "modern") {
        out = UiStyle::Modern;
        return true;
    }
    return false;
}

inline const char* ToString(StatusBarStyle style) {
    switch (style) {
        case StatusBarStyle::Solid:
            return "Solid";
        case StatusBarStyle::Glass:
            return "Glass";
        case StatusBarStyle::Transparent:
            return "Transparent";
        case StatusBarStyle::Tinted:
            return "Tinted";
    }
    return "Solid";
}

inline bool ParseStatusBarStyle(const std::string& raw, StatusBarStyle& out) {
    if (raw == "Solid" || raw == "solid") {
        out = StatusBarStyle::Solid;
        return true;
    }
    if (raw == "Glass" || raw == "glass") {
        out = StatusBarStyle::Glass;
        return true;
    }
    if (raw == "Transparent" || raw == "transparent") {
        out = StatusBarStyle::Transparent;
        return true;
    }
    if (raw == "Tinted" || raw == "tinted") {
        out = StatusBarStyle::Tinted;
        return true;
    }
    return false;
}

inline const char* ToString(StatusBarTint tint) {
    switch (tint) {
        case StatusBarTint::Blue:
            return "Blue";
        case StatusBarTint::Accent:
            return "Accent";
        case StatusBarTint::Neutral:
            return "Neutral";
    }
    return "Blue";
}

inline bool ParseStatusBarTint(const std::string& raw, StatusBarTint& out) {
    if (raw == "Blue" || raw == "blue") {
        out = StatusBarTint::Blue;
        return true;
    }
    if (raw == "Accent" || raw == "accent") {
        out = StatusBarTint::Accent;
        return true;
    }
    if (raw == "Neutral" || raw == "neutral") {
        out = StatusBarTint::Neutral;
        return true;
    }
    return false;
}

inline const char* ToString(HomeWallpaper wp) {
    switch (wp) {
        case HomeWallpaper::None:
            return "None";
        case HomeWallpaper::Aurora:
            return "Aurora";
        case HomeWallpaper::Ember:
            return "Ember";
        case HomeWallpaper::Midnight:
            return "Midnight";
        case HomeWallpaper::Alpine:
            return "Alpine";
        case HomeWallpaper::Prism:
            return "Prism";
        case HomeWallpaper::CustomSd:
            return "CustomSd";
    }
    return "None";
}

inline const char* HomeWallpaperLabel(HomeWallpaper wp) {
    switch (wp) {
        case HomeWallpaper::None:
            return "None";
        case HomeWallpaper::Aurora:
            return "Aurora";
        case HomeWallpaper::Ember:
            return "Ember";
        case HomeWallpaper::Midnight:
            return "Midnight";
        case HomeWallpaper::Alpine:
            return "Alpine (Sharp)";
        case HomeWallpaper::Prism:
            return "Prism (Sharp)";
        case HomeWallpaper::CustomSd:
            return "SD Custom";
    }
    return "None";
}

inline bool ParseHomeWallpaper(const std::string& raw, HomeWallpaper& out) {
    if (raw == "None" || raw == "none") {
        out = HomeWallpaper::None;
        return true;
    }
    if (raw == "Aurora" || raw == "aurora") {
        out = HomeWallpaper::Aurora;
        return true;
    }
    if (raw == "Ember" || raw == "ember") {
        out = HomeWallpaper::Ember;
        return true;
    }
    if (raw == "Midnight" || raw == "midnight") {
        out = HomeWallpaper::Midnight;
        return true;
    }
    if (raw == "Alpine" || raw == "alpine") {
        out = HomeWallpaper::Alpine;
        return true;
    }
    if (raw == "Prism" || raw == "prism") {
        out = HomeWallpaper::Prism;
        return true;
    }
    if (raw == "CustomSd" || raw == "customsd" || raw == "SD") {
        out = HomeWallpaper::CustomSd;
        return true;
    }
    return false;
}

inline const char* ToString(SurfaceStyle style) {
    switch (style) {
        case SurfaceStyle::Solid:
            return "Solid";
        case SurfaceStyle::Glass:
            return "Glass";
        case SurfaceStyle::Gaussian:
            return "Gaussian";
    }
    return "Solid";
}

inline bool ParseSurfaceStyle(const std::string& raw, SurfaceStyle& out) {
    if (raw == "Solid" || raw == "solid") {
        out = SurfaceStyle::Solid;
        return true;
    }
    if (raw == "Glass" || raw == "glass") {
        out = SurfaceStyle::Glass;
        return true;
    }
    if (raw == "Gaussian" || raw == "gaussian") {
        out = SurfaceStyle::Gaussian;
        return true;
    }
    return false;
}

inline const char* ToString(NowPlayingLayout layout) {
    switch (layout) {
        case NowPlayingLayout::FloatingCapsule:
            return "FloatingCapsule";
        case NowPlayingLayout::BottomDock:
            return "BottomDock";
        case NowPlayingLayout::Waveform:
            return "Waveform";
        case NowPlayingLayout::VinylSplit:
            return "VinylSplit";
    }
    return "BottomDock";
}

inline const char* NowPlayingLayoutLabel(NowPlayingLayout layout) {
    switch (layout) {
        case NowPlayingLayout::FloatingCapsule:
            return "Floating Capsule";
        case NowPlayingLayout::BottomDock:
            return "Bottom Dock";
        case NowPlayingLayout::Waveform:
            return "Waveform";
        case NowPlayingLayout::VinylSplit:
            return "Vinyl Split";
    }
    return "Bottom Dock";
}

inline bool ParseNowPlayingLayout(const std::string& raw, NowPlayingLayout& out) {
    if (raw == "FloatingCapsule" || raw == "floatingcapsule") {
        out = NowPlayingLayout::FloatingCapsule;
        return true;
    }
    if (raw == "BottomDock" || raw == "bottomdock") {
        out = NowPlayingLayout::BottomDock;
        return true;
    }
    if (raw == "Waveform" || raw == "waveform") {
        out = NowPlayingLayout::Waveform;
        return true;
    }
    if (raw == "VinylSplit" || raw == "vinylsplit") {
        out = NowPlayingLayout::VinylSplit;
        return true;
    }
    return false;
}

inline const char* ToString(ClockTimezone tz) {
    switch (tz) {
        case ClockTimezone::Local:
            return "Local";
        case ClockTimezone::Utc:
            return "UTC";
        case ClockTimezone::Ist:
            return "IST";
        case ClockTimezone::Gmt:
            return "GMT";
        case ClockTimezone::Cet:
            return "CET";
        case ClockTimezone::Est:
            return "EST";
        case ClockTimezone::Cst:
            return "CST";
        case ClockTimezone::Mst:
            return "MST";
        case ClockTimezone::Pst:
            return "PST";
        case ClockTimezone::Jst:
            return "JST";
        case ClockTimezone::Aest:
            return "AEST";
    }
    return "Local";
}

inline const char* ClockTimezoneLabel(ClockTimezone tz) {
    switch (tz) {
        case ClockTimezone::Local:
            return "Local";
        case ClockTimezone::Utc:
            return "UTC (+0:00)";
        case ClockTimezone::Ist:
            return "IST (+5:30)";
        case ClockTimezone::Gmt:
            return "GMT (+0:00)";
        case ClockTimezone::Cet:
            return "CET (+1:00)";
        case ClockTimezone::Est:
            return "EST (-5:00)";
        case ClockTimezone::Cst:
            return "CST (-6:00)";
        case ClockTimezone::Mst:
            return "MST (-7:00)";
        case ClockTimezone::Pst:
            return "PST (-8:00)";
        case ClockTimezone::Jst:
            return "JST (+9:00)";
        case ClockTimezone::Aest:
            return "AEST (+10:00)";
    }
    return "Local";
}

inline int16_t ClockTimezoneOffsetMinutes(ClockTimezone tz) {
    switch (tz) {
        case ClockTimezone::Local:
        case ClockTimezone::Utc:
        case ClockTimezone::Gmt:
            return 0;
        case ClockTimezone::Cet:
            return 60;
        case ClockTimezone::Ist:
            return 330;
        case ClockTimezone::Est:
            return -300;
        case ClockTimezone::Cst:
            return -360;
        case ClockTimezone::Mst:
            return -420;
        case ClockTimezone::Pst:
            return -480;
        case ClockTimezone::Jst:
            return 540;
        case ClockTimezone::Aest:
            return 600;
    }
    return 0;
}

inline bool ParseClockTimezone(const std::string& raw, ClockTimezone& out) {
    if (raw == "Local" || raw == "local") {
        out = ClockTimezone::Local;
        return true;
    }
    if (raw == "UTC" || raw == "utc") {
        out = ClockTimezone::Utc;
        return true;
    }
    if (raw == "IST" || raw == "ist") {
        out = ClockTimezone::Ist;
        return true;
    }
    if (raw == "GMT" || raw == "gmt") {
        out = ClockTimezone::Gmt;
        return true;
    }
    if (raw == "CET" || raw == "cet") {
        out = ClockTimezone::Cet;
        return true;
    }
    if (raw == "EST" || raw == "est") {
        out = ClockTimezone::Est;
        return true;
    }
    if (raw == "CST" || raw == "cst") {
        out = ClockTimezone::Cst;
        return true;
    }
    if (raw == "MST" || raw == "mst") {
        out = ClockTimezone::Mst;
        return true;
    }
    if (raw == "PST" || raw == "pst") {
        out = ClockTimezone::Pst;
        return true;
    }
    if (raw == "JST" || raw == "jst") {
        out = ClockTimezone::Jst;
        return true;
    }
    if (raw == "AEST" || raw == "aest") {
        out = ClockTimezone::Aest;
        return true;
    }
    return false;
}

inline std::string FormatClockFromHm(uint8_t hour24, uint8_t minute, bool use24h) {
    const uint8_t h = static_cast<uint8_t>(hour24 % 24U);
    const uint8_t m = static_cast<uint8_t>(minute % 60U);
    char buf[16]{};
    if (use24h) {
        std::snprintf(buf, sizeof(buf), "%02u:%02u", static_cast<unsigned>(h),
                      static_cast<unsigned>(m));
        return buf;
    }
    const bool pm = (h >= 12U);
    uint8_t h12 = static_cast<uint8_t>(h % 12U);
    if (h12 == 0U) {
        h12 = 12U;
    }
    std::snprintf(buf, sizeof(buf), "%u:%02u %s", static_cast<unsigned>(h12),
                  static_cast<unsigned>(m), pm ? "PM" : "AM");
    return buf;
}

inline const char* ToString(ColorMode mode) {
    return (mode == ColorMode::Light) ? "Light" : "Dark";
}

inline bool ParseColorMode(const std::string& raw, ColorMode& out) {
    if (raw == "Dark" || raw == "dark") {
        out = ColorMode::Dark;
        return true;
    }
    if (raw == "Light" || raw == "light") {
        out = ColorMode::Light;
        return true;
    }
    return false;
}

inline const char* ToString(WorkoutExportFormat fmt) {
    return (fmt == WorkoutExportFormat::Csv) ? "CSV" : "JSON";
}

inline bool ParseWorkoutExportFormat(const std::string& raw, WorkoutExportFormat& out) {
    if (raw == "JSON" || raw == "json") {
        out = WorkoutExportFormat::Json;
        return true;
    }
    if (raw == "CSV" || raw == "csv") {
        out = WorkoutExportFormat::Csv;
        return true;
    }
    return false;
}

inline const char* ToString(EqPreset preset) {
    switch (preset) {
        case EqPreset::Flat:
            return "Flat";
        case EqPreset::BassBoost:
            return "Bass";
        case EqPreset::Vocal:
            return "Vocal";
        case EqPreset::Rock:
            return "Rock";
        case EqPreset::Jazz:
            return "Jazz";
    }
    return "Flat";
}

inline bool ParseEqPreset(const std::string& raw, EqPreset& out) {
    if (raw == "Flat" || raw == "flat") {
        out = EqPreset::Flat;
        return true;
    }
    if (raw == "Bass" || raw == "bass" || raw == "BassBoost") {
        out = EqPreset::BassBoost;
        return true;
    }
    if (raw == "Vocal" || raw == "vocal") {
        out = EqPreset::Vocal;
        return true;
    }
    if (raw == "Rock" || raw == "rock") {
        out = EqPreset::Rock;
        return true;
    }
    if (raw == "Jazz" || raw == "jazz") {
        out = EqPreset::Jazz;
        return true;
    }
    return false;
}

inline const char* ToString(KeyClickSound sound) {
    switch (sound) {
        case KeyClickSound::Off:
            return "Off";
        case KeyClickSound::Subtle:
            return "Subtle";
        case KeyClickSound::Loud:
            return "Loud";
    }
    return "Off";
}

inline bool ParseKeyClickSound(const std::string& raw, KeyClickSound& out) {
    if (raw == "Off" || raw == "off") {
        out = KeyClickSound::Off;
        return true;
    }
    if (raw == "Subtle" || raw == "subtle") {
        out = KeyClickSound::Subtle;
        return true;
    }
    if (raw == "Loud" || raw == "loud") {
        out = KeyClickSound::Loud;
        return true;
    }
    return false;
}

inline const char* ToString(StartupScreen screen) {
    switch (screen) {
        case StartupScreen::Home:
            return "Home";
        case StartupScreen::NowPlaying:
            return "NowPlaying";
        case StartupScreen::Last:
            return "Last";
    }
    return "Home";
}

inline const char* StartupScreenLabel(StartupScreen screen) {
    switch (screen) {
        case StartupScreen::Home:
            return "Home";
        case StartupScreen::NowPlaying:
            return "Now Playing";
        case StartupScreen::Last:
            return "Last Used";
    }
    return "Home";
}

inline bool ParseStartupScreen(const std::string& raw, StartupScreen& out) {
    if (raw == "Home" || raw == "home") {
        out = StartupScreen::Home;
        return true;
    }
    if (raw == "NowPlaying" || raw == "nowplaying") {
        out = StartupScreen::NowPlaying;
        return true;
    }
    if (raw == "Last" || raw == "last") {
        out = StartupScreen::Last;
        return true;
    }
    return false;
}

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
