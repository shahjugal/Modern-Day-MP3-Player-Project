#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace player::platform {

struct Rgb888Image {
    uint16_t width = 0;
    uint16_t height = 0;
    std::vector<uint8_t> rgb;  // Tightly packed top-to-bottom RGB888 (width * height * 3).

    bool Empty() const { return width == 0 || height == 0 || rgb.empty(); }
};

struct FrameDiffResult {
    bool dimensionsMatch = false;
    std::size_t mismatchPixels = 0;
    std::size_t totalPixels = 0;
    Rgb888Image diffImage;
};

Rgb888Image ConvertRgb565ToRgb888(const uint8_t* src, uint16_t width, uint16_t height,
                                  int pitchBytes);

// Zero-external-dependency uncompressed 24-bit BMP writer/reader.
bool WriteBmp24(const std::string& path, const Rgb888Image& image);
bool ReadBmp24(const std::string& path, Rgb888Image& outImage);

FrameDiffResult CompareImages(const Rgb888Image& actual, const Rgb888Image& golden,
                              uint8_t channelTolerance = 0);

}  // namespace player::platform
