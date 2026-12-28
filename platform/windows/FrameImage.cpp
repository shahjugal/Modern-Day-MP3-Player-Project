#include "FrameImage.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace player::platform {

namespace {

constexpr std::size_t kBmpHeaderSize = 54;

void WriteLe16(uint8_t* dst, uint16_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFFU);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
}

void WriteLe32(uint8_t* dst, uint32_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFFU);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

uint16_t ReadLe16(const uint8_t* src) {
    return static_cast<uint16_t>(src[0]) | (static_cast<uint16_t>(src[1]) << 8);
}

uint32_t ReadLe32(const uint8_t* src) {
    return static_cast<uint32_t>(src[0]) | (static_cast<uint32_t>(src[1]) << 8) |
           (static_cast<uint32_t>(src[2]) << 16) | (static_cast<uint32_t>(src[3]) << 24);
}

std::size_t BmpRowStride(uint16_t width) {
    return ((static_cast<std::size_t>(width) * 3U) + 3U) & ~static_cast<std::size_t>(3U);
}

bool ChannelsMatch(const uint8_t* a, const uint8_t* b, uint8_t tolerance) {
    for (int ch = 0; ch < 3; ++ch) {
        const int diff = std::abs(static_cast<int>(a[ch]) - static_cast<int>(b[ch]));
        if (diff > static_cast<int>(tolerance)) {
            return false;
        }
    }
    return true;
}

void ConvertRowRgb565ToRgb888(const uint8_t* srcRow, uint8_t* dstRow, uint16_t width) {
    for (uint16_t x = 0; x < width; ++x) {
        const uint16_t px = ReadLe16(srcRow + static_cast<std::size_t>(x) * 2U);
        const uint8_t r5 = static_cast<uint8_t>((px >> 11) & 0x1FU);
        const uint8_t g6 = static_cast<uint8_t>((px >> 5) & 0x3FU);
        const uint8_t b5 = static_cast<uint8_t>(px & 0x1FU);

        dstRow[static_cast<std::size_t>(x) * 3U + 0] = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
        dstRow[static_cast<std::size_t>(x) * 3U + 1] = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
        dstRow[static_cast<std::size_t>(x) * 3U + 2] = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
    }
}

void WriteBmpHeader(uint8_t* header, const uint16_t width, const uint16_t height,
                    const uint32_t pixelBytes) {
    std::fill_n(header, kBmpHeaderSize, uint8_t{0});
    header[0] = 'B';
    header[1] = 'M';
    WriteLe32(header + 2, static_cast<uint32_t>(kBmpHeaderSize) + pixelBytes);
    WriteLe32(header + 10, static_cast<uint32_t>(kBmpHeaderSize));
    WriteLe32(header + 14, 40U);
    WriteLe32(header + 18, width);
    WriteLe32(header + 22, height);
    WriteLe16(header + 26, 1U);
    WriteLe16(header + 28, 24U);
    WriteLe32(header + 34, pixelBytes);
}

void PackBmpBgrRow(const uint8_t* srcRgb, uint8_t* dstBgr, uint16_t width) {
    for (uint16_t x = 0; x < width; ++x) {
        const std::size_t s = static_cast<std::size_t>(x) * 3U;
        dstBgr[s + 0] = srcRgb[s + 2];
        dstBgr[s + 1] = srcRgb[s + 1];
        dstBgr[s + 2] = srcRgb[s + 0];
    }
}

void UnpackBmpBgrRow(const uint8_t* srcBgr, uint8_t* dstRgb, uint16_t width) {
    for (uint16_t x = 0; x < width; ++x) {
        const std::size_t s = static_cast<std::size_t>(x) * 3U;
        dstRgb[s + 0] = srcBgr[s + 2];
        dstRgb[s + 1] = srcBgr[s + 1];
        dstRgb[s + 2] = srcBgr[s + 0];
    }
}

}  // namespace

Rgb888Image ConvertRgb565ToRgb888(const uint8_t* src, uint16_t width, uint16_t height,
                                  int pitchBytes) {
    Rgb888Image out;
    if (src == nullptr || width == 0 || height == 0 || pitchBytes <= 0) {
        return out;
    }

    out.width = width;
    out.height = height;
    out.rgb.resize(static_cast<std::size_t>(width) * height * 3U, 0);

    for (uint16_t y = 0; y < height; ++y) {
        const uint8_t* srcRow = src + static_cast<std::size_t>(y) * pitchBytes;
        uint8_t* dstRow = out.rgb.data() + static_cast<std::size_t>(y) * width * 3U;
        ConvertRowRgb565ToRgb888(srcRow, dstRow, width);
    }
    return out;
}

