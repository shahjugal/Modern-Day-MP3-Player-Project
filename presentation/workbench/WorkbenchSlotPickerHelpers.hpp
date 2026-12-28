#pragma once

#include <lvgl.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

#include "common/LvglCallback.hpp"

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

inline void WireClick(lv_obj_t* obj, std::function<void()> fn) {
    lvgl_cb::BindClick(obj, std::move(fn));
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

inline void AverageRgb565Block(const uint8_t* src, uint16_t srcW, uint16_t srcH,
                                uint32_t srcY0, uint32_t srcY1, uint32_t srcX0, uint32_t srcX1,
                                uint8_t* dst, std::size_t dstIdx) {
    uint32_t redSum = 0U;
    uint32_t greenSum = 0U;
    uint32_t blueSum = 0U;
    uint32_t sampleCount = 0U;
    for (uint32_t srcY = srcY0; srcY < srcY1 && srcY < srcH; ++srcY) {
        for (uint32_t srcX = srcX0; srcX < srcX1 && srcX < srcW; ++srcX) {
            const uint16_t pixel = Read565(src, static_cast<std::size_t>(srcY) * srcW + srcX);
            redSum += ((pixel >> 11U) & 0x1FU) * 255U / 31U;
            greenSum += ((pixel >> 5U) & 0x3FU) * 255U / 63U;
            blueSum += (pixel & 0x1FU) * 255U / 31U;
            ++sampleCount;
        }
    }
    if (sampleCount > 0U) {
        Write565(dst, dstIdx, redSum / sampleCount, greenSum / sampleCount, blueSum / sampleCount);
    }
}

// Area box-average downscale keeping even width (4-byte row align for future ESP32-S3 DMA/PPA).
inline void DownscaleRgb565(const uint8_t* src, uint16_t srcW, uint16_t srcH, uint16_t dstW,
                            uint16_t dstH, std::vector<uint8_t>& out) {
    out.assign(static_cast<std::size_t>(dstW) * static_cast<std::size_t>(dstH) * 2U, 0U);
    for (uint16_t dstY = 0; dstY < dstH; ++dstY) {
        const uint32_t srcY0 = (static_cast<uint32_t>(dstY) * srcH) / dstH;
        const uint32_t srcY1 =
            std::max<uint32_t>(srcY0 + 1U, ((static_cast<uint32_t>(dstY) + 1U) * srcH) / dstH);
        for (uint16_t dstX = 0; dstX < dstW; ++dstX) {
            const uint32_t srcX0 = (static_cast<uint32_t>(dstX) * srcW) / dstW;
            const uint32_t srcX1 =
                std::max<uint32_t>(srcX0 + 1U, ((static_cast<uint32_t>(dstX) + 1U) * srcW) / dstW);
            AverageRgb565Block(src, srcW, srcH, srcY0, srcY1, srcX0, srcX1, out.data(),
                               static_cast<std::size_t>(dstY) * dstW + dstX);
        }
    }
}


}  // namespace player::presentation::slot_picker_helpers
