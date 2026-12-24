#include "application/settings/SettingsManager.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <sstream>
#include <vector>

namespace player::core {

namespace {

struct ParseContext {
    bool saw_schema_version = false;
    bool saw_any_setting = false;
    bool schema_supported = false;
};

bool IsValidTextByte(uint8_t byte) {
    if (byte == '\n' || byte == '\r' || byte == '\t') {
        return true;
    }
    return byte >= 0x20U && byte <= 0x7EU;
}

bool ValidateTextBuffer(const std::vector<uint8_t>& bytes) {
    if (bytes.empty()) {
        return false;
    }
    for (uint8_t b : bytes) {
        if (!IsValidTextByte(b)) {
            return false;
        }
    }
    return true;
}

std::string TrimAscii(const std::string& raw) {
    std::size_t start = 0;
    while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start])) != 0) {
        ++start;
    }
    std::size_t end = raw.size();
    while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1])) != 0) {
        --end;
    }
    return raw.substr(start, end - start);
}

// Parses a signed integer strictly without throwing exceptions.
// Saturates magnitude beyond int32 range so out-of-range numeric settings clamp cleanly.
bool ParseIntStrict(const std::string& raw, int& out_value) {
    if (raw.empty()) {
        return false;
    }
    std::size_t i = 0;
    bool negative = false;
    if (raw[0] == '-' || raw[0] == '+') {
        negative = (raw[0] == '-');
        i = 1;
    }
    if (i >= raw.size()) {
        return false;
    }

    int64_t acc = 0;
    for (; i < raw.size(); ++i) {
        const char ch = raw[i];
        if (ch < '0' || ch > '9') {
            return false;
        }
        acc = std::min<int64_t>(acc * 10 + (ch - '0'), 1000000);
    }
    out_value = static_cast<int>(negative ? -acc : acc);
    return true;
}

bool ParseBoolStrict(const std::string& raw, bool& out_value) {
    if (raw == "true" || raw == "1") {
        out_value = true;
        return true;
    }
    if (raw == "false" || raw == "0") {
        out_value = false;
        return true;
    }
    return false;
}

bool ParseBoolSetting(const std::string& raw, bool& out_field, ParseContext& ctx) {
    if (!ParseBoolStrict(raw, out_field)) {
        return false;
    }
    ctx.saw_any_setting = true;
    return true;
}

