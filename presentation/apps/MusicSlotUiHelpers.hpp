#pragma once

#include <lvgl.h>

#include <functional>
#include <vector>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation::music_slot {

struct ActionBinding {
    std::function<void()>* fn = nullptr;
};

inline void InvokeActionCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ActionBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn != nullptr && *b->fn) {
        (*b->fn)();
    }
}

inline void DeleteActionCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ActionBinding*>(lv_event_get_user_data(e));
}

inline void SetTruncatedText(lv_obj_t* lbl, const lv_font_t* font,
                             lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

inline lv_obj_t* MakeCol(lv_obj_t* parent, int32_t gap, lv_flex_align_t mainAlign,
                         lv_flex_align_t crossAlign) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, crossAlign, crossAlign);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

inline lv_obj_t* MakeSlotIconBtn(lv_obj_t* parent, const WorkbenchTheme& theme, MediaIcon icon,
                                 int32_t btnSize, int32_t iconPx, bool primary, bool previewMode,
                                 std::vector<lv_obj_t*>& outControls, lv_obj_t*& outIcon,
                                 std::function<void()>* actionFn) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_set_size(btn, btnSize, btnSize);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    if (primary) {
        theme.ApplyPrimaryFocusable(btn);
    } else {
        lv_obj_set_style_bg_color(
            btn, lv_color_hex(theme.IsLightMode() ? 0xE2E8F0U : 0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, theme.IsLightMode() ? 190U : 26U, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(btn, lv_color_hex(theme.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(btn, 40U, LV_PART_MAIN);
        theme.ApplyFocusable(btn);
    }
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);

    const uint32_t glyphHex = primary ? theme.OnAccentTextHex() : theme.TextHex();
    outIcon = CreateMediaIcon(btn, icon, glyphHex, iconPx);
    lv_obj_center(outIcon);

    if (previewMode) {
        lv_obj_set_clickable(btn, false);
        return btn;
    }
    auto* b = new ActionBinding{actionFn};
    lv_obj_add_event_cb(btn, &InvokeActionCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(btn, &DeleteActionCb, LV_EVENT_DELETE, b);
    outControls.push_back(btn);
    return btn;
}

}  // namespace player::presentation::music_slot
