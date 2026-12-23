#pragma once

#include <cstdint>

#include "music/CoverArtDecoder.hpp"

namespace player::presentation {

// Genuine 2-pass separable Gaussian blur over a sub-rectangle of an RGB565 backdrop buffer.
// Runs once on layout/wallpaper build (never per frame) for experimental iOS 26-style optical
// frosted glass cards without requiring a GPU or external imaging libraries.
bool BlurRgb565RegionGaussian(const uint8_t* srcPixels, uint16_t srcW, uint16_t srcH, int32_t x,
                              int32_t y, uint16_t w, uint16_t h, uint8_t radius,
                              uint32_t tintHex, uint8_t tintOpa, DecodedCover& outPatch);

}  // namespace player::presentation
