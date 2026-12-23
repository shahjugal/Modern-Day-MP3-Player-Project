#include "common/components/BootScreen.hpp"

namespace player::presentation {

BootScreen::BootScreen(lv_obj_t* screenRoot, const core::DisplayProfile& profile,
                       uint32_t accentHex) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const int32_t spinSize = isQvga ? 64 : (isWide ? 96 : 82);
    const lv_font_t* logoFont = isQvga ? &lv_font_montserrat_24 : &lv_font_montserrat_32;

    root_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(root_, true);
    lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_hex(0x000000U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(root_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(root_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(root_, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root_, isQvga ? 12 : 18, LV_PART_MAIN);
    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root_, false);

    lv_obj_t* logoBox = lv_obj_create(root_);
    lv_obj_set_size(logoBox, spinSize, spinSize);
    lv_obj_set_style_bg_opa(logoBox, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(logoBox, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(logoBox, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(logoBox, false);

    spinner_ = lv_spinner_create(logoBox);
    lv_obj_set_size(spinner_, spinSize, spinSize);
    lv_obj_center(spinner_);
    lv_spinner_set_anim_params(spinner_, 1050U, 240U);
    lv_obj_set_style_arc_width(spinner_, 2, LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner_, 2, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(spinner_, 18U, LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner_, lv_color_hex(accentHex), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(spinner_, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(spinner_, true, LV_PART_INDICATOR);

    lv_obj_t* monogram = lv_label_create(logoBox);
    lv_label_set_text(monogram, "J");
    lv_obj_set_style_text_color(monogram, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_text_font(monogram, logoFont, LV_PART_MAIN);
    lv_obj_center(monogram);

    statusLbl_ = lv_label_create(root_);
    lv_label_set_text(statusLbl_, "Booting...");
    lv_obj_set_style_text_color(statusLbl_, lv_color_hex(0xA8B0BEU), LV_PART_MAIN);
    lv_obj_set_style_text_font(statusLbl_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_move_foreground(root_);
}

BootScreen::~BootScreen() {
    if (root_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(root_);
    }
    root_ = nullptr;
    spinner_ = nullptr;
    statusLbl_ = nullptr;
}

void BootScreen::SetStatus(const std::string& text) {
    if (statusLbl_ != nullptr) {
        lv_label_set_text(statusLbl_, text.c_str());
    }
    if (root_ != nullptr) {
        lv_obj_move_foreground(root_);
    }
}

}  // namespace player::presentation
