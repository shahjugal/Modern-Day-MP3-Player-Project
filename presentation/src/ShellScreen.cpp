#include "presentation/ShellScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

namespace player::presentation {

namespace {

struct ShellLayoutSpec {
    lv_flex_flow_t rowFlow;
    lv_flex_flow_t cardFlow;
    lv_flex_align_t cardMainAlign;
    int16_t cardWidth;  // 0 means LV_PCT(100)
    int16_t cardHeight;
    int16_t cardPadHor;
    int16_t cardPadVer;
    int16_t cardGap;
};

ShellLayoutSpec LayoutSpecFor(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return ShellLayoutSpec{LV_FLEX_FLOW_ROW, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, 92,
                                   116, 6, 6, 6};
        case core::LayoutClass::Compact:
            return ShellLayoutSpec{LV_FLEX_FLOW_COLUMN, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, 0,
                                   86, 24, 12, 10};
        case core::LayoutClass::Standard:
            return ShellLayoutSpec{LV_FLEX_FLOW_ROW, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER,
                                   134, 150, 12, 12, 10};
        case core::LayoutClass::Wide:
            return ShellLayoutSpec{LV_FLEX_FLOW_ROW, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER,
                                   210, 210, 12, 12, 10};
    }
    return ShellLayoutSpec{LV_FLEX_FLOW_ROW, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, 134, 150,
                           12, 12, 10};
}

void ApplyCardGeometry(lv_obj_t* card, const ShellLayoutSpec& spec, const lv_font_t* iconFont,
                       const lv_font_t* labelFont) {
    lv_obj_set_flex_flow(card, spec.cardFlow);
    lv_obj_set_flex_align(card, spec.cardMainAlign, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(card, spec.cardWidth == 0 ? LV_PCT(100) : spec.cardWidth, spec.cardHeight);
    lv_obj_set_style_pad_hor(card, spec.cardPadHor, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, spec.cardPadVer, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(card, spec.cardGap, LV_PART_MAIN);

    lv_obj_t* icon = lv_obj_get_child(card, 0);
    lv_obj_t* text = lv_obj_get_child(card, 1);
    if (icon != nullptr) {
        lv_obj_set_style_text_font(icon, iconFont, LV_PART_MAIN);
    }
    if (text != nullptr) {
        lv_obj_set_style_text_font(text, labelFont, LV_PART_MAIN);
    }
}

struct CardBinding {
    ShellScreen* screen;
    core::ShellEntry entry;
};

void CardEventCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* binding = static_cast<CardBinding*>(lv_event_get_user_data(e));
    if (binding != nullptr && binding->screen != nullptr) {
        binding->screen->HandleEntryClicked(binding->entry);
    }
}

void CardDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<CardBinding*>(lv_event_get_user_data(e));
}

}  // namespace

ShellScreen::ShellScreen(core::App& app, Theme& theme) : app_(app), theme_(theme) {}

ShellScreen::~ShellScreen() {
    DestroyView();
}

void ShellScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    lastStatusText_.clear();
    lastVolume_ = 255;

    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(root_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(root_, false);

    BuildMenu();
    BuildFooter();
    ApplyProfileLayout(profile);
    SyncFromState();
}

void ShellScreen::DestroyView() {
    if (group_ != nullptr && lv_is_initialized()) {
        lastFocusIndex_ = FocusIndex();
        lv_group_delete(group_);
    }
    group_ = nullptr;
    root_ = nullptr;
    menuRow_ = nullptr;
    cards_.fill(nullptr);
    footer_ = nullptr;
    statusLabel_ = nullptr;
    volumeLabel_ = nullptr;
}

std::size_t ShellScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return lastFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        if (cards_[i] == focused) {
            return i;
        }
    }
    return lastFocusIndex_;
}

void ShellScreen::SetFocusIndex(std::size_t index) {
    lastFocusIndex_ = std::min<std::size_t>(index, cards_.size() - 1);
    if (group_ != nullptr && cards_[lastFocusIndex_] != nullptr) {
        lv_group_focus_obj(cards_[lastFocusIndex_]);
    }
}

void ShellScreen::OnResize(const core::DisplayProfile& profile) {
    ApplyProfileLayout(profile);
}

