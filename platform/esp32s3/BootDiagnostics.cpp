#include "BootDiagnostics.hpp"

#include "esp_attr.h"
#include "esp_system.h"

namespace player::platform {
namespace {

constexpr uint32_t kRtcMagic = 0x4D504244U;  // "MPBD"

RTC_NOINIT_ATTR uint32_t g_rtcMagic;
RTC_NOINIT_ATTR uint32_t g_crashStreak;
const char* g_cachedReason = "Unknown";
bool g_clearedThisBoot = false;

const char* MapResetReason(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:
            return "PowerOn";
        case ESP_RST_EXT:
            return "ExtPin";
        case ESP_RST_SW:
            return "Software";
        case ESP_RST_PANIC:
            return "Panic";
        case ESP_RST_INT_WDT:
            return "IntWDT";
        case ESP_RST_TASK_WDT:
            return "TaskWDT";
        case ESP_RST_WDT:
            return "OtherWDT";
        case ESP_RST_DEEPSLEEP:
            return "DeepSleepWake";
        case ESP_RST_BROWNOUT:
            return "Brownout";
        case ESP_RST_SDIO:
            return "SDIO";
        default:
            return "Unknown";
    }
}

bool IsAbnormalReset(esp_reset_reason_t reason) {
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT ||
           reason == ESP_RST_WDT || reason == ESP_RST_BROWNOUT;
}

}  // namespace

BootDiagReport BootDiagnostics::RecordBoot() {
    const esp_reset_reason_t reason = esp_reset_reason();
    g_cachedReason = MapResetReason(reason);
    g_clearedThisBoot = false;

    if (g_rtcMagic != kRtcMagic) {
        g_rtcMagic = kRtcMagic;
        g_crashStreak = 0U;
    }

    if (IsAbnormalReset(reason)) {
        ++g_crashStreak;
    } else {
        g_crashStreak = 0U;
    }

    BootDiagReport report{};
    report.resetReasonText = g_cachedReason;
    report.consecutiveAbnormalBoots = g_crashStreak;
    report.safeModeRecommended = (g_crashStreak >= kSafeModeThreshold);
    report.wokeFromDeepSleep = (reason == ESP_RST_DEEPSLEEP);
    return report;
}

void BootDiagnostics::MarkHealthyIfReady(uint64_t uptimeMs) {
    if (g_clearedThisBoot || uptimeMs < kHealthyUptimeResetMs) {
        return;
    }
    g_clearedThisBoot = true;
    g_crashStreak = 0U;
}

const char* BootDiagnostics::CurrentResetReasonText() {
    return g_cachedReason;
}

}  // namespace player::platform
