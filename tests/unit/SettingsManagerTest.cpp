#include "application/settings/SettingsManager.hpp"

#include <gtest/gtest.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace player::core {
namespace {

using platform::StorageEntry;
using platform::StorageError;
using platform::StorageInfo;

std::vector<uint8_t> ToBytes(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

class FakeInternalStorage final : public platform::IInternalStorage {
public:
    StorageError write_error = StorageError::Ok;
    StorageError read_error = StorageError::Ok;
    std::unordered_map<std::string, std::vector<uint8_t>> files;

    StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                          std::size_t max_bytes) const override {
        out_bytes.clear();
        if (read_error != StorageError::Ok) {
            return read_error;
        }
        const auto it = files.find(relative_path);
        if (it == files.end()) {
            return StorageError::NotFound;
        }
        if (it->second.size() > max_bytes) {
            return StorageError::TooLarge;
        }
        out_bytes = it->second;
        return StorageError::Ok;
    }

    StorageError WriteFileAtomic(const std::string& relative_path,
                                 const std::vector<uint8_t>& data) override {
        if (write_error != StorageError::Ok) {
            return write_error;
        }
        files[relative_path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& relative_path) const override {
        return files.find(relative_path) != files.end();
    }

    StorageError RemoveFile(const std::string& relative_path) override {
        return files.erase(relative_path) > 0 ? StorageError::Ok : StorageError::NotFound;
    }

    StorageError ListDirectory(const std::string&, std::vector<StorageEntry>& out) const override {
        out.clear();
        return StorageError::Ok;
    }

    StorageError EnsureDirectory(const std::string&) override { return StorageError::Ok; }

    StorageInfo GetInfo() const override {
        return StorageInfo{true, false, false, 16 * 1024 * 1024, 0};
    }
};

TEST(SettingsManagerTest, MissingFileReturnsDefaults) {
    FakeInternalStorage storage;
    SettingsManager manager(storage);

    EXPECT_EQ(manager.Load(), SettingsLoadStatus::NotFoundUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});
}

TEST(SettingsManagerTest, RoundTripSaveAndReloadAllFields) {
    FakeInternalStorage storage;
    SettingsManager writer(storage);

    UserSettings custom;
    custom.brightness = 45;
    custom.volume = 82;
    custom.sleep_timeout_seconds = 120;
    custom.accent = AccentColor::Violet;
    custom.animated_artwork_enabled = false;
    custom.ui_style = UiStyle::Modern;
    custom.log_capture_level = LogCaptureLevel::Warn;
    custom.home_wallpaper = HomeWallpaper::Aurora;
    custom.surface_style = SurfaceStyle::Gaussian;
    custom.color_mode = ColorMode::Light;
    custom.now_playing_layout = NowPlayingLayout::VinylSplit;
    custom.experimental_gaussian_blur = true;
    custom.clock_24h = false;
    custom.clock_timezone = ClockTimezone::Ist;
    custom.clock_manual_offset_min = -30;
    custom.large_text = true;
    custom.screen_rotated = true;
    custom.show_status_battery_pct = false;
    custom.show_status_sd = false;
    custom.show_status_volume = false;
    custom.max_volume_cap = 85;
    custom.volume_step = 10;
    custom.eq_preset = EqPreset::BassBoost;
    custom.audio_balance = -25;
    custom.mono_audio = true;
    custom.key_click_sound = KeyClickSound::Subtle;
    custom.battery_saver_enabled = true;
    custom.keep_awake_charging = true;
    custom.music_sleep_timer_min = 30;
    custom.auto_power_off_min = 15;
    custom.long_press_ms = 1000;
    custom.pocket_key_lock = true;
    custom.startup_screen = StartupScreen::NowPlaying;
    custom.log_auto_prune = false;
    custom.music_seek_step_seconds = 15;
    custom.music_autoplay_on_headphones = true;
    custom.music_pause_on_unplug = false;
    custom.music_crossfade_sec = 2;
    custom.workout_rest_seconds = 90;
    custom.workout_unit_metric = false;
    custom.workout_export_format = WorkoutExportFormat::Csv;
    custom.workout_auto_start_rest = false;
    custom.workout_rest_cues_enabled = false;
    custom.workout_weight_step_kg_x10 = 10;
    custom.workout_weight_step_lb_x10 = 25;
    custom.home_slot_pill_wide_0 = "none";
    custom.home_slot_widget_large_0 = "workout.summary";
    custom.home_slot_widget_medium_0 = "music.shuffle_all";
    custom.home_slot_pill_small_0 = "system.storage";
    custom.home_slot_pill_small_1 = "system.storage";  // Duplicates allowed.
    writer.Update(custom);

    ASSERT_EQ(writer.Save(), StorageError::Ok);
    EXPECT_TRUE(storage.Exists(SettingsManager::kSettingsPath));

    SettingsManager reader(storage);
    EXPECT_EQ(reader.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(reader.Get(), custom);
}

TEST(SettingsManagerTest, HomeSlotSanitizationPreservesOtherSettingsAndSupportsLegacyFiles) {
    FakeInternalStorage storage;
    // Legacy file with no home_slot_* keys keeps defaults.
    storage.files[SettingsManager::kSettingsPath] = ToBytes("schema_version=1\nbrightness=55\n");
    SettingsManager manager(storage);
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().brightness, 55u);
    EXPECT_EQ(manager.Get().home_slot_pill_wide_0, "music.now_playing");
    EXPECT_EQ(manager.Get().home_slot_widget_large_0, "music.now_playing");
    EXPECT_EQ(manager.Get().home_slot_pill_small_0, "workout.status");
    EXPECT_EQ(manager.Get().home_slot_pill_small_1, "system.storage");

    // Corrupt/empty/uppercase/oversized slot lines must NOT reset unrelated settings.
    const std::string tooLong(64U, 'a');
    storage.files[SettingsManager::kSettingsPath] = ToBytes(
        "schema_version=1\n"
        "brightness=40\n"
        "home_slot_pill_wide_0=\n"
        "home_slot_widget_large_0=BAD UPPER\n"
        "home_slot_widget_medium_0=" +
        tooLong +
        "\n"
        "home_slot_pill_small_0=none\n"
        "home_slot_pill_small_1=system.clock\n");
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().brightness, 40u);
    EXPECT_EQ(manager.Get().home_slot_pill_wide_0, "music.now_playing");
    EXPECT_EQ(manager.Get().home_slot_widget_large_0, "music.now_playing");
    EXPECT_EQ(manager.Get().home_slot_widget_medium_0, "workout.summary");
    EXPECT_EQ(manager.Get().home_slot_pill_small_0, "none");
    EXPECT_EQ(manager.Get().home_slot_pill_small_1, "system.clock");

