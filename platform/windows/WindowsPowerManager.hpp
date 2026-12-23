#pragma once

#include <cstdint>

#include "platform/IClock.hpp"
#include "platform/IDisplay.hpp"
#include "platform/IPowerManager.hpp"

namespace player::platform {

class WindowsPowerManager final : public IPowerManager {
public:
    WindowsPowerManager(IClock& clock, IDisplay& display);

    PowerStatus Status() const override;
    void RequestSleep() override;
    void RequestShutdown() override;
    void PowerOn() override;
    PowerState State() const override { return power_state_; }

    bool IsDisplayOn() const override { return display_on_; }
    void SetDisplayOn(bool on) override;
    void ToggleDisplay() override;

    uint8_t Brightness() const override { return brightness_; }
    void SetBrightness(uint8_t percent) override;

    uint16_t SleepTimeoutSeconds() const override { return sleep_timeout_seconds_; }
    void SetSleepTimeoutSeconds(uint16_t seconds) override { sleep_timeout_seconds_ = seconds; }

    void NotifyUserActivity() override;
    void Tick() override;

private:
    IClock& clock_;
    IDisplay& display_;
    PowerState power_state_ = PowerState::On;
    bool display_on_ = true;
    uint8_t brightness_ = 80;
    uint16_t sleep_timeout_seconds_ = 60;
    uint64_t last_activity_ms_ = 0;
};

}  // namespace player::platform
