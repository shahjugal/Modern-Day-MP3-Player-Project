#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchMusicListHelpers.hpp"

namespace player::presentation {
using namespace music_list_helpers;
namespace {

void LibRowDispatch(void* screen, std::size_t index) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->TriggerRow(index);
}

void LibBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->TriggerBack();
}

TrackInfo FindFirstAlbumCover(const std::vector<TrackInfo>& tracks,
                              const std::vector<std::size_t>& matchIdx) {
    for (const std::size_t trackIdx : matchIdx) {
        if (trackIdx >= tracks.size()) {
            continue;
        }
        const TrackInfo& candidate = tracks[trackIdx];
        if (!candidate.coverPath.empty() || candidate.hasEmbeddedArt) {
            return candidate;
        }
    }
    return TrackInfo{};
}

}  // namespace

// ---------------------------------------------------------------------------
// WorkbenchMusicLibraryScreen
// ---------------------------------------------------------------------------

WorkbenchMusicLibraryScreen::WorkbenchMusicLibraryScreen(
    WorkbenchTheme& theme, MusicViewState& state, MusicCategory category, std::string filter,
    MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying,
    MusicLibraryScreen::OpenSubListCallback onOpenSubList, MusicPresenter* presenter,
    MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist, std::function<void()> onBack)
    : theme_(theme),
      state_(state),
      category_(category),
      filter_(std::move(filter)),
      onOpenNowPlaying_(std::move(onOpenNowPlaying)),
      onOpenSubList_(std::move(onOpenSubList)),
      presenter_(presenter),
      onNewPlaylist_(std::move(onNewPlaylist)),
      onBack_(std::move(onBack)) {}

WorkbenchMusicLibraryScreen::~WorkbenchMusicLibraryScreen() {
    DestroyView();
}

std::string WorkbenchMusicLibraryScreen::Title() const {
    uint32_t grpIdx = 0;
    std::string grpName;
    if (ParsePagedGroupFilter(filter_, grpIdx, grpName)) {
        return grpName;
    }
    if (!filter_.empty()) {
        return filter_;
    }
    return MusicViewState::CategoryTitle(category_);
}

void WorkbenchMusicLibraryScreen::SetVirtualTrackSource(VirtualTrackSource source) {
    virtualSource_ = std::move(source);
    hasVirtualSource_ = static_cast<bool>(virtualSource_.fetchAt);
}

void WorkbenchMusicLibraryScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    isQvga_ = (profile.layoutClass == core::LayoutClass::Qvga);
    thumbSizePx_ = isQvga_ ? 30 : 36;
    builtSdAvailable_ = state_.sdAvailable;
    lastLibraryVersion_ = presenter_ != nullptr ? presenter_->LibraryVersion() : 0U;
    lastCurrentTrackId_ =
        (state_.tracks.empty() && !state_.hasActiveTrack) ? 0U : state_.CurrentTrack().id;
    lastAnimEnabled_ = state_.animatedArtworkEnabled;
    lastListThumbsEnabled_ = state_.experimentalListThumbnails;
    lastIsPlaying_ = state_.isPlaying;
    lastLightMode_ = theme_.IsLightMode();
    lastLargeText_ = theme_.IsLargeText();
    isTrackListMode_ = false;
    hasShuffleRow_ = false;
    totalVirtualRows_ = 0;
    for (const PooledRow& row : pool_) {
        motion::CancelTranslate(row.btn);
    }
    pool_.clear();
    metaWindow_.clear();
    ring_.Detach(/*deleteWidgets=*/false);
    vScrollTrack_ = nullptr;
    vScrollThumb_ = nullptr;
    pendingThumbDecode_ = false;
    eqBars_.fill(nullptr);
    focusables_.clear();
    // Clear stale group cache on teardown.
    actions_.clear();
    groupRows_.clear();
    subsetIndices_.clear();

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        BuildSdRemovedCard(root);
        SetFocusIndex(0);
        return;
    }

    const bool showGroups =
        !hasVirtualSource_ && filter_.empty() &&
        (category_ == MusicCategory::Albums || category_ == MusicCategory::Artists ||
         category_ == MusicCategory::Genres);
    const bool showPlaylists =
        !hasVirtualSource_ && filter_.empty() && (category_ == MusicCategory::Playlists);
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    if (showGroups && useDisk) {
        ConfigurePagedGroupSource();
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showGroups) {
        ConfigureInMemoryGroupSource();
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showPlaylists) {
        if (TryConfigurePlaylistVirtualSource()) {
            BuildTrackRows(root, isQvga_);
            return;
        }
        lv_obj_t* scroll =
            MakeScrollColumn(root, isQvga_ ? 6 : 8, isQvga_ ? 4 : 5, lastLightMode_);
        BuildPlaylistRows(scroll, isQvga_);
        SetFocusIndex(savedFocusIndex_);
        return;
    }
    BuildTrackRows(root, isQvga_);
}

