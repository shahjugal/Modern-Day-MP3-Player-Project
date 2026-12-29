#include "WindowsSystemStats.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

namespace player::platform {
namespace {

#ifdef _WIN32
uint64_t FileTimeToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32U) |
           static_cast<uint64_t>(ft.dwLowDateTime);
}
#endif

}  // namespace

WindowsSystemStats::WindowsSystemStats() {
#ifdef _WIN32
    SYSTEM_INFO sysInfo{};
    GetSystemInfo(&sysInfo);
    processorCount_ = std::max<uint32_t>(1U, static_cast<uint32_t>(sysInfo.dwNumberOfProcessors));
#endif
}

SystemStats WindowsSystemStats::Sample() const {
    SystemStats stats{};
    stats.hasLiveHardwareStats = false;
    stats.hasGpu = false;
    stats.gpuUsagePercent = 0;

#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        stats.processRamUsedBytes = static_cast<uint64_t>(pmc.WorkingSetSize);
        stats.hasProcessStats = true;
    }

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        stats.systemRamTotalBytes = static_cast<uint64_t>(mem.ullTotalPhys);
        stats.systemRamUsedBytes =
            static_cast<uint64_t>(mem.ullTotalPhys - mem.ullAvailPhys);
        stats.hasProcessStats = true;
    }

    FILETIME ftNow{};
    FILETIME ftCreate{};
    FILETIME ftExit{};
    FILETIME ftKernel{};
    FILETIME ftUser{};
    GetSystemTimeAsFileTime(&ftNow);
    if (GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernel, &ftUser)) {
        const uint64_t nowWall = FileTimeToU64(ftNow);
        const uint64_t nowProc = FileTimeToU64(ftKernel) + FileTimeToU64(ftUser);
        // Sample delta at >= 400 ms intervals (FILETIME units are 100 ns).
        constexpr uint64_t kMinDeltaTicks = 4000000ULL;
        std::lock_guard<std::mutex> lock(statsMutex_);
        if (!hasBaseline_) {
            prevWallTicks_ = nowWall;
            prevProcTicks_ = nowProc;
            hasBaseline_ = true;
        } else if (nowWall > prevWallTicks_ && (nowWall - prevWallTicks_) >= kMinDeltaTicks) {
            const uint64_t wallDelta = nowWall - prevWallTicks_;
            const uint64_t procDelta = (nowProc >= prevProcTicks_) ? (nowProc - prevProcTicks_) : 0;
            const double pct =
                (static_cast<double>(procDelta) /
                 (static_cast<double>(wallDelta) * static_cast<double>(processorCount_))) *
                100.0;
            cachedCpuPercent_ = static_cast<uint8_t>(std::clamp(pct, 0.0, 100.0));
            prevWallTicks_ = nowWall;
            prevProcTicks_ = nowProc;
        }
        stats.cpuUsagePercent = cachedCpuPercent_;
    }
#endif

    return stats;
}

}  // namespace player::platform