bool ApplySettingField(const std::string& key, const std::string& value, UserSettings& out,
                       ParseContext& ctx) {
    if (key == "schema_version") {
        int ver = 0;
        if (!ParseIntStrict(value, ver)) {
            return false;
        }
        ctx.saw_schema_version = true;
        ctx.schema_supported = (ver == static_cast<int>(SettingsManager::kSchemaVersion));
        return ctx.schema_supported;
    }

    if (key == "brightness") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.brightness = static_cast<uint8_t>(
            std::clamp(v, static_cast<int>(UserSettings::kMinBrightness),
                       static_cast<int>(UserSettings::kMaxBrightness)));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "volume") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.volume = static_cast<uint8_t>(std::clamp(v, static_cast<int>(UserSettings::kMinVolume),
                                                     static_cast<int>(UserSettings::kMaxVolume)));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "sleep_timeout_seconds") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        const int clamped = std::clamp(v, 0, static_cast<int>(std::numeric_limits<uint16_t>::max()));
        out.sleep_timeout_seconds = static_cast<uint16_t>(clamped);
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "accent") {
        AccentColor parsed = AccentColor::Orange;
        out.accent = ParseAccentColor(value, parsed) ? parsed : AccentColor::Orange;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "animated_artwork_enabled") {
        bool flag = true;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.animated_artwork_enabled = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "ui_style") {
        UiStyle parsed = UiStyle::Classic;
        out.ui_style = ParseUiStyle(value, parsed) ? parsed : UiStyle::Classic;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "log_capture_level") {
        LogCaptureLevel parsed = LogCaptureLevel::Info;
        out.log_capture_level =
            ParseLogCaptureLevel(value, parsed) ? parsed : LogCaptureLevel::Info;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "home_wallpaper") {
        HomeWallpaper parsed = HomeWallpaper::None;
        out.home_wallpaper = ParseHomeWallpaper(value, parsed) ? parsed : HomeWallpaper::None;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "surface_style") {
        SurfaceStyle parsed = SurfaceStyle::Solid;
        out.surface_style = ParseSurfaceStyle(value, parsed) ? parsed : SurfaceStyle::Solid;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "color_mode") {
        ColorMode parsed = ColorMode::Dark;
        out.color_mode = ParseColorMode(value, parsed) ? parsed : ColorMode::Dark;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "status_bar_style") {
        StatusBarStyle parsed = StatusBarStyle::Solid;
        out.status_bar_style = ParseStatusBarStyle(value, parsed) ? parsed : StatusBarStyle::Solid;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "status_bar_tint") {
        StatusBarTint parsed = StatusBarTint::Blue;
        out.status_bar_tint = ParseStatusBarTint(value, parsed) ? parsed : StatusBarTint::Blue;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "now_playing_layout") {
        NowPlayingLayout parsed = NowPlayingLayout::BottomDock;
        out.now_playing_layout =
            ParseNowPlayingLayout(value, parsed) ? parsed : NowPlayingLayout::BottomDock;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "experimental_gaussian_blur") {
        bool flag = false;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.experimental_gaussian_blur = flag;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "experimental_list_thumbnails") {
        return ParseBoolSetting(value, out.experimental_list_thumbnails, ctx);
    }

    if (key == "clock_24h") {
        bool flag = true;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.clock_24h = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "clock_timezone") {
        ClockTimezone parsed = ClockTimezone::Local;
        out.clock_timezone = ParseClockTimezone(value, parsed) ? parsed : ClockTimezone::Local;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "clock_manual_offset_min") {
        int v = 0;
        if (!ParseIntStrict(value, v)) return false;
        out.clock_manual_offset_min = static_cast<int16_t>(std::clamp(v, -720, 720));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "large_text") return ParseBoolSetting(value, out.large_text, ctx);
    if (key == "reduce_motion") return ParseBoolSetting(value, out.reduce_motion, ctx);
    if (key == "screen_rotated") return ParseBoolSetting(value, out.screen_rotated, ctx);
    if (key == "show_status_battery_pct") return ParseBoolSetting(value, out.show_status_battery_pct, ctx);
    if (key == "show_status_sd") return ParseBoolSetting(value, out.show_status_sd, ctx);
    if (key == "show_status_volume") return ParseBoolSetting(value, out.show_status_volume, ctx);
    if (key == "max_volume_cap") {
        int v = 100;
        if (!ParseIntStrict(value, v)) return false;
        out.max_volume_cap = static_cast<uint8_t>(std::clamp(v, 0, 100));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "volume_step") {
        int v = 5;
        if (!ParseIntStrict(value, v)) return false;
        out.volume_step = static_cast<uint8_t>(std::clamp(v, 1, 20));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "eq_preset") {
        EqPreset parsed = EqPreset::Flat;
        out.eq_preset = ParseEqPreset(value, parsed) ? parsed : EqPreset::Flat;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "audio_balance") {
        int v = 0;
        if (!ParseIntStrict(value, v)) return false;
        out.audio_balance = static_cast<int8_t>(std::clamp(v, -100, 100));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "mono_audio") return ParseBoolSetting(value, out.mono_audio, ctx);
    if (key == "key_click_sound") {
        KeyClickSound parsed = KeyClickSound::Off;
        out.key_click_sound = ParseKeyClickSound(value, parsed) ? parsed : KeyClickSound::Off;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "battery_saver_enabled") return ParseBoolSetting(value, out.battery_saver_enabled, ctx);
    if (key == "keep_awake_charging") return ParseBoolSetting(value, out.keep_awake_charging, ctx);
    if (key == "music_sleep_timer_min") {
        int v = 0;
        if (!ParseIntStrict(value, v)) return false;
        out.music_sleep_timer_min = static_cast<uint8_t>(std::clamp(v, 0, 255));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "auto_power_off_min") {
        int v = 0;
        if (!ParseIntStrict(value, v)) return false;
        out.auto_power_off_min = static_cast<uint8_t>(std::clamp(v, 0, 255));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "long_press_ms") {
        int v = 600;
        if (!ParseIntStrict(value, v)) return false;
        out.long_press_ms = static_cast<uint16_t>(std::clamp(v, 100, 3000));
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "pocket_key_lock") return ParseBoolSetting(value, out.pocket_key_lock, ctx);
    if (key == "startup_screen") {
        StartupScreen parsed = StartupScreen::Home;
        out.startup_screen = ParseStartupScreen(value, parsed) ? parsed : StartupScreen::Home;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "log_auto_prune") return ParseBoolSetting(value, out.log_auto_prune, ctx);
    if (key == "music_pause_on_unplug") return ParseBoolSetting(value, out.music_pause_on_unplug, ctx);
    if (key == "music_crossfade_sec") {
        int v = 0;
        if (!ParseIntStrict(value, v)) return false;
        out.music_crossfade_sec = static_cast<uint8_t>(std::clamp(v, 0, 10));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "music_seek_step_seconds") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.music_seek_step_seconds = static_cast<uint8_t>(std::clamp(v, 0, 255));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "music_autoplay_on_headphones") {
        bool flag = false;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.music_autoplay_on_headphones = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_rest_seconds") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.workout_rest_seconds = static_cast<uint16_t>(std::clamp(v, 0, 65535));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_rest_adjust_step_sec") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.workout_rest_adjust_step_sec = static_cast<uint16_t>(std::clamp(v, 0, 65535));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_unit_metric") {
        bool flag = true;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.workout_unit_metric = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_export_format") {
        WorkoutExportFormat parsed = WorkoutExportFormat::Json;
        out.workout_export_format =
            ParseWorkoutExportFormat(value, parsed) ? parsed : WorkoutExportFormat::Json;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_auto_start_rest") {
        bool flag = true;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.workout_auto_start_rest = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_rest_cues_enabled") {
        bool flag = true;
        if (!ParseBoolStrict(value, flag)) {
            return false;
        }
        out.workout_rest_cues_enabled = flag;
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_weight_step_kg_x10") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.workout_weight_step_kg_x10 = static_cast<uint16_t>(std::clamp(v, 0, 65535));
        ctx.saw_any_setting = true;
        return true;
    }

    if (key == "workout_weight_step_lb_x10") {
        int v = 0;
        if (!ParseIntStrict(value, v)) {
            return false;
        }
        out.workout_weight_step_lb_x10 = static_cast<uint16_t>(std::clamp(v, 0, 65535));
        ctx.saw_any_setting = true;
        return true;
    }

    // Always accept home_slot_* lines so one corrupt value never wipes unrelated settings;
    // UserSettings::Clamp() sanitizes invalid IDs back to that slot's default.
    if (key == "home_slot_pill_wide_0") {
        out.home_slot_pill_wide_0 = value;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "home_slot_widget_large_0") {
        out.home_slot_widget_large_0 = value;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "home_slot_widget_medium_0") {
        out.home_slot_widget_medium_0 = value;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "home_slot_pill_small_0") {
        out.home_slot_pill_small_0 = value;
        ctx.saw_any_setting = true;
        return true;
    }
    if (key == "home_slot_pill_small_1") {
        out.home_slot_pill_small_1 = value;
        ctx.saw_any_setting = true;
        return true;
    }

    // Ignore unknown keys cleanly for forward compatibility.
    return true;
}