void ShellScreen::BuildMenu() {
    menuRow_ = lv_obj_create(root_);
    lv_obj_set_width(menuRow_, LV_PCT(100));
    lv_obj_set_flex_grow(menuRow_, 1);
    lv_obj_add_style(menuRow_, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(menuRow_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_flex_align(menuRow_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(menuRow_, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    cards_[0] = CreateMenuCard(menuRow_, LV_SYMBOL_AUDIO, "Music", core::ShellEntry::Music);
    cards_[1] = CreateMenuCard(menuRow_, LV_SYMBOL_CHARGE, "Workout", core::ShellEntry::Workout);
    cards_[2] = CreateMenuCard(menuRow_, LV_SYMBOL_SETTINGS, "Settings", core::ShellEntry::Settings);

    for (lv_obj_t* card : cards_) {
        lv_group_add_obj(group_, card);
    }
    lv_group_focus_obj(cards_[0]);
}

void ShellScreen::BuildFooter() {
    footer_ = lv_obj_create(root_);
    lv_obj_set_width(footer_, LV_PCT(100));
    lv_obj_add_style(footer_, theme_.Bar(), LV_PART_MAIN);
    lv_obj_set_style_border_side(footer_, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(footer_, 16, LV_PART_MAIN);
    lv_obj_set_flex_flow(footer_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(footer_, false);

    statusLabel_ = lv_label_create(footer_);
    lv_obj_add_style(statusLabel_, theme_.LabelMuted(), LV_PART_MAIN);

    volumeLabel_ = lv_label_create(footer_);
    lv_obj_add_style(volumeLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
}

lv_obj_t* ShellScreen::CreateMenuCard(lv_obj_t* parent, const char* symbol, const char* title,
                                      core::ShellEntry entry) {
    lv_obj_t* btn = lv_button_create(parent);
    theme_.ApplyFocusableCard(btn);

    lv_obj_t* icon = lv_label_create(btn);
    lv_label_set_text(icon, symbol);
    lv_obj_add_style(icon, theme_.AccentText(), LV_PART_MAIN);

    lv_obj_t* text = lv_label_create(btn);
    lv_label_set_text(text, title);
    lv_obj_add_style(text, theme_.LabelPrimary(), LV_PART_MAIN);

    auto* binding = new CardBinding{this, entry};
    lv_obj_add_event_cb(btn, &CardEventCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &CardDeleteCb, LV_EVENT_DELETE, binding);

    return btn;
}

void ShellScreen::ApplyProfileLayout(const core::DisplayProfile& profile) {
    if (root_ == nullptr) {
        return;
    }

    const SpacingMetrics& spacing = theme_.Tokens().spacing;
    const ShellLayoutSpec spec = LayoutSpecFor(profile.layoutClass);
    const lv_font_t* metaFont = theme_.FontFor(FontRole::Meta);
    const lv_font_t* iconFont = theme_.FontFor(FontRole::Icon);
    const lv_font_t* labelFont = theme_.FontFor(FontRole::Body);

    lv_obj_set_style_text_font(statusLabel_, metaFont, LV_PART_MAIN);
    lv_obj_set_style_text_font(volumeLabel_, metaFont, LV_PART_MAIN);
    lv_obj_set_height(footer_, spacing.footerHeight);

    lv_obj_set_flex_flow(menuRow_, spec.rowFlow);
    lv_obj_set_style_pad_all(menuRow_, spacing.padOuter, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(menuRow_, spacing.gap, LV_PART_MAIN);

    for (lv_obj_t* card : cards_) {
        ApplyCardGeometry(card, spec, iconFont, labelFont);
    }

    lv_obj_invalidate(root_);
}

void ShellScreen::SyncFromState() {
    if (statusLabel_ == nullptr || volumeLabel_ == nullptr) {
        return;
    }
    const core::AppState& state = app_.State();
    if (state.lastStatus != lastStatusText_) {
        lastStatusText_ = state.lastStatus;
        lv_label_set_text(statusLabel_, lastStatusText_.c_str());
    }
    if (state.volumePercent != lastVolume_) {
        lastVolume_ = state.volumePercent;
        char volText[32]{};
        std::snprintf(volText, sizeof(volText), "Vol: %u%%",
                      static_cast<unsigned>(lastVolume_));
        lv_label_set_text(volumeLabel_, volText);
    }
}

void ShellScreen::HandleEntryClicked(core::ShellEntry entry) {
    lastFocusIndex_ = static_cast<std::size_t>(entry);
    app_.SelectEntry(entry);
    SyncFromState();
    if (entrySelectedCb_) {
        entrySelectedCb_(entry);
    }
}

}  // namespace player::presentation
