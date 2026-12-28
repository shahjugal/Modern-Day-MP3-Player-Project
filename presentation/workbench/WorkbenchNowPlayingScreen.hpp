#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "application/music/ArtworkPolicy.hpp"
#include "common/components/SentinelRing.hpp"
#include "common/navigation/IScreen.hpp"
#include "domain/settings/UserSettings.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsViewState.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

// Full-bleed 3-tier Liquid Glass Now Playing screen supporting 4 selectable layouts
// (Floating Capsule, Bottom Dock, Waveform, Vinyl Split) across all 4 display presets,
// plus inline Queue & Rate and Add to Playlist overlays.
class WorkbenchNowPlayingScreen final : public IScreen {
public:
    WorkbenchNowPlayingScreen(WorkbenchTheme& theme, MusicViewState& state,
                              MusicPresenter* presenter = nullptr,
                              WorkbenchToast* toast = nullptr,
                              std::function<void()> onBack = {},
                              const SettingsViewState* settingsState = nullptr);
    ~WorkbenchNowPlayingScreen() override;

    std::string Title() const override { return "Now Playing"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;
    void OnHide() override;
    void OnShow() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    bool HandleBack() override;
    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void HandleAction(int actionId);
    void HandleRate(uint8_t stars);
    void HandleQueueJump(std::size_t queuePos);
    void HandlePickPlaylist(uint32_t playlistId);
    void HandleSeekRatio(float ratio);
    void ClickFlipSlot(std::size_t slotIndex);
    void ClickPickerPoolSlot(std::size_t slotIndex);
    std::size_t FlipQueuePooledRowCount() const { return flipPool_.size(); }
    std::size_t PlaylistPickerPooledRowCount() const { return pickerPool_.size(); }

private:
    struct CoverStorage;

    core::NowPlayingLayout ActiveLayout() const;
    void BuildSdRemovedCard(lv_obj_t* root);
    void BuildTopBar(lv_obj_t* parent, bool showQueueButton);
    void BuildFlipOverlay(lv_obj_t* parent);
    void BuildPlaylistPickerOverlay(lv_obj_t* parent);

    void BuildFloatingCapsuleBody(lv_obj_t* parent);
    void BuildBottomDockBody(lv_obj_t* parent);
    void BuildWaveformBody(lv_obj_t* parent);
    void BuildVinylSplitBody(lv_obj_t* parent);

    lv_obj_t* BuildArtBox(lv_obj_t* parent, uint16_t sizePx, int32_t radius = 12);
    lv_obj_t* BuildVinylArtGroup(lv_obj_t* parent, uint16_t artSizePx);
    lv_obj_t* BuildSlimScrubber(lv_obj_t* parent, uint32_t fillHex, bool showRemaining);
    lv_obj_t* BuildWaveformScrubber(lv_obj_t* parent, bool compact);
    lv_obj_t* BuildCapsuleTransport(lv_obj_t* parent, bool compact);
    lv_obj_t* BuildDockTransport(lv_obj_t* parent, bool compact);
    lv_obj_t* BuildWaveformTransport(lv_obj_t* parent, bool compact);
    lv_obj_t* BuildVinylTransport(lv_obj_t* parent, bool compact);
    lv_obj_t* BuildShuffleToggle(lv_obj_t* parent, int32_t iconPx);
    lv_obj_t* BuildRepeatToggle(lv_obj_t* parent, int32_t iconPx);
    void BuildMicroActionRow(lv_obj_t* parent);
    void BuildInlineStars(lv_obj_t* parent, bool compact);
    void BuildUpNextCard(lv_obj_t* parent);

    void UpdateDynamicTextAndStates();
    void UpdateProgressVisuals(bool hasTracks, const TrackInfo& track, uint32_t elapsed,
                               uint32_t dur);
    void UpdateTransportAndRatingIcons(bool playChanged, bool shuffleChanged, bool repeatChanged,
                                       bool ratingChanged, uint8_t rating);
    void ApplyArtworkAndBackdrop();
    bool LoadCoverIntoArtBox(const TrackInfo& tr, core::DominantPalette& outPalette);
    void ClearArtwork();
    void CreateGifBackdrop(const std::string& lvglPath);
    void ApplyGradient(uint32_t primaryHex, uint32_t secondaryHex, uint8_t topOpa, uint8_t botOpa);
    void ApplySeamlessScrim(uint8_t topOpa, uint8_t botOpa);
    void StartAmbientTimer(uint32_t primaryHex, uint32_t secondaryHex);
    void StopAmbientTimer();
    void ClearAmbientBars();
    void StartQueueEqTimer();
    void StopQueueEqTimer();
    void CancelTrackTransition();
    void CompleteTrackSwap();
    void HandleTrackTransitionIfNeeded(uint32_t prevId, uint32_t curId, bool animSettingChanged);
    void UpdatePlaybackPausing();
    void RebuildWholeViewPreservingFocus(bool resetFocus);
    void BuildActiveScreenBody(lv_obj_t* fg);
    void FocusPlayButtonIfPresent();
    void RefreshArtBadge(const TrackInfo& track);
    uint64_t ComputeQueueSignature() const;
    static std::string BuildCoverIdentityKey(const TrackInfo& tr);

    static void AmbientTimerCb(lv_timer_t* timer);
    static void QueueEqTimerCb(lv_timer_t* timer);
    static void TrackSwapTimerCb(lv_timer_t* timer);

    WorkbenchTheme& theme_;
    MusicViewState& state_;
    MusicPresenter* presenter_ = nullptr;
    WorkbenchToast* toast_ = nullptr;
    std::function<void()> onBack_;
    const SettingsViewState* settingsState_ = nullptr;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    core::NowPlayingLayout builtLayout_ = core::NowPlayingLayout::BottomDock;
    core::SurfaceStyle builtSurfaceStyle_ = core::SurfaceStyle::Solid;
    core::StatusBarStyle builtStatusBarStyle_ = core::StatusBarStyle::Solid;
    uint32_t builtAccentHex_ = 0U;
    bool builtLightMode_ = false;
    bool builtLargeText_ = false;
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;

    lv_obj_t* bgHost_ = nullptr;
    lv_obj_t* bgGif_ = nullptr;
    lv_obj_t* scrim_ = nullptr;
    lv_obj_t* artBox_ = nullptr;
    lv_obj_t* artImg_ = nullptr;
    lv_obj_t* artPlaceholder_ = nullptr;
    lv_obj_t* artBadge_ = nullptr;
    lv_obj_t* artBadgeLbl_ = nullptr;
    uint16_t artSizePx_ = 0;

    lv_obj_t* queueCountLbl_ = nullptr;
    lv_obj_t* progressBar_ = nullptr;
    lv_obj_t* elapsedLbl_ = nullptr;
    lv_obj_t* remainLbl_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* artistLbl_ = nullptr;
    lv_obj_t* albumLbl_ = nullptr;
    lv_obj_t* genreLbl_ = nullptr;
    lv_obj_t* codecLbl_ = nullptr;
    lv_obj_t* shuffleBtn_ = nullptr;
    lv_obj_t* shuffleIcon_ = nullptr;
    lv_obj_t* shuffleDot_ = nullptr;
    lv_obj_t* shuffleTextLbl_ = nullptr;
    lv_obj_t* playBtn_ = nullptr;
    lv_obj_t* playIcon_ = nullptr;
    lv_obj_t* repeatBtn_ = nullptr;
    lv_obj_t* repeatIcon_ = nullptr;
    lv_obj_t* repeatTextLbl_ = nullptr;
    std::array<lv_obj_t*, 5> starBtns_{};
    std::array<lv_obj_t*, 5> starIcons_{};
    static constexpr std::size_t kWaveBarCount = 28;
    std::array<lv_obj_t*, kWaveBarCount> waveBars_{};
    static constexpr std::size_t kAmbientBarCount = 22;
    std::array<lv_obj_t*, kAmbientBarCount> ambientBars_{};
    int32_t bgHeightPx_ = 294;
    bool hasDecodedCover_ = false;
    bool useDarkPlayGlyph_ = false;
    bool showRemainingTime_ = true;

    lv_timer_t* ambientTimer_ = nullptr;
    lv_timer_t* queueEqTimer_ = nullptr;
    struct FlipQueueRow {
        lv_obj_t* btn = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* eqWrap = nullptr;
        std::array<lv_obj_t*, 3> eqBars{};
        lv_obj_t* durLbl = nullptr;
        int32_t boundQueuePos = -1;
    };
    std::vector<FlipQueueRow> flipPool_;
    SentinelRing flipRing_;
    int32_t flipSelectedRow_ = 0;
    int32_t flipTopRow_ = 0;
    void BindFlipQueueWindow();
    struct PickerPoolRow {
        lv_obj_t* btn = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* rightLbl = nullptr;
        int32_t boundLogicalRow = -1;
        bool boundAccent = false;
    };
    std::vector<PickerPoolRow> pickerPool_;
    SentinelRing pickerRing_;
    lv_obj_t* pickerScrollTrack_ = nullptr;
    lv_obj_t* pickerScrollThumb_ = nullptr;
    int32_t pickerSelectedRow_ = 0;
    int32_t pickerTopRow_ = 0;
    void BindPlaylistPickerWindow();
    std::array<lv_obj_t*, 3> queueEqBars_{};
    uint8_t queueEqPhase_ = 0;
    uint32_t ambientPhase_ = 0;
    uint32_t ambientPrimaryHex_ = 0x161B26U;
    uint32_t ambientSecondaryHex_ = 0x0B0E14U;
    std::unique_ptr<CoverStorage> cover_;

    bool flipped_ = false;
    bool pickingPlaylist_ = false;
    bool pendingRebuild_ = false;
    bool pendingResetFocus_ = false;
    bool builtSdAvailable_ = true;
    uint64_t builtQueueSig_ = 0;
    std::size_t builtQueueCursor_ = 0;
    uint32_t lastTrackId_ = 0;
    bool artAttempted_ = false;
    bool lastAnimEnabled_ = true;
    bool lastDisplayAwake_ = true;
    bool lastGifLoaded_ = false;
    bool seekBarAnim_ = false;
    bool artTransitioning_ = false;
    bool transitionKeepArt_ = false;
    int8_t pendingSkipDir_ = 0;
    int8_t transitionDir_ = 1;
    uint32_t transitionTargetId_ = 0;
    std::size_t lastQueueCursor_ = 0;
    std::size_t lastQueueSize_ = 0;
    std::string lastAlbum_;
    std::string lastCoverKey_;
    lv_timer_t* trackSwapTimer_ = nullptr;
    struct DynamicCache {
        bool valid = false;
        bool hasTracks = false;
        uint32_t trackId = 0;
        uint32_t elapsedSec = 0;
        uint32_t durationSec = 0;
        std::size_t queueCursor = 0;
        std::size_t queueSize = 0;
        bool isPlaying = false;
        bool shuffleEnabled = false;
        RepeatMode repeatMode = RepeatMode::Off;
        uint8_t rating = 0;
        bool gifLoaded = false;
        bool animEnabled = true;
    };
    DynamicCache lastDynamic_{};
    std::size_t savedFocusIndex_ = 2;
};

}  // namespace player::presentation
