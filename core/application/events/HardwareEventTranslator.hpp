#pragma once

#include <array>
#include <cstdint>

#include "application/events/RawHwEvent.hpp"
#include "application/events/SystemEvent.hpp"

namespace player::core::events {

class SystemBus;

// Zero-heap pure-C++17 Layer 2 translator converting RawHwEvent streams into debounced,
// gesture-recognized, coalesced SystemEvents (shared by ESP32-S3, QEMU, and desktop sim).
class HardwareEventTranslator {
public:
    static constexpr uint64_t kDefaultButtonDebounceMs = 20ULL;
    static constexpr uint64_t kDefaultDetectDebounceMs = 150ULL;
    static constexpr uint16_t kDefaultLongPressMs = 600U;
    static constexpr int32_t kDefaultRotaryCountsPerStep = 2;
    static constexpr uint8_t kLowBatteryThresholdPct = 15U;

    HardwareEventTranslator();

    void SetButtonDebounceMs(uint64_t ms) { buttonDebounceMs_ = ms; }
    void SetDetectDebounceMs(uint64_t ms) { detectDebounceMs_ = ms; }
    void SetLongPressThresholdMs(uint16_t ms) { longPressMs_ = ms; }
    void SetRotaryCountsPerStep(int32_t counts) {
        rotaryCountsPerStep_ = (counts > 0) ? counts : 1;
    }

    // Seeds initial hardware levels at boot so no spurious "inserted"/"charging" events fire.
    void SeedPowerHeldAtBoot(bool held);
    void SeedDetectStates(bool sdMounted, bool headphonesConnected, bool charging,
                          uint8_t batteryPercent);

    // Feeds one raw hardware record into the translator.
    void Ingest(const RawHwEvent& raw, SystemBus& bus);

    // Advances debounce windows, long-press timers, and emits coalesced battery/rotary events.
    void Tick(uint64_t nowMs, SystemBus& bus);

private:
    struct ButtonState {
        platform::InputEvent shortEv = platform::InputEvent::Select;
        platform::InputEvent longEv = platform::InputEvent::SelectLong;
        bool hasLong = false;
        bool lastStable = false;
        bool lastRaw = false;
        bool longFired = false;
        bool ignoreUntilRelease = false;
        uint64_t rawChangedMs = 0U;
        uint64_t pressedMs = 0U;
    };

    struct DetectState {
        bool lastStable = false;
        bool lastRaw = false;
        bool pending = false;
        uint64_t rawChangedMs = 0U;
    };

    static int ButtonIndex(RawHwSource source);
    static bool DebounceDetectTransition(DetectState& detectState, uint64_t nowMs,
                                         uint64_t debounceMs, bool& outNewStable);
    static void TickSingleButton(ButtonState& button, uint64_t nowMs, uint64_t debounceMs,
                                 uint64_t longPressMs, SystemBus& bus);
    void UpdateDetect(DetectState& detectState, bool rawActive, uint64_t nowMs);

    std::array<ButtonState, 8> buttons_{};
    DetectState hpDetect_{};
    DetectState chargeDetect_{};
    DetectState sdDetect_{};

    uint64_t buttonDebounceMs_ = kDefaultButtonDebounceMs;
    uint64_t detectDebounceMs_ = kDefaultDetectDebounceMs;
    uint16_t longPressMs_ = kDefaultLongPressMs;
    int32_t rotaryCountsPerStep_ = kDefaultRotaryCountsPerStep;
    int32_t rotaryAccum_ = 0;

    bool hasPendingBattery_ = false;
    uint8_t pendingBatteryPct_ = 84U;
    uint64_t pendingBatteryMs_ = 0U;
    uint8_t lastReportedBatteryPct_ = 84U;
    bool lowBatteryFired_ = false;
};

}  // namespace player::core::events
