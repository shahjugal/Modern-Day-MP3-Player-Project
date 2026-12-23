#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>

namespace player::presentation {

// Shared 3-bar mini equalizer widget + phase animation helpers used across
// WorkbenchStatusBar, WorkbenchMusicLibraryScreen, and WorkbenchNowPlayingScreen.
struct MiniEqHeights {
    static constexpr int32_t kPhases[4][3] = {
        {3, 9, 5},
        {9, 4, 8},
        {5, 10, 3},
        {8, 3, 9},
    };
};

inline lv_obj_t* CreateMiniEqBars(lv_obj_t* parent, std::array<lv_obj_t*, 3>& outBars,
                                  uint32_t accentHex, int32_t wrapHeight = 10,
                                  bool clickable = false) {
    lv_obj_t* wrap = lv_obj_create(parent);
    lv_obj_set_size(wrap, 10, wrapHeight);
    lv_obj_set_style_bg_opa(wrap, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(wrap, 1, LV_PART_MAIN);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_scrollable(wrap, false);
    lv_obj_set_clickable(wrap, clickable);
    for (int i = 0; i < 3; ++i) {
        outBars[i] = lv_obj_create(wrap);
        lv_obj_set_size(outBars[i], 2, 3 + i * 3);
        lv_obj_set_style_border_width(outBars[i], 0, LV_PART_MAIN);
        lv_obj_set_style_radius(outBars[i], 1, LV_PART_MAIN);
        lv_obj_set_style_bg_color(outBars[i], lv_color_hex(accentHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(outBars[i], LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_scrollable(outBars[i], false);
    }
    return wrap;
}

inline void SetMiniEqColor(std::array<lv_obj_t*, 3>& bars, uint32_t accentHex) {
    for (lv_obj_t* bar : bars) {
        if (bar != nullptr) {
            lv_obj_set_style_bg_color(bar, lv_color_hex(accentHex), LV_PART_MAIN);
        }
    }
}

inline void StepMiniEqBars(std::array<lv_obj_t*, 3>& bars, uint8_t& phase) {
    phase = static_cast<uint8_t>((phase + 1U) % 4U);
    for (int i = 0; i < 3; ++i) {
        if (bars[i] != nullptr) {
            lv_obj_set_height(bars[i], MiniEqHeights::kPhases[phase][i]);
        }
    }
}

}  // namespace player::presentation
