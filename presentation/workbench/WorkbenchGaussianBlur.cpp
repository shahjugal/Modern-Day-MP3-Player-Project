#include "workbench/WorkbenchGaussianBlur.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "platform/LargeBuffer.hpp"

namespace player::presentation {
namespace {

constexpr int32_t kMaxBlurRadius = 14;
constexpr std::size_t kMaxKernelLength = static_cast<std::size_t>(kMaxBlurRadius) * 2U + 1U;

struct RgbTriplet {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
};

struct GaussianKernel {
    std::array<uint32_t, kMaxKernelLength> weights{};
    int32_t radius = 1;
};

struct TintSpec {
    uint32_t red = 0U;
    uint32_t green = 0U;
    uint32_t blue = 0U;
    uint32_t opacity = 0U;
    uint32_t inverseOpacity = 255U;
};

constexpr uint16_t ReadRgb565(const uint8_t* pixels, const std::size_t pixelIndex) {
    return static_cast<uint16_t>(pixels[pixelIndex * 2U]) |
           static_cast<uint16_t>(static_cast<uint16_t>(pixels[pixelIndex * 2U + 1U]) << 8U);
}

void WriteRgb565(uint8_t* pixels, const std::size_t pixelIndex, const uint8_t red,
                 const uint8_t green, const uint8_t blue) {
    const uint16_t packed = static_cast<uint16_t>(
        ((red & 0xF8U) << 8U) | ((green & 0xFCU) << 3U) | (blue >> 3U));
    pixels[pixelIndex * 2U] = static_cast<uint8_t>(packed & 0xFFU);
    pixels[pixelIndex * 2U + 1U] = static_cast<uint8_t>((packed >> 8U) & 0xFFU);
}

GaussianKernel BuildGaussianWeights(const int32_t clampedRadius) {
    GaussianKernel kernel{};
    kernel.radius = clampedRadius;
    const float sigma = std::max(1.0f, static_cast<float>(clampedRadius) * 0.55f);
    const float invTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);
    const std::size_t kernelLen = static_cast<std::size_t>(clampedRadius) * 2U + 1U;
    std::array<float, kMaxKernelLength> rawWeights{};
    float weightSum = 0.0f;
    for (int32_t offset = -clampedRadius; offset <= clampedRadius; ++offset) {
        const float weight = std::exp(-static_cast<float>(offset * offset) * invTwoSigmaSq);
        rawWeights[static_cast<std::size_t>(offset + clampedRadius)] = weight;
        weightSum += weight;
    }
    uint32_t fixedSum = 0U;
    for (std::size_t tapIndex = 0U; tapIndex < kernelLen; ++tapIndex) {
        kernel.weights[tapIndex] =
            static_cast<uint32_t>(std::lround((rawWeights[tapIndex] / weightSum) * 4096.0f));
        fixedSum += kernel.weights[tapIndex];
    }
    if (fixedSum != 4096U) {
        const auto centerIndex = static_cast<std::size_t>(clampedRadius);
        const int corrected = static_cast<int>(kernel.weights[centerIndex]) +
                              (4096 - static_cast<int>(fixedSum));
        kernel.weights[centerIndex] = static_cast<uint32_t>(std::max<int>(0, corrected));
    }
    return kernel;
}

RgbTriplet ConvolveHorizontalPixel(const uint8_t* srcPixels, const std::size_t srcRowOffset,
                                   const int32_t centerX, const int32_t maxSrcX,
                                   const GaussianKernel& kernel) {
    uint32_t accRed = 0U;
    uint32_t accGreen = 0U;
    uint32_t accBlue = 0U;
    for (int32_t offset = -kernel.radius; offset <= kernel.radius; ++offset) {
        const int32_t sampleX = std::clamp<int32_t>(centerX + offset, 0, maxSrcX);
        const uint16_t pixel = ReadRgb565(srcPixels, srcRowOffset + static_cast<std::size_t>(sampleX));
        const uint32_t tapWeight = kernel.weights[static_cast<std::size_t>(offset + kernel.radius)];
        accRed += static_cast<uint32_t>(((pixel >> 11U) & 0x1FU) * 255U / 31U) * tapWeight;
        accGreen += static_cast<uint32_t>(((pixel >> 5U) & 0x3FU) * 255U / 63U) * tapWeight;
        accBlue += static_cast<uint32_t>((pixel & 0x1FU) * 255U / 31U) * tapWeight;
    }
    return RgbTriplet{
        static_cast<uint8_t>(std::min<uint32_t>(255U, accRed >> 12U)),
        static_cast<uint8_t>(std::min<uint32_t>(255U, accGreen >> 12U)),
        static_cast<uint8_t>(std::min<uint32_t>(255U, accBlue >> 12U)),
    };
}

RgbTriplet ConvolveVerticalAndTint(const platform::LargeVector<RgbTriplet>& horizBuffer,
                                   const uint16_t patchWidth, const int32_t patchY,
                                   const int32_t patchX, const GaussianKernel& kernel,
                                   const TintSpec& tint) {
    uint32_t accRed = 0U;
    uint32_t accGreen = 0U;
    uint32_t accBlue = 0U;
    for (int32_t offset = -kernel.radius; offset <= kernel.radius; ++offset) {
        const auto sampleY = static_cast<std::size_t>(patchY + kernel.radius + offset);
        const RgbTriplet& sample =
            horizBuffer[sampleY * patchWidth + static_cast<std::size_t>(patchX)];
        const uint32_t tapWeight = kernel.weights[static_cast<std::size_t>(offset + kernel.radius)];
        accRed += static_cast<uint32_t>(sample.red) * tapWeight;
        accGreen += static_cast<uint32_t>(sample.green) * tapWeight;
        accBlue += static_cast<uint32_t>(sample.blue) * tapWeight;
    }
    const uint32_t blurRed = std::min<uint32_t>(255U, accRed >> 12U);
    const uint32_t blurGreen = std::min<uint32_t>(255U, accGreen >> 12U);
    const uint32_t blurBlue = std::min<uint32_t>(255U, accBlue >> 12U);
    return RgbTriplet{
        static_cast<uint8_t>((blurRed * tint.inverseOpacity + tint.red * tint.opacity) / 255U),
        static_cast<uint8_t>((blurGreen * tint.inverseOpacity + tint.green * tint.opacity) / 255U),
        static_cast<uint8_t>((blurBlue * tint.inverseOpacity + tint.blue * tint.opacity) / 255U),
    };
}

}  // namespace

