#pragma once

#include <cstdint>

#include "platform/IClock.hpp"
#include "platform/IDisplay.hpp"
#include "platform/IPowerManager.hpp"

namespace player::platform {

// ESP32-S3 power manager implementing:
// - Display sleep / idle backlight timeout (keeps audio & Workout rest timer running on Light Sleep)
// - True Deep Sleep (esp_deep_sleep_start + EXT1 power button wake) on PowerState::Off
// - Calibrated ADC battery percentage & charging-detect telemetry (safe defaults under QEMU)
class Esp32PowerManager final : public IPowerManager {
public:
    Esp32PowerManager(IClock& clock, IDisplay& display);

    void ConfigurePowerManagement();
    PowerStatus Status() const override;
    void RequestSleep() override;
    void RequestShutdown() override;
    void EnterDeepSleepNow();
    void PowerOn() override;
    PowerState State() const override { return state_; }

    bool IsDisplayOn() const override { return displayOn_; }
    void SetDisplayOn(bool on) override;
    void ToggleDisplay() override;

    uint8_t Brightness() const override { return brightness_; }
    void SetBrightness(uint8_t percent) override;

    uint16_t SleepTimeoutSeconds() const override { return sleepTimeoutSeconds_; }
    void SetSleepTimeoutSeconds(uint16_t seconds) override { sleepTimeoutSeconds_ = seconds; }

    void NotifyUserActivity() override;
    void Tick() override;
    void SetExternalTelemetry(uint8_t batteryPercent, bool charging) {
        cachedBatteryPct_ = (batteryPercent > 100U) ? 100U : batteryPercent;
        cachedCharging_ = charging;
    }

private:
    IClock& clock_;
    IDisplay& display_;
    PowerState state_ = PowerState::On;
    bool displayOn_ = true;
    uint8_t brightness_ = 80U;
    uint16_t sleepTimeoutSeconds_ = 60U;
    uint64_t lastActivityMs_ = 0U;
    uint8_t cachedBatteryPct_ = 84U;
    bool cachedCharging_ = false;
};

}  // namespace player::platform
