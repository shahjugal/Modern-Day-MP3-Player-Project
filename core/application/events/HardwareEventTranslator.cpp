#include "application/events/HardwareEventTranslator.hpp"

#include <algorithm>

#include "application/events/SystemBus.hpp"

namespace player::core::events {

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

int HardwareEventTranslator::ButtonIndex(RawHwSource src) {
    switch (src) {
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

void HardwareEventTranslator::SeedPowerHeldAtBoot(bool held) {
    buttons_[7].ignoreUntilRelease = held;
    buttons_[7].lastRaw = held;
    buttons_[7].lastStable = held;
}

void HardwareEventTranslator::SeedDetectStates(bool sdMounted, bool headphonesConnected,
                                               bool charging, uint8_t batteryPercent) {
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

void HardwareEventTranslator::UpdateDetect(DetectState& st, bool rawActive, uint64_t nowMs) {
    if (rawActive != st.lastRaw) {
        st.lastRaw = rawActive;
        st.rawChangedMs = nowMs;
        st.pending = (st.lastRaw != st.lastStable);
    }
}

void HardwareEventTranslator::Ingest(const RawHwEvent& raw, SystemBus& bus) {
    const int btnIdx = ButtonIndex(raw.source);
    if (btnIdx >= 0) {
        ButtonState& b = buttons_[btnIdx];
        const bool pressed = (raw.value != 0);
        if (pressed != b.lastRaw) {
            b.lastRaw = pressed;
            b.rawChangedMs = raw.timestampMs;
        }
        return;
    }

    switch (raw.source) {
        case RawHwSource::RotaryDelta:
            rotaryAccum_ += raw.value;
            while (rotaryAccum_ >= rotaryCountsPerStep_) {
                bus.Publish(SystemEvent::MakeInput(platform::InputEvent::RotateCW,
                                                   raw.timestampMs));
                rotaryAccum_ -= rotaryCountsPerStep_;
            }
            while (rotaryAccum_ <= -rotaryCountsPerStep_) {
                bus.Publish(SystemEvent::MakeInput(platform::InputEvent::RotateCCW,
                                                   raw.timestampMs));
                rotaryAccum_ += rotaryCountsPerStep_;
            }
            break;

        case RawHwSource::HeadphoneDetect:
            UpdateDetect(hpDetect_, raw.value != 0, raw.timestampMs);
            break;

        case RawHwSource::ChargeDetect:
            UpdateDetect(chargeDetect_, raw.value != 0, raw.timestampMs);
            break;

        case RawHwSource::SdCardDetect:
            UpdateDetect(sdDetect_, raw.value != 0, raw.timestampMs);
            break;

        case RawHwSource::BatteryPercent:
            pendingBatteryPct_ =
                static_cast<uint8_t>(std::clamp<int32_t>(raw.value, 0, 100));
            pendingBatteryMs_ = raw.timestampMs;
            hasPendingBattery_ = true;
            break;

        case RawHwSource::NormalizedInput:
            bus.Publish(SystemEvent::MakeInput(static_cast<platform::InputEvent>(raw.value),
                                               raw.timestampMs));
            break;

        case RawHwSource::SdFaultOverride:
            bus.Publish(SystemEvent::MakeSdStatus((raw.value & 0x01) != 0,
                                                  (raw.value & 0x02) != 0, raw.timestampMs));
            break;

        case RawHwSource::ClockSync:
            bus.Publish(SystemEvent::MakeClockSync(
                raw.i64Value, static_cast<int16_t>(std::clamp<int32_t>(raw.aux, -840, 840)),
                raw.timestampMs));
            break;

        default:
            break;
    }
}

void HardwareEventTranslator::Tick(uint64_t nowMs, SystemBus& bus) {
    for (ButtonState& b : buttons_) {
        if (b.lastRaw != b.lastStable && (nowMs - b.rawChangedMs) >= buttonDebounceMs_) {
            b.lastStable = b.lastRaw;
            if (b.ignoreUntilRelease) {
                if (!b.lastStable) {
                    b.ignoreUntilRelease = false;
                }
                continue;
            }
            if (b.lastStable) {
                b.pressedMs = nowMs;
                b.longFired = false;
            } else if (!b.longFired) {
                bus.Publish(SystemEvent::MakeInput(b.shortEv, nowMs));
            }
        }
        if (!b.ignoreUntilRelease && b.lastStable && b.hasLong && !b.longFired &&
            (nowMs - b.pressedMs) >= static_cast<uint64_t>(longPressMs_)) {
            b.longFired = true;
            bus.Publish(SystemEvent::MakeInput(b.longEv, nowMs));
        }
    }

    if (hpDetect_.pending && (nowMs - hpDetect_.rawChangedMs) >= detectDebounceMs_) {
        hpDetect_.pending = false;
        if (hpDetect_.lastRaw != hpDetect_.lastStable) {
            hpDetect_.lastStable = hpDetect_.lastRaw;
            bus.Publish(SystemEvent::MakeSimple(hpDetect_.lastStable
                                                    ? SystemEventKind::HeadphonesInserted
                                                    : SystemEventKind::HeadphonesRemoved,
                                                EventSeverity::Info, nowMs));
        }
    }

    if (chargeDetect_.pending && (nowMs - chargeDetect_.rawChangedMs) >= detectDebounceMs_) {
        chargeDetect_.pending = false;
        if (chargeDetect_.lastRaw != chargeDetect_.lastStable) {
            chargeDetect_.lastStable = chargeDetect_.lastRaw;
            if (chargeDetect_.lastStable) {
                lowBatteryFired_ = false;
            }
            bus.Publish(SystemEvent::MakeSimple(chargeDetect_.lastStable
                                                    ? SystemEventKind::ChargingStarted
                                                    : SystemEventKind::ChargingStopped,
                                                EventSeverity::Info, nowMs));
        }
    }

    if (sdDetect_.pending && (nowMs - sdDetect_.rawChangedMs) >= detectDebounceMs_) {
        sdDetect_.pending = false;
        if (sdDetect_.lastRaw != sdDetect_.lastStable) {
            sdDetect_.lastStable = sdDetect_.lastRaw;
            bus.Publish(SystemEvent::MakeSimple(
                sdDetect_.lastStable ? SystemEventKind::SdInserted : SystemEventKind::SdRemoving,
                sdDetect_.lastStable ? EventSeverity::Info : EventSeverity::Critical, nowMs));
        }
    }

    if (hasPendingBattery_) {
        hasPendingBattery_ = false;
        if (pendingBatteryPct_ != lastReportedBatteryPct_) {
            lastReportedBatteryPct_ = pendingBatteryPct_;
            bus.Publish(SystemEvent::MakeBattery(SystemEventKind::BatteryChanged,
                                                 lastReportedBatteryPct_, EventSeverity::Info,
                                                 pendingBatteryMs_));
        }
        if (lastReportedBatteryPct_ > kLowBatteryThresholdPct || chargeDetect_.lastStable) {
            lowBatteryFired_ = false;
        } else if (!lowBatteryFired_) {
            lowBatteryFired_ = true;
            const EventSeverity sev =
                (lastReportedBatteryPct_ <= 5U) ? EventSeverity::Critical : EventSeverity::Warning;
            bus.Publish(SystemEvent::MakeBattery(SystemEventKind::LowBattery,
                                                 lastReportedBatteryPct_, sev, pendingBatteryMs_));
        }
    }
}

}  // namespace player::core::events