bool BlurRgb565RegionGaussian(const uint8_t* srcPixels, const uint16_t srcWidth,
                              const uint16_t srcHeight, const int32_t originX,
                              const int32_t originY, const uint16_t patchWidth,
                              const uint16_t patchHeight, const uint8_t radius,
                              const uint32_t tintHex, const uint8_t tintOpa,
                              DecodedCover& outPatch) {
    if (srcPixels == nullptr || srcWidth == 0U || srcHeight == 0U || patchWidth == 0U ||
        patchHeight == 0U || radius == 0U) {
        return false;
    }
    const int32_t clampedRadius = std::clamp<int32_t>(radius, 1, kMaxBlurRadius);
    const GaussianKernel kernel = BuildGaussianWeights(clampedRadius);

    const int32_t padTop = originY - clampedRadius;
    const int32_t padHeight = static_cast<int32_t>(patchHeight) + clampedRadius * 2;
    const int32_t maxSrcX = static_cast<int32_t>(srcWidth) - 1;
    const int32_t maxSrcY = static_cast<int32_t>(srcHeight) - 1;

    // Pass 1: Horizontal separable convolution over padded row span (PSRAM-preferred on ESP32-S3).
    platform::LargeVector<RgbTriplet> horizBuffer(static_cast<std::size_t>(padHeight) *
                                                  static_cast<std::size_t>(patchWidth));
    for (int32_t padY = 0; padY < padHeight; ++padY) {
        const int32_t sampleY = std::clamp<int32_t>(padTop + padY, 0, maxSrcY);
        const std::size_t srcRowOffset = static_cast<std::size_t>(sampleY) * srcWidth;
        const std::size_t dstRowOffset = static_cast<std::size_t>(padY) * patchWidth;
        for (int32_t patchX = 0; patchX < static_cast<int32_t>(patchWidth); ++patchX) {
            horizBuffer[dstRowOffset + static_cast<std::size_t>(patchX)] =
                ConvolveHorizontalPixel(srcPixels, srcRowOffset, originX + patchX, maxSrcX, kernel);
        }
    }

    // Pass 2: Vertical separable convolution + subtle glass tint composite.
    outPatch.width = patchWidth;
    outPatch.height = patchHeight;
    outPatch.rgb565_pixels.assign(
        static_cast<std::size_t>(patchWidth) * static_cast<std::size_t>(patchHeight) * 2U, 0U);
    const TintSpec tint{
        (tintHex >> 16U) & 0xFFU,
        (tintHex >> 8U) & 0xFFU,
        tintHex & 0xFFU,
        static_cast<uint32_t>(tintOpa),
        255U - static_cast<uint32_t>(tintOpa),
    };

    for (int32_t patchY = 0; patchY < static_cast<int32_t>(patchHeight); ++patchY) {
        const std::size_t dstRowOffset = static_cast<std::size_t>(patchY) * patchWidth;
        for (int32_t patchX = 0; patchX < static_cast<int32_t>(patchWidth); ++patchX) {
            const RgbTriplet blended =
                ConvolveVerticalAndTint(horizBuffer, patchWidth, patchY, patchX, kernel, tint);
            WriteRgb565(outPatch.rgb565_pixels.data(),
                        dstRowOffset + static_cast<std::size_t>(patchX), blended.red, blended.green,
                        blended.blue);
        }
    }
    return true;
}

}  // namespace player::presentation
