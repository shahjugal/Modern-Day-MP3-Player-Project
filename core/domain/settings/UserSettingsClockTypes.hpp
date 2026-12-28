#pragma once
// Included by UserSettingsTypes.hpp after enum declarations.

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

