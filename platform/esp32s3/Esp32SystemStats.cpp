#include "Esp32SystemStats.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include "BootDiagnostics.hpp"
#include "Esp32I2sAudio.hpp"
#include "esp_heap_caps.h"

namespace player::platform {
namespace {

uint32_t SumIdleRuntimeTicks(const std::vector<TaskStatus_t>& statuses, UBaseType_t count) {
    uint32_t idleSum = 0U;
    for (UBaseType_t idx = 0; idx < count; ++idx) {
        const char* name = statuses[idx].pcTaskName;
        if (name != nullptr && std::strncmp(name, "IDLE", 4) == 0) {
            idleSum += statuses[idx].ulRunTimeCounter;
        }
    }
    return idleSum;
}

}  // namespace

SystemStats Esp32SystemStats::Sample() const {
    SystemStats stats{};
    stats.hasLiveHardwareStats = true;
    stats.hasProcessStats = false;
    stats.hasGpu = false;
    stats.gpuUsagePercent = 0U;

    const size_t intTotal = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    const size_t intFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    stats.internalRamTotalBytes = static_cast<uint64_t>(intTotal);
    stats.internalRamUsedBytes = static_cast<uint64_t>(intTotal > intFree ? intTotal - intFree : 0U);

    const size_t psTotal = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t psFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    stats.psramTotalBytes = static_cast<uint64_t>(psTotal);
    stats.psramUsedBytes = static_cast<uint64_t>(psTotal > psFree ? psTotal - psFree : 0U);

#if configGENERATE_RUN_TIME_STATS
    const UBaseType_t capacity = uxTaskGetNumberOfTasks() + 4U;
    std::vector<TaskStatus_t> statuses(capacity);
    uint32_t totalRuntime = 0U;
    const UBaseType_t taskCount = uxTaskGetSystemState(statuses.data(), capacity, &totalRuntime);
    std::lock_guard<std::mutex> lock(statsMutex_);
    if (taskCount > 0U) {
        const uint32_t idleSum = SumIdleRuntimeTicks(statuses, taskCount);
        const uint32_t dtTotal = totalRuntime - prevTotalTicks_;
        if (!hasBaseline_) {
            prevIdleTicks_ = idleSum;
            prevTotalTicks_ = totalRuntime;
            hasBaseline_ = true;
        } else if (dtTotal >= 500000U && dtTotal < 0x80000000U) {
            const uint32_t dtIdle = idleSum - prevIdleTicks_;
            // Compute in 64-bit to avoid overflow after ~42.9 s of accumulated idle time.
            const uint64_t idlePct = std::min<uint64_t>(
                100ULL,
                (static_cast<uint64_t>(dtIdle) * 100ULL) /
                    (static_cast<uint64_t>(dtTotal) * static_cast<uint64_t>(portNUM_PROCESSORS)));
            cachedCpuPct_ = static_cast<uint8_t>(100ULL - idlePct);
            prevIdleTicks_ = idleSum;
            prevTotalTicks_ = totalRuntime;
        }
    }
    stats.cpuUsagePercent = cachedCpuPct_;
#endif

    stats.uiTaskStackFreeBytes = uiStackFreeBytes_.load(std::memory_order_relaxed);
    stats.audioTaskStackFreeBytes = audioStackFreeBytes_.load(std::memory_order_relaxed);
    stats.ioTaskStackFreeBytes = ioStackFreeBytes_.load(std::memory_order_relaxed);
    const Esp32I2sAudio* aud = audio_.load(std::memory_order_acquire);
    stats.audioUnderruns = (aud != nullptr) ? aud->UnderrunCount() : 0U;
    stats.audioPumpMaxUs = audioPumpMaxUs_.load(std::memory_order_relaxed);
    stats.resetReason = BootDiagnostics::CurrentResetReasonText();
    return stats;
}

}  // namespace player::platform
