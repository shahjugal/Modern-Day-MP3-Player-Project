#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "application/music/ArtworkPolicy.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "music/layouts/INowPlayingLayout.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

class NowPlayingScreen final : public IScreen {
public:
    using OpenQueueCallback = std::function<void()>;

    NowPlayingScreen(Theme& theme, MusicViewState& state, OpenQueueCallback onOpenQueue,
                     MusicPresenter* presenter = nullptr);
    ~NowPlayingScreen() override;

    std::string Title() const override { return "Now Playing"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

private:
    void HandleAction(NowPlayingAction action);
    void ApplyTrackAndModeText();
    void ApplyLiveArtwork(const TrackInfo& track);
    void ClearLiveArtwork();
    void ApplyGradientBackdrop(uint32_t primaryHex, uint32_t secondaryHex, uint8_t overlayOpa);
    void StartAmbientTimer(uint32_t basePrimaryHex, uint32_t baseSecondaryHex);
    void StopAmbientTimer();
    void UpdateGifPlaybackState();
    void CreateLiveCoverImage(const void* src);
    void CreateLiveBgGif(const std::string& lvglPath);

    static void AmbientTimerCb(lv_timer_t* timer);

    Theme& theme_;
    MusicViewState& state_;
    OpenQueueCallback onOpenQueue_;
    MusicPresenter* presenter_ = nullptr;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_group_t* group_ = nullptr;
    std::unique_ptr<INowPlayingLayout> layout_;
    NowPlayingWidgets widgets_{};
    lv_obj_t* bgHost_ = nullptr;
    lv_obj_t* bgGif_ = nullptr;
    lv_obj_t* coverImg_ = nullptr;
    lv_timer_t* ambientTimer_ = nullptr;
    uint32_t ambientPhase_ = 0;
    uint32_t ambientPrimaryHex_ = 0x161B26U;
    uint32_t ambientSecondaryHex_ = 0x0B0E14U;
    std::vector<uint8_t> coverBytes_;
    struct CoverDscStorage;
    std::unique_ptr<CoverDscStorage> coverDsc_;

    std::size_t savedFocusIndex_ = 1;  // Default focus on Play/Pause
    std::size_t lastTrackIdx_ = static_cast<std::size_t>(-1);
    uint32_t lastTrackId_ = 0;
    uint32_t lastElapsedSec_ = static_cast<uint32_t>(-1);
    bool lastPlaying_ = false;
    bool lastShuffle_ = false;
    RepeatMode lastRepeat_ = RepeatMode::Off;
    ArtworkBgTier lastTier_ = ArtworkBgTier::Fallback;
    bool lastAnimEnabled_ = true;
    bool lastSdAvailable_ = true;
    bool lastDisplayAwake_ = true;
    bool lastLiveGifLoaded_ = false;
    std::string lastStatus_;
    bool hasSynced_ = false;
};

}  // namespace player::presentation
