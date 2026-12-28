#pragma once

#include <lvgl.h>

#include <cstdint>

#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::presentation {

struct WorkbenchVolumeHud::BlurStorage : WorkbenchImageBuffer {};

}  // namespace player::presentation

namespace player::presentation::vol_hud {

inline constexpr uint32_t kFadeOutMs = 240U;

inline uint32_t HighContrastOnColor(uint32_t hex) {
    return WorkbenchTheme::HighContrastOnColor(hex);
}

inline lv_obj_t* CreateGlowBadge(lv_obj_t* parent, MediaIcon icon, uint32_t colorHex,
                                 int32_t haloPx, int32_t corePx, int32_t iconPx, bool lightMode) {
    lv_obj_t* halo = lv_obj_create(parent);
    lv_obj_set_size(halo, haloPx, haloPx);
    lv_obj_set_style_radius(halo, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(halo, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(halo, lightMode ? 32U : 46U, LV_PART_MAIN);
    lv_obj_set_style_border_width(halo, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(halo, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(halo, lightMode ? 76U : 96U, LV_PART_MAIN);
    lv_obj_set_style_pad_all(halo, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(halo, false);
    lv_obj_set_clickable(halo, false);

    lv_obj_t* core = lv_obj_create(halo);
    lv_obj_set_size(core, corePx, corePx);
    lv_obj_center(core);
    lv_obj_set_style_radius(core, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(core, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(core, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(core, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(core, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(core, false);
    lv_obj_set_clickable(core, false);

    lv_obj_t* ic = CreateMediaIcon(core, icon, WorkbenchTheme::HighContrastOnColor(colorHex),
                                   iconPx);
    lv_obj_center(ic);
    return halo;
}

}  // namespace player::presentation::vol_hud
