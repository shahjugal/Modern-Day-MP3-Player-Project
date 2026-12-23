#include "music/MusicMenuScreen.hpp"

#include <lvgl.h>

#include <vector>

namespace player::presentation {

namespace {

std::vector<FocusListItem> BuildMenuItems(bool showRescan) {
    std::vector<FocusListItem> items = {
        {LV_SYMBOL_PLAY, "Now Playing", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_IMAGE, "Albums", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_AUDIO, "Artists", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_LIST, "Genres", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_FILE, "All Songs", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_REFRESH, "Recently Played", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_DIRECTORY, "Playlists", LV_SYMBOL_RIGHT},
        {LV_SYMBOL_SHUFFLE, "Shuffle All", ""},
    };
    if (showRescan) {
        items.push_back({LV_SYMBOL_REFRESH, "Rescan Library", ""});
    }
    return items;
}

}  // namespace

MusicMenuScreen::MusicMenuScreen(Theme& theme, MusicViewState& state, ActionCallback onAction,
                                 bool showRescan)
    : theme_(theme), state_(state), onAction_(std::move(onAction)), showRescan_(showRescan) {}

MusicMenuScreen::~MusicMenuScreen() {
    DestroyView();
}

void MusicMenuScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    const SpacingMetrics& s = theme_.Tokens().spacing;
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    list_ = std::make_unique<FocusList>(root, theme_, group_);
    list_->SetItems(BuildMenuItems(showRescan_));
    list_->ApplyProfile(profile);
    list_->SetActivateCallback([this](std::size_t index) {
        savedFocusIndex_ = index;
        if (onAction_ && index <= static_cast<std::size_t>(MusicMenuAction::RescanLibrary)) {
            onAction_(static_cast<MusicMenuAction>(index));
        }
    });
    list_->FocusIndex(savedFocusIndex_);
    (void)state_;
}

void MusicMenuScreen::DestroyView() {
    if (list_ != nullptr) {
        savedFocusIndex_ = list_->FocusedIndex();
        list_.reset();
    }
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t MusicMenuScreen::FocusIndex() const {
    return list_ != nullptr ? list_->FocusedIndex() : savedFocusIndex_;
}

void MusicMenuScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index;
    if (list_ != nullptr) {
        list_->FocusIndex(index);
    }
}

void MusicMenuScreen::OnResize(const core::DisplayProfile& profile) {
    if (list_ != nullptr) {
        list_->ApplyProfile(profile);
    }
}

}  // namespace player::presentation
