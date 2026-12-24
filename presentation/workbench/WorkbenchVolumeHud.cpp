#include "workbench/WorkbenchVolumeHud.hpp"
#include "workbench/WorkbenchMotion.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

namespace player::presentation {

WorkbenchVolumeHud::WorkbenchVolumeHud(lv_obj_t* screenRoot, WorkbenchTheme& theme)
    : theme_(theme) {
    pill_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(pill_, true);
    lv_obj_set_clickable(pill_, false);
    lv_obj_set_scrollable(pill_, false);
    lv_obj_set_size(pill_, 196, 30);
    lv_obj_set_style_radius(pill_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(pill_, lv_color_hex(0x141B2BU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pill_, 180U, LV_PART_MAIN);
    lv_obj_set_style_border_width(pill_, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(pill_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pill_, 68U, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(pill_, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(pill_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(pill_, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(pill_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(pill_, LV_ALIGN_TOP_MID, 0, 32);

    iconLbl_ = lv_label_create(pill_);
    lv_obj_set_style_text_font(iconLbl_, &lv_font_montserrat_12, LV_PART_MAIN);

    bar_ = lv_bar_create(pill_);
    lv_obj_set_height(bar_, 5);
    lv_obj_set_flex_grow(bar_, 1);
    lv_obj_add_style(bar_, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(bar_, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(bar_, 0, 100);
    lv_obj_set_clickable(bar_, false);

    valueLbl_ = lv_label_create(pill_);
    lv_obj_set_width(valueLbl_, 48);
    lv_obj_set_style_text_align(valueLbl_, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_font(valueLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

    lv_obj_set_hidden(pill_, true);
}

WorkbenchVolumeHud::~WorkbenchVolumeHud() {
    if (holdTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(holdTimer_);
    }
    holdTimer_ = nullptr;
    if (pill_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(pill_, &WorkbenchVolumeHud::FadeExecCb);
        motion::CancelTranslate(pill_);
        lv_obj_delete(pill_);
    }
    pill_ = nullptr;
    iconLbl_ = nullptr;
    bar_ = nullptr;
    valueLbl_ = nullptr;
}

void WorkbenchVolumeHud::PresentPill(const core::DisplayProfile& profile, uint8_t percent,
                                     uint32_t borderHex, lv_opa_t borderOpa, const char* symbol,
                                     uint32_t iconHex, uint32_t barHex, const char* valueText,
                                     uint32_t textHex, uint32_t holdMs) {
    if (pill_ == nullptr) {
        return;
    }
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool light = theme_.IsLightMode();
    const bool glass = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    lv_anim_delete(pill_, &WorkbenchVolumeHud::FadeExecCb);
    lv_obj_set_size(pill_, isQvga ? 168 : 196, isQvga ? 26 : 30);
    lv_obj_align(pill_, LV_ALIGN_TOP_MID, 0, isQvga ? 25 : 33);
    lv_obj_set_style_bg_color(pill_, lv_color_hex(light ? 0xFFFFFFU : 0x141B2BU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        pill_, glass ? static_cast<lv_opa_t>(light ? 232U : 222U) : LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_opa(pill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(pill_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pill_, borderOpa, LV_PART_MAIN);

    lv_label_set_text(iconLbl_, symbol);
    lv_obj_set_style_text_color(iconLbl_, lv_color_hex(iconHex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_, lv_color_hex(barHex), LV_PART_INDICATOR);
    lv_bar_set_value(bar_, std::min<uint8_t>(percent, 100U), LV_ANIM_OFF);
    lv_label_set_text(valueLbl_, valueText);
    lv_obj_set_style_text_color(valueLbl_, lv_color_hex(textHex), LV_PART_MAIN);

    lv_obj_set_hidden(pill_, false);
    lv_obj_move_foreground(pill_);
    motion::SlideInY(pill_, -10, motion::kToastSlideMs);
    if (holdTimer_ != nullptr) {
        lv_timer_delete(holdTimer_);
    }
    holdTimer_ = lv_timer_create(&WorkbenchVolumeHud::HoldTimerCb, holdMs, this);
    lv_timer_set_repeat_count(holdTimer_, 1);
}

void WorkbenchVolumeHud::Show(uint8_t volumePercent, const core::DisplayProfile& profile,
                              uint32_t holdMs) {
    const uint8_t pct = std::min<uint8_t>(volumePercent, 100U);
    const bool muted = (pct == 0U);
    const uint32_t fgHex = theme_.TextHex();
    const uint32_t defaultBorder = theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU;
    char buf[12]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    PresentPill(profile, pct, muted ? WorkbenchColors::kDanger : defaultBorder,
                muted ? LV_OPA_80 : (theme_.IsLightMode() ? 52U : 68U),
                muted ? LV_SYMBOL_MUTE : (pct >= 60U ? LV_SYMBOL_VOLUME_MAX : LV_SYMBOL_VOLUME_MID),
                muted ? WorkbenchColors::kDanger : fgHex,
                muted ? WorkbenchColors::kDanger : theme_.AccentHex(),
                muted ? "Muted" : buf,
                muted ? WorkbenchColors::kDanger : fgHex, holdMs);
}

void WorkbenchVolumeHud::ShowCharging(uint8_t batteryPercent, const core::DisplayProfile& profile,
                                      uint32_t holdMs) {
    const uint8_t pct = std::min<uint8_t>(batteryPercent, 100U);
    char buf[12]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    const uint32_t okHex = theme_.SuccessTextHex();
    PresentPill(profile, pct, WorkbenchColors::kSuccess, LV_OPA_80, LV_SYMBOL_CHARGE,
                okHex, WorkbenchColors::kSuccess, buf, okHex, holdMs);
}

void WorkbenchVolumeHud::Hide() {
    if (holdTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(holdTimer_);
    }
    holdTimer_ = nullptr;
    if (pill_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(pill_, &WorkbenchVolumeHud::FadeExecCb);
        motion::CancelTranslate(pill_);
        lv_obj_set_hidden(pill_, true);
    }
}

void WorkbenchVolumeHud::StartFadeOut() {
    if (pill_ == nullptr) {
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, pill_);
    lv_anim_set_exec_cb(&a, &WorkbenchVolumeHud::FadeExecCb);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&a, 240U);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_completed_cb(&a, &WorkbenchVolumeHud::FadeDoneCb);
    lv_anim_start(&a);
    motion::SlideOutY(pill_, -8, 220U, nullptr, nullptr);
}

void WorkbenchVolumeHud::HoldTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->holdTimer_ = nullptr;
        self->StartFadeOut();
    }
}

void WorkbenchVolumeHud::FadeExecCb(void* obj, int32_t value) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

void WorkbenchVolumeHud::FadeDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_anim_get_user_data(anim));
    if (self != nullptr && self->pill_ != nullptr) {
        motion::CancelTranslate(self->pill_);
        lv_obj_set_hidden(self->pill_, true);
        lv_obj_set_style_opa(self->pill_, LV_OPA_COVER, LV_PART_MAIN);
    }
}

}  // namespace player::presentation