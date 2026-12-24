#pragma once

#include <lvgl.h>

namespace player::presentation {
namespace detail {

inline void ScrollFadeExecCb(void* var, int32_t opa) {
    lv_obj_set_style_bg_opa(static_cast<lv_obj_t*>(var), static_cast<lv_opa_t>(opa),
                            LV_PART_SCROLLBAR);
}

inline void ScrollFadeEventCb(lv_event_t* e) {
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (obj == nullptr) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        lv_anim_delete(obj, &ScrollFadeExecCb);
        return;
    }
    lv_anim_delete(obj, &ScrollFadeExecCb);
    lv_obj_set_style_bg_opa(obj, 165U, LV_PART_SCROLLBAR);
    if (code == LV_EVENT_SCROLL || code == LV_EVENT_SCROLL_END) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, obj);
        lv_anim_set_exec_cb(&a, &ScrollFadeExecCb);
        lv_anim_set_values(&a, 165, 0);
        lv_anim_set_delay(&a, 650);
        lv_anim_set_duration(&a, 280);
        lv_anim_start(&a);
    }
}

}  // namespace detail

// Enables iOS-style overlay scrollbars that work with LV_INDEV_TYPE_ENCODER focus scrolling.
// (LVGL's built-in LV_SCROLLBAR_MODE_ACTIVE only triggers on pointer drag gestures.)
inline void EnableAutoFadeScrollbar(lv_obj_t* obj, bool lightMode = false) {
    if (obj == nullptr) {
        return;
    }
    // Re-enable scrolling explicitly: Navigator::MountActiveView and MakeCol clear it.
    lv_obj_set_scrollable(obj, true);
    lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(obj, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(obj, lv_color_hex(lightMode ? 0x475569U : 0x94A3B8U),
                              LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_SCROLLBAR);
    lv_obj_add_event_cb(obj, &detail::ScrollFadeEventCb, LV_EVENT_SCROLL_BEGIN, nullptr);
    lv_obj_add_event_cb(obj, &detail::ScrollFadeEventCb, LV_EVENT_SCROLL, nullptr);
    lv_obj_add_event_cb(obj, &detail::ScrollFadeEventCb, LV_EVENT_SCROLL_END, nullptr);
    lv_obj_add_event_cb(obj, &detail::ScrollFadeEventCb, LV_EVENT_DELETE, nullptr);
}

}  // namespace player::presentation
