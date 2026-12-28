#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "FirmwareContext.hpp"
#include "application/events/RawHwEvent.hpp"

namespace player::firmware {

inline void EmitRawEvent(FirmwareContext& ctx, const core::events::RawHwSource source,
                         const int32_t value, const uint64_t nowMs) {
    core::events::RawHwEvent rawEvent{};
    rawEvent.source = source;
    rawEvent.value = value;
    rawEvent.timestampMs = nowMs;
    ctx.hwTranslator.Ingest(rawEvent, ctx.sysBus);
    ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
}

inline uint8_t NextSimulatedBatteryLevel(const uint8_t currentPercent) {
    static constexpr std::array<uint8_t, 5> kLevels = {100U, 50U, 15U, 5U, 84U};
    for (std::size_t levelIndex = 0U; levelIndex < kLevels.size(); ++levelIndex) {
        if (currentPercent == kLevels[levelIndex]) {
            return kLevels[(levelIndex + 1U) % kLevels.size()];
        }
    }
    return 84U;
}

inline void PollFirmwareInputs(FirmwareContext& ctx, const uint64_t nowMs) {
    ctx.input.PollHardware(nowMs, ctx.hwTranslator, ctx.sysBus);
    bool wantSdMounted = false;
    if (ctx.sdStorage.PollCardDetectDesired(wantSdMounted)) {
        EmitRawEvent(ctx, core::events::RawHwSource::SdCardDetect, wantSdMounted ? 1 : 0, nowMs);
    }
#if PLAYER_BOARD_PROFILE_QEMU
    if (ctx.toggleSdRequested.exchange(false, std::memory_order_acq_rel)) {
        const bool nextMounted = !ctx.sdStorage.IsMounted();
        EmitRawEvent(ctx, core::events::RawHwSource::SdCardDetect, nextMounted ? 1 : 0, nowMs);
    }
    if (ctx.toggleHpRequested.exchange(false, std::memory_order_acq_rel)) {
        ctx.simHeadphones = !ctx.simHeadphones;
        EmitRawEvent(ctx, core::events::RawHwSource::HeadphoneDetect, ctx.simHeadphones ? 1 : 0,
                     nowMs);
    }
    if (ctx.toggleChargeRequested.exchange(false, std::memory_order_acq_rel)) {
        ctx.simCharging = !ctx.simCharging;
        ctx.power.SetExternalTelemetry(ctx.simBatteryPct, ctx.simCharging);
        EmitRawEvent(ctx, core::events::RawHwSource::ChargeDetect, ctx.simCharging ? 1 : 0, nowMs);
    }
    if (ctx.cycleBatteryRequested.exchange(false, std::memory_order_acq_rel)) {
        ctx.simBatteryPct = NextSimulatedBatteryLevel(ctx.simBatteryPct);
        ctx.power.SetExternalTelemetry(ctx.simBatteryPct, ctx.simCharging);
        EmitRawEvent(ctx, core::events::RawHwSource::BatteryPercent,
                     static_cast<int32_t>(ctx.simBatteryPct), nowMs);
    }
#endif
}

}  // namespace player::firmware
