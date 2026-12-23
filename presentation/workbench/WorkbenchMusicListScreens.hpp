#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "common/navigation/IScreen.hpp"
#include "music/ListWindowMetrics.hpp"
#include "music/MusicLibraryScreen.hpp"
#include "music/MusicMenuScreen.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "music/ThumbnailCache.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

// Workbench Music Menu matching modern_ipod_player_ui_mockup_workbench.html.
class WorkbenchMusicMenuScreen final : public IScreen {
public:
    using ActionCallback = std::function<void(MusicMenuAction)>;

    WorkbenchMusicMenuScreen(WorkbenchTheme& theme, MusicViewState& state, ActionCallback onAction,
                             std::function<void()> onBack = {},
                             MusicPresenter* presenter = nullptr);
    ~WorkbenchMusicMenuScreen() override;

    std::string Title() const override { return "Music"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void TriggerRow(std::size_t index);
    void TriggerBack();

private:
    void BuildMenuRows(lv_obj_t* scroll, bool isQvga);
    void BuildSdRemovedCard(lv_obj_t* root);

    WorkbenchTheme& theme_;
    MusicViewState& state_;
    ActionCallback onAction_;
    std::function<void()> onBack_;
    MusicPresenter* presenter_ = nullptr;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::vector<MusicMenuAction> rowActions_;
    bool builtSdAvailable_ = true;
    std::size_t lastTrackCount_ = 0;
    std::size_t lastPlaylistCount_ = 0;
    std::size_t lastRecentCount_ = 0;
    uint32_t lastCurrentTrackId_ = 0;
    std::string lastCurrentTrackTitle_;
    bool lastLightMode_ = false;
    bool lastLargeText_ = false;
    std::size_t savedFocusIndex_ = 0;
};

// Workbench drill-down screen for Playlists, Artists, Albums, Genres, Songs, and Recent.
class WorkbenchMusicLibraryScreen final : public IScreen {
public:
    WorkbenchMusicLibraryScreen(WorkbenchTheme& theme, MusicViewState& state,
                                MusicCategory category, std::string filter = {},
                                MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying = {},
                                MusicLibraryScreen::OpenSubListCallback onOpenSubList = {},
                                MusicPresenter* presenter = nullptr,
                                MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist = {},
                                std::function<void()> onBack = {});
    ~WorkbenchMusicLibraryScreen() override;

    std::string Title() const override;
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void TriggerRow(std::size_t index);
    void TriggerBack();

    // Virtualized track-list controls (continuous O(1)-RAM scrolling up to 100,000+ songs).
    struct VirtualTrackSource {
        uint32_t totalCount = 0;
        bool isGroupRows = false;
        bool allowShuffle = false;
        std::string shuffleLabel;
        std::function<bool(uint32_t index, TrackInfo& out)> fetchAt;
        std::function<void(uint32_t index)> onPlayAt;
        std::function<void()> onShuffle;
    };
    void SetVirtualTrackSource(VirtualTrackSource source);
    void StepVirtualSelection(int32_t delta);
    void ActivateVirtualSelected();
    void ClickVirtualSlot(std::size_t slotIndex);
    void HandleSentinelFocus(int direction);  // -1 = prev, +1 = next
    std::size_t PooledRowWidgetCount() const { return pool_.size(); }
    uint32_t VirtualSelectedRow() const { return static_cast<uint32_t>(selectedRow_); }
    uint32_t VirtualTotalRows() const { return totalVirtualRows_; }

private:
    enum class RowKind {
        Info,
        Shuffle,
        NewPlaylist,
        SubGroup,
        Track,
    };

    struct RowAction {
        RowKind kind = RowKind::Info;
        std::string filter;
        std::size_t trackIndex = 0;
        std::size_t subsetPos = 0;
    };

    struct PooledRow {
        lv_obj_t* btn = nullptr;
        lv_obj_t* thumbBox = nullptr;
        lv_obj_t* thumbImg = nullptr;
        lv_obj_t* thumbFallbackIcon = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* artistLbl = nullptr;
        lv_obj_t* eqWrap = nullptr;
        std::array<lv_obj_t*, 3> eqBars{};
        lv_obj_t* badge = nullptr;
        lv_obj_t* badgeLbl = nullptr;
        lv_obj_t* durLbl = nullptr;
        lv_obj_t* rightBox = nullptr;
        bool isCurrent = false;
        bool isShuffle = false;
        bool hasTrack = false;
        uint32_t boundTrackId = 0;
        int32_t boundLogicalRow = -1;
        bool thumbLoaded = false;
        std::string boundCoverKey;
    };

    void BuildSdRemovedCard(lv_obj_t* root);
    void BuildPlaylistRows(lv_obj_t* scroll, bool isQvga);
    void BuildTrackRows(lv_obj_t* root, bool isQvga);
    void BindVirtualWindow(int decodeBudget);
    void RefreshMetaWindow() const;
    void UpdateVirtualScrollbar();
    void UpdateVirtualRowVisual(PooledRow& row, uint32_t logicalRow, bool isSelected,
                                int& decodeBudget);
    bool FetchTrackForLogicalRow(uint32_t logicalRow, TrackInfo& out) const;
    void AddAccentActionRow(lv_obj_t* scroll, const std::string& label, const std::string& right,
                            const RowAction& action, bool isQvga);
    void StartEqTimer();
    void StopEqTimer();
    static void EqTimerCb(lv_timer_t* timer);

