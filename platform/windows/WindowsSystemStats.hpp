#pragma once

#include <cstdint>
#include <mutex>

#include "platform/ISystemStats.hpp"

namespace player::platform {

// Desktop Windows telemetry provider for Developer diagnostics.
// Samples live process working set, host physical RAM, and delta process CPU%.
// ESP32-S3 Internal SRAM / PSRAM remain target metadata until Phase 6 hardware impl.
class WindowsSystemStats final : public ISystemStats {
public:
    WindowsSystemStats();

    SystemStats Sample() const override;

private:
    uint32_t processorCount_ = 1;
    mutable std::mutex statsMutex_;
    mutable uint64_t prevWallTicks_ = 0;
    mutable uint64_t prevProcTicks_ = 0;
    mutable uint8_t cachedCpuPercent_ = 0;
    mutable bool hasBaseline_ = false;
};

}  // namespace player::platform