bool ParseSettingsLine(const std::string& raw_line, UserSettings& out, ParseContext& ctx) {
    const std::string line = TrimAscii(raw_line);
    if (line.empty() || line[0] == '#') {
        return true;
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
        return false;
    }
    const std::string key = TrimAscii(line.substr(0, eq));
    const std::string value = TrimAscii(line.substr(eq + 1));
    if (key.empty()) {
        return false;
    }
    return ApplySettingField(key, value, out, ctx);
}

bool ParseSettingsBytes(const std::vector<uint8_t>& bytes, UserSettings& out_settings) {
    if (!ValidateTextBuffer(bytes)) {
        return false;
    }
    const std::string text(bytes.begin(), bytes.end());
    std::istringstream stream(text);
    std::string line;
    UserSettings parsed;
    ParseContext ctx;

    while (std::getline(stream, line)) {
        if (!ParseSettingsLine(line, parsed, ctx)) {
            return false;
        }
    }
    if (!ctx.saw_schema_version || !ctx.schema_supported || !ctx.saw_any_setting) {
        return false;
    }

    parsed.Clamp();
    out_settings = parsed;
    return true;
}

std::vector<uint8_t> SerializeSettings(const UserSettings& s) {
    std::ostringstream oss;
    oss << "# Modern Player user settings\n"
        << "schema_version=" << SettingsManager::kSchemaVersion << "\n"
        << "brightness=" << static_cast<unsigned>(s.brightness) << "\n"
        << "volume=" << static_cast<unsigned>(s.volume) << "\n"
        << "sleep_timeout_seconds=" << static_cast<unsigned>(s.sleep_timeout_seconds) << "\n"
        << "accent=" << ToString(s.accent) << "\n"
        << "animated_artwork_enabled=" << (s.animated_artwork_enabled ? "true" : "false") << "\n"
        << "ui_style=" << ToString(s.ui_style) << "\n"
        << "log_capture_level=" << ToString(s.log_capture_level) << "\n"
        << "home_wallpaper=" << ToString(s.home_wallpaper) << "\n"
        << "surface_style=" << ToString(s.surface_style) << "\n"
        << "color_mode=" << ToString(s.color_mode) << "\n"
        << "now_playing_layout=" << ToString(s.now_playing_layout) << "\n"
        << "experimental_gaussian_blur=" << (s.experimental_gaussian_blur ? "true" : "false")
        << "\n"
        << "experimental_list_thumbnails=" << (s.experimental_list_thumbnails ? "true" : "false")
        << "\n"
        << "clock_24h=" << (s.clock_24h ? "true" : "false") << "\n"
        << "clock_timezone=" << ToString(s.clock_timezone) << "\n"
        << "clock_manual_offset_min=" << static_cast<int>(s.clock_manual_offset_min) << "\n"
        << "large_text=" << (s.large_text ? "true" : "false") << "\n"
        << "reduce_motion=" << (s.reduce_motion ? "true" : "false") << "\n"
        << "screen_rotated=" << (s.screen_rotated ? "true" : "false") << "\n"
        << "show_status_battery_pct=" << (s.show_status_battery_pct ? "true" : "false") << "\n"
        << "show_status_sd=" << (s.show_status_sd ? "true" : "false") << "\n"
        << "show_status_volume=" << (s.show_status_volume ? "true" : "false") << "\n"
        << "status_bar_style=" << ToString(s.status_bar_style) << "\n"
        << "status_bar_tint=" << ToString(s.status_bar_tint) << "\n"
        << "max_volume_cap=" << static_cast<unsigned>(s.max_volume_cap) << "\n"
        << "volume_step=" << static_cast<unsigned>(s.volume_step) << "\n"
        << "eq_preset=" << ToString(s.eq_preset) << "\n"
        << "audio_balance=" << static_cast<int>(s.audio_balance) << "\n"
        << "mono_audio=" << (s.mono_audio ? "true" : "false") << "\n"
        << "key_click_sound=" << ToString(s.key_click_sound) << "\n"
        << "battery_saver_enabled=" << (s.battery_saver_enabled ? "true" : "false") << "\n"
        << "keep_awake_charging=" << (s.keep_awake_charging ? "true" : "false") << "\n"
        << "music_sleep_timer_min=" << static_cast<unsigned>(s.music_sleep_timer_min) << "\n"
        << "auto_power_off_min=" << static_cast<unsigned>(s.auto_power_off_min) << "\n"
        << "long_press_ms=" << static_cast<unsigned>(s.long_press_ms) << "\n"
        << "pocket_key_lock=" << (s.pocket_key_lock ? "true" : "false") << "\n"
        << "startup_screen=" << ToString(s.startup_screen) << "\n"
        << "log_auto_prune=" << (s.log_auto_prune ? "true" : "false") << "\n"
        << "music_pause_on_unplug=" << (s.music_pause_on_unplug ? "true" : "false") << "\n"
        << "music_crossfade_sec=" << static_cast<unsigned>(s.music_crossfade_sec) << "\n"
        << "music_seek_step_seconds=" << static_cast<unsigned>(s.music_seek_step_seconds) << "\n"
        << "music_autoplay_on_headphones="
        << (s.music_autoplay_on_headphones ? "true" : "false") << "\n"
        << "workout_rest_seconds=" << static_cast<unsigned>(s.workout_rest_seconds) << "\n"
        << "workout_rest_adjust_step_sec=" << static_cast<unsigned>(s.workout_rest_adjust_step_sec)
        << "\n"
        << "workout_unit_metric=" << (s.workout_unit_metric ? "true" : "false") << "\n"
        << "workout_export_format=" << ToString(s.workout_export_format) << "\n"
        << "workout_auto_start_rest=" << (s.workout_auto_start_rest ? "true" : "false") << "\n"
        << "workout_rest_cues_enabled=" << (s.workout_rest_cues_enabled ? "true" : "false") << "\n"
        << "workout_weight_step_kg_x10=" << static_cast<unsigned>(s.workout_weight_step_kg_x10)
        << "\n"
        << "workout_weight_step_lb_x10=" << static_cast<unsigned>(s.workout_weight_step_lb_x10)
        << "\n"
        << "home_slot_pill_wide_0=" << s.home_slot_pill_wide_0 << "\n"
        << "home_slot_widget_large_0=" << s.home_slot_widget_large_0 << "\n"
        << "home_slot_widget_medium_0=" << s.home_slot_widget_medium_0 << "\n"
        << "home_slot_pill_small_0=" << s.home_slot_pill_small_0 << "\n"
        << "home_slot_pill_small_1=" << s.home_slot_pill_small_1 << "\n";
    const std::string text = oss.str();
    return std::vector<uint8_t>(text.begin(), text.end());
}

}  // namespace

