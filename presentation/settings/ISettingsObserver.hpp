#pragma once

#include <cstdint>
#include <string>

#include "domain/logging/LogTypes.hpp"
#include "domain/settings/UserSettings.hpp"

namespace player::presentation {

// Typed observer for SettingsPresenter notifications (replaces individual std::function hooks).
// Default no-op methods allow lightweight partial observers in tests and shell hosts.
class ISettingsObserver {
public:
    virtual ~ISettingsObserver() = default;

    virtual void OnVolumeApplied(uint8_t percent) { (void)percent; }
    virtual void OnUiStyleChanged(core::UiStyle style) { (void)style; }
    virtual void OnLogCaptureLevelChanged(core::LogCaptureLevel level) { (void)level; }
    virtual void OnHomeWallpaperChanged(core::HomeWallpaper wallpaper) { (void)wallpaper; }
    virtual void OnSurfaceStyleChanged(core::SurfaceStyle style) { (void)style; }
    virtual void OnColorModeChanged(core::ColorMode mode) { (void)mode; }
    virtual void OnAccentChanged(core::AccentColor accent) { (void)accent; }
    virtual void OnClockSettingsChanged() {}
    virtual void OnStatusOptionsChanged() {}
    virtual void OnPolicySettingsChanged() {}
    virtual void OnFactoryReset() {}
    virtual void OnToast(const std::string& message, int kind) {
        (void)message;
        (void)kind;
    }
    virtual void OnSaveError(const std::string& message) { (void)message; }
};

}  // namespace player::presentation
