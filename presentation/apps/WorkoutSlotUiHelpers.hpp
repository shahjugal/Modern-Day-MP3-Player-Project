#pragma once

#include <lvgl.h>

#include <algorithm>
#include <functional>
#include <string>

#include "application/workout/WorkoutService.hpp"

namespace player::presentation::workout_slot {

struct PillActionBinding {
    std::function<void()> fn;
};

inline void PillClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<PillActionBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

inline void PillDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<PillActionBinding*>(lv_event_get_user_data(e));
}

inline void SetLine(lv_obj_t* lbl, const lv_font_t* font,
                    lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

inline void SetIfChanged(lv_obj_t* lbl, const std::string& s) {
    if (lbl == nullptr) {
        return;
    }
    const char* cur = lv_label_get_text(lbl);
    if (cur == nullptr || s != cur) {
        lv_label_set_text(lbl, s.c_str());
    }
}

inline lv_obj_t* MakeTransparentContainer(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

inline std::string ActiveExerciseTag(const core::WorkoutService& svc) {
    const auto& cp = svc.Active();
    if (cp.session.exercises.empty() || cp.activeExerciseIdx >= cp.session.exercises.size()) {
        return "Empty workout";
    }
    const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
    const std::size_t setNo =
        ex.sets.empty() ? 0U : (std::min(cp.activeSetIdx, ex.sets.size() - 1U) + 1U);
    if (setNo == 0U) {
        return ex.titleSnapshot;
    }
    return ex.titleSnapshot + " (" + std::to_string(setNo) + ")";
}

}  // namespace player::presentation::workout_slot
