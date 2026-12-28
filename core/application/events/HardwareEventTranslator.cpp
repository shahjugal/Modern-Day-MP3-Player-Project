#include "application/events/HardwareEventTranslator.hpp"

#include <algorithm>

#include "application/events/SystemBus.hpp"

namespace player::core::events {
bool HardwareEventTranslator::DebounceDetectTransition(DetectState& state,
                                                       const uint64_t nowMs,
                                                       const uint64_t debounceMs,
                                                       bool& outNewStable) {
    if (!state.pending || (nowMs - state.rawChangedMs) < debounceMs) {
        return false;
    }
    state.pending = false;
    if (state.lastRaw == state.lastStable) {
        return false;
    }
    state.lastStable = state.lastRaw;
    outNewStable = state.lastStable;
    return true;
}

HardwareEventTranslator::HardwareEventTranslator() {
    buttons_[0] = {platform::InputEvent::Select, platform::InputEvent::SelectLong, true};
    buttons_[1] = {platform::InputEvent::Back, platform::InputEvent::BackLong, true};
    buttons_[2] = {platform::InputEvent::PlayPause, platform::InputEvent::PlayPause, false};
    buttons_[3] = {platform::InputEvent::Next, platform::InputEvent::NextLong, true};
    buttons_[4] = {platform::InputEvent::Prev, platform::InputEvent::PrevLong, true};
    buttons_[5] = {platform::InputEvent::VolUp, platform::InputEvent::VolUpLong, true};
    buttons_[6] = {platform::InputEvent::VolDown, platform::InputEvent::VolDownLong, true};
    buttons_[7] = {platform::InputEvent::PowerShort, platform::InputEvent::PowerLong, true};
}

int HardwareEventTranslator::ButtonIndex(const RawHwSource source) {
    switch (source) {
        case RawHwSource::BtnSelect: return 0;
        case RawHwSource::BtnBack: return 1;
        case RawHwSource::BtnPlayPause: return 2;
        case RawHwSource::BtnNext: return 3;
        case RawHwSource::BtnPrev: return 4;
        case RawHwSource::BtnVolUp: return 5;
        case RawHwSource::BtnVolDown: return 6;
        case RawHwSource::BtnPower: return 7;
        default: return -1;
    }
}

void HardwareEventTranslator::SeedPowerHeldAtBoot(const bool held) {
    buttons_[7].ignoreUntilRelease = held;
    buttons_[7].lastRaw = held;
    buttons_[7].lastStable = held;
}

void HardwareEventTranslator::SeedDetectStates(const bool sdMounted, const bool headphonesConnected,
                                               const bool charging, const uint8_t batteryPercent) {
    sdDetect_.lastStable = sdMounted;
    sdDetect_.lastRaw = sdMounted;
    sdDetect_.pending = false;

    hpDetect_.lastStable = headphonesConnected;
    hpDetect_.lastRaw = headphonesConnected;
    hpDetect_.pending = false;

    chargeDetect_.lastStable = charging;
    chargeDetect_.lastRaw = charging;
    chargeDetect_.pending = false;

    lastReportedBatteryPct_ = std::min<uint8_t>(batteryPercent, 100U);
    pendingBatteryPct_ = lastReportedBatteryPct_;
    hasPendingBattery_ = false;
    lowBatteryFired_ = (lastReportedBatteryPct_ <= kLowBatteryThresholdPct && !charging);
}

void HardwareEventTranslator::UpdateDetect(DetectState& detectState, const bool rawActive,
                                           const uint64_t nowMs) {
    if (rawActive == detectState.lastRaw) {
        return;
    }
    detectState.lastRaw = rawActive;
    detectState.rawChangedMs = nowMs;
    detectState.pending = (detectState.lastRaw != detectState.lastStable);
}

void HardwareEventTranslator::Ingest(const RawHwEvent& rawEvent, SystemBus& bus) {
    const int buttonIdx = ButtonIndex(rawEvent.source);
    if (buttonIdx >= 0) {
        ButtonState& button = buttons_[buttonIdx];
        const bool isPressed = (rawEvent.value != 0);
        if (isPressed != button.lastRaw) {
            button.lastRaw = isPressed;
            button.rawChangedMs = rawEvent.timestampMs;
        }
        return;
    }

    switch (rawEvent.source) {
        case RawHwSource::RotaryDelta:
            rotaryAccum_ += rawEvent.value;
            while (rotaryAccum_ >= rotaryCountsPerStep_) {
                bus.Publish(
                    SystemEvent::MakeInput(platform::InputEvent::RotateCW, rawEvent.timestampMs));
                rotaryAccum_ -= rotaryCountsPerStep_;
            }
            while (rotaryAccum_ <= -rotaryCountsPerStep_) {
                bus.Publish(
                    SystemEvent::MakeInput(platform::InputEvent::RotateCCW, rawEvent.timestampMs));
                rotaryAccum_ += rotaryCountsPerStep_;
            }
            break;

        case RawHwSource::HeadphoneDetect:
            UpdateDetect(hpDetect_, rawEvent.value != 0, rawEvent.timestampMs);
            break;

        case RawHwSource::ChargeDetect:
            UpdateDetect(chargeDetect_, rawEvent.value != 0, rawEvent.timestampMs);
            break;

        case RawHwSource::SdCardDetect:
            UpdateDetect(sdDetect_, rawEvent.value != 0, rawEvent.timestampMs);
            break;

        case RawHwSource::BatteryPercent:
            pendingBatteryPct_ = static_cast<uint8_t>(std::clamp<int32_t>(rawEvent.value, 0, 100));
            pendingBatteryMs_ = rawEvent.timestampMs;
            hasPendingBattery_ = true;
            break;

        case RawHwSource::NormalizedInput:
            bus.Publish(SystemEvent::MakeInput(static_cast<platform::InputEvent>(rawEvent.value),
                                               rawEvent.timestampMs));
            break;

        case RawHwSource::SdFaultOverride:
            bus.Publish(SystemEvent::MakeSdStatus((rawEvent.value & 0x01) != 0,
                                                  (rawEvent.value & 0x02) != 0,
                                                  rawEvent.timestampMs));
            break;

        case RawHwSource::ClockSync:
            bus.Publish(SystemEvent::MakeClockSync(
                rawEvent.i64Value,
                static_cast<int16_t>(std::clamp<int32_t>(rawEvent.aux, -840, 840)),
                rawEvent.timestampMs));
            break;

        default:
            break;
    }
}

void HardwareEventTranslator::TickSingleButton(ButtonState& button, const uint64_t nowMs,
                                               const uint64_t debounceMs,
                                               const uint64_t longPressMs, SystemBus& bus) {
    const bool debounceElapsed =
        (button.lastRaw != button.lastStable) && ((nowMs - button.rawChangedMs) >= debounceMs);
    if (debounceElapsed) {
        button.lastStable = button.lastRaw;
        if (button.ignoreUntilRelease) {
            button.ignoreUntilRelease = button.lastStable;
            return;
        }
        if (button.lastStable) {
            button.pressedMs = nowMs;
            button.longFired = false;
        } else if (!button.longFired) {
            bus.Publish(SystemEvent::MakeInput(button.shortEv, nowMs));
        }
    }
    const bool shouldFireLong = !button.ignoreUntilRelease && button.lastStable && button.hasLong &&
                                !button.longFired && ((nowMs - button.pressedMs) >= longPressMs);
    if (shouldFireLong) {
        button.longFired = true;
        bus.Publish(SystemEvent::MakeInput(button.longEv, nowMs));
    }
}

void HardwareEventTranslator::Tick(const uint64_t nowMs, SystemBus& bus) {
    for (ButtonState& button : buttons_) {
        TickSingleButton(button, nowMs, buttonDebounceMs_, longPressMs_, bus);
    }

    bool newStable = false;
    if (DebounceDetectTransition(hpDetect_, nowMs, detectDebounceMs_, newStable)) {
        const SystemEventKind kind = newStable ? SystemEventKind::HeadphonesInserted
                                               : SystemEventKind::HeadphonesRemoved;
        bus.Publish(SystemEvent::MakeSimple(kind, EventSeverity::Info, nowMs));
    }
    if (DebounceDetectTransition(chargeDetect_, nowMs, detectDebounceMs_, newStable)) {
        if (newStable) {
            lowBatteryFired_ = false;
        }
        const SystemEventKind kind =
            newStable ? SystemEventKind::ChargingStarted : SystemEventKind::ChargingStopped;
        bus.Publish(SystemEvent::MakeSimple(kind, EventSeverity::Info, nowMs));
    }
    if (DebounceDetectTransition(sdDetect_, nowMs, detectDebounceMs_, newStable)) {
        const SystemEventKind kind =
            newStable ? SystemEventKind::SdInserted : SystemEventKind::SdRemoving;
        const EventSeverity severity = newStable ? EventSeverity::Info : EventSeverity::Critical;
        bus.Publish(SystemEvent::MakeSimple(kind, severity, nowMs));
    }

    if (!hasPendingBattery_) {
        return;
    }
    hasPendingBattery_ = false;
    if (pendingBatteryPct_ != lastReportedBatteryPct_) {
        lastReportedBatteryPct_ = pendingBatteryPct_;
        bus.Publish(SystemEvent::MakeBattery(SystemEventKind::BatteryChanged,
                                             lastReportedBatteryPct_, EventSeverity::Info,
                                             pendingBatteryMs_));
    }
    if (lastReportedBatteryPct_ > kLowBatteryThresholdPct || chargeDetect_.lastStable) {
        lowBatteryFired_ = false;
        return;
    }
    if (!lowBatteryFired_) {
        lowBatteryFired_ = true;
        const EventSeverity severity =
            (lastReportedBatteryPct_ <= 5U) ? EventSeverity::Critical : EventSeverity::Warning;
        bus.Publish(SystemEvent::MakeBattery(SystemEventKind::LowBattery, lastReportedBatteryPct_,
                                             severity, pendingBatteryMs_));
    }
}

}  // namespace player::core::events
