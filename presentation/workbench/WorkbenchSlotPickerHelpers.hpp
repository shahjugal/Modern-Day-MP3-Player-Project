#pragma once

#include <lvgl.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

namespace player::presentation::slot_picker_helpers {

inline void SetOneLine(lv_obj_t* lbl, const lv_font_t* font,
                       lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

inline lv_obj_t* MakeSkeletonBar(lv_obj_t* parent, int32_t wPctOrPx, bool isPct, int32_t h,
                                 uint32_t colorHex, uint8_t opa) {
    lv_obj_t* b = lv_obj_create(parent);
    lv_obj_set_size(b, isPct ? LV_PCT(wPctOrPx) : wPctOrPx, h);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, opa, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(b, false);
    lv_obj_set_clickable(b, false);
    return b;
}

struct ClickFnBinding {
    std::function<void()> fn;
};

inline void ClickFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

inline void DeleteFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
}

inline void WireClick(lv_obj_t* obj, std::function<void()> fn) {
    auto* b = new ClickFnBinding{std::move(fn)};
    lv_obj_add_event_cb(obj, &ClickFnCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &DeleteFnCb, LV_EVENT_DELETE, b);
}


inline uint16_t Read565(const uint8_t* px, std::size_t idx) {
    return static_cast<uint16_t>(px[idx * 2U]) |
           static_cast<uint16_t>(static_cast<uint16_t>(px[idx * 2U + 1U]) << 8U);
}

inline void Write565(uint8_t* px, std::size_t idx, uint32_t r, uint32_t g, uint32_t b) {
    const uint16_t p =
        static_cast<uint16_t>(((r & 0xF8U) << 8U) | ((g & 0xFCU) << 3U) | (b >> 3U));
    px[idx * 2U] = static_cast<uint8_t>(p & 0xFFU);
    px[idx * 2U + 1U] = static_cast<uint8_t>((p >> 8U) & 0xFFU);
}

// Area box-average downscale keeping even width (4-byte row align for future ESP32-S3 DMA/PPA).
inline void DownscaleRgb565(const uint8_t* src, uint16_t sw, uint16_t sh, uint16_t dw, uint16_t dh,
                     std::vector<uint8_t>& out) {
    out.assign(static_cast<std::size_t>(dw) * static_cast<std::size_t>(dh) * 2U, 0U);
    for (uint16_t dy = 0; dy < dh; ++dy) {
        const uint32_t sy0 = (static_cast<uint32_t>(dy) * sh) / dh;
        const uint32_t sy1 =
            std::max<uint32_t>(sy0 + 1U, ((static_cast<uint32_t>(dy) + 1U) * sh) / dh);
        for (uint16_t dx = 0; dx < dw; ++dx) {
            const uint32_t sx0 = (static_cast<uint32_t>(dx) * sw) / dw;
            const uint32_t sx1 =
                std::max<uint32_t>(sx0 + 1U, ((static_cast<uint32_t>(dx) + 1U) * sw) / dw);
            uint32_t r = 0U, g = 0U, b = 0U, n = 0U;
            for (uint32_t y = sy0; y < sy1 && y < sh; ++y) {
                for (uint32_t x = sx0; x < sx1 && x < sw; ++x) {
                    const uint16_t p = Read565(src, static_cast<std::size_t>(y) * sw + x);
                    r += ((p >> 11U) & 0x1FU) * 255U / 31U;
                    g += ((p >> 5U) & 0x3FU) * 255U / 63U;
                    b += (p & 0x1FU) * 255U / 31U;
                    ++n;
                }
            }
            if (n > 0U) {
                Write565(out.data(), static_cast<std::size_t>(dy) * dw + dx, r / n, g / n, b / n);
            }
        }
    }
}


}  // namespace player::presentation::slot_picker_helpers
