#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "application/events/SystemBus.hpp"
#include "application/settings/SettingsManager.hpp"
#include "common/components/IStatusBar.hpp"
#include "core/App.hpp"
#include "platform/IInput.hpp"
#include "platform/IPowerManager.hpp"
#include "shell/AppRegistry.hpp"

namespace player::presentation {

struct VolumeStepResult {
    uint8_t nextPercent = 0U;
    bool atLimit = false;
};

// Shared OS shell policy helpers used identically by ESP32-S3 firmware and desktop simulator.
// Completely independent of concrete apps (Music, Workout, Settings).
VolumeStepResult ComputeAdjustedVolume(uint8_t currentPercent, platform::InputEvent ev,
                                       uint8_t stepPercent, uint8_t maxVolumeCap);
std::string FormatShellClockText(int64_t epochSecUtc, const core::UserSettings& cfg,
                                 int16_t localTzOffsetMin);
void SyncStatusBarFromSystemState(const core::events::SystemStateSnapshot& st, IStatusBar& bar);

struct ShellHostBindings {
    core::events::SystemBus* bus = nullptr;
    core::App* app = nullptr;
    platform::IPowerManager* power = nullptr;
    core::SettingsManager* settings = nullptr;
    MediaSessionRouter* mediaRouter = nullptr;
    IStatusBar** activeBarPtr = nullptr;

    // When true, Safety/Service subscribers also handle PowerShort/PowerLong, sleep veto,
    // volume step/cap math, MediaSessionRouter dispatch, and forwarding nav InputEvents.
    bool handleInputEvents = false;

    std::function<bool()> isSdMounted;
    std::function<void()> onBeforeSdUnmount;
    std::function<void()> onRequestSdMount;
    std::function<void()> onSdMountedUi;
    std::function<void()> onSdRemovedUi;
    std::function<void(bool readOnly, bool full)> onSdStatusChanged;
    std::function<void(bool connected, bool pausedOnUnplug)> onHeadphonesChanged;
    std::function<void(bool charging, uint8_t batteryPct)> onChargingChanged;
    std::function<void(uint8_t batteryPct)> onBatteryChanged;
    std::function<void(uint8_t batteryPct)> onLowBattery;
    std::function<void(int64_t epochSecUtc, int16_t tzOffsetMin)> onClockSynced;
    std::function<void(platform::InputEvent)> onForwardInput;
    std::function<void(bool displayOn)> onPowerToggled;
    std::function<void(bool displayOn)> onDisplayAwakeChanged;
    std::function<void()> onShutdownRequested;
    std::function<void(uint8_t nextVol)> onExternalVolumeChanged;
    std::function<void(uint8_t nextVol, bool atLimit)> onVolumeChanged;
    std::function<void(platform::InputEvent)> onMediaKey;
    std::function<void(platform::InputEvent)> onSleepIgnoredKey;
    std::function<void(const core::events::SystemEvent&)> onSysEventLogged;
};

// Shared OS-layer coordinator binding SystemBus (Safety -> Service -> Ui) to OS services,
// active IMediaSession lifecycle hooks, and UI chrome without depending on concrete apps.
class ShellHostController {
public:
    ShellHostController() = default;
    ~ShellHostController();

    ShellHostController(const ShellHostController&) = delete;
    ShellHostController& operator=(const ShellHostController&) = delete;

    void Attach(ShellHostBindings bindings);
    void Detach();

private:
    static bool OnSafetyEvent(const core::events::SystemEvent& ev, void* user);
    static bool OnServiceEvent(const core::events::SystemEvent& ev, void* user);
    static bool OnUiEvent(const core::events::SystemEvent& ev, void* user);

    ShellHostBindings b_{};
    core::events::SystemBus::ListenerHandle safetyHandle_ = 0U;
    core::events::SystemBus::ListenerHandle serviceHandle_ = 0U;
    core::events::SystemBus::ListenerHandle uiHandle_ = 0U;
    bool lastPausedOnUnplug_ = false;
};

}  // namespace player::presentation
