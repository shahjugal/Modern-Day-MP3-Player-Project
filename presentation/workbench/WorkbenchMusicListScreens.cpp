#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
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

void VirtualSlotDispatch(void* screen, std::size_t slotIndex) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->ClickVirtualSlot(slotIndex);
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
        VirtualTrackSource src{};
        src.isGroupRows = true;
        src.totalCount = presenter_->GroupCount(category_);
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            PagedGroupInfo g{};
            if (!presenter_->FetchPagedGroupAt(category_, i, g)) {
                return false;
            }
            out.id = (category_ == MusicCategory::Albums) ? g.coverTrackId : 0U;
            out.title = g.name;
            out.artist = PluralizeCount(g.trackCount, "song", "songs");
            out.durationSec = g.trackCount;
            out.coverPath = (category_ == MusicCategory::Albums) ? g.coverPath : std::string{};
            out.hasEmbeddedArt = (category_ == MusicCategory::Albums) && g.hasEmbeddedArt;
            out.hasGif = g.hasGif;
            out.hasCoverColor = g.hasCover || g.hasEmbeddedArt;
            return true;
        };
        src.onPlayAt = [this](uint32_t i) {
            PagedGroupInfo g{};
            if (onOpenSubList_ && presenter_->FetchPagedGroupAt(category_, i, g)) {
                onOpenSubList_("#grp:" + std::to_string(i) + ":" + g.name);
            }
        };
        SetVirtualTrackSource(std::move(src));
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showGroups) {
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
                for (std::size_t idx : matchIdx) {
                    if (idx < state_.tracks.size() &&
                        (!state_.tracks[idx].coverPath.empty() ||
                         state_.tracks[idx].hasEmbeddedArt)) {
                        entry.coverTrack = state_.tracks[idx];
                        break;
                    }
                }
            }
            groupRows_.push_back(std::move(entry));
        }
        VirtualTrackSource src{};
        src.isGroupRows = true;
        src.totalCount = static_cast<uint32_t>(groupRows_.size());
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            if (i >= groupRows_.size()) {
                return false;
            }
            const GroupRowCache& g = groupRows_[i];
            out = g.coverTrack;
            out.title = g.name;
            out.artist = PluralizeCount(g.trackCount, "track", "tracks");
            out.durationSec = g.trackCount;
            return true;
        };
        src.onPlayAt = [this](uint32_t i) {
            if (onOpenSubList_ && i < groupRows_.size()) {
                onOpenSubList_(groupRows_[i].name);
            }
        };
        SetVirtualTrackSource(std::move(src));
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showPlaylists) {
        const std::size_t visCap = ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows;
        if (state_.playlists.size() > visCap) {
            VirtualTrackSource src{};
            src.isGroupRows = true;
            src.totalCount = static_cast<uint32_t>(state_.playlists.size() + 1U);
            src.fetchAt = [this](uint32_t i, TrackInfo& out) {
                if (i == 0U) {
                    out.title = LV_SYMBOL_PLUS " Create New Playlist";
                    out.artist = "On-The-Go";
                    return true;
                }
                const std::size_t pIdx = static_cast<std::size_t>(i - 1U);
                if (pIdx >= state_.playlists.size()) {
                    return false;
                }
                const PlaylistInfo& pl = state_.playlists[pIdx];
                out.title = pl.name;
                out.artist = PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "song", "songs");
                return true;
            };
            src.onPlayAt = [this](uint32_t i) {
                if (i == 0U) {
                    if (onNewPlaylist_) {
                        onNewPlaylist_();
                    }
                    return;
                }
                const std::size_t pIdx = static_cast<std::size_t>(i - 1U);
                if (onOpenSubList_ && pIdx < state_.playlists.size()) {
                    onOpenSubList_(state_.playlists[pIdx].name);
                }
            };
            SetVirtualTrackSource(std::move(src));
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

void WorkbenchMusicLibraryScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    StopEqTimer();
    eqBars_.fill(nullptr);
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
        if (selectedRow_ < topRow_) {
            topRow_ = selectedRow_;
        } else if (selectedRow_ >= topRow_ + poolSz) {
            topRow_ = selectedRow_ - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
        ring_.SetSelectedRowSilent(static_cast<std::size_t>(selectedRow_));
        BindVirtualWindow(/*decodeBudget=*/4);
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
    if (self->isTrackListMode_) {
        self->eqPhase_ = static_cast<uint8_t>((self->eqPhase_ + 1U) % 4U);
        for (PooledRow& r : self->pool_) {
            if (!r.isCurrent || r.eqBars[0] == nullptr) {
                continue;
            }
            for (int i = 0; i < 3; ++i) {
                lv_obj_set_height(r.eqBars[i], MiniEqHeights::kPhases[self->eqPhase_][i]);
            }
        }
        return;
    }
    StepMiniEqBars(self->eqBars_, self->eqPhase_);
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

void WorkbenchMusicLibraryScreen::BuildTrackRows(lv_obj_t* root, bool isQvga) {
    uint32_t grpIdx = 0;
    std::string grpName;
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    if (!hasVirtualSource_ && useDisk && ParsePagedGroupFilter(filter_, grpIdx, grpName)) {
        PagedGroupInfo g{};
        const uint32_t grpCount =
            presenter_->FetchPagedGroupAt(category_, grpIdx, g) ? g.trackCount : 0U;
        VirtualTrackSource src{};
        src.totalCount = grpCount;
        src.allowShuffle = (grpCount > 1U);
        src.shuffleLabel = "Shuffle " + (g.name.empty() ? grpName : g.name);
        src.fetchAt = [this, grpIdx](uint32_t i, TrackInfo& out) {
            return presenter_->FetchPagedGroupTrackAt(category_, grpIdx, i, out);
        };
        src.onPlayAt = [this, grpIdx](uint32_t i) {
            presenter_->PlayPagedGroupTrackAt(category_, grpIdx, i);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this, grpIdx]() {
            presenter_->PlayPagedGroupTrackAt(category_, grpIdx, 0U, /*shuffleNow=*/true);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && useDisk && category_ == MusicCategory::AllSongs &&
               filter_.empty()) {
        VirtualTrackSource src{};
        src.totalCount = presenter_->TotalTrackCount();
        src.allowShuffle = (src.totalCount > 1U);
        src.shuffleLabel = "Shuffle All";
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            return presenter_->FetchPagedTrackAt(i, out);
        };
        src.onPlayAt = [this](uint32_t i) {
            presenter_->PlayPagedTrackAt(i);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this]() {
            presenter_->ShuffleAll();
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && presenter_ != nullptr &&
               category_ == MusicCategory::RecentlyPlayed && !state_.recentTrackIds.empty()) {
        const std::vector<uint32_t> ids = state_.recentTrackIds;
        VirtualTrackSource src{};
        src.totalCount = static_cast<uint32_t>(ids.size());
        src.allowShuffle = (src.totalCount > 1U);
        src.shuffleLabel = "Shuffle Recent";
        src.fetchAt = [this, ids](uint32_t i, TrackInfo& out) {
            return i < ids.size() && presenter_->FetchTrackById(ids[i], out);
        };
        src.onPlayAt = [this, ids](uint32_t i) {
            presenter_->PlayTrackIds(ids, i, false);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this, ids]() {
            presenter_->PlayTrackIds(ids, 0U, true);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && presenter_ != nullptr &&
               category_ == MusicCategory::Playlists && !filter_.empty()) {
        for (const PlaylistInfo& pl : state_.playlists) {
            if (pl.name != filter_ || pl.trackIds.empty()) {
                continue;
            }
            const std::vector<uint32_t> ids = pl.trackIds;
            VirtualTrackSource src{};
            src.totalCount = static_cast<uint32_t>(ids.size());
            src.allowShuffle = (src.totalCount > 1U);
            src.shuffleLabel = "Shuffle " + pl.name;
            src.fetchAt = [this, ids](uint32_t i, TrackInfo& out) {
                return i < ids.size() && presenter_->FetchTrackById(ids[i], out);
            };
            src.onPlayAt = [this, ids](uint32_t i) {
                presenter_->PlayTrackIds(ids, i, false);
                if (onOpenNowPlaying_) {
                    onOpenNowPlaying_();
                }
            };
            src.onShuffle = [this, ids]() {
                presenter_->PlayTrackIds(ids, 0U, true);
                if (onOpenNowPlaying_) {
                    onOpenNowPlaying_();
                }
            };
            SetVirtualTrackSource(std::move(src));
            break;
        }
    }
    isTrackListMode_ = true;
    uint32_t trackCount = 0;
    if (hasVirtualSource_) {
        trackCount = virtualSource_.totalCount;
        hasShuffleRow_ = virtualSource_.allowShuffle && (trackCount > 1U);
    } else {
        subsetIndices_ = state_.TracksMatching(category_, filter_);
        trackCount = static_cast<uint32_t>(subsetIndices_.size());
        hasShuffleRow_ = (trackCount > 1U);
    }
    totalVirtualRows_ = trackCount + (hasShuffleRow_ ? 1U : 0U);
    if (totalVirtualRows_ == 0U) {
        isTrackListMode_ = false;
        lv_obj_t* empty = lv_label_create(root);
        lv_label_set_text(empty, "No tracks in this view.");
        lv_obj_add_style(empty, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 12, LV_PART_MAIN);
        return;
    }

    const int32_t pad = isQvga ? 6 : 8;
    const int32_t gap = isQvga ? 3 : 4;
    const int32_t rowH = isQvga ? 42 : 48;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - pad * 2);
    const std::size_t poolCount = std::min<std::size_t>(
        static_cast<std::size_t>(totalVirtualRows_),
        std::clamp<std::size_t>(static_cast<std::size_t>(availH / (rowH + gap)), 4U, 12U));

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, pad, LV_PART_MAIN);
    lv_obj_set_style_pad_right(root, pad + 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, gap, LV_PART_MAIN);

    SentinelRing::Callbacks libCbs;
    libCbs.itemCount = [this]() { return static_cast<std::size_t>(totalVirtualRows_); };
    libCbs.onSelect = [this](std::size_t idx) { SetFocusIndex(idx); };
    libCbs.onActivate = [this](std::size_t idx) {
        selectedRow_ = static_cast<int32_t>(idx);
        savedFocusIndex_ = idx;
        ActivateVirtualSelected();
    };
    ring_.Attach(root, group_, SentinelBoundaryMode::Clamp, std::move(libCbs));

    pool_.reserve(poolCount);
    for (std::size_t s = 0; s < poolCount; ++s) {
        PooledRow r{};
        r.btn = lv_button_create(root);
        theme_.ApplyContentRowButton(r.btn, isQvga);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_style_pad_hor(r.btn, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, 3, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(r.btn, false);

        r.thumbBox = lv_obj_create(r.btn);
        lv_obj_set_size(r.thumbBox, thumbSizePx_, thumbSizePx_);
        lv_obj_set_style_radius(r.thumbBox, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            r.thumbBox, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : 0x1F2533U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.thumbBox, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.thumbBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(r.thumbBox, 0, LV_PART_MAIN);
        lv_obj_set_style_clip_corner(r.thumbBox, true, LV_PART_MAIN);
        lv_obj_set_scrollable(r.thumbBox, false);
        lv_obj_set_clickable(r.thumbBox, false);

        r.thumbFallbackIcon =
            CreateMediaIcon(r.thumbBox, MediaIcon::MusicNote, theme_.MutedHex(), isQvga ? 16 : 18);
        lv_obj_center(r.thumbFallbackIcon);

        r.thumbImg = lv_image_create(r.thumbBox);
        lv_obj_set_size(r.thumbImg, thumbSizePx_, thumbSizePx_);
        lv_obj_center(r.thumbImg);
        lv_obj_set_hidden(r.thumbImg, true);

        lv_obj_t* col = MakeTextColumn(r.btn);
        r.titleLbl = lv_label_create(col);
        lv_obj_add_style(r.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
        SetSingleLineLabel(r.titleLbl, theme_.ScaleFont(&lv_font_montserrat_12));

        r.artistLbl = lv_label_create(col);
        lv_obj_add_style(r.artistLbl, theme_.LabelMuted(), LV_PART_MAIN);
        SetSingleLineLabel(r.artistLbl, theme_.ScaleFont(&lv_font_montserrat_10));

        r.rightBox = lv_obj_create(r.btn);
        lv_obj_set_size(r.rightBox, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(r.rightBox, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.rightBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(r.rightBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.rightBox, 5, LV_PART_MAIN);
        lv_obj_set_flex_flow(r.rightBox, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.rightBox, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(r.rightBox, false);
        lv_obj_set_clickable(r.rightBox, false);

        r.eqWrap = CreateMiniEqBars(r.rightBox, r.eqBars, theme_.AccentHex(), /*wrapHeight=*/10);
        lv_obj_set_hidden(r.eqWrap, true);

        r.badge = lv_obj_create(r.rightBox);
        lv_obj_set_size(r.badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(r.badge, false);
        lv_obj_set_clickable(r.badge, false);
        r.badgeLbl = lv_label_create(r.badge);
        lv_obj_set_style_text_font(r.badgeLbl, &lv_font_montserrat_10, LV_PART_MAIN);

        r.durLbl = lv_label_create(r.rightBox);
        lv_obj_add_style(r.durLbl, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.durLbl, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);

        AttachClick(r.btn, this, s, &VirtualSlotDispatch);
        pool_.push_back(r);
    }

    // Proportional right-edge scrollbar track + thumb for 100,000-track navigation feedback.
    vScrollTrack_ = lv_obj_create(root);
    lv_obj_set_ignore_layout(vScrollTrack_, true);
    lv_obj_set_size(vScrollTrack_, 4, std::max<int32_t>(24, availH));
    lv_obj_align(vScrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(vScrollTrack_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vScrollTrack_, theme_.IsLightMode() ? 22U : 26U, LV_PART_MAIN);
    lv_obj_set_style_radius(vScrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(vScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(vScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(vScrollTrack_, false);
    lv_obj_set_clickable(vScrollTrack_, false);

    vScrollThumb_ = lv_obj_create(vScrollTrack_);
    lv_obj_set_size(vScrollThumb_, 4, 24);
    lv_obj_set_style_bg_color(vScrollThumb_,
                              lv_color_hex(theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vScrollThumb_, 170U, LV_PART_MAIN);
    lv_obj_set_style_radius(vScrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(vScrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(vScrollThumb_, false);
    lv_obj_set_clickable(vScrollThumb_, false);
    lv_obj_set_hidden(vScrollTrack_, totalVirtualRows_ <= poolCount);

    ring_.FocusRow(savedFocusIndex_);
}

void WorkbenchMusicLibraryScreen::UpdateVirtualRowVisual(PooledRow& row, uint32_t logicalRow,
                                                         bool isSelected, int& decodeBudget) {
    const bool isShuffle = hasShuffleRow_ && (logicalRow == 0U);
    row.isShuffle = isShuffle;
    row.isCurrent = false;
    row.hasTrack = false;

    lv_obj_remove_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
    lv_obj_remove_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
    lv_obj_remove_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_remove_style(row.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_hidden(row.eqWrap, true);

    if (isShuffle) {
        row.boundTrackId = 0;
        row.boundCoverKey.clear();
        row.thumbLoaded = false;
        lv_obj_add_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
        if (isSelected) {
            lv_obj_add_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
        }
        SetMediaIcon(row.thumbFallbackIcon, MediaIcon::Shuffle, theme_.AccentTextHex());
        lv_obj_set_hidden(row.thumbFallbackIcon, false);
        lv_obj_set_hidden(row.thumbImg, true);
        const std::string shLabel =
            (hasVirtualSource_ && !virtualSource_.shuffleLabel.empty())
                ? virtualSource_.shuffleLabel
                : (std::string("Shuffle ") + (filter_.empty() ? "All" : filter_));
        const uint32_t shCount =
            hasVirtualSource_ ? virtualSource_.totalCount
                              : static_cast<uint32_t>(subsetIndices_.size());
        lv_label_set_text(row.titleLbl, shLabel.c_str());
        lv_obj_add_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
        lv_label_set_text(row.artistLbl, PluralizeCount(shCount, "track", "tracks").c_str());
        lv_obj_set_hidden(row.badge, true);
        lv_label_set_text(row.durLbl, "");
        return;
    }

    TrackInfo tr{};
    if (!FetchTrackForLogicalRow(logicalRow, tr)) {
        return;
    }
    row.hasTrack = true;
    const bool isGroupMode = hasVirtualSource_ && virtualSource_.isGroupRows;
    const uint32_t curId =
        (isGroupMode || !state_.HasAnyTracks()) ? 0U : state_.CurrentTrack().id;
    const bool isCur = (!isGroupMode && tr.id != 0U && tr.id == curId);
    row.isCurrent = isCur;
    if (isCur) {
        lv_obj_add_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
        lv_obj_add_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
        lv_obj_set_hidden(row.eqWrap, false);
        for (int b = 0; b < 3; ++b) {
            lv_obj_set_size(row.eqBars[b], 2, state_.isPlaying ? (3 + b * 3) : 2);
            lv_obj_set_style_bg_color(row.eqBars[b], lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
        }
    } else {
        lv_obj_add_style(row.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    }
    if (isSelected) {
        lv_obj_add_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
    }

    if (row.boundLogicalRow != static_cast<int32_t>(logicalRow)) {
        lv_label_set_text(row.titleLbl, tr.title.c_str());
        lv_label_set_text(row.artistLbl, tr.artist.c_str());
    }
    if (hasVirtualSource_ && virtualSource_.isGroupRows) {
        lv_obj_set_hidden(row.badge, true);
        lv_label_set_text(row.durLbl, LV_SYMBOL_RIGHT);
    } else {
        lv_obj_set_hidden(row.badge, false);
        ApplyTierBadge(row.badge, row.badgeLbl, theme_, tr, state_.animatedArtworkEnabled);
        lv_label_set_text(row.durLbl, MusicViewState::FormatDuration(tr.durationSec).c_str());
    }

    // Bounded 16-slot 36x36 RGB565 LRU thumbnail decode strictly for visible rows (exp. toggle).
    const std::string cKey = ThumbnailCache::CacheKeyFor(tr);
    const lv_image_dsc_t* dsc = nullptr;
    const bool canHaveArt = state_.experimentalListThumbnails &&
                            (!tr.coverPath.empty() || tr.hasEmbeddedArt) && presenter_ != nullptr;
    if (canHaveArt && thumbCache_.LookupOrDecode(tr, presenter_, decodeBudget, dsc) &&
        dsc != nullptr) {
        if (row.boundCoverKey != cKey || !row.thumbLoaded) {
            lv_image_set_src(row.thumbImg, dsc);
            row.boundCoverKey = cKey;
            row.thumbLoaded = true;
        }
        lv_obj_set_hidden(row.thumbImg, false);
        lv_obj_set_hidden(row.thumbFallbackIcon, true);
    } else {
        if (canHaveArt && decodeBudget <= 0) {
            pendingThumbDecode_ = true;
        }
        row.boundCoverKey.clear();
        row.thumbLoaded = false;
        MediaIcon fallback = MediaIcon::MusicNote;
        if (hasVirtualSource_ && virtualSource_.isGroupRows) {
            if (category_ == MusicCategory::Albums) {
                fallback = MediaIcon::AlbumDisc;
            } else if (category_ == MusicCategory::Artists) {
                fallback = MediaIcon::Artist;
            } else if (category_ == MusicCategory::Genres) {
                fallback = MediaIcon::Tag;
            }
        }
        SetMediaIcon(row.thumbFallbackIcon, fallback, theme_.MutedHex());
        lv_obj_set_hidden(row.thumbImg, true);
        lv_obj_set_hidden(row.thumbFallbackIcon, false);
    }
    row.boundTrackId = tr.id;
}

void WorkbenchMusicLibraryScreen::UpdateVirtualScrollbar() {
    SentinelRing::UpdateScrollbarThumb(vScrollTrack_, vScrollThumb_, totalVirtualRows_,
                                       static_cast<uint32_t>(pool_.size()),
                                       static_cast<uint32_t>(std::max<int32_t>(0, topRow_)));
}

void WorkbenchMusicLibraryScreen::BindVirtualWindow(int decodeBudget) {
    if (!isTrackListMode_) {
        return;
    }
    RefreshMetaWindow();
    pendingThumbDecode_ = false;
    bool anyCurrent = false;
    for (std::size_t s = 0; s < pool_.size(); ++s) {
        const uint32_t logicalRow = static_cast<uint32_t>(topRow_) + static_cast<uint32_t>(s);
        if (logicalRow >= totalVirtualRows_) {
            lv_obj_set_hidden(pool_[s].btn, true);
            pool_[s].boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(pool_[s].btn, false);
        UpdateVirtualRowVisual(pool_[s], logicalRow,
                               static_cast<int32_t>(logicalRow) == selectedRow_, decodeBudget);
        pool_[s].boundLogicalRow = static_cast<int32_t>(logicalRow);
        anyCurrent = anyCurrent || pool_[s].isCurrent;
    }
    UpdateVirtualScrollbar();
    if (anyCurrent && state_.isPlaying) {
        StartEqTimer();
    } else {
        StopEqTimer();
    }
}

void WorkbenchMusicLibraryScreen::StepVirtualSelection(int32_t delta) {
    if (!isTrackListMode_ || totalVirtualRows_ == 0U || delta == 0) {
        return;
    }
    const int32_t maxRow = static_cast<int32_t>(totalVirtualRows_) - 1;
    const int32_t next = std::clamp<int32_t>(selectedRow_ + delta, 0, maxRow);
    if (next == selectedRow_) {
        return;
    }
    SetFocusIndex(static_cast<std::size_t>(next));
}

void WorkbenchMusicLibraryScreen::ActivateVirtualSelected() {
    if (!isTrackListMode_ || totalVirtualRows_ == 0U) {
        return;
    }
    const uint32_t row = static_cast<uint32_t>(selectedRow_);
    if (hasShuffleRow_ && row == 0U) {
        if (hasVirtualSource_ && virtualSource_.onShuffle) {
            virtualSource_.onShuffle();
            return;
        }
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
    const uint32_t trackPos = hasShuffleRow_ ? (row - 1U) : row;
    if (hasVirtualSource_) {
        if (virtualSource_.onPlayAt) {
            virtualSource_.onPlayAt(trackPos);
        }
        return;
    }
    if (trackPos >= subsetIndices_.size()) {
        return;
    }
    if (presenter_ != nullptr) {
        presenter_->PlaySubset(subsetIndices_, trackPos, /*shuffleNow=*/false);
    } else {
        state_.SelectTrack(subsetIndices_[trackPos]);
    }
    if (onOpenNowPlaying_) {
        onOpenNowPlaying_();
    }
}

void WorkbenchMusicLibraryScreen::ClickVirtualSlot(std::size_t slotIndex) {
    if (!isTrackListMode_ || slotIndex >= pool_.size()) {
        return;
    }
    const uint32_t logicalRow = static_cast<uint32_t>(topRow_) + static_cast<uint32_t>(slotIndex);
    if (logicalRow >= totalVirtualRows_) {
        return;
    }
    selectedRow_ = static_cast<int32_t>(logicalRow);
    savedFocusIndex_ = logicalRow;
    ring_.SetSelectedRowSilent(logicalRow);
    ActivateVirtualSelected();
}

}  // namespace player::presentation
