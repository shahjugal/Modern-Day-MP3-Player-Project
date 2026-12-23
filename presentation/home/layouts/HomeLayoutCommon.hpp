#pragma once

#include <lvgl.h>

#include <cstddef>
#include <cstdio>

#include "home/layouts/IHomeLayout.hpp"

namespace player::presentation::home_detail {

inline const char* SymbolFor(core::ShellEntry entry) {
    switch (entry) {
        case core::ShellEntry::Music:
            return LV_SYMBOL_AUDIO;
        case core::ShellEntry::Workout:
            return LV_SYMBOL_CHARGE;
        case core::ShellEntry::Settings:
            return LV_SYMBOL_SETTINGS;
    }
    return LV_SYMBOL_AUDIO;
}

struct CardBinding {
    HomeSelectCallback onSelect;
    HomeFocusCallback onFocus;
    core::ShellEntry entry;
    std::size_t index;
};

inline void CardEventCb(lv_event_t* e) {
    auto* binding = static_cast<CardBinding*>(lv_event_get_user_data(e));
    if (binding == nullptr) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED && binding->onSelect) {
        binding->onSelect(binding->entry);
    } else if (code == LV_EVENT_FOCUSED && binding->onFocus) {
        binding->onFocus(binding->index);
    }
}

inline void CardDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<CardBinding*>(lv_event_get_user_data(e));
}

inline void AttachCardCallbacks(lv_obj_t* btn, core::ShellEntry entry, std::size_t index,
                                HomeSelectCallback onSelect, HomeFocusCallback onFocus) {
    auto* binding = new CardBinding{std::move(onSelect), std::move(onFocus), entry, index};
    lv_obj_add_event_cb(btn, &CardEventCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &CardEventCb, LV_EVENT_FOCUSED, binding);
    lv_obj_add_event_cb(btn, &CardDeleteCb, LV_EVENT_DELETE, binding);
}

inline lv_obj_t* BuildFooterBar(lv_obj_t* parent, Theme& theme, lv_obj_t*& outLeft,
                                lv_obj_t*& outRight) {
    const SpacingMetrics& s = theme.Tokens().spacing;
    lv_obj_t* bar = lv_obj_create(parent);
    lv_obj_set_size(bar, LV_PCT(100), s.footerHeight);
    lv_obj_add_style(bar, theme.Bar(), LV_PART_MAIN);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(bar, s.padOuter, LV_PART_MAIN);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(bar, false);

    outLeft = lv_label_create(bar);
    lv_obj_add_style(outLeft, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outLeft, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
    lv_label_set_long_mode(outLeft, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(outLeft, 1);

    outRight = lv_label_create(bar);
    lv_obj_add_style(outRight, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outRight, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
    return bar;
}

inline void UpdateFooterLabels(lv_obj_t* left, lv_obj_t* right, const HomeViewState& state) {
    if (left != nullptr) {
        const std::string status =
            (state.isPlaying ? std::string(LV_SYMBOL_PLAY " ") : std::string("Paused | ")) +
            state.nowPlayingTitle;
        lv_label_set_text(left, status.c_str());
    }
    if (right != nullptr) {
        char vol[24]{};
        std::snprintf(vol, sizeof(vol), "Vol: %u%%", static_cast<unsigned>(state.volumePercent));
        lv_label_set_text(right, vol);
    }
}

inline std::size_t FindFocusedCard(lv_group_t* group,
                                   const std::array<lv_obj_t*, HomeViewState::kEntryCount>& cards,
                                   std::size_t fallback) {
    if (group == nullptr) {
        return fallback;
    }
    lv_obj_t* focused = lv_group_get_focused(group);
    for (std::size_t i = 0; i < cards.size(); ++i) {
        if (cards[i] == focused) {
            return i;
        }
    }
    return fallback;
}

}  // namespace player::presentation::home_detail
