#include "presentation/PlaceholderScreen.hpp"

#include <lvgl.h>

#include <cstdio>

namespace player::presentation {

namespace {

void ActionClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* self = static_cast<PlaceholderScreen*>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->HandleDrillClicked();
    }
}

}  // namespace

PlaceholderScreen::PlaceholderScreen(std::string title, Theme& theme, DrillCallback onDrill)
    : title_(std::move(title)), theme_(theme), onDrill_(std::move(onDrill)) {}

PlaceholderScreen::~PlaceholderScreen() {
    DestroyView();
}

void PlaceholderScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root_, false);

    card_ = lv_obj_create(root_);
    lv_obj_add_style(card_, theme_.Card(), LV_PART_MAIN);
    lv_obj_set_flex_flow(card_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(card_, false);

    nameLabel_ = lv_label_create(card_);
    lv_label_set_text(nameLabel_, title_.c_str());
    lv_obj_add_style(nameLabel_, theme_.LabelPrimary(), LV_PART_MAIN);

    layoutLabel_ = lv_label_create(card_);
    lv_obj_add_style(layoutLabel_, theme_.AccentText(), LV_PART_MAIN);

    hintLabel_ = lv_label_create(card_);
    lv_label_set_text(hintLabel_, "Esc: back | Hold Esc: Home");
    lv_obj_add_style(hintLabel_, theme_.LabelMuted(), LV_PART_MAIN);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (onDrill_) {
        actionBtn_ = lv_button_create(card_);
        theme_.ApplyFocusableCard(actionBtn_);
        actionLabel_ = lv_label_create(actionBtn_);
        lv_label_set_text(actionLabel_, "Open Nested View");
        lv_obj_add_style(actionLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_add_event_cb(actionBtn_, &ActionClickCb, LV_EVENT_CLICKED, this);
        lv_group_add_obj(group_, actionBtn_);
        lv_group_focus_obj(actionBtn_);
    }

    ApplyProfileLayout(profile);
}

void PlaceholderScreen::DestroyView() {
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
    root_ = nullptr;
    card_ = nullptr;
    nameLabel_ = nullptr;
    layoutLabel_ = nullptr;
    hintLabel_ = nullptr;
    actionBtn_ = nullptr;
    actionLabel_ = nullptr;
}

void PlaceholderScreen::OnResize(const core::DisplayProfile& profile) {
    ApplyProfileLayout(profile);
}

void PlaceholderScreen::HandleDrillClicked() {
    if (onDrill_) {
        onDrill_();
    }
}

void PlaceholderScreen::ApplyProfileLayout(const core::DisplayProfile& profile) {
    if (root_ == nullptr || card_ == nullptr) {
        return;
    }

    const SpacingMetrics& s = theme_.Tokens().spacing;
    char text[64]{};
    std::snprintf(text, sizeof(text), "%ux%u %s", profile.width, profile.height,
                  core::DisplayProfile::LayoutClassName(profile.layoutClass));
    lv_label_set_text(layoutLabel_, text);

    lv_obj_set_style_pad_all(root_, s.padOuter, LV_PART_MAIN);
    lv_obj_set_width(card_, LV_PCT(100));
    lv_obj_set_height(card_, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(card_, s.padCard + 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card_, s.gap, LV_PART_MAIN);

    lv_obj_set_style_text_font(nameLabel_, theme_.FontFor(FontRole::Title), LV_PART_MAIN);
    lv_obj_set_style_text_font(layoutLabel_, theme_.FontFor(FontRole::Body), LV_PART_MAIN);
    lv_obj_set_style_text_font(hintLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    if (actionBtn_ != nullptr && actionLabel_ != nullptr) {
        lv_obj_set_style_pad_hor(actionBtn_, s.padCard + 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(actionBtn_, s.padCard, LV_PART_MAIN);
        lv_obj_set_style_text_font(actionLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
    }

    lv_obj_invalidate(root_);
}

}  // namespace player::presentation
