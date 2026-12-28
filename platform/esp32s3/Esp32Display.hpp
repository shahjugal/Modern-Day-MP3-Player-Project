#pragma once

#include <cstdint>

#include "platform/IDisplay.hpp"

typedef struct _lv_display_t lv_display_t;
typedef struct _lv_obj_t lv_obj_t;

namespace player::platform {

// ESP32-S3 LVGL v9 display bridge with 2x internal DMA-capable partial RGB565 buffers,
// LEDC PWM backlight control, and safe software-only flush under PLAYER_BOARD_PROFILE_QEMU.
class Esp32Display final : public IDisplay {
public:
    Esp32Display(uint16_t width, uint16_t height);
    ~Esp32Display() override;

    Esp32Display(const Esp32Display&) = delete;
    Esp32Display& operator=(const Esp32Display&) = delete;

    bool Initialize();
    void Shutdown();

    uint16_t Width() const override { return width_; }
    uint16_t Height() const override { return height_; }
    void SetDimensions(uint16_t width, uint16_t height) override;
    void SetBacklight(uint8_t levelPercent) override;
    void SetPower(bool on) override;
    void RenderTick() override;
    // Returns LVGL's suggested wait duration (ms) for accurate GIF/animation pacing.
    uint32_t RenderTickMs();

    bool IsInitialized() const { return disp_ != nullptr; }
    bool IsPoweredOn() const { return poweredOn_; }
    uint32_t FrameFlushCount() const { return flushCount_; }

private:
    uint16_t width_ = 480U;
    uint16_t height_ = 320U;
    uint8_t backlightPct_ = 80U;
    bool poweredOn_ = true;
    bool pendingSleepBlank_ = false;
    bool pendingWakeRedraw_ = false;
    uint64_t lastTickMs_ = 0U;
    uint32_t flushCount_ = 0U;
    std::size_t bufBytes_ = 0U;
    lv_display_t* disp_ = nullptr;
    lv_obj_t* sleepCurtain_ = nullptr;
    void* qemuPanel_ = nullptr;
    uint8_t* buf1_ = nullptr;
    uint8_t* buf2_ = nullptr;
};

}  // namespace player::platform
