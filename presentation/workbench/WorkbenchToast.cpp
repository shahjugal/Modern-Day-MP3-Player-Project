#include "workbench/WorkbenchToast.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"

namespace player::presentation {
namespace {

uint32_t HighContrastOnColor(uint32_t hex) {
    const uint32_t r = (hex >> 16U) & 0xFFU;
    const uint32_t g = (hex >> 8U) & 0xFFU;
    const uint32_t b = hex & 0xFFU;
    const uint32_t luma = (299U * r + 587U * g + 114U * b) / 1000U;
    return (luma >= 175U) ? 0x0B0F19U : 0xFFFFFFU;
}

std::string ShortenPathSuffix(const std::string& raw) {
    const std::size_t slash = raw.find_last_of("/\\");
    if (slash == std::string::npos || slash == 0U || raw.size() <= 34U) {
        return raw;
    }
    const std::size_t prevSlash = raw.find_last_of("/\\", slash - 1U);
    if (prevSlash == std::string::npos) {
        return raw.substr(slash + 1U);
    }
    return raw.substr(prevSlash + 1U);
}

void SplitLegacyMessage(const std::string& msg, std::string& outTitle, std::string& outDetail) {
    const std::size_t sep = msg.find(": ");
    if (sep != std::string::npos && sep >= 3U && sep + 2U < msg.size()) {
        outTitle = msg.substr(0, sep);
        outDetail = ShortenPathSuffix(msg.substr(sep + 2U));
        return;
    }
    outTitle = msg;
    outDetail.clear();
}

}  // namespace

WorkbenchToast::WorkbenchToast(lv_obj_t* screenRoot, WorkbenchTheme& theme) : theme_(theme) {
    pill_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(pill_, true);
    lv_obj_set_clickable(pill_, false);
    lv_obj_set_scrollable(pill_, false);
    lv_obj_set_size(pill_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(pill_, LV_PCT(92), LV_PART_MAIN);
    lv_obj_set_style_radius(pill_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pill_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_left(pill_, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(pill_, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(pill_, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_column(pill_, 9, LV_PART_MAIN);
    lv_obj_set_flex_flow(pill_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(pill_, LV_ALIGN_BOTTOM_MID, 0, -10);

    // Subtle glowing concentric halo behind circular SDF icon badge (zero blur buffer).
    badgeHalo_ = lv_obj_create(pill_);
    lv_obj_set_size(badgeHalo_, 26, 26);
    lv_obj_set_style_radius(badgeHalo_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(badgeHalo_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(badgeHalo_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(badgeHalo_, false);
    lv_obj_set_clickable(badgeHalo_, false);

    badgeCore_ = lv_obj_create(badgeHalo_);
    lv_obj_set_size(badgeCore_, 20, 20);
    lv_obj_center(badgeCore_);
    lv_obj_set_style_radius(badgeCore_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badgeCore_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(badgeCore_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(badgeCore_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(badgeCore_, false);
    lv_obj_set_clickable(badgeCore_, false);

    badgeIcon_ = CreateMediaIcon(badgeCore_, MediaIcon::InfoCircle, 0xFFFFFFU, 12);
    lv_obj_center(badgeIcon_);

    lv_obj_t* textCol = lv_obj_create(pill_);
    lv_obj_set_size(textCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(textCol, 224, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(textCol, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(textCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(textCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(textCol, 1, LV_PART_MAIN);
    lv_obj_set_flex_flow(textCol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(textCol, false);
    lv_obj_set_clickable(textCol, false);

    titleLbl_ = lv_label_create(textCol);
    lv_obj_set_style_text_font(titleLbl_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_label_set_long_mode(titleLbl_, LV_LABEL_LONG_DOT);

    detailLbl_ = lv_label_create(textCol);
    lv_obj_set_style_text_font(detailLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_label_set_long_mode(detailLbl_, LV_LABEL_LONG_DOT);
    lv_obj_set_hidden(detailLbl_, true);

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
    badgeHalo_ = nullptr;
    badgeCore_ = nullptr;
    badgeIcon_ = nullptr;
    titleLbl_ = nullptr;
    detailLbl_ = nullptr;
}

void WorkbenchToast::Show(const std::string& message, ToastKind kind, uint32_t durationMs) {
    if (message.empty()) {
        return;
    }
    std::string title;
    std::string detail;
    SplitLegacyMessage(message, title, detail);
    ShowDetail(title, detail, kind, durationMs);
}

void WorkbenchToast::ShowDetail(const std::string& title, const std::string& detail, ToastKind kind,
                                uint32_t durationMs) {
    if (pill_ == nullptr || titleLbl_ == nullptr || title.empty()) {
        return;
    }
    const bool light = theme_.IsLightMode();
    const bool glass = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);

    // Option 3A: neutral matte/glass pill with tinted glowing circular SDF icon badge.
    const uint32_t bgHex = light ? 0xFFFFFFU : 0x161A24U;
    const uint32_t borderHex = light ? 0x0F172AU : 0xFFFFFFU;
    const lv_opa_t borderOpa = light ? 42U : 56U;

    uint32_t badgeHex = theme_.AccentHex();
    MediaIcon icon = MediaIcon::InfoCircle;
    if (kind == ToastKind::Success) {
        badgeHex = WorkbenchColors::kSuccess;
        icon = MediaIcon::Check;
    } else if (kind == ToastKind::Warning) {
        badgeHex = WorkbenchColors::kWarning;
        icon = MediaIcon::Warning;
    } else if (kind == ToastKind::Error) {
        badgeHex = WorkbenchColors::kDanger;
        icon = MediaIcon::Close;
    }

    lv_anim_delete(pill_, &WorkbenchToast::FadeExecCb);
    lv_obj_set_style_bg_color(pill_, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        pill_, glass ? static_cast<lv_opa_t>(light ? 236U : 226U) : LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_opa(pill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(pill_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pill_, borderOpa, LV_PART_MAIN);

    lv_obj_set_style_bg_color(badgeHalo_, lv_color_hex(badgeHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badgeHalo_, light ? 30U : 44U, LV_PART_MAIN);
    lv_obj_set_style_border_color(badgeHalo_, lv_color_hex(badgeHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(badgeHalo_, light ? 72U : 92U, LV_PART_MAIN);
    lv_obj_set_style_bg_color(badgeCore_, lv_color_hex(badgeHex), LV_PART_MAIN);
    SetMediaIcon(badgeIcon_, icon, HighContrastOnColor(badgeHex));

    lv_label_set_text(titleLbl_, title.c_str());
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(theme_.TextHex()), LV_PART_MAIN);

    if (!detail.empty()) {
        lv_label_set_text(detailLbl_, detail.c_str());
        lv_obj_set_style_text_color(detailLbl_, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
        lv_obj_set_hidden(detailLbl_, false);
        lv_obj_set_style_pad_ver(pill_, 6, LV_PART_MAIN);
    } else {
        lv_obj_set_hidden(detailLbl_, true);
        lv_obj_set_style_pad_ver(pill_, 7, LV_PART_MAIN);
    }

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
