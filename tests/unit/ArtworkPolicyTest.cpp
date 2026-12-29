#include "application/music/ArtworkPolicy.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace player::core {
namespace {

TEST(ArtworkPolicyTest, SelectsAllFourBackgroundTiers) {
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(true, true, true), BackgroundTier::SongGif);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(true, true, false), BackgroundTier::SongGif);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(false, true, true),
              BackgroundTier::CoverGradient);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(true, false, true),
              BackgroundTier::CoverGradient);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(true, false, false),
              BackgroundTier::AmbientFallback);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(false, true, false),
              BackgroundTier::StaticDarkFallback);
    EXPECT_EQ(ArtworkPolicy::SelectBackgroundTier(false, false, false),
              BackgroundTier::StaticDarkFallback);
}

TEST(ArtworkPolicyTest, InspectsGifPngAndJpegDimensionsAndEnforcesCaps) {
    const std::vector<uint8_t> gif = {'G', 'I', 'F', '8', '9', 'a', 0xE0, 0x01, 0x40, 0x01};
    ImageDimensions dim;
    ASSERT_TRUE(ArtworkPolicy::InspectGifDimensions(gif.data(), gif.size(), dim));
    EXPECT_EQ(dim.width, 480u);
    EXPECT_EQ(dim.height, 320u);
    EXPECT_TRUE(ArtworkPolicy::IsGifAllowed(512 * 1024, dim));
    EXPECT_TRUE(ArtworkPolicy::IsGifAllowed(16U * 1024U * 1024U, dim));
    EXPECT_FALSE(ArtworkPolicy::IsGifAllowed(ArtworkPolicy::kMaxGifBytes + 1, dim));
    EXPECT_FALSE(ArtworkPolicy::IsGifAllowed(1024, ImageDimensions{640, 480}));

    const std::vector<uint8_t> png = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
        'I',  'H',  'D',  'R',  0x00, 0x00, 0x01, 0xF4, 0x00, 0x00, 0x01, 0xF4,
    };
    ASSERT_TRUE(ArtworkPolicy::InspectPngDimensions(png.data(), png.size(), dim));
    EXPECT_EQ(dim.width, 500u);
    EXPECT_EQ(dim.height, 500u);
    EXPECT_TRUE(ArtworkPolicy::IsCoverAllowed(256 * 1024, dim));
#ifndef ESP_PLATFORM
    // Real FLAC embedded cover edge case (1,100,996 B) is allowed on desktop.
    EXPECT_TRUE(ArtworkPolicy::IsCoverAllowed(1100996U, dim));
#endif
    EXPECT_FALSE(ArtworkPolicy::IsCoverAllowed(ArtworkPolicy::kMaxCoverBytes + 1, dim));
    EXPECT_FALSE(ArtworkPolicy::IsCoverAllowed(1024, ImageDimensions{1024, 1024}));

    // Minimal JPEG SOI + SOF0 segment describing 320x240.
    const std::vector<uint8_t> jpeg = {
        0xFF, 0xD8, 0xFF, 0xC0, 0x00, 0x0B, 0x08, 0x00, 0xF0, 0x01, 0x40, 0x01, 0x01, 0x11, 0x00,
    };
    ASSERT_TRUE(ArtworkPolicy::InspectJpegDimensions(jpeg.data(), jpeg.size(), dim));
    EXPECT_EQ(dim.width, 320u);
    EXPECT_EQ(dim.height, 240u);

    const std::vector<uint8_t> garbage = {0x01, 0x02, 0x03, 0x04};
    EXPECT_FALSE(ArtworkPolicy::InspectImageDimensions(garbage.data(), garbage.size(), dim));
    EXPECT_FALSE(ArtworkPolicy::InspectImageDimensions(nullptr, 0, dim));
}

TEST(ArtworkPolicyTest, ExtractsContrastingDarkAdjustedPalette) {
    // 8x8 image: 75% bright red, 25% bright blue -> both darkened for white-text readability.
    std::vector<uint8_t> rgb(8 * 8 * 3, 0);
    for (std::size_t i = 0; i < 48; ++i) {
        rgb[i * 3] = 255;
        rgb[i * 3 + 1] = 40;
        rgb[i * 3 + 2] = 40;
    }
    for (std::size_t i = 48; i < 64; ++i) {
        rgb[i * 3] = 40;
        rgb[i * 3 + 1] = 80;
        rgb[i * 3 + 2] = 255;
    }

    const DominantPalette p = ArtworkPolicy::ExtractDominantPalette(rgb.data(), 8, 8);
    EXPECT_NE(p.primary_hex, p.secondary_hex);

    const uint32_t pr = (p.primary_hex >> 16) & 0xFF;
    const uint32_t pg = (p.primary_hex >> 8) & 0xFF;
    const uint32_t pb = p.primary_hex & 0xFF;
    EXPECT_GT(pr, pb);
    const uint32_t luma = (pr * 299 + pg * 587 + pb * 114) / 1000;
    EXPECT_LE(luma, 80u);

    const uint32_t sr = (p.secondary_hex >> 16) & 0xFF;
    const uint32_t sb = p.secondary_hex & 0xFF;
    EXPECT_GT(sb, sr);
}

}  // namespace
}  // namespace player::core
