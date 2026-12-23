#pragma once

#include <cstdint>
#include <deque>
#include <unordered_map>

#include "platform/IClock.hpp"
#include "platform/IInput.hpp"

namespace player::platform {

// Simulator-only fault-injection commands (kept out of hardware InputEvent).
enum class StorageFaultToggle {
    ToggleMounted,
    ToggleReadOnly,
    ToggleFull,
};

// Simulator-only peripheral/power mocks (kept out of hardware InputEvent).
enum class DeviceStateToggle {
    ToggleHeadphones,
    ToggleCharging,
    CycleBatteryLevel,
};

class WindowsInput final : public IInput {
public:
    static constexpr uint64_t kLongPressThresholdMs = 600;

    explicit WindowsInput(IClock& clock);

    // Drains SDL events and updates IClock-based long-press detection timers.
    void PumpSdlEvents();
    // Drops queued keys and held-key timers (e.g. during boot/power-on) while keeping quit flag.
    void ClearPendingInput();

    bool PollEvent(InputEvent& out) override;

    bool ConsumeQuitRequested();
    bool ConsumeDisplayPreset(uint16_t& outWidth, uint16_t& outHeight);
    bool ConsumeStorageFaultToggle(StorageFaultToggle& out);
    bool ConsumeDeviceStateToggle(DeviceStateToggle& out);
    void SetLongPressThresholdMs(uint64_t ms);

    static void PrintKeymap();

private:
    struct HeldKeyState {
        InputEvent shortEvent;
        InputEvent longEvent;
        uint64_t pressedAtMs = 0;
        bool longFired = false;
    };

    void HandleKeyDown(int32_t key, bool isRepeat);
    void HandleKeyUp(int32_t key);
    void HandleInstantKey(int32_t key);
    void HandleWindowEvent(uint8_t windowEvent);
    void HandleMouseWheel(int32_t wheelY);
    void UpdateHeldKeys();

    IClock& clock_;
    std::deque<InputEvent> queue_;
    std::deque<StorageFaultToggle> faultQueue_;
    std::deque<DeviceStateToggle> deviceQueue_;
    std::unordered_map<int32_t, HeldKeyState> heldKeys_;
    uint64_t longPressThresholdMs_ = kLongPressThresholdMs;
    bool quitRequested_ = false;
    bool hasPendingPreset_ = false;
    uint16_t pendingWidth_ = 0;
    uint16_t pendingHeight_ = 0;
};

}  // namespace player::platform
