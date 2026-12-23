#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "platform/IInput.hpp"
#include "shell/AppContracts.hpp"

namespace player::presentation {

// Compile-time static registry of built-in app modules and app/system Home slot providers.
// Non-owning: modules and providers must outlive the registry and any mounted WorkbenchHomeScreen.
class AppRegistry {
public:
    bool RegisterModule(IAppModule* module);
    bool RegisterSystemSlotProvider(IHomeSlotProvider* provider);

    const std::vector<IAppModule*>& Modules() const { return modules_; }
    const std::vector<IHomeSlotProvider*>& SlotProviders() const { return providers_; }

    IAppModule* FindModuleById(const char* id) const;
    IHomeSlotProvider* FindSlotProviderById(const char* id) const;
    std::vector<IHomeSlotProvider*> ListProvidersForSize(HomeSlotSize size) const;

private:
    bool RegisterSlotProviderInternal(IHomeSlotProvider* provider);

    std::vector<IAppModule*> modules_;
    std::vector<IHomeSlotProvider*> providers_;
};

// Routes global hardware transport keys (PlayPause, Next, Prev, Seek) to the active
// media session using a LIFO claim stack with safe pointer-based release.
class MediaSessionRouter {
public:
    void RegisterDefault(IMediaSession* session) { defaultSession_ = session; }
    void ClaimSession(IMediaSession* session);
    void ReleaseSession(IMediaSession* session);

    IMediaSession* ActiveSession() const;
    bool Dispatch(platform::InputEvent event, int64_t seekStepMs);

private:
    IMediaSession* defaultSession_ = nullptr;
    std::vector<IMediaSession*> stack_;
};

}  // namespace player::presentation
