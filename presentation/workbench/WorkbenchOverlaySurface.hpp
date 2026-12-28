#pragma once

#include <lvgl.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation::overlay_surface {

inline void ClearBlur(lv_obj_t*& outBlurImg, WorkbenchImageBuffer& outBlurBuf) {
    if (outBlurImg != nullptr && lv_is_initialized()) {
        lv_obj_delete(outBlurImg);
    }
    outBlurImg = nullptr;
    outBlurBuf.Clear();
}

inline bool CopyRgb565Crop(const lv_draw_buf_t& snap, int32_t cropX0, int32_t cropY0,
                           int32_t cropW, int32_t cropH, std::vector<uint8_t>& outTight) {
    const auto stride = static_cast<int32_t>(snap.header.stride);
    if (cropW < 8 || cropH < 8 || stride < (cropX0 + cropW) * 2) {
        return false;
    }
    outTight.resize(static_cast<std::size_t>(cropW) * static_cast<std::size_t>(cropH) * 2U);
    const auto rowBytes = static_cast<std::size_t>(cropW) * 2U;
    for (int32_t rowIdx = 0; rowIdx < cropH; ++rowIdx) {
        const uint8_t* srcRow = snap.data + static_cast<std::size_t>(cropY0 + rowIdx) * stride +
                                static_cast<std::size_t>(cropX0) * 2U;
        uint8_t* dstRow = outTight.data() + static_cast<std::size_t>(rowIdx) * rowBytes;
        std::memcpy(dstRow, srcRow, rowBytes);
    }
    return true;
}