    // ResetToDefaults restores default slot IDs cleanly.
    manager.ResetToDefaults();
    EXPECT_EQ(manager.Get().home_slot_pill_small_0, "workout.status");
    EXPECT_EQ(manager.Get().home_slot_pill_small_1, "system.storage");
}

TEST(SettingsManagerTest, CorruptBinaryTruncatedAndWrongSchemaFallbackToDefaults) {
    FakeInternalStorage storage;
    SettingsManager manager(storage);

    storage.files[SettingsManager::kSettingsPath] = std::vector<uint8_t>{0x00, 0xFF, 0x01, 0x7F};
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::CorruptedUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});

    storage.files[SettingsManager::kSettingsPath] = ToBytes("schema_version=1\n");
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::CorruptedUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});

    storage.files[SettingsManager::kSettingsPath] = ToBytes("schema_version=99\nbrightness=50\n");
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::CorruptedUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});

    storage.files[SettingsManager::kSettingsPath] =
        ToBytes("schema_version=1\nmalformed_line_without_equals\n");
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::CorruptedUsedDefaults);
}

TEST(SettingsManagerTest, OutOfRangeAndInvalidAccentClampAndDefaultSafely) {
    FakeInternalStorage storage;
    storage.files[SettingsManager::kSettingsPath] = ToBytes(
        "# Comment line\n"
        "\n"
        "schema_version=1\n"
        "unknown_future_key=hello\n"
        "brightness=250\n"
        "volume=999\n"
        "sleep_timeout_seconds=77\n"
        "accent=NeonPink\n"
        "animated_artwork_enabled=false\n");

    SettingsManager manager(storage);
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().brightness, 100u);
    EXPECT_EQ(manager.Get().volume, 100u);
    EXPECT_EQ(manager.Get().sleep_timeout_seconds, 60u);
    EXPECT_EQ(manager.Get().accent, AccentColor::Orange);
    EXPECT_FALSE(manager.Get().animated_artwork_enabled);

    storage.files[SettingsManager::kSettingsPath] =
        ToBytes("schema_version=1\nbrightness=0\nvolume=-5\n");
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().brightness, 10u);
    EXPECT_EQ(manager.Get().volume, 0u);
}

