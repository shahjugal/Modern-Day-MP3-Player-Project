#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchMotion.hpp"

#include <lvgl.h>

namespace player::presentation {

WorkbenchToast::WorkbenchToast(lv_obj_t* screenRoot, WorkbenchTheme& theme) : theme_(theme) {
    pill_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(pill_, true);
    lv_obj_set_clickable(pill_, false);
    lv_obj_set_size(pill_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(pill_, LV_PCT(92), LV_PART_MAIN);
    lv_obj_set_style_radius(pill_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pill_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(pill_, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(pill_, 6, LV_PART_MAIN);
    lv_obj_set_scrollable(pill_, false);
    lv_obj_align(pill_, LV_ALIGN_BOTTOM_MID, 0, -10);

    label_ = lv_label_create(pill_);
    lv_obj_set_style_text_font(label_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_label_set_long_mode(label_, LV_LABEL_LONG_DOT);
    lv_obj_set_hidden(pill_, true);
}

WorkbenchToast::~WorkbenchToast() {
    if (timer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(timer_);
    }
    timer_ = nullptr;
    if (pill_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(pill_, &WorkbenchToast::FadeExecCb);
        motion::CancelTranslate(pill_);
        lv_obj_delete(pill_);
    }
    pill_ = nullptr;
    label_ = nullptr;
}

void WorkbenchToast::Show(const std::string& message, ToastKind kind, uint32_t durationMs) {
    if (pill_ == nullptr || label_ == nullptr || message.empty()) {
        return;
    }
    const bool light = theme_.IsLightMode();
    const bool glass = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);

    uint32_t bg = light ? 0xFFFFFFU : 0x151D2EU;
    uint32_t border = light ? 0x0F172AU : 0xFFFFFFU;
    lv_opa_t borderOpa = light ? 48U : 68U;
    uint32_t textHex = light ? 0x0F172AU : 0xF8FAFCU;

    if (kind == ToastKind::Success) {
        bg = light ? 0xE6F9EEU : 0x0D3322U;
        border = WorkbenchColors::kSuccess;
        borderOpa = LV_OPA_80;
        textHex = light ? 0x0A4A28U : 0xDCFCE7U;
    } else if (kind == ToastKind::Error) {
        bg = light ? 0xFEECEEU : 0x451218U;
        border = WorkbenchColors::kDanger;
        borderOpa = LV_OPA_80;
        textHex = light ? 0x7F1D1DU : 0xFEE2E2U;
    }

    lv_anim_delete(pill_, &WorkbenchToast::FadeExecCb);
    lv_obj_set_style_bg_color(pill_, lv_color_hex(bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        pill_, glass ? static_cast<lv_opa_t>(light ? 232U : 220U) : LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_opa(pill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(pill_, lv_color_hex(border), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pill_, borderOpa, LV_PART_MAIN);
    lv_obj_set_style_text_color(label_, lv_color_hex(textHex), LV_PART_MAIN);

    lv_label_set_text(label_, message.c_str());
    lv_obj_set_hidden(pill_, false);
    lv_obj_move_foreground(pill_);
    motion::SlideInY(pill_, 12, motion::kToastSlideMs);

    if (timer_ != nullptr) {
        lv_timer_delete(timer_);
    }
    timer_ = lv_timer_create(&WorkbenchToast::HideTimerCb, durationMs, this);
    lv_timer_set_repeat_count(timer_, 1);
}

void WorkbenchToast::Hide() {
    if (timer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(timer_);
    }
    timer_ = nullptr;
    if (pill_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(pill_, &WorkbenchToast::FadeExecCb);
        motion::CancelTranslate(pill_);
        lv_obj_set_hidden(pill_, true);
    }
}

void WorkbenchToast::StartFadeOut() {
    if (pill_ == nullptr) {
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, pill_);
    lv_anim_set_exec_cb(&a, &WorkbenchToast::FadeExecCb);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&a, 240U);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_completed_cb(&a, &WorkbenchToast::FadeDoneCb);
    lv_anim_start(&a);
    motion::SlideOutY(pill_, 8, 220U, nullptr, nullptr);
}

void WorkbenchToast::HideTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchToast*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->timer_ = nullptr;
        self->StartFadeOut();
    }
}

void WorkbenchToast::FadeExecCb(void* obj, int32_t value) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

void WorkbenchToast::FadeDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<WorkbenchToast*>(lv_anim_get_user_data(anim));
    if (self != nullptr && self->pill_ != nullptr) {
        motion::CancelTranslate(self->pill_);
        lv_obj_set_hidden(self->pill_, true);
        lv_obj_set_style_opa(self->pill_, LV_OPA_COVER, LV_PART_MAIN);
    }
}

}  // namespace player::presentation
