#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "shell/AppContracts.hpp"
#include "workbench/UiScreenFactory.hpp"

namespace player::presentation {

struct MusicModuleCallbacks {
    std::function<void()> onOpenNowPlaying;
    std::function<void()> onShuffleSongs;
    std::function<void(MusicMenuAction)> onMenuAction;
};

// Built-in Music app module: implements IMediaSession ("music") and exposes 3 Home slot providers
// (music.now_playing, music.shuffle_all, music.library). Non-copyable / non-movable.
class MusicAppModule final : public IAppModule, public IMediaSession {
public:
    MusicAppModule(UiFactoryContext& uiCtx, MusicModuleCallbacks callbacks);
    ~MusicAppModule() override;

    MusicAppModule(const MusicAppModule&) = delete;
    MusicAppModule& operator=(const MusicAppModule&) = delete;
    MusicAppModule(MusicAppModule&&) = delete;
    MusicAppModule& operator=(MusicAppModule&&) = delete;

    // IAppModule
    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass layout) const override;
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                            std::function<void()> onBack) override;
    std::vector<IHomeSlotProvider*> SlotProviders() override;
    IMediaSession* MediaSession() override { return this; }

    // IMediaSession
    const char* SessionId() const override { return "music"; }
    bool IsActive() const override { return true; }
    bool IsPlaying() const override;
    void HandlePlayPause() override;
    void HandleNext() override;
    void HandlePrev() override;
    void HandleSeekRelativeMs(int64_t deltaMs) override;

private:
    struct Impl;
    UiFactoryContext& uiCtx_;
    MusicModuleCallbacks callbacks_;
    AppTileDescriptor desc_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace player::presentation
