#include "application/settings/SettingsManager.hpp"

#include <sstream>
#include <string>
#include <vector>

namespace player::core {

namespace settings_codec {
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

}  // namespace settings_codec

}  // namespace player::core
