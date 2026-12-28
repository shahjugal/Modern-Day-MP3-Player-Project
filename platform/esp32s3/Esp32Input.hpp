#pragma once

#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "platform/IInput.hpp"

namespace player::platform {

// ESP32-S3 PCNT rotary encoder + debounced GPIO buttons feeding a bounded FreeRTOS queue.
// Safe to run under PLAYER_BOARD_PROFILE_QEMU with pins set to -1.
class Esp32Input final : public IInput {
public:
    Esp32Input();
    ~Esp32Input() override;

    Esp32Input(const Esp32Input&) = delete;
    Esp32Input& operator=(const Esp32Input&) = delete;

    bool Initialize();
    void PollHardware(uint64_t nowMs);
    bool PushEvent(InputEvent ev);
    bool PollEvent(InputEvent& out) override;

    void SetLongPressThresholdMs(uint16_t ms) { longPressMs_ = ms; }
    bool IsHeadphonesConnected() const { return headphonesConnected_; }

private:
    struct ButtonState {
        int gpio = -1;
        InputEvent shortEv = InputEvent::Select;
        InputEvent longEv = InputEvent::SelectLong;
        bool hasLong = false;
        bool lastStable = false;
        bool lastRaw = false;
        bool longFired = false;
        bool ignoreUntilRelease = false;
        uint64_t rawChangedMs = 0U;
        uint64_t pressedMs = 0U;
    };

    QueueHandle_t queue_ = nullptr;
    ButtonState buttons_[8]{};
    uint16_t longPressMs_ = 600U;
    bool headphonesConnected_ = false;
    void* pcntUnit_ = nullptr;
    void* pcntChan_ = nullptr;
    int lastPcnt_ = 0;
};

}  // namespace player::platform
