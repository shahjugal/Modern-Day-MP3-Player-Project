#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "shell/AppContracts.hpp"

namespace player::presentation {

struct IAppHost;
struct UiFactoryContext;
enum class MusicCategory;
enum class MusicMenuAction;

struct MusicModuleCallbacks {
    std::function<void()> onOpenNowPlaying;
    std::function<void()> onShuffleSongs;
    std::function<void(MusicMenuAction)> onMenuAction;
};

// Built-in Music app module: implements IMediaSession ("music"), owns Music screen routing via
// IAppHost, and exposes 3 Home slot providers (music.now_playing, music.shuffle_all,
// music.library). Non-copyable / non-movable.
class MusicAppModule final : public IAppModule, public IMediaSession {
public:
    MusicAppModule(UiFactoryContext& uiCtx, MusicModuleCallbacks callbacks = {});
    ~MusicAppModule() override;

    MusicAppModule(const MusicAppModule&) = delete;
    MusicAppModule& operator=(const MusicAppModule&) = delete;
    MusicAppModule(MusicAppModule&&) = delete;
    MusicAppModule& operator=(MusicAppModule&&) = delete;

    void AttachHost(IAppHost* host) { host_ = host; }

    // Internal Music routes (executed through the attached IAppHost).
    void OpenNowPlaying();
    void OpenLibrary(MusicCategory category, const std::string& filter = {});
    void OpenPlaylistPicker();
    void ShuffleAndOpenNowPlaying();
    void HandleMenuAction(MusicMenuAction action);

    // IAppModule
    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass layout) const override;
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                            std::function<void()> onBack) override;
    void Launch(IAppHost& host) override;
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
    bool OnAudioRouteLost(bool pauseIfPlaying) override;
    void OnAudioRouteRestored(bool autoPlay) override;
    void OnStorageMounted() override;
    void OnStorageRemoved() override;

private:
    struct Impl;
    UiFactoryContext& uiCtx_;
    IAppHost* host_ = nullptr;
    MusicModuleCallbacks callbacks_;
    AppTileDescriptor desc_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace player::presentation
