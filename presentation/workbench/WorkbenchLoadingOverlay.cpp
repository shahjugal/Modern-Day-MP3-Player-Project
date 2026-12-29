#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchMotion.hpp"

#include <algorithm>
#include <cstdio>

namespace player::presentation {

WorkbenchLoadingOverlay::WorkbenchLoadingOverlay(lv_obj_t* screenRoot, WorkbenchTheme& theme)
    : theme_(theme) {
    // Fullscreen click-swallowing dim scrim.
    backdrop_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(backdrop_, true);
    lv_obj_set_size(backdrop_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(backdrop_, 0, 0);
    lv_obj_set_style_bg_color(backdrop_, lv_color_hex(0x05070BU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(backdrop_, 195U, LV_PART_MAIN);
    lv_obj_set_style_border_width(backdrop_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(backdrop_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(backdrop_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(backdrop_, false);
    lv_obj_set_clickable(backdrop_, true);

    card_ = lv_obj_create(backdrop_);
    lv_obj_add_style(card_, theme_.Card(), LV_PART_MAIN);
    lv_obj_set_size(card_, 276, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card_, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card_, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card_, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(card_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(card_, false);
    lv_obj_center(card_);

    titleLbl_ = lv_label_create(card_);
    lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLbl_, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_align(titleLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_width(titleLbl_, LV_PCT(100));
    lv_obj_set_height(titleLbl_, lv_font_get_line_height(&lv_font_montserrat_14));
    lv_label_set_long_mode(titleLbl_, LV_LABEL_LONG_DOT);

    subLbl_ = lv_label_create(card_);
    lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(subLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_align(subLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_width(subLbl_, LV_PCT(100));
    lv_obj_set_height(subLbl_, lv_font_get_line_height(&lv_font_montserrat_10));
    lv_label_set_long_mode(subLbl_, LV_LABEL_LONG_DOT);

    track_ = lv_obj_create(card_);
    lv_obj_set_size(track_, trackWidthPx_, 6);
    lv_obj_add_style(track_, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(track_, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(track_, true, LV_PART_MAIN);
    lv_obj_set_scrollable(track_, false);

    detBar_ = lv_bar_create(track_);
    lv_obj_set_size(detBar_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(detBar_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_add_style(detBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(detBar_, 0, 100);
    lv_obj_set_clickable(detBar_, false);

    indBar_ = lv_obj_create(track_);
    lv_obj_set_size(indBar_, 76, LV_PCT(100));
    lv_obj_set_style_bg_color(indBar_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(indBar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(indBar_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(indBar_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_scrollable(indBar_, false);
    lv_obj_set_clickable(indBar_, false);

    pctLbl_ = lv_label_create(card_);
    lv_obj_add_style(pctLbl_, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(pctLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

    lv_obj_set_hidden(backdrop_, true);
}

WorkbenchLoadingOverlay::~WorkbenchLoadingOverlay() {
    StopIndeterminateAnim();
    if (card_ != nullptr && lv_is_initialized()) {
        motion::CancelTranslate(card_);
    }
    if (backdrop_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(backdrop_);
    }
    backdrop_ = nullptr;
}

void WorkbenchLoadingOverlay::ConfigureCommon(const std::string& title,
                                              const std::string& subtitle,
                                              const core::DisplayProfile& profile,
                                              bool determinate) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool light = theme_.IsLightMode();
    const int32_t cardW = isQvga ? 240 : 284;
    trackWidthPx_ = cardW - 36;
    lv_obj_set_style_bg_color(backdrop_, lv_color_hex(light ? 0x0F172AU : 0x05070BU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(backdrop_, light ? 150U : 195U, LV_PART_MAIN);
    // Modal loading card stays opaque matte so text stays crisp in Light + Gaussian mode.
    lv_obj_set_style_bg_color(card_, lv_color_hex(light ? 0xFFFFFFU : 0x161B26U), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(card_, LV_GRAD_DIR_NONE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_, lv_color_hex(light ? 0xCBD5E1U : 0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(
        card_, light ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(36U),
        LV_PART_MAIN);
    lv_obj_set_width(card_, cardW);
    lv_obj_set_width(track_, trackWidthPx_);
    lv_obj_center(card_);

    lv_label_set_text(titleLbl_, title.c_str());
    lv_label_set_text(subLbl_, subtitle.c_str());
    lv_obj_set_hidden(subLbl_, subtitle.empty());
    lv_obj_set_hidden(detBar_, !determinate);
    lv_obj_set_hidden(indBar_, determinate);
    lv_obj_set_hidden(pctLbl_, !determinate);
    lv_obj_set_style_bg_color(indBar_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);

    visible_ = true;
    lv_obj_set_hidden(backdrop_, false);
    lv_obj_move_foreground(backdrop_);
    motion::SlideInY(card_, 14, motion::kToastSlideMs);
}

void WorkbenchLoadingOverlay::ShowIndeterminate(const std::string& title,
                                                const std::string& subtitle,
                                                const core::DisplayProfile& profile) {
    if (backdrop_ == nullptr) {
        return;
    }
    StopIndeterminateAnim();
    ConfigureCommon(title, subtitle, profile, /*determinate=*/false);
    StartIndeterminateAnim();
}

void WorkbenchLoadingOverlay::ShowProgress(const std::string& title, const std::string& subtitle,
                                           uint8_t percent, const core::DisplayProfile& profile) {
    if (backdrop_ == nullptr) {
        return;
    }
    StopIndeterminateAnim();
    ConfigureCommon(title, subtitle, profile, /*determinate=*/true);
    UpdateProgress(percent, subtitle);
}

void WorkbenchLoadingOverlay::UpdateProgress(uint8_t percent, const std::string& subtitle) {
    if (backdrop_ == nullptr) {
        return;
    }
    const uint8_t clamped = std::min<uint8_t>(percent, 100U);
    lv_bar_set_value(detBar_, clamped, LV_ANIM_OFF);
    char buf[12]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(clamped));
    lv_label_set_text(pctLbl_, buf);
    if (!subtitle.empty()) {
        lv_label_set_text(subLbl_, subtitle.c_str());
        lv_obj_set_hidden(subLbl_, false);
    }
}

void WorkbenchLoadingOverlay::Hide() {
    StopIndeterminateAnim();
    visible_ = false;
    if (backdrop_ != nullptr && lv_is_initialized()) {
        motion::CancelTranslate(card_);
        lv_obj_set_hidden(backdrop_, true);
    }
}

void WorkbenchLoadingOverlay::StartIndeterminateAnim() {
    if (indBar_ == nullptr) {
        return;
    }
    const int32_t pillW = std::max<int32_t>(48, trackWidthPx_ / 3);
    lv_obj_set_width(indBar_, pillW);
    lv_obj_set_x(indBar_, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, indBar_);
    lv_anim_set_exec_cb(&a, &WorkbenchLoadingOverlay::SlideExecCb);
    lv_anim_set_values(&a, 0, std::max<int32_t>(1, trackWidthPx_ - pillW));
    lv_anim_set_duration(&a, 750U);
    lv_anim_set_playback_duration(&a, 750U);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

void WorkbenchLoadingOverlay::StopIndeterminateAnim() {
    if (indBar_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(indBar_, &WorkbenchLoadingOverlay::SlideExecCb);
    }
}

void WorkbenchLoadingOverlay::SlideExecCb(void* obj, int32_t value) {
    lv_obj_set_x(static_cast<lv_obj_t*>(obj), value);
}

}  // namespace player::presentation