#pragma once

#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"

namespace player::presentation {

// Common contract implemented by Classic StatusBar and Modern WorkbenchStatusBar.
class IStatusBar {
public:
    virtual ~IStatusBar() = default;

    virtual void ApplyProfile(const core::DisplayProfile& profile) = 0;
    virtual void SetTitle(const std::string& title) = 0;
    virtual void SetClockText(const std::string& text) = 0;
    virtual void SetPlaying(bool playing) = 0;
    virtual void SetSdMounted(bool mounted) = 0;
    virtual void SetBatteryPercent(uint8_t percent) = 0;
    virtual void SetBatteryCharging(bool charging) { (void)charging; }
    virtual void SetHeadphonesConnected(bool connected) { (void)connected; }
    virtual void SetVolumePercent(uint8_t percent) { (void)percent; }
    virtual void SetRestTimerText(const std::string& text, bool paused) {
        (void)text;
        (void)paused;
    }
};

}  // namespace player::presentation
