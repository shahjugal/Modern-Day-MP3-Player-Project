#pragma once

// Compile-time feature flags backed by build parameters today (CMake / ESP-IDF).
// To drive these from a JSON manifest at configure time, generate this header via
// CMake `configure_file()` or a tiny build script without changing any C++ call sites.
//
// Prefer `if constexpr (player::core::features::kDevSettingsEnabled)` in C++ code so
// both branches remain type-checked while inactive branches compile to zero bytes.
// Keep `#if` only where headers or struct fields themselves are conditionally omitted.

#ifndef PLAYER_ENABLE_DEV_SETTINGS
#define PLAYER_ENABLE_DEV_SETTINGS 0
#endif

#ifndef PLAYER_BOARD_PROFILE_QEMU
#define PLAYER_BOARD_PROFILE_QEMU 0
#endif

namespace player::core::features {

inline constexpr bool kDevSettingsEnabled = (PLAYER_ENABLE_DEV_SETTINGS != 0);
inline constexpr bool kQemuBoardProfile = (PLAYER_BOARD_PROFILE_QEMU != 0);

enum class BuildFeature {
    DevSettings,
    QemuBoardProfile,
};

constexpr bool IsEnabled(const BuildFeature feature) {
    switch (feature) {
        case BuildFeature::DevSettings:
            return kDevSettingsEnabled;
        case BuildFeature::QemuBoardProfile:
            return kQemuBoardProfile;
    }
    return false;
}

}  // namespace player::core::features
