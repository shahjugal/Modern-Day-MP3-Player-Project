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

#include "domain/settings/UserSettingsClockTypes.hpp"

}  // namespace player::core
