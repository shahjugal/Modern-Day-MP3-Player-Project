#include "application/music/ArtworkPolicy.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace player::core {
namespace {

uint16_t ReadLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8U));
}

uint16_t ReadBe16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8U) | p[1]);
}

uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24U) | (static_cast<uint32_t>(p[1]) << 16U) |
           (static_cast<uint32_t>(p[2]) << 8U) | static_cast<uint32_t>(p[3]);
}

bool IsJpegSofMarker(uint8_t marker) {
    return (marker >= 0xC0U && marker <= 0xC3U) || (marker >= 0xC5U && marker <= 0xC7U) ||
           (marker >= 0xC9U && marker <= 0xCBU) || (marker >= 0xCDU && marker <= 0xCFU);
}

struct ColorBucket {
    uint32_t count = 0;
    uint64_t r_sum = 0;
    uint64_t g_sum = 0;
    uint64_t b_sum = 0;
};

uint32_t PackRgb(uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<uint32_t>(r) << 16U) | (static_cast<uint32_t>(g) << 8U) |
           static_cast<uint32_t>(b);
}

// Scales brightness down so white foreground text stays crisp and legible over any cover palette.
uint32_t DarkenForBackdrop(uint8_t r, uint8_t g, uint8_t b, uint32_t max_luma) {
    const uint32_t luma = (static_cast<uint32_t>(r) * 299U + static_cast<uint32_t>(g) * 587U +
                           static_cast<uint32_t>(b) * 114U) /
                          1000U;
    if (luma <= max_luma || luma == 0U) {
        return PackRgb(r, g, b);
    }
    const uint32_t nr = (static_cast<uint32_t>(r) * max_luma) / luma;
    const uint32_t ng = (static_cast<uint32_t>(g) * max_luma) / luma;
    const uint32_t nb = (static_cast<uint32_t>(b) * max_luma) / luma;
    return PackRgb(static_cast<uint8_t>(nr), static_cast<uint8_t>(ng), static_cast<uint8_t>(nb));
}

int ColorDistanceSq(const ColorBucket& a, const ColorBucket& b) {
    if (a.count == 0U || b.count == 0U) {
        return 0;
    }
    const int dr = static_cast<int>(a.r_sum / a.count) - static_cast<int>(b.r_sum / b.count);
    const int dg = static_cast<int>(a.g_sum / a.count) - static_cast<int>(b.g_sum / b.count);
    const int db = static_cast<int>(a.b_sum / a.count) - static_cast<int>(b.b_sum / b.count);
    return dr * dr + dg * dg + db * db;
}

uint32_t BucketToDarkHex(const ColorBucket& b, uint32_t max_luma) {
    if (b.count == 0U) {
        return 0x161B26U;
    }
    return DarkenForBackdrop(static_cast<uint8_t>(b.r_sum / b.count),
                             static_cast<uint8_t>(b.g_sum / b.count),
                             static_cast<uint8_t>(b.b_sum / b.count), max_luma);
}

}  // namespace

BackgroundTier ArtworkPolicy::SelectBackgroundTier(bool animated_artwork_enabled, bool has_gif,
                                                   bool has_static_cover) {
    if (animated_artwork_enabled && has_gif) {
        return BackgroundTier::SongGif;
    }
    if (has_static_cover) {
        return BackgroundTier::CoverGradient;
    }
    return animated_artwork_enabled ? BackgroundTier::AmbientFallback
                                    : BackgroundTier::StaticDarkFallback;
}

bool ArtworkPolicy::InspectGifDimensions(const uint8_t* data, std::size_t size,
                                         ImageDimensions& out_dim) {
    out_dim = ImageDimensions{};
    if (data == nullptr || size < 10U) {
        return false;
    }
    const bool is_87a = (data[0] == 'G' && data[1] == 'I' && data[2] == 'F' && data[3] == '8' &&
                         data[4] == '7' && data[5] == 'a');
    const bool is_89a = (data[0] == 'G' && data[1] == 'I' && data[2] == 'F' && data[3] == '8' &&
                         data[4] == '9' && data[5] == 'a');
    if (!is_87a && !is_89a) {
        return false;
    }
    out_dim.width = ReadLe16(data + 6);
    out_dim.height = ReadLe16(data + 8);
    return out_dim.IsValid();
}

bool ArtworkPolicy::InspectPngDimensions(const uint8_t* data, std::size_t size,
                                         ImageDimensions& out_dim) {
    out_dim = ImageDimensions{};
    static constexpr std::array<uint8_t, 8> kPngSig = {0x89, 0x50, 0x4E, 0x47,
                                                       0x0D, 0x0A, 0x1A, 0x0A};
    if (data == nullptr || size < 24U || !std::equal(kPngSig.begin(), kPngSig.end(), data)) {
        return false;
    }
    if (data[12] != 'I' || data[13] != 'H' || data[14] != 'D' || data[15] != 'R') {
        return false;
    }
    const uint32_t w = ReadBe32(data + 16);
    const uint32_t h = ReadBe32(data + 20);
    if (w == 0U || h == 0U || w > 65535U || h > 65535U) {
        return false;
    }
    out_dim = ImageDimensions{static_cast<uint16_t>(w), static_cast<uint16_t>(h)};
    return true;
}

