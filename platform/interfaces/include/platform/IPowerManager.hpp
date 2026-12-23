#pragma once

#include <cstdint>

namespace player::platform {

enum class PowerState {
    On,
    Sleep,
    Off,
};

struct PowerStatus {
    uint8_t batteryPercent = 0;
    bool isCharging = false;
    bool isExternalPower = false;
};

// Contract for battery telemetry, backlight brightness, display sleep, power off/on, and idle timeout.
class IPowerManager {
public:
    virtual ~IPowerManager() = default;

    virtual PowerStatus Status() const = 0;
    virtual void RequestSleep() = 0;
    virtual void RequestShutdown() = 0;
    virtual void PowerOn() { SetDisplayOn(true); }
    virtual PowerState State() const { return IsDisplayOn() ? PowerState::On : PowerState::Sleep; }

    virtual bool IsDisplayOn() const = 0;
    virtual void SetDisplayOn(bool on) = 0;
    virtual void ToggleDisplay() = 0;

    virtual uint8_t Brightness() const = 0;
    virtual void SetBrightness(uint8_t percent) = 0;

    virtual uint16_t SleepTimeoutSeconds() const = 0;
    virtual void SetSleepTimeoutSeconds(uint16_t seconds) = 0;

    virtual void NotifyUserActivity() = 0;
    virtual void Tick() = 0;
};

}  // namespace player::platform
