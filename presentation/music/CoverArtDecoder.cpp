#include "music/CoverArtDecoder.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
extern "C" {
#include "tjpgd/tjpgd.h"
unsigned lodepng_decode24(unsigned char** out, unsigned* w, unsigned* h, const unsigned char* in,
                          size_t insize);
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace player::presentation {
namespace {

constexpr std::size_t kTjpgdWorkBytes = 4096U;

struct MemReader {
    const uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t pos = 0;
    std::vector<uint8_t>* rgb = nullptr;
    uint16_t width = 0;
    uint16_t height = 0;
};

size_t JpegInputCb(JDEC* jd, uint8_t* buff, size_t nbyte) {
    auto* r = static_cast<MemReader*>(jd->device);
    if (r == nullptr || r->pos >= r->size) {
        return 0U;
    }
    const size_t avail = r->size - r->pos;
    const size_t count = std::min(avail, nbyte);
    if (buff != nullptr) {
        std::memcpy(buff, r->data + r->pos, count);
    }
    r->pos += count;
    return count;
}

int JpegOutputCb(JDEC* jd, void* bitmap, JRECT* rect) {
    auto* r = static_cast<MemReader*>(jd->device);
    if (r == nullptr || r->rgb == nullptr || bitmap == nullptr || rect == nullptr) {
        return 0;
    }
    const auto* src = static_cast<const uint8_t*>(bitmap);
    const uint32_t rect_w = static_cast<uint32_t>(rect->right - rect->left + 1);
    const uint32_t max_y = std::min<uint32_t>(rect->bottom, r->height - 1);
    const uint32_t max_x = std::min<uint32_t>(rect->right, r->width - 1);
    for (uint32_t y = rect->top; y <= max_y; ++y) {
        const uint8_t* src_row = src + ((y - rect->top) * rect_w * 3U);
        uint8_t* dst_row = r->rgb->data() + ((y * r->width + rect->left) * 3U);
        const uint32_t count = max_x - rect->left + 1U;
        // LVGL's forked tjpgd.c emits BGR order; convert to RGB to match lodepng and ArtworkPolicy.
        for (uint32_t x = 0; x < count; ++x) {
            dst_row[x * 3U] = src_row[x * 3U + 2U];
            dst_row[x * 3U + 1U] = src_row[x * 3U + 1U];
            dst_row[x * 3U + 2U] = src_row[x * 3U];
        }
    }
    return 1;
}

bool DecodeJpegToRgb888(const uint8_t* data, std::size_t size, std::vector<uint8_t>& out_rgb,
                        uint16_t& out_w, uint16_t& out_h) {
    std::vector<uint8_t> work(kTjpgdWorkBytes, 0);
    MemReader reader{data, size, 0, &out_rgb, 0, 0};
    JDEC jd{};
    if (jd_prepare(&jd, &JpegInputCb, work.data(), work.size(), &reader) != JDR_OK) {
        return false;
    }
    const core::ImageDimensions dim{jd.width, jd.height};
    if (!core::ArtworkPolicy::IsCoverAllowed(size, dim)) {
        return false;
    }
    out_w = jd.width;
    out_h = jd.height;
    reader.width = out_w;
    reader.height = out_h;
    out_rgb.assign(static_cast<std::size_t>(out_w) * out_h * 3U, 0);
    return jd_decomp(&jd, &JpegOutputCb, 0) == JDR_OK;
}

bool DecodePngToRgb888(const uint8_t* data, const std::size_t size, std::vector<uint8_t>& outRgb,
                       uint16_t& outWidth, uint16_t& outHeight) {
    unsigned char* rawDecoded = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    if (lodepng_decode24(&rawDecoded, &width, &height, data, size) != 0 || rawDecoded == nullptr) {
        return false;
    }
    const std::unique_ptr<unsigned char, decltype(&std::free)> decodedOwner(rawDecoded, &std::free);
    const std::size_t bytes = static_cast<std::size_t>(width) * height * 3U;
    outWidth = static_cast<uint16_t>(width);
    outHeight = static_cast<uint16_t>(height);
    outRgb.assign(decodedOwner.get(), decodedOwner.get() + bytes);
    return true;
}

uint16_t PackRgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((static_cast<uint16_t>(r & 0xF8U)) << 8U) |
                                 ((static_cast<uint16_t>(g & 0xFCU)) << 3U) |
                                 (static_cast<uint16_t>(b) >> 3U));
}

void AspectFillToRgb565(const std::vector<uint8_t>& src_rgb, uint16_t src_w, uint16_t src_h,
                        uint16_t dst_w, uint16_t dst_h, std::vector<uint8_t>& out_rgb565) {
    // Aspect-fill (object-fit: cover): compute centered crop matching target aspect ratio.
    const uint64_t lhs = static_cast<uint64_t>(src_w) * dst_h;
    const uint64_t rhs = static_cast<uint64_t>(src_h) * dst_w;
    uint32_t crop_w = src_w;
    uint32_t crop_h = src_h;
    uint32_t crop_x = 0;
    uint32_t crop_y = 0;
    if (lhs > rhs) {
        crop_w = std::max<uint32_t>(1U, static_cast<uint32_t>(rhs / dst_h));
        crop_x = (src_w - crop_w) / 2U;
    } else if (rhs > lhs) {
        crop_h = std::max<uint32_t>(1U, static_cast<uint32_t>(lhs / dst_w));
        crop_y = (src_h - crop_h) / 2U;
    }

    out_rgb565.resize(static_cast<std::size_t>(dst_w) * dst_h * 2U);
    for (uint16_t y = 0; y < dst_h; ++y) {
        const uint32_t sy = crop_y + (static_cast<uint32_t>(y) * crop_h) / dst_h;
        for (uint16_t x = 0; x < dst_w; ++x) {
            const uint32_t sx = crop_x + (static_cast<uint32_t>(x) * crop_w) / dst_w;
            const std::size_t si = (static_cast<std::size_t>(sy) * src_w + sx) * 3U;
            const uint16_t px = PackRgb565(src_rgb[si], src_rgb[si + 1U], src_rgb[si + 2U]);
            const std::size_t di = (static_cast<std::size_t>(y) * dst_w + x) * 2U;
            out_rgb565[di] = static_cast<uint8_t>(px & 0xFFU);
            out_rgb565[di + 1U] = static_cast<uint8_t>((px >> 8U) & 0xFFU);
        }
    }
}

void BoxBlurHorizontal(const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, uint16_t w,
                       uint16_t h, int radius) {
    dst.resize(src.size());
    for (uint16_t y = 0; y < h; ++y) {
        const std::size_t rowOff = static_cast<std::size_t>(y) * w;
        for (uint16_t x = 0; x < w; ++x) {
            const int x0 = std::max(0, static_cast<int>(x) - radius);
            const int x1 = std::min(static_cast<int>(w) - 1, static_cast<int>(x) + radius);
            uint32_t rs = 0, gs = 0, bs = 0;
            for (int sx = x0; sx <= x1; ++sx) {
                const std::size_t i = (rowOff + static_cast<std::size_t>(sx)) * 3U;
                rs += src[i];
                gs += src[i + 1U];
                bs += src[i + 2U];
            }
            const uint32_t count = static_cast<uint32_t>(x1 - x0 + 1);
            const std::size_t di = (rowOff + x) * 3U;
            dst[di] = static_cast<uint8_t>(rs / count);
            dst[di + 1U] = static_cast<uint8_t>(gs / count);
            dst[di + 2U] = static_cast<uint8_t>(bs / count);
        }
    }
}

void BoxBlurVertical(const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, uint16_t w,
                     uint16_t h, int radius) {
    dst.resize(src.size());
    for (uint16_t x = 0; x < w; ++x) {
        for (uint16_t y = 0; y < h; ++y) {
            const int y0 = std::max(0, static_cast<int>(y) - radius);
            const int y1 = std::min(static_cast<int>(h) - 1, static_cast<int>(y) + radius);
            uint32_t rs = 0, gs = 0, bs = 0;
            for (int sy = y0; sy <= y1; ++sy) {
                const std::size_t i = (static_cast<std::size_t>(sy) * w + x) * 3U;
                rs += src[i];
                gs += src[i + 1U];
                bs += src[i + 2U];
            }
            const uint32_t count = static_cast<uint32_t>(y1 - y0 + 1);
            const std::size_t di = (static_cast<std::size_t>(y) * w + x) * 3U;
            dst[di] = static_cast<uint8_t>(rs / count);
            dst[di + 1U] = static_cast<uint8_t>(gs / count);
            dst[di + 2U] = static_cast<uint8_t>(bs / count);
        }
    }
}

void ApplyFrostedBlur(std::vector<uint8_t>& rgb, uint16_t w, uint16_t h, uint8_t radius) {
    if (radius == 0U || w == 0U || h == 0U) {
        return;
    }
    const int r = std::min<int>(radius, 12);
    std::vector<uint8_t> tmp;
    for (int pass = 0; pass < 2; ++pass) {
        BoxBlurHorizontal(rgb, tmp, w, h, r);
        BoxBlurVertical(tmp, rgb, w, h, r);
    }
}

bool IsJpegHeader(const uint8_t* data, std::size_t size) {
    return size >= 2U && data[0] == 0xFFU && data[1] == 0xD8U;
}

bool IsPngHeader(const uint8_t* data, std::size_t size) {
    static constexpr std::array<uint8_t, 8> kPngSig = {0x89, 0x50, 0x4E, 0x47,
                                                       0x0D, 0x0A, 0x1A, 0x0A};
    return size >= 8U && std::equal(kPngSig.begin(), kPngSig.end(), data);
}

}  // namespace

