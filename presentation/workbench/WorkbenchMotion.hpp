#pragma once

#include <lvgl.h>

#include <algorithm>
#include <cstdint>

namespace player::presentation::motion {

// iOS-aligned timings kept snappy for rotary/physical-button hardware (0 ms when reduced).
constexpr uint32_t kLaunchZoomMs = 230U;
constexpr uint32_t kNavPushMs = 230U;
constexpr uint32_t kNavPopMs = 210U;
constexpr uint32_t kSheetInMs = 220U;
constexpr uint32_t kSheetOutMs = 170U;
constexpr uint32_t kPageSlideMs = 170U;
constexpr uint32_t kCarouselSlideMs = 150U;
constexpr uint32_t kCalendarSlideMs = 150U;
constexpr uint32_t kTrashSlideMs = 140U;
constexpr uint32_t kTrackNudgeMs = 180U;
constexpr uint32_t kToastSlideMs = 190U;
constexpr uint32_t kArcSmoothMs = 180U;

inline bool& EnabledFlag() {
    static bool s_enabled = false;  // Off by default so headless/Classic tests stay deterministic.
    return s_enabled;
}

inline void SetEnabled(bool enabled) { EnabledFlag() = enabled; }
inline bool IsEnabled() { return EnabledFlag(); }

// Fast-out slow-in cubic deceleration matching iOS UIKit transitions (integer math, ESP32-safe).
inline int32_t EaseOutCubic(const lv_anim_t* a) {
    if (a == nullptr || a->duration <= 0) {
        return a != nullptr ? a->end_value : 0;
    }
    const int64_t t = std::clamp<int64_t>(
        (static_cast<int64_t>(a->act_time) * 1024LL) / a->duration, 0LL, 1024LL);
    const int64_t inv = 1024LL - t;
    const int64_t inv3 = (inv * inv * inv) / (1024LL * 1024LL);  // 0..1024
    const int64_t step = 1024LL - inv3;
    return static_cast<int32_t>(
        a->start_value + ((static_cast<int64_t>(a->end_value - a->start_value) * step) / 1024LL));
}

inline int32_t EaseInCubic(const lv_anim_t* a) {
    if (a == nullptr || a->duration <= 0) {
        return a != nullptr ? a->end_value : 0;
    }
    const int64_t t = std::clamp<int64_t>(
        (static_cast<int64_t>(a->act_time) * 1024LL) / a->duration, 0LL, 1024LL);
    const int64_t step = (t * t * t) / (1024LL * 1024LL);  // 0..1024
    return static_cast<int32_t>(
        a->start_value + ((static_cast<int64_t>(a->end_value - a->start_value) * step) / 1024LL));
}

inline void TranslateXExecCb(void* obj, int32_t v) {
    lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(obj), v, LV_PART_MAIN);
}

inline void TranslateYExecCb(void* obj, int32_t v) {
    lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(obj), v, LV_PART_MAIN);
}

inline void ArcValueExecCb(void* obj, int32_t v) {
    lv_arc_set_value(static_cast<lv_obj_t*>(obj), v);
}

inline void ArcWidthExecCb(void* obj, int32_t v) {
    lv_obj_t* arc = static_cast<lv_obj_t*>(obj);
    lv_obj_set_style_arc_width(arc, v, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, v, LV_PART_INDICATOR);
}

inline void CancelTranslate(lv_obj_t* obj) {
    if (obj == nullptr || !lv_is_initialized()) {
        return;
    }
    lv_anim_delete(obj, &TranslateXExecCb);
    lv_anim_delete(obj, &TranslateYExecCb);
    lv_obj_set_style_translate_x(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_translate_y(obj, 0, LV_PART_MAIN);
}

inline void SlideInX(lv_obj_t* obj, int32_t fromOffset, uint32_t durationMs = kPageSlideMs) {
    if (obj == nullptr || fromOffset == 0) {
        return;
    }
    lv_anim_delete(obj, &TranslateXExecCb);
    if (!IsEnabled() || durationMs == 0U) {
        lv_obj_set_style_translate_x(obj, 0, LV_PART_MAIN);
        return;
    }
    lv_obj_set_style_translate_x(obj, fromOffset, LV_PART_MAIN);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, &TranslateXExecCb);
    lv_anim_set_values(&a, fromOffset, 0);
    lv_anim_set_duration(&a, durationMs);
    lv_anim_set_path_cb(&a, &EaseOutCubic);
    lv_anim_start(&a);
}