bool WriteBmp24(const std::string& path, const Rgb888Image& image) {
    if (image.Empty()) {
        return false;
    }

    const std::size_t rowBytes = BmpRowStride(image.width);
    const uint32_t pixelBytes = static_cast<uint32_t>(rowBytes * image.height);
    uint8_t header[kBmpHeaderSize]{};
    WriteBmpHeader(header, image.width, image.height, pixelBytes);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }

    file.write(reinterpret_cast<const char*>(header), kBmpHeaderSize);
    std::vector<uint8_t> rowBuf(rowBytes, 0);

    for (int y = static_cast<int>(image.height) - 1; y >= 0; --y) {
        const uint8_t* srcRow =
            image.rgb.data() + static_cast<std::size_t>(y) * image.width * 3U;
        PackBmpBgrRow(srcRow, rowBuf.data(), image.width);
        file.write(reinterpret_cast<const char*>(rowBuf.data()),
                   static_cast<std::streamsize>(rowBytes));
    }
    return file.good();
}

bool ReadBmp24(const std::string& path, Rgb888Image& outImage) {
    outImage = Rgb888Image{};
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }

    uint8_t header[kBmpHeaderSize]{};
    file.read(reinterpret_cast<char*>(header), kBmpHeaderSize);
    if (file.gcount() != static_cast<std::streamsize>(kBmpHeaderSize)) {
        return false;
    }
    if (header[0] != 'B' || header[1] != 'M') {
        return false;
    }

    const uint32_t pixelOffset = ReadLe32(header + 10);
    const int32_t rawW = static_cast<int32_t>(ReadLe32(header + 18));
    const int32_t rawH = static_cast<int32_t>(ReadLe32(header + 22));
    const uint16_t bpp = ReadLe16(header + 28);
    const uint32_t compression = ReadLe32(header + 30);

    if (rawW <= 0 || rawH == 0 || bpp != 24U || compression != 0U) {
        return false;
    }

    const bool topDown = rawH < 0;
    const uint16_t width = static_cast<uint16_t>(rawW);
    const uint16_t height = static_cast<uint16_t>(std::abs(rawH));
    const std::size_t rowBytes = BmpRowStride(width);

    file.seekg(static_cast<std::streamoff>(pixelOffset), std::ios::beg);
    outImage.width = width;
    outImage.height = height;
    outImage.rgb.resize(static_cast<std::size_t>(width) * height * 3U, 0);

    std::vector<uint8_t> rowBuf(rowBytes, 0);
    for (uint16_t row = 0; row < height; ++row) {
        file.read(reinterpret_cast<char*>(rowBuf.data()), static_cast<std::streamsize>(rowBytes));
        if (!file.good()) {
            outImage = Rgb888Image{};
            return false;
        }
        const uint16_t dstY = topDown ? row : static_cast<uint16_t>(height - 1U - row);
        uint8_t* dstRow = outImage.rgb.data() + static_cast<std::size_t>(dstY) * width * 3U;
        UnpackBmpBgrRow(rowBuf.data(), dstRow, width);
    }
    return true;
}

FrameDiffResult CompareImages(const Rgb888Image& actual, const Rgb888Image& golden,
                              uint8_t channelTolerance) {
    FrameDiffResult result;
    if (actual.Empty() || golden.Empty() || actual.width != golden.width ||
        actual.height != golden.height) {
        return result;
    }

    result.dimensionsMatch = true;
    result.totalPixels = static_cast<std::size_t>(actual.width) * actual.height;
    result.diffImage.width = actual.width;
    result.diffImage.height = actual.height;
    result.diffImage.rgb.resize(result.totalPixels * 3U, 0);

    for (std::size_t i = 0; i < result.totalPixels; ++i) {
        const std::size_t p = i * 3U;
        const bool match =
            ChannelsMatch(actual.rgb.data() + p, golden.rgb.data() + p, channelTolerance);
        if (match) {
            result.diffImage.rgb[p + 0] = actual.rgb[p + 0] / 3U;
            result.diffImage.rgb[p + 1] = actual.rgb[p + 1] / 3U;
            result.diffImage.rgb[p + 2] = actual.rgb[p + 2] / 3U;
            continue;
        }
        ++result.mismatchPixels;
        result.diffImage.rgb[p + 0] = 255;
        result.diffImage.rgb[p + 1] = 0;
        result.diffImage.rgb[p + 2] = 128;
    }
    return result;
}

}  // namespace player::platform
