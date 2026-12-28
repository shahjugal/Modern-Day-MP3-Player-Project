#pragma once

#include <string>

#include "WindowsPowerManager.hpp"
#include "application/settings/SettingsManager.hpp"
#include "common/components/IStatusBar.hpp"
#include "core/App.hpp"
#include "platform/IInput.hpp"
#include "shell/AppRegistry.hpp"

namespace player::desktop {

struct PendingUiTasks {
    bool styleSwitch = false;
    player::core::UiStyle requestedStyle = player::core::UiStyle::Classic;
    bool rebuildCache = false;
    bool clearCache = false;
    bool exportLogs = false;
    bool clearLogs = false;
    bool exportWorkoutJson = false;
    bool exportWorkoutCsv = false;
    bool cancelWorkoutExport = false;
    bool powerOff = false;
    bool powerOn = false;
    std::string wakeToast;
};

bool IsWakeNavigationKey(player::platform::InputEvent event);
bool IsTransportOrVolumeEvent(player::platform::InputEvent event);
bool IsVolumeEvent(player::platform::InputEvent event);
bool InterceptPowerAndWake(player::platform::InputEvent event,
                           player::platform::WindowsPowerManager& power, player::core::App& app,
                           bool pocketKeyLock, PendingUiTasks& pending);
void HandleGlobalTransport(player::platform::InputEvent event,
                           player::presentation::MediaSessionRouter& mediaRouter,
                           const player::core::SettingsManager& settingsManager,
                           player::presentation::IStatusBar& activeBar);

}  // namespace player::desktop
