#pragma once

#include <lvgl.h>

#include <cstdint>
#include <string>

#include "WindowsInternalStorage.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/workout/WorkoutService.hpp"
#include "core/App.hpp"
#include "domain/settings/UserSettings.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsViewState.hpp"
#include "workout/WorkoutViewState.hpp"

namespace player::desktop {

struct LiveStates {
    presentation::MusicViewState music{};
    presentation::WorkoutViewState workout = presentation::WorkoutViewState::CreateSeeded();
    presentation::SettingsViewState settings{};
};

struct SimDeviceState {
    bool headphonesConnected = false;
    bool batteryCharging = false;
    uint8_t batteryPercent = 100;
    bool batteryOverride = false;
};

struct HomeTelemetryCache {
    std::string clockText = "--:--";
    std::string dateText;
    uint32_t internalUsedKb = 0U;
    uint32_t internalTotalKb = 16U * 1024U;
    uint32_t sdUsedKb = 0U;
    uint32_t sdTotalKb = 0U;
};

inline constexpr const char* kUiStatePath = "app_data/ui_state.cfg";

void SetLogCapture(core::LogCapture* capture);
int16_t GetLocalUtcOffsetMinutes();
void SaveLastTopScreen(platform::IInternalStorage& storage, const std::string& screenName);
std::string LoadLastTopScreen(platform::IInternalStorage& storage);
uint8_t NextBatteryLevel(uint8_t current);
core::LogTimestamp MakeWallClockTimestamp();
core::WallClockTime MakeUtcWallClock();
std::string FormatWallClockText(bool use24h, core::ClockTimezone tz, int16_t manualOffsetMin);
void LvglLogPrintCb(lv_log_level_t level, const char* buf);
void LogInfo(const char* tag, const std::string& msg);
std::string FormatLocalDateShort();
void RefreshHomeStorageCache(const platform::WindowsInternalStorage& internalStorage,
                             const platform::WindowsRemovableStorage& sdStorage,
                             HomeTelemetryCache& cache);
std::string FormatHudTitle(const core::App& app, const platform::WindowsPowerManager& power,
                           const platform::WindowsRemovableStorage& sdStorage,
                           const SimDeviceState& simDevice,
                           const presentation::MusicPresenter& musicPresenter,
                           core::UiStyle style);

}  // namespace player::desktop
