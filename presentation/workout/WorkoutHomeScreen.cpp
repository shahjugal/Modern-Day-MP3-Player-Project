#include "workout/WorkoutHomeScreen.hpp"

#include <lvgl.h>

#include <vector>

namespace player::presentation {

WorkoutHomeScreen::WorkoutHomeScreen(Theme& theme, WorkoutViewState& state,
                                     ActionCallback onAction)
    : theme_(theme), state_(state), onAction_(std::move(onAction)) {}

WorkoutHomeScreen::~WorkoutHomeScreen() {
    DestroyView();
}

void WorkoutHomeScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    const SpacingMetrics& s = theme_.Tokens().spacing;
    lastToast_.clear();

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, s.gap, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    lv_obj_t* listHost = lv_obj_create(root);
    lv_obj_set_width(listHost, LV_PCT(100));
    lv_obj_set_flex_grow(listHost, 1);
    lv_obj_add_style(listHost, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(listHost, false);

    list_ = std::make_unique<FocusList>(listHost, theme_, group_);
    const std::string startLabel =
        state_.session.active ? "Resume Active Workout" : "Start New Workout";
    std::vector<FocusListItem> items{
        {LV_SYMBOL_CHARGE, startLabel, LV_SYMBOL_RIGHT},
        {LV_SYMBOL_LIST, "Workout History", std::to_string(state_.history.size())},
        {LV_SYMBOL_DIRECTORY, "Export / Import (microSD)", LV_SYMBOL_RIGHT},
    };
    list_->SetItems(items);
    list_->ApplyProfile(profile);
    list_->SetActivateCallback([this](std::size_t idx) {
        savedFocusIndex_ = idx;
        if (idx == 0) {
            state_.StartOrResume();
        }
        if (onAction_ && idx <= static_cast<std::size_t>(WorkoutMenuAction::ExportImport)) {
            onAction_(static_cast<WorkoutMenuAction>(idx));
        }
    });
    list_->FocusIndex(savedFocusIndex_);

    toastBanner_ = lv_obj_create(root);
    lv_obj_set_size(toastBanner_, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_add_style(toastBanner_, theme_.Pill(), LV_PART_MAIN);
    lv_obj_set_style_border_color(toastBanner_,
                                  lv_color_hex(theme_.Tokens().colors.accent.primary),
                                  LV_PART_MAIN);
    lv_obj_set_style_pad_hor(toastBanner_, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(toastBanner_, 6, LV_PART_MAIN);
    toastLabel_ = lv_label_create(toastBanner_);
    lv_obj_add_style(toastLabel_, theme_.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(toastLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    RefreshToast();
}

void WorkoutHomeScreen::DestroyView() {
    if (list_ != nullptr) {
        savedFocusIndex_ = list_->FocusedIndex();
        list_.reset();
    }
    toastBanner_ = nullptr;
    toastLabel_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkoutHomeScreen::FocusIndex() const {
    return list_ != nullptr ? list_->FocusedIndex() : savedFocusIndex_;
}

void WorkoutHomeScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index;
    if (list_ != nullptr) {
        list_->FocusIndex(index);
    }
}

void WorkoutHomeScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void WorkoutHomeScreen::SyncFromState() {
    RefreshToast();
}

void WorkoutHomeScreen::RefreshToast() {
    if (toastBanner_ == nullptr || toastLabel_ == nullptr) {
        return;
    }
    const bool show = !state_.toastMessage.empty();
    lv_obj_set_hidden(toastBanner_, !show);
    if (show && state_.toastMessage != lastToast_) {
        lastToast_ = state_.toastMessage;
        lv_label_set_text(toastLabel_, lastToast_.c_str());
    }
}

}  // namespace player::presentation
