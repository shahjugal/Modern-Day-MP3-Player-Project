#include "shell/AppRegistry.hpp"

#include <algorithm>
#include <cstring>

#include "common/navigation/Navigator.hpp"
#include "shell/AppHost.hpp"

namespace player::presentation {

void IAppModule::Launch(IAppHost& host) {
    if (auto screen = MakeRootScreen(host.CurrentStyle(), [&host]() { host.Pop(); })) {
        host.Push(std::move(screen));
    }
}

NavigatorAppHost::NavigatorAppHost(Navigator& navigator, const AppRegistry& registry,
                                   std::function<core::UiStyle()> styleGetter)
    : navigator_(navigator), registry_(registry), styleGetter_(std::move(styleGetter)) {}

core::UiStyle NavigatorAppHost::CurrentStyle() const {
    return styleGetter_ ? styleGetter_() : core::UiStyle::Classic;
}

void NavigatorAppHost::Push(std::unique_ptr<IScreen> screen) {
    if (screen != nullptr) {
        navigator_.QueuePush(std::move(screen));
    }
}

void NavigatorAppHost::Pop() {
    navigator_.QueuePop();
}

void NavigatorAppHost::ReplaceTop(std::unique_ptr<IScreen> screen) {
    if (screen != nullptr) {
        navigator_.QueueReplaceTop(std::move(screen));
    }
}

void NavigatorAppHost::LaunchApp(const char* appId) {
    registry_.LaunchApp(appId, *this);
}

bool AppRegistry::RegisterSlotProviderInternal(IHomeSlotProvider* provider) {
    if (provider == nullptr) {
        return false;
    }
    const std::string& id = provider->Describe().id;
    if (id.empty() || FindSlotProviderById(id.c_str()) != nullptr) {
        return false;
    }
    providers_.push_back(provider);
    return true;
}

bool AppRegistry::RegisterModule(IAppModule* module) {
    if (module == nullptr) {
        return false;
    }
    const std::string& id = module->Describe().id;
    if (id.empty() || FindModuleById(id.c_str()) != nullptr) {
        return false;
    }
    modules_.push_back(module);
    for (IHomeSlotProvider* p : module->SlotProviders()) {
        RegisterSlotProviderInternal(p);
    }
    return true;
}

bool AppRegistry::RegisterSystemSlotProvider(IHomeSlotProvider* provider) {
    return RegisterSlotProviderInternal(provider);
}

IAppModule* AppRegistry::FindModuleById(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (IAppModule* m : modules_) {
        if (m != nullptr && std::strcmp(m->Describe().id.c_str(), id) == 0) {
            return m;
        }
    }
    return nullptr;
}

bool AppRegistry::LaunchApp(const char* id, IAppHost& host) const {
    IAppModule* mod = FindModuleById(id);
    if (mod == nullptr) {
        return false;
    }
    mod->Launch(host);
    return true;
}

IHomeSlotProvider* AppRegistry::FindSlotProviderById(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (IHomeSlotProvider* p : providers_) {
        if (p != nullptr && std::strcmp(p->Describe().id.c_str(), id) == 0) {
            return p;
        }
    }
    return nullptr;
}

std::vector<IHomeSlotProvider*> AppRegistry::ListProvidersForSize(HomeSlotSize size) const {
    std::vector<IHomeSlotProvider*> out;
    for (IHomeSlotProvider* p : providers_) {
        if (p != nullptr && p->Describe().SupportsSize(size)) {
            out.push_back(p);
        }
    }
    return out;
}

void MediaSessionRouter::ClaimSession(IMediaSession* session) {
    if (session == nullptr) {
        return;
    }
    stack_.erase(std::remove(stack_.begin(), stack_.end(), session), stack_.end());
    stack_.push_back(session);
}

void MediaSessionRouter::ReleaseSession(IMediaSession* session) {
    if (session == nullptr) {
        return;
    }
    stack_.erase(std::remove(stack_.begin(), stack_.end(), session), stack_.end());
}

IMediaSession* MediaSessionRouter::ActiveSession() const {
    for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
        if (*it != nullptr && (*it)->IsActive()) {
            return *it;
        }
    }
    return defaultSession_;
}

bool MediaSessionRouter::Dispatch(platform::InputEvent event, int64_t seekStepMs) {
    IMediaSession* target = ActiveSession();
    if (target == nullptr) {
        return false;
    }
    using platform::InputEvent;
    switch (event) {
        case InputEvent::PlayPause:
            target->HandlePlayPause();
            return true;
        case InputEvent::Next:
            target->HandleNext();
            return true;
        case InputEvent::Prev:
            target->HandlePrev();
            return true;
        case InputEvent::NextLong:
            target->HandleSeekRelativeMs(seekStepMs);
            return true;
        case InputEvent::PrevLong:
            target->HandleSeekRelativeMs(-seekStepMs);
            return true;
        default:
            return false;
    }
}

bool MediaSessionRouter::NotifyAudioRouteLost(const bool pauseIfPlaying) {
    IMediaSession* target = ActiveSession();
    return (target != nullptr) ? target->OnAudioRouteLost(pauseIfPlaying) : false;
}

void MediaSessionRouter::NotifyAudioRouteRestored(const bool autoPlay) {
    IMediaSession* target = ActiveSession();
    if (target != nullptr) {
        target->OnAudioRouteRestored(autoPlay);
    }
}

void MediaSessionRouter::NotifyStorageMounted() {
    if (IMediaSession* target = ActiveSession()) {
        target->OnStorageMounted();
    }
}

void MediaSessionRouter::NotifyStorageRemoved() {
    if (IMediaSession* target = ActiveSession()) {
        target->OnStorageRemoved();
    }
}

}  // namespace player::presentation
