#pragma once

#include <cstdint>

namespace player::platform {

struct BootDiagReport {
    const char* resetReasonText = "Unknown";
    uint32_t consecutiveAbnormalBoots = 0U;
    bool safeModeRecommended = false;
    bool wokeFromDeepSleep = false;
};

// Captures ESP32-S3 reset reason and tracks RTC crash loops (auto-safe-mode after 3 faults).
class BootDiagnostics {
public:
    static constexpr uint32_t kSafeModeThreshold = 3U;
    static constexpr uint64_t kHealthyUptimeResetMs = 60000ULL;

    static BootDiagReport RecordBoot();
    static void MarkHealthyIfReady(uint64_t uptimeMs);
    static const char* CurrentResetReasonText();
};

}  // namespace player::platform
