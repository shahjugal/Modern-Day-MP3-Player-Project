#pragma once

#include <cstdint>
#include <type_traits>

namespace player::core::events {

enum class RawHwSource : uint8_t {
    BtnSelect = 0,
    BtnBack,
    BtnPlayPause,
    BtnNext,
    BtnPrev,
    BtnVolUp,
    BtnVolDown,
    BtnPower,
    RotaryDelta,
    HeadphoneDetect,
    ChargeDetect,
    SdCardDetect,
    BatteryPercent,
    NormalizedInput,   // Pre-translated platform::InputEvent (UART / SDL keyboard).
    SdFaultOverride,   // value bit0 = readOnly, bit1 = simulatedFull.
    ClockSync,         // i64Value = UTC epoch seconds, aux = local tz offset minutes.
};

// Trivially copyable POD record safe for FreeRTOS xQueueSendFromISR() and lock-free rings.
struct RawHwEvent {
    RawHwSource source = RawHwSource::BtnSelect;
    int32_t value = 0;
    int32_t aux = 0;
    int64_t i64Value = 0;
    uint64_t timestampMs = 0U;
};

static_assert(std::is_trivially_copyable<RawHwEvent>::value,
              "RawHwEvent must remain trivially copyable for ISR queues");

}  // namespace player::core::events
