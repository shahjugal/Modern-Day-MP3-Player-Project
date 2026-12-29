#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace player::core {

enum class BackgroundTier {
    SongGif,
    CoverGradient,
    AmbientFallback,
    StaticDarkFallback,
};

inline const char* ToString(BackgroundTier tier) {
    switch (tier) {
        case BackgroundTier::SongGif:
            return "Song GIF";
        case BackgroundTier::CoverGradient:
            return "Cover Color";
        case BackgroundTier::AmbientFallback:
            return "Ambient";
        case BackgroundTier::StaticDarkFallback:
            return "Fallback";
    }
    return "Fallback";
}

struct ImageDimensions {
    uint16_t width = 0;
    uint16_t height = 0;

    bool IsValid() const { return width > 0U && height > 0U; }
};

struct DominantPalette {
    uint32_t primary_hex = 0x161B26U;
    uint32_t secondary_hex = 0x0B0E14U;
};

// Pure C++17 artwork safety limits, tier selection, header probing, and dominant color extraction.
// Zero LVGL/SDL/Win32 dependencies.
class ArtworkPolicy {
public:
    // 1.5 MiB on desktop accommodates large real FLAC covers (~1.1 MB); keep 1 MiB on ESP32-S3
    // to protect constrained internal SRAM on no-PSRAM targets.
#ifdef ESP_PLATFORM
    static constexpr std::size_t kMaxCoverBytes = 1024U * 1024U;
#else
    static constexpr std::size_t kMaxCoverBytes = 1536U * 1024U;
#endif
    static constexpr uint16_t kMaxCoverWidth = 640U;
    static constexpr uint16_t kMaxCoverHeight = 640U;
    static constexpr std::size_t kMaxGifBytes = 32U * 1024U * 1024U;
    static constexpr uint16_t kMaxGifWidth = 480U;
    static constexpr uint16_t kMaxGifHeight = 320U;

    static BackgroundTier SelectBackgroundTier(bool animated_artwork_enabled, bool has_gif,
                                               bool has_static_cover);

    static bool InspectGifDimensions(const uint8_t* data, std::size_t size,
                                     ImageDimensions& out_dim);
    static bool InspectPngDimensions(const uint8_t* data, std::size_t size,
                                     ImageDimensions& out_dim);
    static bool InspectJpegDimensions(const uint8_t* data, std::size_t size,
                                      ImageDimensions& out_dim);
    static bool InspectImageDimensions(const uint8_t* data, std::size_t size,
                                       ImageDimensions& out_dim);

    static bool IsGifAllowed(std::size_t file_bytes, const ImageDimensions& dim);
    static bool IsCoverAllowed(std::size_t file_bytes, const ImageDimensions& dim);

    // Extracts 2 dark-adjusted contrasting palette colors from interleaved 24-bit RGB pixels.
    static DominantPalette ExtractDominantPalette(const uint8_t* rgb_pixels, std::size_t width,
                                                  std::size_t height);
};

}  // namespace player::core