void WorkbenchMusicLibraryScreen::ConfigurePagedGroupSource() {
    VirtualTrackSource src{};
    src.isGroupRows = true;
    src.totalCount = presenter_->GroupCount(category_);
    src.fetchAt = [this](uint32_t rowIdx, TrackInfo& out) {
        PagedGroupInfo group{};
        if (!presenter_->FetchPagedGroupAt(category_, rowIdx, group)) {
            return false;
        }
        out.id = (category_ == MusicCategory::Albums) ? group.coverTrackId : 0U;
        out.title = group.name;
        out.artist = PluralizeCount(group.trackCount, "song", "songs");
        out.durationSec = group.trackCount;
        out.coverPath = (category_ == MusicCategory::Albums) ? group.coverPath : std::string{};
        out.hasEmbeddedArt = (category_ == MusicCategory::Albums) && group.hasEmbeddedArt;
        out.hasGif = group.hasGif;
        out.hasCoverColor = group.hasCover || group.hasEmbeddedArt;
        return true;
    };
    src.onPlayAt = [this](uint32_t rowIdx) {
        PagedGroupInfo group{};
        if (onOpenSubList_ && presenter_->FetchPagedGroupAt(category_, rowIdx, group)) {
            onOpenSubList_("#grp:" + std::to_string(rowIdx) + ":" + group.name);
        }
    };
    SetVirtualTrackSource(std::move(src));
}

void WorkbenchMusicLibraryScreen::ConfigureInMemoryGroupSource() {
    std::vector<std::string> names;
    if (category_ == MusicCategory::Albums) {
        names = state_.UniqueAlbums();
    } else if (category_ == MusicCategory::Artists) {
        names = state_.UniqueArtists();
    } else {
        names = state_.UniqueGenres();
    }
    groupRows_.clear();
    groupRows_.reserve(names.size());
    for (const std::string& name : names) {
        const auto matchIdx = state_.TracksMatching(category_, name);
        GroupRowCache entry{};
        entry.name = name;
        entry.trackCount = static_cast<uint32_t>(matchIdx.size());
        if (category_ == MusicCategory::Albums) {
            entry.coverTrack = FindFirstAlbumCover(state_.tracks, matchIdx);
        }
        groupRows_.push_back(std::move(entry));
    }
    VirtualTrackSource src{};
    src.isGroupRows = true;
    src.totalCount = static_cast<uint32_t>(groupRows_.size());
    src.fetchAt = [this](uint32_t rowIdx, TrackInfo& out) {
        if (rowIdx >= groupRows_.size()) {
            return false;
        }
        const GroupRowCache& group = groupRows_[rowIdx];
        out = group.coverTrack;
        out.title = group.name;
        out.artist = PluralizeCount(group.trackCount, "track", "tracks");
        out.durationSec = group.trackCount;
        return true;
    };
    src.onPlayAt = [this](uint32_t rowIdx) {
        if (onOpenSubList_ && rowIdx < groupRows_.size()) {
            onOpenSubList_(groupRows_[rowIdx].name);
        }
    };
    SetVirtualTrackSource(std::move(src));
}