inline bool TryRenderBackdropBlur(lv_obj_t* popup, lv_obj_t* screenRoot, const lv_area_t& area,
                                  uint8_t blurRadius, bool light, lv_obj_t*& outBlurImg,
                                  WorkbenchImageBuffer& outBlurBuf) {
    const int32_t popupW = area.x2 - area.x1 + 1;
    const int32_t popupH = area.y2 - area.y1 + 1;
    if (popupW < 8 || popupH < 8) {
        return false;
    }
    lv_draw_buf_t* snap = lv_snapshot_take(screenRoot, LV_COLOR_FORMAT_RGB565);
    if (snap == nullptr || snap->data == nullptr || snap->header.w == 0U || snap->header.h == 0U) {
        if (snap != nullptr) {
            lv_draw_buf_destroy(snap);
        }
        return false;
    }
    const int32_t radius = std::clamp<int32_t>(blurRadius, 1, 10);
    const auto srcW = static_cast<int32_t>(snap->header.w);
    const auto srcH = static_cast<int32_t>(snap->header.h);
    const int32_t cropX0 = std::clamp<int32_t>(area.x1 - radius, 0, srcW - 1);
    const int32_t cropY0 = std::clamp<int32_t>(area.y1 - radius, 0, srcH - 1);
    const int32_t cropX1 = std::clamp<int32_t>(area.x2 + radius, 0, srcW - 1);
    const int32_t cropY1 = std::clamp<int32_t>(area.y2 + radius, 0, srcH - 1);
    const int32_t cropW = cropX1 - cropX0 + 1;
    const int32_t cropH = cropY1 - cropY0 + 1;

    std::vector<uint8_t> tight;
    const bool cropped = CopyRgb565Crop(*snap, cropX0, cropY0, cropW, cropH, tight);
    lv_draw_buf_destroy(snap);
    if (!cropped) {
        return false;
    }
    const uint32_t tintHex = light ? 0xFFFFFFU : 0x0B1020U;
    const uint8_t tintOpa = light ? 198U : 132U;
    const int32_t innerX = std::max<int32_t>(0, area.x1 - cropX0);
    const int32_t innerY = std::max<int32_t>(0, area.y1 - cropY0);
    const auto patchW = static_cast<uint16_t>(std::min(popupW, cropW - innerX));
    const auto patchH = static_cast<uint16_t>(std::min(popupH, cropH - innerY));
    DecodedCover patch{};
    if (patchW < 4U || patchH < 4U ||
        !BlurRgb565RegionGaussian(tight.data(), static_cast<uint16_t>(cropW),
                                  static_cast<uint16_t>(cropH), innerX, innerY, patchW, patchH,
                                  static_cast<uint8_t>(radius), tintHex, tintOpa, patch)) {
        return false;
    }
    outBlurBuf.Assign(std::move(patch));
    outBlurImg = lv_image_create(popup);
    lv_obj_set_ignore_layout(outBlurImg, true);
    lv_obj_set_size(outBlurImg, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(outBlurImg, 0, 0);
    lv_image_set_inner_align(outBlurImg, LV_IMAGE_ALIGN_COVER);
    lv_image_set_src(outBlurImg, &outBlurBuf.dsc);
    lv_obj_set_clickable(outBlurImg, false);
    lv_obj_move_background(outBlurImg);
    return true;
}

inline bool TryApplyGaussianSurface(lv_obj_t* popup, lv_obj_t* screenRoot, bool light,
                                    lv_obj_t*& outBlurImg, WorkbenchImageBuffer& outBlurBuf,
                                    uint8_t blurRadius) {
    if (screenRoot == nullptr || !lv_is_initialized()) {
        return false;
    }
    const bool wasHidden = lv_obj_is_hidden(popup);
    lv_obj_set_hidden(popup, false);
    lv_obj_update_layout(popup);
    lv_area_t area{};
    lv_obj_get_coords(popup, &area);
    lv_obj_set_hidden(popup, true);
    const bool applied =
        TryRenderBackdropBlur(popup, screenRoot, area, blurRadius, light, outBlurImg, outBlurBuf);
    lv_obj_set_hidden(popup, wasHidden);
    return applied;
}

// Applies exact Solid / Glass / Gaussian surface styling to a floating overlay capsule.
// For Gaussian mode, captures a one-shot RGB565 region snapshot of what sits beneath `popup`
// (while `popup` is temporarily hidden) and blurs it via BlurRgb565RegionGaussian.
// Falls back cleanly to Glass if snapshot capture fails or the buffer is unavailable.
inline void Apply(lv_obj_t* popup, lv_obj_t* screenRoot, const WorkbenchTheme& theme,
                  lv_obj_t*& outBlurImg, WorkbenchImageBuffer& outBlurBuf, uint8_t blurRadius = 5U) {
    if (popup == nullptr) {
        return;
    }
    ClearBlur(outBlurImg, outBlurBuf);

    const bool light = theme.IsLightMode();
    const core::SurfaceStyle style = theme.GetSurfaceStyle();

    if (style == core::SurfaceStyle::Solid) {
        lv_obj_set_style_bg_color(popup, lv_color_hex(light ? 0xFFFFFFU : 0x161A24U), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(popup, LV_GRAD_DIR_NONE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(popup, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(popup, lv_color_hex(light ? 0x0F172AU : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(popup, light ? 38U : 42U, LV_PART_MAIN);
        return;
    }

    // Try one-shot optical Gaussian blur behind the popup when SurfaceStyle == Gaussian.
    if (style == core::SurfaceStyle::Gaussian &&
        TryApplyGaussianSurface(popup, screenRoot, light, outBlurImg, outBlurBuf, blurRadius)) {
        lv_obj_set_style_bg_color(popup, lv_color_hex(light ? 0xFFFFFFU : 0x0E1320U), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(popup, LV_GRAD_DIR_NONE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(popup, 44U, LV_PART_MAIN);
        lv_obj_set_style_border_color(popup, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_opa(popup, light ? 128U : 96U, LV_PART_MAIN);
        return;
    }

    // Distinct frosted Glass fallback (noticeably translucent vs Solid).
    lv_obj_set_style_bg_color(popup, lv_color_hex(light ? 0xFFFFFFU : 0x1D2539U), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(popup, lv_color_hex(light ? 0xE2ECF8U : 0x0E131FU),
                                   LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(popup, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(popup, light ? 226U : 178U, LV_PART_MAIN);
    lv_obj_set_style_border_color(popup, lv_color_hex(light ? 0x0F172AU : 0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(popup, light ? 54U : 96U, LV_PART_MAIN);
}

}  // namespace player::presentation::overlay_surface
