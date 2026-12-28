#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "FirmwareContext.hpp"
#include "application/events/RawHwEvent.hpp"

namespace player::firmware {

inline void PollFirmwareInputs(FirmwareContext& ctx, uint64_t nowMs) {
    ctx.input.PollHardware(nowMs, ctx.hwTranslator, ctx.sysBus);
    bool wantSdMounted = false;
    if (ctx.sdStorage.PollCardDetectDesired(wantSdMounted)) {
        core::events::RawHwEvent sdRaw{};
        sdRaw.source = core::events::RawHwSource::SdCardDetect;
        sdRaw.value = wantSdMounted ? 1 : 0;
        sdRaw.timestampMs = nowMs;
        ctx.hwTranslator.Ingest(sdRaw, ctx.sysBus);
        ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    }
#if PLAYER_BOARD_PROFILE_QEMU
    if (ctx.toggleSdRequested.exchange(false, std::memory_order_acq_rel)) {
        const bool nextMounted = !ctx.sdStorage.IsMounted();
        core::events::RawHwEvent sdRaw{};
        sdRaw.source = core::events::RawHwSource::SdCardDetect;
        sdRaw.value = nextMounted ? 1 : 0;
        sdRaw.timestampMs = nowMs;
        ctx.hwTranslator.Ingest(sdRaw, ctx.sysBus);
        ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    }
    if (ctx.toggleHpRequested.exchange(false, std::memory_order_acq_rel)) {
        ctx.simHeadphones = !ctx.simHeadphones;
        core::events::RawHwEvent hpRaw{};
        hpRaw.source = core::events::RawHwSource::HeadphoneDetect;
        hpRaw.value = ctx.simHeadphones ? 1 : 0;
        hpRaw.timestampMs = nowMs;
        ctx.hwTranslator.Ingest(hpRaw, ctx.sysBus);
        ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    }
    if (ctx.toggleChargeRequested.exchange(false, std::memory_order_acq_rel)) {
        ctx.simCharging = !ctx.simCharging;
        ctx.power.SetExternalTelemetry(ctx.simBatteryPct, ctx.simCharging);
        core::events::RawHwEvent chgRaw{};
        chgRaw.source = core::events::RawHwSource::ChargeDetect;
        chgRaw.value = ctx.simCharging ? 1 : 0;
        chgRaw.timestampMs = nowMs;
        ctx.hwTranslator.Ingest(chgRaw, ctx.sysBus);
        ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    }
    if (ctx.cycleBatteryRequested.exchange(false, std::memory_order_acq_rel)) {
        static constexpr uint8_t kLevels[] = {100U, 50U, 15U, 5U, 84U};
        uint8_t nextPct = 84U;
        for (std::size_t i = 0U; i < 5U; ++i) {
            if (ctx.simBatteryPct == kLevels[i]) {
                nextPct = kLevels[(i + 1U) % 5U];
                break;
            }
        }
        ctx.simBatteryPct = nextPct;
        ctx.power.SetExternalTelemetry(ctx.simBatteryPct, ctx.simCharging);
        core::events::RawHwEvent batRaw{};
        batRaw.source = core::events::RawHwSource::BatteryPercent;
        batRaw.value = static_cast<int32_t>(ctx.simBatteryPct);
        batRaw.timestampMs = nowMs;
        ctx.hwTranslator.Ingest(batRaw, ctx.sysBus);
        ctx.hwTranslator.Tick(nowMs, ctx.sysBus);
    }
#endif
}

}  // namespace player::firmware