    WorkbenchTheme& theme_;
    MusicViewState& state_;
    MusicCategory category_;
    std::string filter_;
    MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying_;
    MusicLibraryScreen::OpenSubListCallback onOpenSubList_;
    MusicPresenter* presenter_ = nullptr;
    MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist_;
    std::function<void()> onBack_;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::vector<RowAction> actions_;
    struct GroupRowCache {
        std::string name;
        uint32_t trackCount = 0;
        TrackInfo coverTrack{};
    };
    std::vector<GroupRowCache> groupRows_;
    std::vector<std::size_t> subsetIndices_;

    VirtualTrackSource virtualSource_{};
    bool hasVirtualSource_ = false;
    bool isTrackListMode_ = false;
    bool hasShuffleRow_ = false;
    uint32_t totalVirtualRows_ = 0;
    int32_t selectedRow_ = 0;
    int32_t topRow_ = 0;
    bool suppressSentinel_ = false;
    bool isQvga_ = false;
    int32_t thumbSizePx_ = 36;
    lv_obj_t* prevSentinel_ = nullptr;
    lv_obj_t* anchorSentinel_ = nullptr;
    lv_obj_t* nextSentinel_ = nullptr;
    lv_obj_t* vScrollTrack_ = nullptr;
    lv_obj_t* vScrollThumb_ = nullptr;
    std::vector<PooledRow> pool_;
    mutable std::unordered_map<uint32_t, TrackInfo> metaWindow_;
    ThumbnailCache thumbCache_;
    bool pendingThumbDecode_ = false;

    std::array<lv_obj_t*, 3> eqBars_{};
    lv_timer_t* eqTimer_ = nullptr;
    uint8_t eqPhase_ = 0;

    uint32_t lastLibraryVersion_ = 0;
    bool builtSdAvailable_ = true;
    uint32_t lastCurrentTrackId_ = 0;
    bool lastAnimEnabled_ = true;
    bool lastListThumbsEnabled_ = false;
    bool lastIsPlaying_ = false;
    bool lastLightMode_ = false;
    bool lastLargeText_ = false;
    std::size_t savedFocusIndex_ = 0;
};

// Workbench On-The-Go Playlist Creator screen.
class WorkbenchPlaylistPickerScreen final : public IScreen {
public:
    using SavedCallback = std::function<void()>;

    WorkbenchPlaylistPickerScreen(WorkbenchTheme& theme, MusicViewState& state,
                                  MusicPresenter& presenter, WorkbenchToast* toast,
                                  SavedCallback onSaved);
    ~WorkbenchPlaylistPickerScreen() override;

    std::string Title() const override { return "New Playlist"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void TriggerSave();
    void TriggerBack();
    void ToggleTrack(std::size_t trackIndex);
    void HandleSentinelFocus(int direction);
    void ClickPoolSlot(std::size_t slotIndex);
    std::size_t PooledRowWidgetCount() const { return pickerPool_.size(); }

private:
    struct PickerRow {
        lv_obj_t* btn = nullptr;
        lv_obj_t* label = nullptr;
        lv_obj_t* badge = nullptr;
        lv_obj_t* badgeLbl = nullptr;
        int32_t boundLogicalRow = -1;
    };

    std::size_t SelectedCount() const;
    std::vector<uint32_t> SelectedTrackIds() const;
    uint32_t TotalTrackCount() const;
    bool FetchTrackAt(uint32_t idx, TrackInfo& out) const;
    void RefreshMetaWindow() const;
    void BindPickerWindow();
    void RebuildTrackList();

    WorkbenchTheme& theme_;
    MusicViewState& state_;
    MusicPresenter& presenter_;
    WorkbenchToast* toast_ = nullptr;
    SavedCallback onSaved_;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    bool builtSdAvailable_ = true;
    bool lastLightMode_ = false;
    lv_obj_t* saveBtn_ = nullptr;
    lv_obj_t* saveBtnLabel_ = nullptr;
    lv_obj_t* scroll_ = nullptr;
    lv_obj_t* scrollTrack_ = nullptr;
    lv_obj_t* scrollThumb_ = nullptr;
    lv_obj_t* prevSentinel_ = nullptr;
    lv_obj_t* anchorSentinel_ = nullptr;
    lv_obj_t* nextSentinel_ = nullptr;
    std::vector<PickerRow> pickerPool_;
    mutable std::unordered_map<uint32_t, TrackInfo> metaWindow_;
    std::unordered_set<uint32_t> selectedIds_;
    uint32_t totalRows_ = 0;
    int32_t selectedRow_ = 0;  // 0 = Save button, 1..totalRows_ = track rows
    int32_t topRow_ = 0;
    bool suppressSentinel_ = false;
    std::string draftName_;
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation