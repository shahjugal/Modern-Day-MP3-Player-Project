#include "DesktopShellHelpers.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <vector>

#include "shell/ShellHostController.hpp"

namespace player::desktop {
using namespace player::presentation;
namespace {

std::atomic<core::LogCapture*> s_logCapture{nullptr};

}  // namespace

void SetLogCapture(core::LogCapture* capture) {
    s_logCapture.store(capture, std::memory_order_release);
}

int16_t GetLocalUtcOffsetMinutes() {
    const std::time_t now = std::time(nullptr);
    if (now <= 0) {
        return 0;
    }
    std::tm localTm{};
    std::tm utcTm{};
#if defined(_WIN32)
    if (localtime_s(&localTm, &now) != 0 || gmtime_s(&utcTm, &now) != 0) {
        return 0;
    }
#else
    if (localtime_r(&now, &localTm) == nullptr || gmtime_r(&now, &utcTm) == nullptr) {
        return 0;
    }
#endif
    const int64_t localDay = player::core::DaysFromCivil(
        localTm.tm_year + 1900, static_cast<unsigned>(localTm.tm_mon + 1),
        static_cast<unsigned>(localTm.tm_mday));
    const int64_t utcDay = player::core::DaysFromCivil(
        utcTm.tm_year + 1900, static_cast<unsigned>(utcTm.tm_mon + 1),
        static_cast<unsigned>(utcTm.tm_mday));
    const int64_t localMin = localDay * 1440LL + localTm.tm_hour * 60LL + localTm.tm_min;
    const int64_t utcMin = utcDay * 1440LL + utcTm.tm_hour * 60LL + utcTm.tm_min;
    return static_cast<int16_t>(std::clamp<int64_t>(localMin - utcMin, -840LL, 840LL));
}


void SaveLastTopScreen(player::platform::IInternalStorage& storage, const std::string& screenName) {
    if (screenName.empty()) {
        return;
    }
    std::vector<uint8_t> bytes(screenName.begin(), screenName.end());
    storage.WriteFileAtomic(kUiStatePath, bytes);
}

std::string LoadLastTopScreen(player::platform::IInternalStorage& storage) {
    std::vector<uint8_t> bytes;
    if (storage.ReadFile(kUiStatePath, bytes, 64U) != player::platform::StorageError::Ok) {
        return {};
    }
    return std::string(bytes.begin(), bytes.end());
}

uint8_t NextBatteryLevel(uint8_t current) {
    static constexpr uint8_t kLevels[] = {100, 75, 50, 25, 15, 5};
    for (std::size_t i = 0; i < 6; ++i) {
        if (current >= kLevels[i]) {
            return kLevels[(i + 1U) % 6U];
        }
    }
    return 100;
}


player::core::LogTimestamp MakeWallClockTimestamp() {
    player::core::LogTimestamp ts{};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_s(&local, &now) == 0) {
        ts.hasWallClock = true;
        ts.year = static_cast<uint16_t>(local.tm_year + 1900);
        ts.month = static_cast<uint8_t>(local.tm_mon + 1);
        ts.day = static_cast<uint8_t>(local.tm_mday);
        ts.hour = static_cast<uint8_t>(local.tm_hour);
        ts.minute = static_cast<uint8_t>(local.tm_min);
        ts.second = static_cast<uint8_t>(local.tm_sec);
    }
    return ts;
}

std::string FormatWallClockText(bool use24h, player::core::ClockTimezone tz,
                                int16_t manualOffsetMin) {
    player::core::UserSettings tmp{};
    tmp.clock_24h = use24h;
    tmp.clock_timezone = tz;
    tmp.clock_manual_offset_min = manualOffsetMin;
    return FormatShellClockText(static_cast<int64_t>(std::time(nullptr)), tmp,
                                GetLocalUtcOffsetMinutes());
}

void LvglLogPrintCb(lv_log_level_t level, const char* buf) {
    core::LogCapture* capture = s_logCapture.load(std::memory_order_acquire);
    if (capture == nullptr || buf == nullptr) {
        return;
    }
    player::core::LogLevel mapped = player::core::LogLevel::Info;
    if (level == LV_LOG_LEVEL_ERROR) {
        mapped = player::core::LogLevel::Error;
    } else if (level == LV_LOG_LEVEL_WARN) {
        mapped = player::core::LogLevel::Warn;
    }
    std::string msg(buf);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) {
        msg.pop_back();
    }
    capture->Log(mapped, "LVGL", msg);
}

void LogInfo(const char* tag, const std::string& msg) {
    core::LogCapture* capture = s_logCapture.load(std::memory_order_acquire);
    if (capture != nullptr) {
        capture->Info(tag, msg);
    } else {
        std::printf("[%s] %s\n", tag, msg.c_str());
        std::fflush(stdout);
    }
}



std::string FormatLocalDateShort() {
    const std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#ifdef _WIN32
    if (localtime_s(&tmBuf, &now) != 0) {
        return {};
    }
#else
    if (localtime_r(&now, &tmBuf) == nullptr) {
        return {};
    }
#endif
    char buf[32]{};
    if (std::strftime(buf, sizeof(buf), "%a, %b %d", &tmBuf) == 0) {
        return {};
    }
    return buf;
}

void RefreshHomeStorageCache(const player::platform::WindowsInternalStorage& internalStorage,
                             const player::platform::WindowsRemovableStorage& sdStorage,
                             HomeTelemetryCache& cache) {
    const auto intInfo = internalStorage.GetInfo();
    cache.internalTotalKb = static_cast<uint32_t>(intInfo.total_bytes / 1024ULL);
    cache.internalUsedKb = static_cast<uint32_t>(intInfo.used_bytes / 1024ULL);
    const auto sdInfo = sdStorage.GetInfo();
    cache.sdTotalKb = sdInfo.available ? static_cast<uint32_t>(sdInfo.total_bytes / 1024ULL) : 0U;
    cache.sdUsedKb = sdInfo.available ? static_cast<uint32_t>(sdInfo.used_bytes / 1024ULL) : 0U;
}


std::string FormatHudTitle(const player::core::App& app,
                           const player::platform::WindowsPowerManager& power,
                           const player::platform::WindowsRemovableStorage& sdStorage,
                           const SimDeviceState& simDevice,
                           const MusicPresenter& musicPresenter, player::core::UiStyle style) {
    const auto& s = app.State();
    const char* sdState =
        player::platform::WindowsRemovableStorage::FormatHudStatus(sdStorage.GetInfo());
    const char* displayText = "ON";
    if (power.State() == player::platform::PowerState::Off) {
        displayText = "OFF";
    } else if (power.State() == player::platform::PowerState::Sleep) {
        displayText = "SLEEP";
    }
    std::string title = "Modern Player [" + std::to_string(s.displayProfile.width) + "x" +
                        std::to_string(s.displayProfile.height) + " " +
                        player::core::DisplayProfile::LayoutClassName(s.displayProfile.layoutClass) +
                        " " + player::core::ToString(style) +
                        "] | Display: " + displayText +
                        " | SD: " + sdState +
                        " | HP: " + (simDevice.headphonesConnected ? "IN" : "OUT") +
                        " | BAT: " + std::to_string(simDevice.batteryPercent) + "%" +
                        (simDevice.batteryCharging ? " CHG" : "") +
                        " | Vol: " + std::to_string(s.volumePercent) + "%";
    const auto playState = musicPresenter.PlaybackState();
    if (playState == player::core::PlaybackState::Playing) {
        title += " | PLAY";
    } else if (playState == player::core::PlaybackState::Paused) {
        title += " | PAUSE";
    }
    return title;
}

// TEMPORARY preview delay so each boot stage and spinner animation can be inspected.

player::core::WallClockTime MakeUtcWallClock() {
    const std::time_t now = std::time(nullptr);
    if (now <= 0) {
        return player::core::WallClockTime{false, 0U};
    }
    return player::core::WallClockTime{true, static_cast<uint64_t>(now)};
}

}  // namespace player::desktop
