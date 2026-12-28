#pragma once

#include <lvgl.h>

#include <algorithm>
#include <cstdint>

#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchNowPlayingScreen.hpp"

namespace player::presentation {

struct WorkbenchNowPlayingScreen::CoverStorage : WorkbenchImageBuffer {};

}  // namespace player::presentation

namespace player::presentation::wb_np {

enum NpActionId {
    kActFlip = 1,
    kActShuffle = 2,
    kActPrev = 3,
    kActPlayPause = 4,
    kActNext = 5,
    kActRepeat = 6,
    kActAddPlaylist = 7,
    kActBack = 8,
    kActCancelPick = 9,
};

struct NpBinding {
    WorkbenchNowPlayingScreen* screen = nullptr;
    int value = 0;
    int kind = 0;  // 0=action, 1=rate, 2=queueJump, 3=pickPlaylist
};

inline void NpClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<NpBinding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->screen == nullptr) {
        return;
    }
    if (b->kind == 1) {
        b->screen->HandleRate(static_cast<uint8_t>(b->value));
    } else if (b->kind == 2) {
        b->screen->HandleQueueJump(static_cast<std::size_t>(b->value));
    } else if (b->kind == 3) {
        b->screen->HandlePickPlaylist(static_cast<uint32_t>(b->value));
    } else {
        b->screen->HandleAction(b->value);
    }
}

inline void NpDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<NpBinding*>(lv_event_get_user_data(e));
}

inline void AttachNpClick(lv_obj_t* obj, WorkbenchNowPlayingScreen* screen, int value,
                          int kind = 0) {
    auto* b = new NpBinding{screen, value, kind};
    lv_obj_add_event_cb(obj, &NpClickCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &NpDeleteCb, LV_EVENT_DELETE, b);
}

inline void BarSeekCb(lv_event_t* e) {
    const lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_PRESSING) {
        return;
    }
    auto* screen = static_cast<WorkbenchNowPlayingScreen*>(lv_event_get_user_data(e));
    lv_obj_t* bar = static_cast<lv_obj_t*>(lv_event_get_target(e));
    lv_indev_t* indev = lv_indev_active();
    if (screen == nullptr || bar == nullptr || indev == nullptr) {
        return;
    }
    lv_point_t pt{};
    lv_indev_get_point(indev, &pt);
    lv_area_t coords{};
    lv_obj_get_coords(bar, &coords);
    const int32_t w = std::max<int32_t>(1, coords.x2 - coords.x1);
    const float ratio = std::clamp(static_cast<float>(pt.x - coords.x1) / static_cast<float>(w),
                                   0.0f, 1.0f);
    screen->HandleSeekRatio(ratio);
}

inline constexpr uint32_t kNpText = 0xF8FAFCU;
inline constexpr uint32_t kNpSub = 0xCBD5E1U;
inline constexpr uint32_t kNpMuted = 0x94A3B8U;
inline constexpr uint32_t kNpGold = 0xFBBF24U;
inline constexpr uint32_t kNpStarOff = 0x64748BU;
inline constexpr uint32_t kNpDarkGlyph = 0x0B0D14U;

inline void SetSingleLine(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 4);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

inline uint32_t DarkAccentTintHex(uint32_t accentHex) {
    const uint32_t r = ((accentHex >> 16U) & 0xFFU) / 5U + 10U;
    const uint32_t g = ((accentHex >> 8U) & 0xFFU) / 5U + 14U;
    const uint32_t b = (accentHex & 0xFFU) / 5U + 22U;
    return (r << 16U) | (g << 8U) | b;
}

inline void ApplyDarkStageFocusable(lv_obj_t* obj, uint32_t accentHex, int32_t borderW = 0) {
    lv_obj_set_style_border_width(obj, borderW, LV_PART_MAIN);
    lv_obj_set_style_outline_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_color(obj, lv_color_hex(accentHex), LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(obj, 1, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(obj, lv_color_hex(accentHex),
                                   LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(obj, 1, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

inline void StyleGlassPill(lv_obj_t* obj, uint8_t bgOpa = 128U, uint8_t borderOpa = 44U,
                           uint32_t bgHex = 0x0C101AU) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, static_cast<lv_opa_t>(bgOpa), LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(obj, static_cast<lv_opa_t>(borderOpa), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
}

inline lv_obj_t* MakeTransparentBox(lv_obj_t* parent, lv_flex_flow_t flow, int32_t gap = 0) {
    lv_obj_t* box = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(box, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(box, 0, LV_PART_MAIN);
    if (flow == LV_FLEX_FLOW_COLUMN) {
        lv_obj_set_style_pad_row(box, gap, LV_PART_MAIN);
    } else {
        lv_obj_set_style_pad_column(box, gap, LV_PART_MAIN);
    }
    lv_obj_set_flex_flow(box, flow);
    lv_obj_set_scrollable(box, false);
    return box;
}

inline uint32_t ScaleHex(uint32_t hex, uint32_t pct) {
    const uint32_t r = std::min<uint32_t>(255U, (((hex >> 16U) & 0xFFU) * pct) / 100U);
    const uint32_t g = std::min<uint32_t>(255U, (((hex >> 8U) & 0xFFU) * pct) / 100U);
    const uint32_t b = std::min<uint32_t>(255U, ((hex & 0xFFU) * pct) / 100U);
    return (r << 16U) | (g << 8U) | b;
}

inline void ScrimPairFor(core::NowPlayingLayout layout, uint8_t& outTop, uint8_t& outBot) {
    switch (layout) {
        case core::NowPlayingLayout::FloatingCapsule:
            outTop = 185U;
            outBot = 170U;
            return;
        case core::NowPlayingLayout::BottomDock:
            outTop = 165U;
            outBot = 232U;
            return;
        case core::NowPlayingLayout::Waveform:
            outTop = 190U;
            outBot = 185U;
            return;
        case core::NowPlayingLayout::VinylSplit:
            outTop = 200U;
            outBot = 200U;
            return;
    }
    outTop = 175U;
    outBot = 210U;
}

}  // namespace player::presentation::wb_np
