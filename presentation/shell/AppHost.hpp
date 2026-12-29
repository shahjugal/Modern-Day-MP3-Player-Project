#pragma once

#include <functional>
#include <memory>

#include "common/navigation/IScreen.hpp"
#include "domain/settings/UserSettings.hpp"

namespace player::presentation {

class AppRegistry;
class Navigator;

// OS capability interface exposed to app modules so apps own their internal screen routing
// without coupling to desktop simulator or ESP32-S3 firmware hosts.
struct IAppHost {
    virtual ~IAppHost() = default;

    virtual core::UiStyle CurrentStyle() const = 0;
    virtual void Push(std::unique_ptr<IScreen> screen) = 0;
    virtual void Pop() = 0;
    virtual void ReplaceTop(std::unique_ptr<IScreen> screen) = 0;
    virtual void LaunchApp(const char* appId) = 0;
};

// Standard Navigator + AppRegistry implementation shared by desktop and ESP32-S3 hosts.
class NavigatorAppHost final : public IAppHost {
public:
    NavigatorAppHost(Navigator& navigator, const AppRegistry& registry,
                     std::function<core::UiStyle()> styleGetter);

    core::UiStyle CurrentStyle() const override;
    void Push(std::unique_ptr<IScreen> screen) override;
    void Pop() override;
    void ReplaceTop(std::unique_ptr<IScreen> screen) override;
    void LaunchApp(const char* appId) override;

private:
    Navigator& navigator_;
    const AppRegistry& registry_;
    std::function<core::UiStyle()> styleGetter_;
};

}  // namespace player::presentation