TEST(SettingsManagerTest, OversizedFileFallsBackSafelyToDefaults) {
    FakeInternalStorage storage;
    storage.files[SettingsManager::kSettingsPath] =
        std::vector<uint8_t>(SettingsManager::kMaxFileBytes + 1, 'a');

    SettingsManager manager(storage);
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::CorruptedUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});
}

TEST(SettingsManagerTest, PropagatesSaveErrorsAndReadIoErrors) {
    FakeInternalStorage storage;
    SettingsManager manager(storage);

    storage.write_error = StorageError::StorageFull;
    EXPECT_EQ(manager.Save(), StorageError::StorageFull);

    storage.write_error = StorageError::IoError;
    EXPECT_EQ(manager.Save(), StorageError::IoError);

    storage.read_error = StorageError::IoError;
    EXPECT_EQ(manager.Load(), SettingsLoadStatus::IoErrorUsedDefaults);
    EXPECT_EQ(manager.Get(), UserSettings{});
}

TEST(SettingsManagerTest, ResetToDefaultsRestoresInitialValues) {
    FakeInternalStorage storage;
    SettingsManager manager(storage);

    UserSettings modified;
    modified.brightness = 25;
    modified.accent = AccentColor::Mint;
    modified.animated_artwork_enabled = false;
    manager.Update(modified);
    EXPECT_NE(manager.Get(), UserSettings{});

    manager.ResetToDefaults();
    EXPECT_EQ(manager.Get(), UserSettings{});
}

TEST(SettingsManagerTest, BackwardCompatibleLoadFillsDefaultsForMissingNewKeys) {
    FakeInternalStorage storage;
    // Simulates a pre-Phase-4.x settings.cfg lacking log/wallpaper/glass/per-app keys.
    storage.files[SettingsManager::kSettingsPath] =
        ToBytes("schema_version=1\nbrightness=72\nvolume=40\naccent=Mint\n");

    SettingsManager manager(storage);
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().brightness, 72u);
    EXPECT_EQ(manager.Get().volume, 40u);
    EXPECT_EQ(manager.Get().accent, AccentColor::Mint);
    EXPECT_EQ(manager.Get().log_capture_level, LogCaptureLevel::Info);
    EXPECT_EQ(manager.Get().home_wallpaper, HomeWallpaper::None);
    EXPECT_EQ(manager.Get().surface_style, SurfaceStyle::Solid);
    EXPECT_EQ(manager.Get().now_playing_layout, NowPlayingLayout::BottomDock);
    EXPECT_FALSE(manager.Get().experimental_gaussian_blur);
    EXPECT_FALSE(manager.Get().reduce_motion);
    EXPECT_EQ(manager.Get().status_bar_style, StatusBarStyle::Solid);
    EXPECT_EQ(manager.Get().status_bar_tint, StatusBarTint::Blue);
    EXPECT_TRUE(manager.Get().clock_24h);
    EXPECT_EQ(manager.Get().clock_timezone, ClockTimezone::Local);
    EXPECT_EQ(manager.Get().music_seek_step_seconds, 5u);
    EXPECT_FALSE(manager.Get().music_autoplay_on_headphones);
    EXPECT_EQ(manager.Get().workout_rest_seconds, 60u);
    EXPECT_EQ(manager.Get().workout_rest_adjust_step_sec, 5u);
    EXPECT_TRUE(manager.Get().workout_unit_metric);
    EXPECT_EQ(manager.Get().workout_export_format, WorkoutExportFormat::Json);
}

