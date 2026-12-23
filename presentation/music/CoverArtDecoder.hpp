#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "application/music/ArtworkPolicy.hpp"

namespace player::presentation {

struct DecodedCover {
    std::vector<uint8_t> rgb565_pixels;
    uint16_t width = 0;
    uint16_t height = 0;
    core::DominantPalette palette{};
};

// Decodes bounded JPEG/PNG cover bytes once on track load into an exact-size aspect-fill RGB565
// buffer plus extracted dominant palette. Optional one-time blur_radius > 0 produces a frosted
// backdrop (e.g., sharp SD wallpapers behind Liquid Glass cards) with zero per-frame CPU cost.
bool DecodeCoverAspectFillRgb565(const uint8_t* raw_bytes, std::size_t raw_size, uint16_t target_w,
                                 uint16_t target_h, DecodedCover& out_cover,
                                 uint8_t blur_radius = 0);

}  // namespace player::presentation
