#include "music/MusicLibraryScreen.hpp"

#include <lvgl.h>

namespace player::presentation {
namespace {

uint32_t ParseGroupIndexSafe(const std::string& filter) {
    const std::size_t separator = filter.find(':', 5);
    if (separator == std::string::npos || separator <= 5U) {
        return 0U;
    }
    uint64_t value = 0U;
    for (std::size_t charIndex = 5U; charIndex < separator; ++charIndex) {
        const char ch = filter[charIndex];
        if (ch < '0' || ch > '9') {
            return 0U;
        }
        value = value * 10U + static_cast<uint64_t>(ch - '0');
        if (value > 0xFFFFFFFFULL) {
            return 0xFFFFFFFFU;
        }
    }
    return static_cast<uint32_t>(value);
}

}  // namespace

MusicLibraryScreen::MusicLibraryScreen(Theme& theme, MusicViewState& state,
                                       const MusicCategory category, std::string filter,
                                       OpenTrackCallback onOpenNowPlaying,
                                       OpenSubListCallback onOpenSubList,
                                       MusicPresenter* presenter,
                                       OpenNewPlaylistCallback onNewPlaylist)
    : theme_(theme),
      state_(state),
      category_(category),
      filter_(std::move(filter)),
      onOpenNowPlaying_(std::move(onOpenNowPlaying)),
      onOpenSubList_(std::move(onOpenSubList)),
      presenter_(presenter),
      onNewPlaylist_(std::move(onNewPlaylist)) {}

MusicLibraryScreen::~MusicLibraryScreen() {
    DestroyView();
}

std::string MusicLibraryScreen::Title() const {
    if (!filter_.empty()) {
        return filter_;
    }
    return std::string("Music > ") + MusicViewState::CategoryTitle(category_);
}

void MusicLibraryScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    const SpacingMetrics& spacing = theme_.Tokens().spacing;
    lv_obj_set_style_pad_all(root, spacing.padOuter, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    list_ = std::make_unique<FocusList>(root, theme_, group_);
    PopulateItems();
    list_->SetActivateCallback([this](const std::size_t index) { HandleRowActivated(index); });
    list_->FocusIndex(savedFocusIndex_);
}

void MusicLibraryScreen::DestroyView() {
    if (list_ != nullptr) {
        savedFocusIndex_ = list_->FocusedIndex();
        list_.reset();
    }
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t MusicLibraryScreen::FocusIndex() const {
    return list_ != nullptr ? list_->FocusedIndex() : savedFocusIndex_;
}

void MusicLibraryScreen::SetFocusIndex(const std::size_t index) {
    savedFocusIndex_ = index;
    if (list_ != nullptr) {
        list_->FocusIndex(index);
    }
}

void MusicLibraryScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
    if (list_ != nullptr) {
        list_->ApplyProfile(profile);
    }
}

void MusicLibraryScreen::SyncFromState() {
    if (presenter_ == nullptr || list_ == nullptr) {
        return;
    }
    const bool changed = (presenter_->LibraryVersion() != lastLibraryVersion_) ||
                         (state_.sdAvailable != lastSdAvailable_) ||
                         (state_.statusMessage != lastStatusMessage_);
    if (!changed) {
        return;
    }
    const std::size_t prevFocus = list_->FocusedIndex();
    PopulateItems();
    list_->FocusIndex(prevFocus);
}

void MusicLibraryScreen::PopulateItems() {
    actions_.clear();
    subsetIndices_.clear();
    std::vector<FocusListItem> items;

    if (presenter_ != nullptr) {
        lastLibraryVersion_ = presenter_->LibraryVersion();
        lastSdAvailable_ = state_.sdAvailable;
        lastStatusMessage_ = state_.statusMessage;
    }
    if (!state_.statusMessage.empty()) {
        items.push_back({LV_SYMBOL_WARNING, state_.statusMessage, ""});
        actions_.push_back(RowAction{RowKind::Info, {}, 0, 0});
    }

    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    const bool showGroups =
        filter_.empty() &&
        (category_ == MusicCategory::Albums || category_ == MusicCategory::Artists ||
         category_ == MusicCategory::Genres || category_ == MusicCategory::Playlists);
    const bool isPagedGroupFilter =
        useDisk && !filter_.empty() && filter_.compare(0, 5, "#grp:") == 0;

    auto appendPagedAllSongs = [&]() {
        const uint32_t total = presenter_->TotalTrackCount();
        if (total > 1U) {
            items.push_back({LV_SYMBOL_SHUFFLE, "Shuffle All", ""});
            actions_.push_back(RowAction{RowKind::Shuffle, {}, 0, 0});
        }
        for (uint32_t trackIndex = 0U; trackIndex < total; ++trackIndex) {
            TrackInfo track{};
            if (!presenter_->FetchPagedTrackAt(trackIndex, track)) {
                continue;
            }
            items.push_back(
                {LV_SYMBOL_AUDIO, track.title, MusicViewState::FormatDuration(track.durationSec)});
            actions_.push_back(RowAction{RowKind::Track, {}, trackIndex, trackIndex});
        }
    };

    auto appendPagedGroups = [&]() {
        const uint32_t count = presenter_->GroupCount(category_);
        for (uint32_t groupIndex = 0U; groupIndex < count; ++groupIndex) {
            PagedGroupInfo groupInfo{};
            if (!presenter_->FetchPagedGroupAt(category_, groupIndex, groupInfo)) {
                continue;
            }
            items.push_back({LV_SYMBOL_LIST, groupInfo.name, LV_SYMBOL_RIGHT});
            actions_.push_back(RowAction{
                RowKind::SubGroup, "#grp:" + std::to_string(groupIndex) + ":" + groupInfo.name, 0,
                0});
        }
    };

    auto appendPagedGroupTracks = [&]() {
        const uint32_t groupIndex = ParseGroupIndexSafe(filter_);
        PagedGroupInfo groupInfo{};
        const uint32_t groupCount =
            presenter_->FetchPagedGroupAt(category_, groupIndex, groupInfo) ? groupInfo.trackCount
                                                                            : 0U;
        if (groupCount > 1U) {
            items.push_back({LV_SYMBOL_SHUFFLE, "Shuffle " + groupInfo.name, ""});
            actions_.push_back(RowAction{RowKind::Shuffle, filter_, groupIndex, 0});
        }
        for (uint32_t trackOffset = 0U; trackOffset < groupCount; ++trackOffset) {
            TrackInfo track{};
            if (!presenter_->FetchPagedGroupTrackAt(category_, groupIndex, trackOffset, track)) {
                continue;
            }
            items.push_back(
                {LV_SYMBOL_AUDIO, track.title, MusicViewState::FormatDuration(track.durationSec)});
            actions_.push_back(RowAction{RowKind::Track, filter_, groupIndex, trackOffset});
        }
    };

    auto appendInMemoryRows = [&]() {
        if (!showGroups) {
            subsetIndices_ = state_.TracksMatching(category_, filter_);
        }
        if (!showGroups && subsetIndices_.size() > 1U) {
            items.push_back({LV_SYMBOL_SHUFFLE, "Shuffle", ""});
            actions_.push_back(RowAction{RowKind::Shuffle, {}, 0, 0});
        }
        if (category_ == MusicCategory::Playlists && filter_.empty()) {
            items.push_back({LV_SYMBOL_PLUS, "+ New Playlist", ""});
            actions_.push_back(RowAction{RowKind::NewPlaylist, {}, 0, 0});
        }
        if (showGroups) {
            AppendGroupRows(items);
        } else {
            AppendTrackRows(items, subsetIndices_);
        }
    };

    if (useDisk && category_ == MusicCategory::AllSongs && filter_.empty()) {
        appendPagedAllSongs();
    } else if (useDisk && showGroups && category_ != MusicCategory::Playlists) {
        appendPagedGroups();
    } else if (isPagedGroupFilter) {
        appendPagedGroupTracks();
    } else {
        appendInMemoryRows();
    }

    if (items.empty()) {
        items.push_back({LV_SYMBOL_FILE, "No tracks found", ""});
        actions_.push_back(RowAction{RowKind::Info, {}, 0, 0});
    }
    list_->SetItems(items);
    list_->ApplyProfile(profile_);
}

void MusicLibraryScreen::AppendGroupRows(std::vector<FocusListItem>& items) {
    std::vector<std::string> names;
    if (category_ == MusicCategory::Albums) {
        names = state_.UniqueAlbums();
    } else if (category_ == MusicCategory::Artists) {
        names = state_.UniqueArtists();
    } else if (category_ == MusicCategory::Genres) {
        names = state_.UniqueGenres();
    } else if (category_ == MusicCategory::Playlists) {
        for (const auto& playlist : state_.playlists) {
            names.push_back(playlist.name);
        }
    }
    for (const std::string& name : names) {
        items.push_back({LV_SYMBOL_LIST, name, LV_SYMBOL_RIGHT});
        actions_.push_back(RowAction{RowKind::SubGroup, name, 0, 0});
    }
}

void MusicLibraryScreen::AppendTrackRows(std::vector<FocusListItem>& items,
                                         const std::vector<std::size_t>& indices) {
    for (std::size_t listPos = 0U; listPos < indices.size(); ++listPos) {
        const std::size_t trackIndex = indices[listPos];
        if (trackIndex >= state_.tracks.size()) {
            continue;
        }
        const TrackInfo& track = state_.tracks[trackIndex];
        items.push_back(
            {LV_SYMBOL_AUDIO, track.title, MusicViewState::FormatDuration(track.durationSec)});
        actions_.push_back(RowAction{RowKind::Track, {}, trackIndex, listPos});
    }
}

void MusicLibraryScreen::HandleRowActivated(const std::size_t index) {
    if (index >= actions_.size()) {
        return;
    }
    const RowAction& action = actions_[index];
    savedFocusIndex_ = index;
    if (action.kind == RowKind::Info) {
        return;
    }
    if (action.kind == RowKind::NewPlaylist) {
        if (presenter_ != nullptr && onNewPlaylist_) {
            onNewPlaylist_();
            return;
        }
        state_.CreateMockPlaylist();
        PopulateItems();
        list_->FocusIndex(1);
        return;
    }
    if (action.kind == RowKind::SubGroup) {
        if (onOpenSubList_) {
            onOpenSubList_(action.filter);
        }
        return;
    }
    const bool isPagedGroup =
        presenter_ != nullptr && presenter_->UseDiskIndex() &&
        action.filter.compare(0, 5, "#grp:") == 0;
    if (action.kind == RowKind::Shuffle) {
        if (isPagedGroup) {
            presenter_->PlayPagedGroupTrackAt(category_, static_cast<uint32_t>(action.trackIndex),
                                              0U, /*shuffleNow=*/true);
        } else if (presenter_ != nullptr && !subsetIndices_.empty()) {
            presenter_->PlaySubset(subsetIndices_, 0, true);
        } else if (presenter_ != nullptr) {
            presenter_->ShuffleAll();
        } else {
            state_.ShuffleAll();
        }
        if (onOpenNowPlaying_) onOpenNowPlaying_();
        return;
    }
    if (isPagedGroup) {
        presenter_->PlayPagedGroupTrackAt(category_, static_cast<uint32_t>(action.trackIndex),
                                          static_cast<uint32_t>(action.subsetPos), false);
    } else if (presenter_ != nullptr && presenter_->UseDiskIndex() &&
               category_ == MusicCategory::AllSongs && filter_.empty()) {
        presenter_->PlayPagedTrackAt(static_cast<uint32_t>(action.subsetPos), false);
    } else if (presenter_ != nullptr) {
        presenter_->PlaySubset(subsetIndices_, action.subsetPos, false);
    } else {
        state_.SelectTrack(action.trackIndex);
    }
    if (onOpenNowPlaying_) onOpenNowPlaying_();
}

}  // namespace player::presentation