bool WorkbenchMusicLibraryScreen::TryConfigurePlaylistVirtualSource() {
    const std::size_t visCap = ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows;
    if (state_.playlists.size() <= visCap) {
        return false;
    }
    VirtualTrackSource src{};
    src.isGroupRows = true;
    src.totalCount = static_cast<uint32_t>(state_.playlists.size() + 1U);
    src.fetchAt = [this](uint32_t rowIdx, TrackInfo& out) {
        if (rowIdx == 0U) {
            out.title = LV_SYMBOL_PLUS " Create New Playlist";
            out.artist = "On-The-Go";
            return true;
        }
        const auto playlistIdx = static_cast<std::size_t>(rowIdx - 1U);
        if (playlistIdx >= state_.playlists.size()) {
            return false;
        }
        const PlaylistInfo& playlist = state_.playlists[playlistIdx];
        out.title = playlist.name;
        out.artist =
            PluralizeCount(MusicViewState::PlaylistTrackCount(playlist), "song", "songs");
        return true;
    };
    src.onPlayAt = [this](uint32_t rowIdx) {
        if (rowIdx == 0U) {
            if (onNewPlaylist_) {
                onNewPlaylist_();
            }
            return;
        }
        const auto playlistIdx = static_cast<std::size_t>(rowIdx - 1U);
        if (onOpenSubList_ && playlistIdx < state_.playlists.size()) {
            onOpenSubList_(state_.playlists[playlistIdx].name);
        }
    };
    SetVirtualTrackSource(std::move(src));
    return true;
}

void WorkbenchMusicLibraryScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    StopEqTimer();
    eqBars_.fill(nullptr);
    for (const PooledRow& row : pool_) {
        motion::CancelTranslate(row.btn);
    }
    pool_.clear();
    metaWindow_.clear();
    thumbCache_.Clear();
    ring_.Detach(/*deleteWidgets=*/false);
    vScrollTrack_ = nullptr;
    vScrollThumb_ = nullptr;
    isTrackListMode_ = false;
    focusables_.clear();
    // Clear stale group cache on teardown.
    actions_.clear();
    groupRows_.clear();
    subsetIndices_.clear();
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchMusicLibraryScreen::FocusIndex() const {
    if (isTrackListMode_) {
        return static_cast<std::size_t>(std::max<int32_t>(0, selectedRow_));
    }
    return FindFocused(group_, focusables_, savedFocusIndex_);
}

void WorkbenchMusicLibraryScreen::SetFocusIndex(std::size_t index) {
    if (isTrackListMode_) {
        if (totalVirtualRows_ == 0U) {
            selectedRow_ = 0;
            topRow_ = 0;
            savedFocusIndex_ = 0;
            return;
        }
        selectedRow_ = static_cast<int32_t>(
            std::min<std::size_t>(index, static_cast<std::size_t>(totalVirtualRows_ - 1U)));
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalVirtualRows_) - poolSz);
        const int32_t prevTopRow = topRow_;
        if (selectedRow_ < topRow_) {
            topRow_ = selectedRow_;
        } else if (selectedRow_ >= topRow_ + poolSz) {
            topRow_ = selectedRow_ - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
        ring_.SetSelectedRowSilent(static_cast<std::size_t>(selectedRow_));
        BindVirtualWindow(/*decodeBudget=*/4);
        if (topRow_ != prevTopRow && motion::IsEnabled()) {
            const int32_t slidePx = std::clamp<int32_t>((topRow_ - prevTopRow) * 20, -24, 24);
            for (const PooledRow& row : pool_) {
                if (row.btn != nullptr && !lv_obj_has_flag(row.btn, LV_OBJ_FLAG_HIDDEN)) {
                    motion::SlideInY(row.btn, slidePx, motion::kMicroNudgeMs);
                }
            }
        }
        return;
    }
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (group_ != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
}

void WorkbenchMusicLibraryScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

void WorkbenchMusicLibraryScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    const uint32_t ver = presenter_ != nullptr ? presenter_->LibraryVersion() : 0U;
    const uint32_t curId =
        (state_.tracks.empty() && !state_.hasActiveTrack) ? 0U : state_.CurrentTrack().id;
    const bool playOnlyChanged =
        (state_.isPlaying != lastIsPlaying_) && (state_.sdAvailable == builtSdAvailable_) &&
        (ver == lastLibraryVersion_) && (curId == lastCurrentTrackId_) &&
        (state_.animatedArtworkEnabled == lastAnimEnabled_) &&
        (state_.experimentalListThumbnails == lastListThumbsEnabled_) &&
        (theme_.IsLightMode() == lastLightMode_) && (theme_.IsLargeText() == lastLargeText_);
    if (playOnlyChanged) {
        lastIsPlaying_ = state_.isPlaying;
        if (isTrackListMode_) {
            BindVirtualWindow(/*decodeBudget=*/2);
        }
        state_.isPlaying ? StartEqTimer() : StopEqTimer();
        return;
    }
    const bool changed = (state_.sdAvailable != builtSdAvailable_) || (ver != lastLibraryVersion_) ||
                         (curId != lastCurrentTrackId_) ||
                         (state_.animatedArtworkEnabled != lastAnimEnabled_) ||
                         (state_.experimentalListThumbnails != lastListThumbsEnabled_) ||
                         (theme_.IsLightMode() != lastLightMode_) ||
                         (theme_.IsLargeText() != lastLargeText_) ||
                         (theme_.AccentHex() != lastAccentHex_);
    if (!changed) {
        if (isTrackListMode_ && pendingThumbDecode_) {
            BindVirtualWindow(/*decodeBudget=*/2);
        }
        return;
    }
    const std::size_t focus = FocusIndex();
    lv_obj_t* host = root_;
    DestroyView();
    lv_obj_clean(host);
    BuildView(host, profile_);
    SetFocusIndex(focus);
}

