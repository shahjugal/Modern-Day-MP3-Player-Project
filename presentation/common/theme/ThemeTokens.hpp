#pragma once

#include <cstdint>

#include "core/DisplayProfile.hpp"
#include "domain/settings/UserSettings.hpp"

namespace player::presentation {

using AccentColor = core::AccentColor;

enum class FontRole {
    Meta,
    Body,
    Title,
    Icon,
};

struct AccentPalette {
    AccentColor id;
    const char* name;
    uint32_t primary;
    uint32_t focusSurface;
    uint32_t pressedSurface;
};

struct ColorPalette {
    uint32_t background;
    uint32_t barSurface;
    uint32_t cardSurface;
    uint32_t cardElevated;
    uint32_t borderSubtle;
    uint32_t divider;
    uint32_t textPrimary;
    uint32_t textMuted;
    uint32_t trackBg;
    uint8_t borderAlpha;
    uint8_t dividerAlpha;
    uint8_t surfaceOverlayAlpha;
    AccentPalette accent;
};

struct SpacingMetrics {
    int16_t padOuter;
    int16_t padCard;
    int16_t gap;
    int16_t headerHeight;
    int16_t footerHeight;
    int16_t radiusCard;
    int16_t radiusPill;
    int16_t borderWidth;
    int16_t focusBorderWidth;
    int16_t progressHeight;
};

struct FontSizes {
    uint8_t meta;
    uint8_t body;
    uint8_t title;
    uint8_t icon;
};

struct ThemeTokens {
    core::LayoutClass layoutClass;
    ColorPalette colors;
    SpacingMetrics spacing;
    FontSizes fonts;

    static AccentPalette ResolveAccent(AccentColor accent) {
        switch (accent) {
            case AccentColor::Orange:
                return AccentPalette{AccentColor::Orange, "Orange", 0xFF6B2B, 0x351E15, 0x4A291B};
            case AccentColor::Cyan:
                return AccentPalette{AccentColor::Cyan, "Cyan", 0x22D3EE, 0x112C33, 0x183D47};
            case AccentColor::Mint:
                return AccentPalette{AccentColor::Mint, "Mint", 0x34D399, 0x132E25, 0x1A4235};
            case AccentColor::Rose:
                return AccentPalette{AccentColor::Rose, "Rose", 0xFB7185, 0x341A21, 0x49232E};
            case AccentColor::Violet:
                return AccentPalette{AccentColor::Violet, "Violet", 0xA78BFA, 0x252038, 0x342D50};
        }
        return AccentPalette{AccentColor::Orange, "Orange", 0xFF6B2B, 0x351E15, 0x4A291B};
    }

    static ColorPalette BaseColors(AccentColor accent,
                                   core::ColorMode mode = core::ColorMode::Dark) {
        if (mode == core::ColorMode::Light) {
            AccentPalette acc = ResolveAccent(accent);
            const uint32_t p = acc.primary;
            const uint32_t r = (((p >> 16U) & 0xFFU) * 18U + 255U * 82U) / 100U;
            const uint32_t g = (((p >> 8U) & 0xFFU) * 18U + 255U * 82U) / 100U;
            const uint32_t b = ((p & 0xFFU) * 18U + 255U * 82U) / 100U;
            acc.focusSurface = (r << 16U) | (g << 8U) | b;
            acc.pressedSurface = ((r * 92U) / 100U << 16U) | ((g * 92U) / 100U << 8U) |
                                 ((b * 92U) / 100U);
            return ColorPalette{
                0xEEF2F9,  // background
                0xE2E8F4,  // barSurface
                0xFFFFFF,  // cardSurface
                0xF1F5F9,  // cardElevated
                0x0F172A,  // borderSubtle
                0x0F172A,  // divider
                0x0F172A,  // textPrimary
                0x52607A,  // textMuted
                0xCBD5E1,  // trackBg
                34,        // borderAlpha
                24,        // dividerAlpha
                235,       // surfaceOverlayAlpha
                acc,
            };
        }
        return ColorPalette{
            0x0E1015,  // background
            0x151821,  // barSurface
            0x1A1E28,  // cardSurface
            0x222735,  // cardElevated
            0xFFFFFF,  // borderSubtle (paired with borderAlpha)
            0xFFFFFF,  // divider (paired with dividerAlpha)
            0xF3F6FA,  // textPrimary
            0x94A0B4,  // textMuted
            0x2B3242,  // trackBg
            28,        // borderAlpha (~11% crisp 1px edge)
            22,        // dividerAlpha (~9% hairline)
            220,       // surfaceOverlayAlpha (simulated frosted dark overlay)
            ResolveAccent(accent),
        };
    }

    static SpacingMetrics MetricsForLayout(core::LayoutClass layout) {
        switch (layout) {
            case core::LayoutClass::Qvga:
                return SpacingMetrics{10, 6, 8, 34, 30, 10, 8, 1, 2, 6};
            case core::LayoutClass::Compact:
                return SpacingMetrics{20, 12, 16, 44, 38, 14, 10, 1, 2, 6};
            case core::LayoutClass::Standard:
                return SpacingMetrics{18, 12, 16, 44, 38, 14, 10, 1, 2, 8};
            case core::LayoutClass::Wide:
                return SpacingMetrics{32, 16, 28, 56, 46, 16, 12, 1, 2, 10};
        }
        return SpacingMetrics{18, 12, 16, 44, 38, 14, 10, 1, 2, 8};
    }

    static FontSizes FontSizesForLayout(core::LayoutClass layout) {
        switch (layout) {
            case core::LayoutClass::Qvga:
                return FontSizes{12, 14, 14, 22};
            case core::LayoutClass::Compact:
                return FontSizes{12, 16, 16, 24};
            case core::LayoutClass::Standard:
                return FontSizes{12, 16, 16, 24};
            case core::LayoutClass::Wide:
                return FontSizes{14, 22, 20, 32};
        }
        return FontSizes{12, 16, 16, 24};
    }

    static ThemeTokens ForLayout(core::LayoutClass layout,
                                 AccentColor accent = AccentColor::Cyan,
                                 core::ColorMode mode = core::ColorMode::Dark) {
        return ThemeTokens{
            layout,
            BaseColors(accent, mode),
            MetricsForLayout(layout),
            FontSizesForLayout(layout),
        };
    }

    static uint8_t FontSizeForRole(const FontSizes& sizes, FontRole role) {
        switch (role) {
            case FontRole::Meta:
                return sizes.meta;
            case FontRole::Body:
                return sizes.body;
            case FontRole::Title:
                return sizes.title;
            case FontRole::Icon:
                return sizes.icon;
        }
        return sizes.body;
    }
};

}  // namespace player::presentation