TEST(SettingsManagerTest, ClampsInvalidPerAppSeekAndRestValues) {
    FakeInternalStorage storage;
    storage.files[SettingsManager::kSettingsPath] = ToBytes(
        "schema_version=1\nmusic_seek_step_seconds=42\nworkout_rest_seconds=999\n"
        "workout_rest_adjust_step_sec=12\n");

    SettingsManager manager(storage);
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().music_seek_step_seconds, 5u);
    EXPECT_EQ(manager.Get().workout_rest_seconds, 60u);
    EXPECT_EQ(manager.Get().workout_rest_adjust_step_sec, 5u);

    UserSettings u = manager.Get();
    u.workout_rest_adjust_step_sec = 15u;
    u.reduce_motion = true;
    u.status_bar_style = StatusBarStyle::Tinted;
    u.status_bar_tint = StatusBarTint::Accent;
    manager.Update(u);
    ASSERT_EQ(manager.Save(), platform::StorageError::Ok);
    SettingsManager reloaded(storage);
    ASSERT_EQ(reloaded.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(reloaded.Get().workout_rest_adjust_step_sec, 15u);
    EXPECT_TRUE(reloaded.Get().reduce_motion);
    EXPECT_EQ(reloaded.Get().status_bar_style, StatusBarStyle::Tinted);
    EXPECT_EQ(reloaded.Get().status_bar_tint, StatusBarTint::Accent);

    u.reduce_motion = false;
    u.status_bar_style = StatusBarStyle::Transparent;
    u.status_bar_tint = StatusBarTint::Neutral;
    reloaded.Update(u);
    ASSERT_EQ(reloaded.Save(), platform::StorageError::Ok);
    SettingsManager reloadedOff(storage);
    ASSERT_EQ(reloadedOff.Load(), SettingsLoadStatus::Loaded);
    EXPECT_FALSE(reloadedOff.Get().reduce_motion);
    EXPECT_EQ(reloadedOff.Get().status_bar_style, StatusBarStyle::Transparent);
    EXPECT_EQ(reloadedOff.Get().status_bar_tint, StatusBarTint::Neutral);
}

TEST(SettingsManagerTest, GaussianDemotesToGlassWhenExperimentalFlagDisabled) {
    FakeInternalStorage storage;
    storage.files[SettingsManager::kSettingsPath] = ToBytes(
        "schema_version=1\nexperimental_gaussian_blur=false\nsurface_style=Gaussian\n");

    SettingsManager manager(storage);
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_FALSE(manager.Get().experimental_gaussian_blur);
    EXPECT_EQ(manager.Get().surface_style, SurfaceStyle::Glass);

    EXPECT_EQ(FormatClockFromHm(0, 5, true), "00:05");
    EXPECT_EQ(FormatClockFromHm(0, 5, false), "12:05 AM");
    EXPECT_EQ(FormatClockFromHm(13, 45, false), "1:45 PM");
    EXPECT_EQ(FormatClockFromHm(12, 0, false), "12:00 PM");

    // Verify volume cap enforcement on load.
    storage.files[SettingsManager::kSettingsPath] =
        ToBytes("schema_version=1\nmax_volume_cap=70\nvolume=95\nvolume_step=99\n");
    ASSERT_EQ(manager.Load(), SettingsLoadStatus::Loaded);
    EXPECT_EQ(manager.Get().max_volume_cap, 70u);
    EXPECT_EQ(manager.Get().volume, 70u);
    EXPECT_EQ(manager.Get().volume_step, 5u);
}

}  // namespace
}  // namespace player::core
