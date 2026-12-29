#pragma once

#include "shell/AppHost.hpp"
#include "shell/AppRegistry.hpp"

namespace player::firmware {

inline bool OpenFirmwareAppById(const char* appId, const presentation::AppRegistry& registry,
                                presentation::IAppHost& appHost) {
    return registry.LaunchApp(appId, appHost);
}

}  // namespace player::firmware
