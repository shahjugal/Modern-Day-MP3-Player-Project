#include "music/PlaylistPickerScreen.hpp"

#include <lvgl.h>

#include <cstdio>

namespace player::presentation {

PlaylistPickerScreen::PlaylistPickerScreen(Theme& theme, MusicViewState& state,
                                           MusicPresenter& presenter, SavedCallback onSaved)
    : theme_(theme),
      state_(state),
      presenter_(presenter),
      onSaved_(std::move(onSaved)),
      selected_(state.tracks.size(), false) {}

PlaylistPickerScreen::~PlaylistPickerScreen() {
    DestroyView();
}

void PlaylistPickerScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    const SpacingMetrics& s = theme_.Tokens().spacing;
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    if (selected_.size() != state_.tracks.size()) {
        selected_.assign(state_.tracks.size(), false);
    }

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    list_ = std::make_unique<FocusList>(root, theme_, group_);
    RebuildItems();
    list_->SetActivateCallback([this](std::size_t idx) { HandleActivated(idx); });
    list_->FocusIndex(savedFocusIndex_);
}

void PlaylistPickerScreen::DestroyView() {
    if (list_ != nullptr) {
        savedFocusIndex_ = list_->FocusedIndex();
        list_.reset();
    }
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t PlaylistPickerScreen::FocusIndex() const {
    return list_ != nullptr ? list_->FocusedIndex() : savedFocusIndex_;
}

void PlaylistPickerScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index;
    if (list_ != nullptr) {
        list_->FocusIndex(index);
    }
}

void PlaylistPickerScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
    if (list_ != nullptr) {
        list_->ApplyProfile(profile);
    }
}

std::size_t PlaylistPickerScreen::SelectedCount() const {
    std::size_t count = 0;
    for (bool flag : selected_) {
        if (flag) {
            ++count;
        }
    }
    return count;
}

std::vector<uint32_t> PlaylistPickerScreen::SelectedTrackIds() const {
    std::vector<uint32_t> ids;
    for (std::size_t i = 0; i < selected_.size() && i < state_.tracks.size(); ++i) {
        if (selected_[i]) {
            ids.push_back(state_.tracks[i].id);
        }
    }
    return ids;
}

void PlaylistPickerScreen::RebuildItems() {
    std::vector<FocusListItem> items;
    if (state_.tracks.empty()) {
        items.push_back({LV_SYMBOL_WARNING, "No audio files to add", ""});
        list_->SetItems(items);
        list_->ApplyProfile(profile_);
        return;
    }

    char saveLabel[64]{};
    std::snprintf(saveLabel, sizeof(saveLabel), "Save %s (%zu)",
                  presenter_.NextAutoPlaylistName().c_str(), SelectedCount());
    items.push_back({LV_SYMBOL_OK, saveLabel, ""});

    for (std::size_t i = 0; i < state_.tracks.size(); ++i) {
        const char* icon = selected_[i] ? LV_SYMBOL_OK : LV_SYMBOL_PLUS;
        items.push_back({icon, state_.tracks[i].title, state_.tracks[i].artist});
    }
    list_->SetItems(items);
    list_->ApplyProfile(profile_);
}

void PlaylistPickerScreen::HandleActivated(std::size_t index) {
    if (state_.tracks.empty()) {
        return;
    }
    if (index == 0) {
        const std::vector<uint32_t> ids = SelectedTrackIds();
        if (ids.empty()) {
            return;
        }
        presenter_.CreatePlaylistWithTracks(presenter_.NextAutoPlaylistName(), ids);
        if (onSaved_) {
            onSaved_();
        }
        return;
    }

    const std::size_t trackIdx = index - 1;
    if (trackIdx >= selected_.size()) {
        return;
    }
    selected_[trackIdx] = !selected_[trackIdx];
    savedFocusIndex_ = index;
    RebuildItems();
    list_->FocusIndex(savedFocusIndex_);
}

}  // namespace player::presentation