SettingsManager::SettingsManager(platform::IInternalStorage& storage, std::string relative_path)
    : storage_(storage), relative_path_(std::move(relative_path)) {}

SettingsLoadStatus SettingsManager::Load() {
    std::vector<uint8_t> bytes;
    const platform::StorageError err = storage_.ReadFile(relative_path_, bytes, kMaxFileBytes);

    if (err == platform::StorageError::NotFound) {
        settings_ = UserSettings{};
        last_status_ = SettingsLoadStatus::NotFoundUsedDefaults;
        return last_status_;
    }

    if (err == platform::StorageError::TooLarge) {
        settings_ = UserSettings{};
        last_status_ = SettingsLoadStatus::CorruptedUsedDefaults;
        return last_status_;
    }

    if (err != platform::StorageError::Ok) {
        settings_ = UserSettings{};
        last_status_ = SettingsLoadStatus::IoErrorUsedDefaults;
        return last_status_;
    }

    UserSettings parsed;
    if (!ParseSettingsBytes(bytes, parsed)) {
        settings_ = UserSettings{};
        last_status_ = SettingsLoadStatus::CorruptedUsedDefaults;
        return last_status_;
    }

    settings_ = parsed;
    last_status_ = SettingsLoadStatus::Loaded;
    return last_status_;
}

platform::StorageError SettingsManager::Save() const {
    return storage_.WriteFileAtomic(relative_path_, SerializeSettings(settings_));
}

void SettingsManager::ResetToDefaults() {
    settings_ = UserSettings{};
}

void SettingsManager::Update(const UserSettings& next) {
    settings_ = next;
    settings_.Clamp();
}

}  // namespace player::core