void WorkbenchMusicLibraryScreen::StartEqTimer() {
    if (eqTimer_ == nullptr && (isTrackListMode_ || eqBars_[0] != nullptr)) {
        eqTimer_ = lv_timer_create(&WorkbenchMusicLibraryScreen::EqTimerCb, 160U, this);
    }
}

void WorkbenchMusicLibraryScreen::StopEqTimer() {
    if (eqTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(eqTimer_);
    }
    eqTimer_ = nullptr;
}

void WorkbenchMusicLibraryScreen::EqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchMusicLibraryScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.isPlaying || !self->state_.displayAwake) {
        return;
    }
    if (!self->isTrackListMode_) {
        StepMiniEqBars(self->eqBars_, self->eqPhase_);
        return;
    }
    self->eqPhase_ = static_cast<uint8_t>((self->eqPhase_ + 1U) % 4U);
    for (PooledRow& row : self->pool_) {
        if (!row.isCurrent || row.eqBars[0] == nullptr) {
            continue;
        }
        lv_obj_set_height(row.eqBars[0], MiniEqHeights::kPhases[self->eqPhase_][0]);
        lv_obj_set_height(row.eqBars[1], MiniEqHeights::kPhases[self->eqPhase_][1]);
        lv_obj_set_height(row.eqBars[2], MiniEqHeights::kPhases[self->eqPhase_][2]);
    }
}

void WorkbenchMusicLibraryScreen::BuildSdRemovedCard(lv_obj_t* root) {
    BuildSdCardRemovedPane(root, theme_, group_, focusables_, this, &LibBackDispatch,
                           static_cast<bool>(onBack_));
}

void WorkbenchMusicLibraryScreen::TriggerBack() {
    if (onBack_) {
        onBack_();
    }
}

void WorkbenchMusicLibraryScreen::TriggerRow(std::size_t index) {
    if (index >= actions_.size()) {
        return;
    }
    const RowAction& a = actions_[index];
    if (a.kind == RowKind::NewPlaylist) {
        if (onNewPlaylist_) {
            onNewPlaylist_();
        }
        return;
    }
    if (a.kind == RowKind::SubGroup) {
        if (onOpenSubList_) {
            onOpenSubList_(a.filter);
        }
        return;
    }
    if (a.kind == RowKind::Shuffle && !subsetIndices_.empty()) {
        if (presenter_ != nullptr) {
            presenter_->PlaySubset(subsetIndices_, 0, /*shuffleNow=*/true);
        } else {
            state_.ShuffleAll();
        }
        if (onOpenNowPlaying_) {
            onOpenNowPlaying_();
        }
        return;
    }
    if (a.kind == RowKind::Track) {
        if (presenter_ != nullptr) {
            presenter_->PlaySubset(subsetIndices_, a.subsetPos, /*shuffleNow=*/false);
        } else {
            state_.SelectTrack(a.trackIndex);
        }
        if (onOpenNowPlaying_) {
            onOpenNowPlaying_();
        }
    }
}