inline void SlideInY(lv_obj_t* obj, int32_t fromOffset, uint32_t durationMs = kSheetInMs) {
    if (obj == nullptr || fromOffset == 0) {
        return;
    }
    lv_anim_delete(obj, &TranslateYExecCb);
    if (!IsEnabled() || durationMs == 0U) {
        lv_obj_set_style_translate_y(obj, 0, LV_PART_MAIN);
        return;
    }
    lv_obj_set_style_translate_y(obj, fromOffset, LV_PART_MAIN);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, &TranslateYExecCb);
    lv_anim_set_values(&a, fromOffset, 0);
    lv_anim_set_duration(&a, durationMs);
    lv_anim_set_path_cb(&a, &EaseOutCubic);
    lv_anim_start(&a);
}

inline void SlideOutY(lv_obj_t* obj, int32_t toOffset, uint32_t durationMs,
                      lv_anim_completed_cb_t onDone, void* userData) {
    if (obj == nullptr) {
        return;
    }
    lv_anim_delete(obj, &TranslateYExecCb);
    if (!IsEnabled() || durationMs == 0U) {
        lv_obj_set_style_translate_y(obj, toOffset, LV_PART_MAIN);
        if (onDone != nullptr) {
            lv_anim_t dummy;
            lv_anim_init(&dummy);
            dummy.user_data = userData;
            onDone(&dummy);
        }
        return;
    }
    const int32_t start = lv_obj_get_style_translate_y(obj, LV_PART_MAIN);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, &TranslateYExecCb);
    lv_anim_set_values(&a, start, toOffset);
    lv_anim_set_duration(&a, durationMs);
    lv_anim_set_path_cb(&a, &EaseInCubic);
    lv_anim_set_user_data(&a, userData);
    lv_anim_set_completed_cb(&a, onDone);
    lv_anim_start(&a);
}

inline void AnimateArcValue(lv_obj_t* arc, int32_t targetVal, uint32_t durationMs = kArcSmoothMs) {
    if (arc == nullptr) {
        return;
    }
    const int32_t cur = lv_arc_get_value(arc);
    lv_anim_delete(arc, &ArcValueExecCb);
    if (!IsEnabled() || durationMs == 0U || std::abs(targetVal - cur) < 4 || targetVal == 0 ||
        targetVal > cur) {
        // Snap immediately on jump-up (new rest / +5s) or zero (skip/reset).
        lv_arc_set_value(arc, targetVal);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, arc);
    lv_anim_set_exec_cb(&a, &ArcValueExecCb);
    lv_anim_set_values(&a, cur, targetVal);
    lv_anim_set_duration(&a, durationMs);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);
}

inline void PulseArcWidth(lv_obj_t* arc, int32_t baseWidth, int32_t boostPx = 2) {
    if (arc == nullptr || !IsEnabled()) {
        return;
    }
    lv_anim_delete(arc, &ArcWidthExecCb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, arc);
    lv_anim_set_exec_cb(&a, &ArcWidthExecCb);
    lv_anim_set_values(&a, baseWidth, baseWidth + boostPx);
    lv_anim_set_duration(&a, 90U);
    lv_anim_set_playback_duration(&a, 140U);
    lv_anim_set_path_cb(&a, &EaseOutCubic);
    lv_anim_start(&a);
}

}  // namespace player::presentation::motion
