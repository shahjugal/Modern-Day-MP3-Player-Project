#pragma once

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <string>

#include "QemuDebugBridge.hpp"
#include "application/workout/WorkoutService.hpp"
#include "domain/settings/UserSettings.hpp"
#include "shell/ShellHostController.hpp"

namespace player::firmware {

inline int16_t GetLocalUtcOffsetMinutes() {
    int16_t qemuTz = 0;
    if (TryGetQemuLocalTzOffset(qemuTz)) {
        return qemuTz;
    }
    const std::time_t now = std::time(nullptr);
    if (now <= 1700000000) {
        return 0;
    }
    struct tm localTm{};
    struct tm utcTm{};
    if (localtime_r(&now, &localTm) == nullptr || gmtime_r(&now, &utcTm) == nullptr) {
        return 0;
    }
    const int64_t localDay = core::DaysFromCivil(localTm.tm_year + 1900,
                                                 static_cast<unsigned>(localTm.tm_mon + 1),
                                                 static_cast<unsigned>(localTm.tm_mday));
    const int64_t utcDay = core::DaysFromCivil(utcTm.tm_year + 1900,
                                               static_cast<unsigned>(utcTm.tm_mon + 1),
                                               static_cast<unsigned>(utcTm.tm_mday));
    const int64_t localMin = localDay * 1440LL + localTm.tm_hour * 60LL + localTm.tm_min;
    const int64_t utcMin = utcDay * 1440LL + utcTm.tm_hour * 60LL + utcTm.tm_min;
    return static_cast<int16_t>(std::clamp<int64_t>(localMin - utcMin, -840LL, 840LL));
}

inline core::WallClockTime MakeUtcWallClock() {
    core::WallClockTime wt{};
    const std::time_t now = std::time(nullptr);
    if (now > 1700000000) {
        wt.epochSecUtc = static_cast<uint64_t>(now);
        wt.hasWallClock = true;
    }
    return wt;
}

inline std::string FormatClockText(const core::UserSettings& cfg) {
    return presentation::FormatShellClockText(static_cast<int64_t>(std::time(nullptr)), cfg,
                                              GetLocalUtcOffsetMinutes());
}

}  // namespace player::firmware
