#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMusicListHelpers.hpp"

namespace player::presentation {
using namespace music_list_helpers;
namespace {

void VirtualSlotDispatch(void* screen, std::size_t slotIndex) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->ClickVirtualSlot(slotIndex);
}

using TrackSource = WorkbenchMusicLibraryScreen::VirtualTrackSource;

TrackSource MakeTrackIdsSource(MusicPresenter* presenter,
                               const MusicLibraryScreen::OpenTrackCallback& onOpenNowPlaying,
                               const std::vector<uint32_t>& ids, const std::string& shuffleLabel) {
    TrackSource src{};
    src.totalCount = static_cast<uint32_t>(ids.size());
    src.allowShuffle = (src.totalCount > 1U);
    src.shuffleLabel = shuffleLabel;
    src.fetchAt = [presenter, ids](uint32_t rowIdx, TrackInfo& out) {
        return rowIdx < ids.size() && presenter->FetchTrackById(ids[rowIdx], out);
    };
    src.onPlayAt = [presenter, onOpenNowPlaying, ids](uint32_t rowIdx) {
        presenter->PlayTrackIds(ids, rowIdx, false);
        if (onOpenNowPlaying) {
            onOpenNowPlaying();
        }
    };
    src.onShuffle = [presenter, onOpenNowPlaying, ids]() {
        presenter->PlayTrackIds(ids, 0U, true);
        if (onOpenNowPlaying) {
            onOpenNowPlaying();
        }
    };
    return src;
}

bool TryMakePlaylistTrackSource(MusicPresenter* presenter, const MusicViewState& state,
                                const std::string& filter,
                                const MusicLibraryScreen::OpenTrackCallback& onOpenNowPlaying,
                                TrackSource& outSource) {
    for (const PlaylistInfo& playlist : state.playlists) {
        if (playlist.name != filter || playlist.trackIds.empty()) {
            continue;
        }
        outSource = MakeTrackIdsSource(presenter, onOpenNowPlaying, playlist.trackIds,
                                       "Shuffle " + playlist.name);
        return true;
    }
    return false;
}

MediaIcon FallbackIconForGroup(MusicCategory category) {
    if (category == MusicCategory::Albums) {
        return MediaIcon::AlbumDisc;
    }
    if (category == MusicCategory::Artists) {
        return MediaIcon::Artist;
    }
    if (category == MusicCategory::Genres) {
        return MediaIcon::Tag;
    }
    return MediaIcon::MusicNote;
}

}  // namespace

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
        SetVirtualTrackSource(MakeTrackIdsSource(presenter_, onOpenNowPlaying_,
                                                 state_.recentTrackIds, "Shuffle Recent"));
    } else if (!hasVirtualSource_ && presenter_ != nullptr &&
               category_ == MusicCategory::Playlists && !filter_.empty()) {
        VirtualTrackSource playlistSrc{};
        if (TryMakePlaylistTrackSource(presenter_, state_, filter_, onOpenNowPlaying_,
                                       playlistSrc)) {
            SetVirtualTrackSource(std::move(playlistSrc));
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
        const bool isGroupRows = hasVirtualSource_ && virtualSource_.isGroupRows;
        const MediaIcon fallback =
            isGroupRows ? FallbackIconForGroup(category_) : MediaIcon::MusicNote;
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