void WorkbenchMusicLibraryScreen::AddAccentActionRow(lv_obj_t* scroll, const std::string& label,
                                                     const std::string& right,
                                                     const RowAction& action, bool isQvga) {
    lv_obj_t* btn = lv_button_create(scroll);
    lv_obj_add_style(btn, theme_.AccentTintRow(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(btn, isQvga ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, isQvga ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label.c_str());
    lv_obj_add_style(lbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(lbl, 1);

    lv_obj_t* r = lv_label_create(btn);
    lv_label_set_text(r, right.c_str());
    lv_obj_add_style(r, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(r, &lv_font_montserrat_12, LV_PART_MAIN);

    AttachClick(btn, this, actions_.size(), &LibRowDispatch);
    lv_group_add_obj(group_, btn);
    focusables_.push_back(btn);
    actions_.push_back(action);
}

void WorkbenchMusicLibraryScreen::BuildPlaylistRows(lv_obj_t* scroll, bool isQvga) {
    AddAccentActionRow(scroll, LV_SYMBOL_PLUS " Create New Playlist", "On-The-Go",
                       RowAction{RowKind::NewPlaylist, {}, 0, 0}, isQvga);

    for (const PlaylistInfo& pl : state_.playlists) {
        lv_obj_t* btn = lv_button_create(scroll);
        theme_.ApplyContentRowButton(btn, isQvga);
        lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* col = MakeTextColumn(btn);
        lv_obj_t* t = lv_label_create(col);
        lv_label_set_text(t, pl.name.c_str());
        lv_obj_add_style(t, theme_.LabelPrimary(), LV_PART_MAIN);
        SetSingleLineLabel(t, &lv_font_montserrat_12);

        lv_obj_t* s = lv_label_create(col);
        lv_label_set_text(
            s, PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "song", "songs").c_str());
        lv_obj_add_style(s, theme_.LabelMuted(), LV_PART_MAIN);
        SetSingleLineLabel(s, &lv_font_montserrat_12);

        lv_obj_t* chev = lv_label_create(btn);
        lv_label_set_text(chev, LV_SYMBOL_RIGHT);
        lv_obj_add_style(chev, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(chev, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachClick(btn, this, actions_.size(), &LibRowDispatch);
        lv_group_add_obj(group_, btn);
        focusables_.push_back(btn);
        actions_.push_back(RowAction{RowKind::SubGroup, pl.name, 0, 0});
    }
}

bool WorkbenchMusicLibraryScreen::FetchTrackForLogicalRow(uint32_t logicalRow,
                                                          TrackInfo& out) const {
    const uint32_t trackPos = hasShuffleRow_ ? (logicalRow - 1U) : logicalRow;
    const auto cached = metaWindow_.find(trackPos);
    if (cached != metaWindow_.end()) {
        out = cached->second;
        return true;
    }
    if (hasVirtualSource_) {
        return virtualSource_.fetchAt && virtualSource_.fetchAt(trackPos, out);
    }
    if (trackPos >= subsetIndices_.size()) {
        return false;
    }
    const std::size_t idx = subsetIndices_[trackPos];
    if (idx >= state_.tracks.size()) {
        return false;
    }
    out = state_.tracks[idx];
    return true;
}

void WorkbenchMusicLibraryScreen::RefreshMetaWindow() const {
    const uint32_t trackCount =
        hasShuffleRow_ ? (totalVirtualRows_ > 0U ? totalVirtualRows_ - 1U : 0U) : totalVirtualRows_;
    if (trackCount == 0U) {
        metaWindow_.clear();
        return;
    }
    const int32_t radius = ListWindowMetrics::ForLayout(profile_.layoutClass).prefetchRadius;
    const int32_t focusTrack = hasShuffleRow_ ? std::max<int32_t>(0, selectedRow_ - 1)
                                              : std::max<int32_t>(0, selectedRow_);
    const uint32_t lo = static_cast<uint32_t>(std::max<int32_t>(0, focusTrack - radius));
    const uint32_t hi =
        std::min<uint32_t>(trackCount - 1U, static_cast<uint32_t>(focusTrack + radius));

    for (auto it = metaWindow_.begin(); it != metaWindow_.end();) {
        if (it->first < lo || it->first > hi) {
            it = metaWindow_.erase(it);
        } else {
            ++it;
        }
    }
    for (uint32_t pos = lo; pos <= hi; ++pos) {
        if (metaWindow_.find(pos) != metaWindow_.end()) {
            continue;
        }
        TrackInfo tr{};
        bool ok = false;
        if (hasVirtualSource_) {
            ok = virtualSource_.fetchAt && virtualSource_.fetchAt(pos, tr);
        } else if (pos < subsetIndices_.size() && subsetIndices_[pos] < state_.tracks.size()) {
            tr = state_.tracks[subsetIndices_[pos]];
            ok = true;
        }
        if (ok) {
            metaWindow_.emplace(pos, std::move(tr));
        }
    }
}

}  // namespace player::presentation