bool DecodeCoverAspectFillRgb565(const uint8_t* raw_bytes, std::size_t raw_size, uint16_t target_w,
                                 uint16_t target_h, DecodedCover& out_cover,
                                 uint8_t blur_radius) {
    out_cover = DecodedCover{};
    if (raw_bytes == nullptr || raw_size == 0U || target_w == 0U || target_h == 0U) {
        return false;
    }
    core::ImageDimensions dim;
    if (!core::ArtworkPolicy::InspectImageDimensions(raw_bytes, raw_size, dim) ||
        !core::ArtworkPolicy::IsCoverAllowed(raw_size, dim)) {
        return false;
    }

    std::vector<uint8_t> rgb;
    uint16_t src_w = 0;
    uint16_t src_h = 0;
    bool ok = false;
    if (IsJpegHeader(raw_bytes, raw_size)) {
        ok = DecodeJpegToRgb888(raw_bytes, raw_size, rgb, src_w, src_h);
    } else if (IsPngHeader(raw_bytes, raw_size)) {
        ok = DecodePngToRgb888(raw_bytes, raw_size, rgb, src_w, src_h);
    }
    if (!ok || rgb.empty() || src_w == 0U || src_h == 0U) {
        return false;
    }

    out_cover.palette = core::ArtworkPolicy::ExtractDominantPalette(rgb.data(), src_w, src_h);
    if (blur_radius > 0U) {
        ApplyFrostedBlur(rgb, src_w, src_h, blur_radius);
    }
    AspectFillToRgb565(rgb, src_w, src_h, target_w, target_h, out_cover.rgb565_pixels);
    out_cover.width = target_w;
    out_cover.height = target_h;
    return true;
}

}  // namespace player::presentation