bool ArtworkPolicy::InspectJpegDimensions(const uint8_t* data, std::size_t size,
                                          ImageDimensions& out_dim) {
    out_dim = ImageDimensions{};
    if (data == nullptr || size < 4U || data[0] != 0xFFU || data[1] != 0xD8U) {
        return false;
    }
    std::size_t pos = 2U;
    while (pos + 4U <= size) {
        if (data[pos] != 0xFFU) {
            return false;
        }
        while (pos < size && data[pos] == 0xFFU) {
            ++pos;
        }
        if (pos >= size) {
            return false;
        }
        const uint8_t marker = data[pos++];
        if (marker == 0xD9U || marker == 0xDAU) {
            return false;
        }
        if (marker == 0x01U || (marker >= 0xD0U && marker <= 0xD8U)) {
            continue;
        }
        if (pos + 2U > size) {
            return false;
        }
        const uint16_t seg_len = ReadBe16(data + pos);
        if (seg_len < 2U || pos + seg_len > size) {
            return false;
        }
        if (IsJpegSofMarker(marker) && seg_len >= 7U) {
            out_dim.height = ReadBe16(data + pos + 3U);
            out_dim.width = ReadBe16(data + pos + 5U);
            return out_dim.IsValid();
        }
        pos += seg_len;
    }
    return false;
}

bool ArtworkPolicy::InspectImageDimensions(const uint8_t* data, std::size_t size,
                                           ImageDimensions& out_dim) {
    return InspectJpegDimensions(data, size, out_dim) ||
           InspectPngDimensions(data, size, out_dim) || InspectGifDimensions(data, size, out_dim);
}

bool ArtworkPolicy::IsGifAllowed(std::size_t file_bytes, const ImageDimensions& dim) {
    return file_bytes > 0U && file_bytes <= kMaxGifBytes && dim.IsValid() &&
           dim.width <= kMaxGifWidth && dim.height <= kMaxGifHeight;
}

bool ArtworkPolicy::IsCoverAllowed(std::size_t file_bytes, const ImageDimensions& dim) {
    return file_bytes > 0U && file_bytes <= kMaxCoverBytes && dim.IsValid() &&
           dim.width <= kMaxCoverWidth && dim.height <= kMaxCoverHeight;
}

DominantPalette ArtworkPolicy::ExtractDominantPalette(const uint8_t* rgb_pixels, std::size_t width,
                                                      std::size_t height) {
    DominantPalette fallback{};
    if (rgb_pixels == nullptr || width == 0U || height == 0U) {
        return fallback;
    }

    // 4-bit per channel = 4096 buckets (tiny fixed array, zero dynamic sorting overhead).
    std::vector<ColorBucket> buckets(4096U);
    const std::size_t total = width * height;
    const std::size_t stride = std::max<std::size_t>(1U, total / 1024U);
    for (std::size_t i = 0; i < total; i += stride) {
        const uint8_t r = rgb_pixels[i * 3U];
        const uint8_t g = rgb_pixels[i * 3U + 1U];
        const uint8_t b = rgb_pixels[i * 3U + 2U];
        const std::size_t idx =
            ((static_cast<std::size_t>(r >> 4U)) << 8U) |
            ((static_cast<std::size_t>(g >> 4U)) << 4U) | static_cast<std::size_t>(b >> 4U);
        ColorBucket& slot = buckets[idx];
        ++slot.count;
        slot.r_sum += r;
        slot.g_sum += g;
        slot.b_sum += b;
    }

    std::size_t primary_idx = 0U;
    for (std::size_t i = 1U; i < buckets.size(); ++i) {
        if (buckets[i].count > buckets[primary_idx].count) {
            primary_idx = i;
        }
    }
    if (buckets[primary_idx].count == 0U) {
        return fallback;
    }

    // Pick the most frequent bucket with meaningful separation for secondary gradient stop.
    std::size_t secondary_idx = primary_idx;
    uint32_t best_secondary_score = 0U;
    for (std::size_t i = 0; i < buckets.size(); ++i) {
        if (i == primary_idx || buckets[i].count == 0U) {
            continue;
        }
        const int dist_sq = ColorDistanceSq(buckets[primary_idx], buckets[i]);
        if (dist_sq < 900) {
            continue;
        }
        if (buckets[i].count > best_secondary_score) {
            best_secondary_score = buckets[i].count;
            secondary_idx = i;
        }
    }

    DominantPalette out;
    out.primary_hex = BucketToDarkHex(buckets[primary_idx], 76U);
    out.secondary_hex = (secondary_idx != primary_idx) ? BucketToDarkHex(buckets[secondary_idx], 48U)
                                                       : BucketToDarkHex(buckets[primary_idx], 32U);
    return out;
}

}  // namespace player::core
