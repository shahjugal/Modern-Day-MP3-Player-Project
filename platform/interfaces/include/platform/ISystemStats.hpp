#pragma once

#include <cstdint>

namespace player::platform {

// Hardware telemetry contract for Device Info / Developer profiling
// (comparing themes, wallpapers, Glass vs Solid, and GIFs).
// On ESP32-S3 (Phase 6), implement using heap_caps_get_* (Internal SRAM / PSRAM) and FreeRTOS
// idle-task CPU %. ESP32-S3 has no GPU so hasGpu stays false.
struct SystemStats {
    uint64_t internalRamUsedBytes = 0;
    uint64_t internalRamTotalBytes = 0;
    uint64_t psramUsedBytes = 0;
    uint64_t psramTotalBytes = 0;
    uint64_t processRamUsedBytes = 0;
    uint64_t systemRamUsedBytes = 0;
    uint64_t systemRamTotalBytes = 0;
    uint8_t cpuUsagePercent = 0;
    bool hasLiveHardwareStats = false;
    bool hasProcessStats = false;
    bool hasGpu = false;
    uint8_t gpuUsagePercent = 0;
    // ESP32-S3 live hardware profiling fields (populated when hasLiveHardwareStats == true).
    uint32_t audioUnderruns = 0;
    uint32_t audioPumpMaxUs = 0;
    uint32_t uiTaskStackFreeBytes = 0;
    uint32_t audioTaskStackFreeBytes = 0;
    uint32_t ioTaskStackFreeBytes = 0;
    const char* resetReason = "";
};

class ISystemStats {
public:
    virtual ~ISystemStats() = default;
    virtual SystemStats Sample() const = 0;
};

}  // namespace player::platform
