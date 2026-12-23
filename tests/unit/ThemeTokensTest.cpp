#include "common/theme/ThemeTokens.hpp"

#include <gtest/gtest.h>

namespace player::presentation {
namespace {

TEST(ThemeTokensTest, ResolvesAllSelectableAccents) {
    const AccentPalette orange = ThemeTokens::ResolveAccent(AccentColor::Orange);
    const AccentPalette cyan = ThemeTokens::ResolveAccent(AccentColor::Cyan);
    const AccentPalette mint = ThemeTokens::ResolveAccent(AccentColor::Mint);
    const AccentPalette rose = ThemeTokens::ResolveAccent(AccentColor::Rose);
    const AccentPalette violet = ThemeTokens::ResolveAccent(AccentColor::Violet);

    EXPECT_STREQ(orange.name, "Orange");
    EXPECT_STREQ(cyan.name, "Cyan");
    EXPECT_STREQ(mint.name, "Mint");
    EXPECT_STREQ(rose.name, "Rose");
    EXPECT_STREQ(violet.name, "Violet");

    EXPECT_NE(orange.primary, cyan.primary);
    EXPECT_NE(cyan.primary, mint.primary);
    EXPECT_NE(mint.primary, rose.primary);
    EXPECT_NE(rose.primary, violet.primary);
}

TEST(ThemeTokensTest, ScalesMetricsMonotonicallyAcrossLandscapePresets) {
    const ThemeTokens qvga = ThemeTokens::ForLayout(core::LayoutClass::Qvga);
    const ThemeTokens standard = ThemeTokens::ForLayout(core::LayoutClass::Standard);
    const ThemeTokens wide = ThemeTokens::ForLayout(core::LayoutClass::Wide);

    EXPECT_LT(qvga.spacing.headerHeight, standard.spacing.headerHeight);
    EXPECT_LT(standard.spacing.headerHeight, wide.spacing.headerHeight);

    EXPECT_LT(qvga.spacing.footerHeight, standard.spacing.footerHeight);
    EXPECT_LT(standard.spacing.footerHeight, wide.spacing.footerHeight);

    EXPECT_LT(qvga.fonts.body, standard.fonts.body);
    EXPECT_LT(standard.fonts.body, wide.fonts.body);
    EXPECT_LT(qvga.fonts.icon, wide.fonts.icon);

    EXPECT_EQ(qvga.spacing.borderWidth, 1);
    EXPECT_EQ(qvga.spacing.focusBorderWidth, 2);
}

TEST(ThemeTokensTest, CompactUsesVerticalFriendlyMetrics) {
    const ThemeTokens compact = ThemeTokens::ForLayout(core::LayoutClass::Compact);
    EXPECT_EQ(compact.layoutClass, core::LayoutClass::Compact);
    EXPECT_EQ(compact.spacing.borderWidth, 1);
    EXPECT_EQ(compact.spacing.focusBorderWidth, 2);
    EXPECT_EQ(ThemeTokens::FontSizeForRole(compact.fonts, FontRole::Title), 16);
    EXPECT_EQ(ThemeTokens::FontSizeForRole(compact.fonts, FontRole::Meta), 12);
}

}  // namespace
}  // namespace player::presentation
