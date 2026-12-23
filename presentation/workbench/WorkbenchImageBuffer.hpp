#pragma once

#include <lvgl.h>

#include <cstdint>
#include <utility>

#include "music/CoverArtDecoder.hpp"

namespace player::presentation {

// Owns a decoded RGB565 pixel buffer alongside its LVGL image descriptor so
// Home cover art, Home wallpaper, and Now Playing art share one clean binding helper.
struct WorkbenchImageBuffer {
    DecodedCover decoded{};
    lv_image_dsc_t dsc{};
    bool valid = false;

    void Assign(DecodedCover&& next) {
        decoded = std::move(next);
        dsc = lv_image_dsc_t{};
        dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        dsc.header.w = decoded.width;
        dsc.header.h = decoded.height;
        dsc.header.stride = static_cast<uint32_t>(decoded.width) * 2U;
        dsc.data_size = static_cast<uint32_t>(decoded.rgb565_pixels.size());
        dsc.data = decoded.rgb565_pixels.data();
        valid = true;
    }

    void Clear() {
        valid = false;
        decoded = DecodedCover{};
        dsc = lv_image_dsc_t{};
    }
};

}  // namespace player::presentation
