#include "workbench/WorkbenchGaussianBlur.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "platform/LargeBuffer.hpp"

namespace player::presentation {
namespace {

constexpr uint16_t ReadRgb565(const uint8_t* pixels, std::size_t idx) {
    return static_cast<uint16_t>(pixels[idx * 2U]) |
           static_cast<uint16_t>(static_cast<uint16_t>(pixels[idx * 2U + 1U]) << 8U);
}

void WriteRgb565(uint8_t* pixels, std::size_t idx, uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t p = static_cast<uint16_t>(((r & 0xF8U) << 8U) | ((g & 0xFCU) << 3U) | (b >> 3U));
    pixels[idx * 2U] = static_cast<uint8_t>(p & 0xFFU);
    pixels[idx * 2U + 1U] = static_cast<uint8_t>((p >> 8U) & 0xFFU);
}

std::vector<uint32_t> BuildGaussianWeights(uint8_t radius) {
    const float sigma = std::max(1.0f, static_cast<float>(radius) * 0.55f);
    const float invTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
    const std::size_t kLen = static_cast<std::size_t>(radius) * 2U + 1U;
    std::vector<float> raw(kLen, 0.0f);
    float sum = 0.0f;
    for (int i = -static_cast<int>(radius); i <= static_cast<int>(radius); ++i) {
        const float w = std::exp(-static_cast<float>(i * i) * invTwoSigmaSq);
        raw[static_cast<std::size_t>(i + radius)] = w;
        sum += w;
    }
    std::vector<uint32_t> fixed(kLen, 0U);
    uint32_t fixedSum = 0U;
    for (std::size_t i = 0; i < kLen; ++i) {
        fixed[i] = static_cast<uint32_t>(std::lround((raw[i] / sum) * 4096.0f));
        fixedSum += fixed[i];
    }
    // Keep exact normalization on center tap.
    if (fixedSum != 4096U) {
        fixed[radius] = static_cast<uint32_t>(
            std::max<int>(0, static_cast<int>(fixed[radius]) + (4096 - static_cast<int>(fixedSum))));
    }
    return fixed;
}

struct RgbTriplet {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

}  // namespace

bool BlurRgb565RegionGaussian(const uint8_t* srcPixels, uint16_t srcW, uint16_t srcH, int32_t x,
                              int32_t y, uint16_t w, uint16_t h, uint8_t radius,
                              uint32_t tintHex, uint8_t tintOpa, DecodedCover& outPatch) {
    if (srcPixels == nullptr || srcW == 0U || srcH == 0U || w == 0U || h == 0U || radius == 0U) {
        return false;
    }
    const int32_t r = std::clamp<int32_t>(radius, 1, 14);
    const std::vector<uint32_t> kernel = BuildGaussianWeights(static_cast<uint8_t>(r));

    const int32_t padTop = y - r;
    const int32_t padBot = y + static_cast<int32_t>(h) + r;
    const int32_t padH = padBot - padTop;
    const int32_t maxSx = static_cast<int32_t>(srcW) - 1;
    const int32_t maxSy = static_cast<int32_t>(srcH) - 1;

    // Pass 1: Horizontal separable convolution over padded row span (PSRAM-preferred on ESP32-S3).
    platform::LargeVector<RgbTriplet> horiz(static_cast<std::size_t>(padH) *
                                            static_cast<std::size_t>(w));
    for (int32_t py = 0; py < padH; ++py) {
        const int32_t sy = std::clamp<int32_t>(padTop + py, 0, maxSy);
        const std::size_t rowOff = static_cast<std::size_t>(sy) * srcW;
        const std::size_t dstRow = static_cast<std::size_t>(py) * w;
        for (int32_t px = 0; px < static_cast<int32_t>(w); ++px) {
            uint32_t accR = 0U, accG = 0U, accB = 0U;
            for (int32_t k = -r; k <= r; ++k) {
                const int32_t sx = std::clamp<int32_t>(x + px + k, 0, maxSx);
                const uint16_t p = ReadRgb565(srcPixels, rowOff + static_cast<std::size_t>(sx));
                const uint32_t wt = kernel[static_cast<std::size_t>(k + r)];
                accR += static_cast<uint32_t>(((p >> 11U) & 0x1FU) * 255U / 31U) * wt;
                accG += static_cast<uint32_t>(((p >> 5U) & 0x3FU) * 255U / 63U) * wt;
                accB += static_cast<uint32_t>((p & 0x1FU) * 255U / 31U) * wt;
            }
            horiz[dstRow + static_cast<std::size_t>(px)] = RgbTriplet{
                static_cast<uint8_t>(std::min<uint32_t>(255U, accR >> 12U)),
                static_cast<uint8_t>(std::min<uint32_t>(255U, accG >> 12U)),
                static_cast<uint8_t>(std::min<uint32_t>(255U, accB >> 12U)),
            };
        }
    }

    // Pass 2: Vertical separable convolution + subtle glass tint composite.
    outPatch.width = w;
    outPatch.height = h;
    outPatch.rgb565_pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 2U,
                                  0U);
    const uint32_t tR = (tintHex >> 16U) & 0xFFU;
    const uint32_t tG = (tintHex >> 8U) & 0xFFU;
    const uint32_t tB = tintHex & 0xFFU;
    const uint32_t invOpa = 255U - static_cast<uint32_t>(tintOpa);

    for (int32_t py = 0; py < static_cast<int32_t>(h); ++py) {
        const std::size_t dstRow = static_cast<std::size_t>(py) * w;
        for (int32_t px = 0; px < static_cast<int32_t>(w); ++px) {
            uint32_t accR = 0U, accG = 0U, accB = 0U;
            for (int32_t k = -r; k <= r; ++k) {
                const RgbTriplet& c = horiz[static_cast<std::size_t>(py + r + k) * w +
                                            static_cast<std::size_t>(px)];
                const uint32_t wt = kernel[static_cast<std::size_t>(k + r)];
                accR += static_cast<uint32_t>(c.r) * wt;
                accG += static_cast<uint32_t>(c.g) * wt;
                accB += static_cast<uint32_t>(c.b) * wt;
            }
            const uint32_t br = std::min<uint32_t>(255U, accR >> 12U);
            const uint32_t bg = std::min<uint32_t>(255U, accG >> 12U);
            const uint32_t bb = std::min<uint32_t>(255U, accB >> 12U);
            const uint8_t fr = static_cast<uint8_t>((br * invOpa + tR * tintOpa) / 255U);
            const uint8_t fg = static_cast<uint8_t>((bg * invOpa + tG * tintOpa) / 255U);
            const uint8_t fb = static_cast<uint8_t>((bb * invOpa + tB * tintOpa) / 255U);
            WriteRgb565(outPatch.rgb565_pixels.data(), dstRow + static_cast<std::size_t>(px), fr, fg,
                        fb);
        }
    }
    return true;
}

}  // namespace player::presentation
