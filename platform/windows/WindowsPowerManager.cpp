#include "WindowsPowerManager.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace player::platform {

WindowsPowerManager::WindowsPowerManager(IClock& clock, IDisplay& display)
    : clock_(clock), display_(display), last_activity_ms_(clock.NowMs()) {
    display_.SetBacklight(brightness_);
    display_.SetPower(display_on_);
}

PowerStatus WindowsPowerManager::Status() const {
#ifdef _WIN32
    SYSTEM_POWER_STATUS sps{};
    if (GetSystemPowerStatus(&sps)) {
        const bool noBattery = (sps.BatteryFlag == 255) || ((sps.BatteryFlag & 128) != 0);
        const bool onAc = (sps.ACLineStatus == 1);
        const uint8_t pct = (noBattery || sps.BatteryLifePercent == 255)
                                ? uint8_t{100}
                                : std::min<uint8_t>(sps.BatteryLifePercent, 100);
        const bool charging =
            !noBattery && (((sps.BatteryFlag & 8) != 0) || (onAc && pct < 100));
        return PowerStatus{pct, charging, onAc};
    }
#endif
    return PowerStatus{100, false, true};
}

void WindowsPowerManager::RequestSleep() {
    if (power_state_ == PowerState::Off) {
        return;
    }
    power_state_ = PowerState::Sleep;
    display_on_ = false;
    display_.SetPower(false);
}

void WindowsPowerManager::RequestShutdown() {
    power_state_ = PowerState::Off;
    display_on_ = false;
    display_.SetPower(false);
}

void WindowsPowerManager::PowerOn() {
    power_state_ = PowerState::On;
    display_on_ = true;
    display_.SetPower(true);
    last_activity_ms_ = clock_.NowMs();
}

void WindowsPowerManager::SetDisplayOn(bool on) {
    if (power_state_ == PowerState::Off) {
        return;
    }
    power_state_ = on ? PowerState::On : PowerState::Sleep;
    display_on_ = on;
    display_.SetPower(display_on_);
    if (display_on_) {
        last_activity_ms_ = clock_.NowMs();
    }
}

void WindowsPowerManager::ToggleDisplay() {
    if (power_state_ == PowerState::Off) {
        return;
    }
    SetDisplayOn(!display_on_);
}

void WindowsPowerManager::SetBrightness(uint8_t percent) {
    brightness_ = std::clamp<uint8_t>(percent, 10, 100);
    display_.SetBacklight(brightness_);
}

void WindowsPowerManager::NotifyUserActivity() {
    if (power_state_ == PowerState::Off) {
        return;
    }
    last_activity_ms_ = clock_.NowMs();
    if (!display_on_) {
        SetDisplayOn(true);
    }
}

void WindowsPowerManager::Tick() {
    if (power_state_ != PowerState::On || !display_on_ || sleep_timeout_seconds_ == 0) {
        return;
    }
    const uint64_t timeout_ms = static_cast<uint64_t>(sleep_timeout_seconds_) * 1000ULL;
    if ((clock_.NowMs() - last_activity_ms_) >= timeout_ms) {
        SetDisplayOn(false);
    }
}

}  // namespace player::platform
