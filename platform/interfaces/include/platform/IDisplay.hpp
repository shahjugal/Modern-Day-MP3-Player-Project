#pragma once

#include <cstdint>

namespace player::platform {

class IDisplay {
public:
    virtual ~IDisplay() = default;

    virtual uint16_t Width() const = 0;
    virtual uint16_t Height() const = 0;

    virtual void SetDimensions(uint16_t width, uint16_t height) = 0;

    // Backlight intensity percentage (0..100).
    virtual void SetBacklight(uint8_t levelPercent) = 0;

    // Enables or disables display output (sleep/wake).
    virtual void SetPower(bool on) = 0;

    // Drives one UI refresh/present step.
    virtual void RenderTick() = 0;
};

}  // namespace player::platform
