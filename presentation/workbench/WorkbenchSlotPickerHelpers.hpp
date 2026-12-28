#pragma once

#include <lvgl.h>

#include <cstdint>
#include <functional>

namespace player::presentation::slot_picker_helpers {

inline void SetOneLine(lv_obj_t* lbl, const lv_font_t* font,
                       lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

inline lv_obj_t* MakeSkeletonBar(lv_obj_t* parent, int32_t wPctOrPx, bool isPct, int32_t h,
                                 uint32_t colorHex, uint8_t opa) {
    lv_obj_t* b = lv_obj_create(parent);
    lv_obj_set_size(b, isPct ? LV_PCT(wPctOrPx) : wPctOrPx, h);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, opa, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(b, false);
    lv_obj_set_clickable(b, false);
    return b;
}

struct ClickFnBinding {
    std::function<void()> fn;
};

inline void ClickFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

inline void DeleteFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
}

inline void WireClick(lv_obj_t* obj, std::function<void()> fn) {
    auto* b = new ClickFnBinding{std::move(fn)};
    lv_obj_add_event_cb(obj, &ClickFnCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &DeleteFnCb, LV_EVENT_DELETE, b);
}

}  // namespace player::presentation::slot_picker_helpers
