#include "workout/WorkoutHistoryScreen.hpp"

#include <lvgl.h>

#include <vector>

namespace player::presentation {

WorkoutHistoryScreen::WorkoutHistoryScreen(Theme& theme, const WorkoutViewState& state)
    : theme_(theme), state_(state) {}

WorkoutHistoryScreen::~WorkoutHistoryScreen() {
    DestroyView();
}

void WorkoutHistoryScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    const SpacingMetrics& s = theme_.Tokens().spacing;
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    list_ = std::make_unique<FocusList>(root, theme_, group_);
    std::vector<FocusListItem> items;
    for (const auto& rec : state_.history) {
        const std::string label = rec.dateLabel + " - " + rec.title;
        const std::string trail =
            std::to_string(rec.completedSets) + "s | " + std::to_string(rec.totalVolumeKg) + "kg";
        items.push_back({LV_SYMBOL_CHARGE, label, trail});
    }
    list_->SetItems(items);
    list_->ApplyProfile(profile);
    list_->FocusIndex(savedFocusIndex_);
}

void WorkoutHistoryScreen::DestroyView() {
    if (list_ != nullptr) {
        savedFocusIndex_ = list_->FocusedIndex();
        list_.reset();
    }
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkoutHistoryScreen::FocusIndex() const {
    return list_ != nullptr ? list_->FocusedIndex() : savedFocusIndex_;
}

void WorkoutHistoryScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index;
    if (list_ != nullptr) {
        list_->FocusIndex(index);
    }
}

void WorkoutHistoryScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

}  // namespace player::presentation
