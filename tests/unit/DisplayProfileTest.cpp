#include "core/DisplayProfile.hpp"

#include <gtest/gtest.h>

namespace player::core {
namespace {

TEST(DisplayProfileTest, QvgaPreset320x240) {
    const DisplayProfile profile = DisplayProfile::FromDimensions(320, 240);
    EXPECT_EQ(profile.width, 320);
    EXPECT_EQ(profile.height, 240);
    EXPECT_EQ(profile.layoutClass, LayoutClass::Qvga);
    EXPECT_STREQ(DisplayProfile::LayoutClassName(profile.layoutClass), "QVGA");
}

TEST(DisplayProfileTest, QvgaBoundaries) {
    EXPECT_EQ(DisplayProfile::FromDimensions(360, 240).layoutClass, LayoutClass::Qvga);
    EXPECT_EQ(DisplayProfile::FromDimensions(240, 240).layoutClass, LayoutClass::Qvga);
}

TEST(DisplayProfileTest, CompactPreset320x480) {
    const DisplayProfile profile = DisplayProfile::FromDimensions(320, 480);
    EXPECT_EQ(profile.width, 320);
    EXPECT_EQ(profile.height, 480);
    EXPECT_EQ(profile.layoutClass, LayoutClass::Compact);
    EXPECT_STREQ(DisplayProfile::LayoutClassName(profile.layoutClass), "Compact");
}

TEST(DisplayProfileTest, CompactBoundaries) {
    EXPECT_EQ(DisplayProfile::FromDimensions(240, 320).layoutClass, LayoutClass::Compact);
    EXPECT_EQ(DisplayProfile::FromDimensions(480, 480).layoutClass, LayoutClass::Compact);
}

TEST(DisplayProfileTest, StandardPreset480x320) {
    const DisplayProfile profile = DisplayProfile::FromDimensions(480, 320);
    EXPECT_EQ(profile.width, 480);
    EXPECT_EQ(profile.height, 320);
    EXPECT_EQ(profile.layoutClass, LayoutClass::Standard);
    EXPECT_STREQ(DisplayProfile::LayoutClassName(profile.layoutClass), "Standard");
}

TEST(DisplayProfileTest, StandardBoundaries) {
    EXPECT_EQ(DisplayProfile::FromDimensions(361, 320).layoutClass, LayoutClass::Standard);
    EXPECT_EQ(DisplayProfile::FromDimensions(699, 480).layoutClass, LayoutClass::Standard);
}

TEST(DisplayProfileTest, WidePreset800x480) {
    const DisplayProfile profile = DisplayProfile::FromDimensions(800, 480);
    EXPECT_EQ(profile.width, 800);
    EXPECT_EQ(profile.height, 480);
    EXPECT_EQ(profile.layoutClass, LayoutClass::Wide);
    EXPECT_STREQ(DisplayProfile::LayoutClassName(profile.layoutClass), "Wide");
}

TEST(DisplayProfileTest, WideBoundaries) {
    EXPECT_EQ(DisplayProfile::FromDimensions(700, 480).layoutClass, LayoutClass::Wide);
    EXPECT_EQ(DisplayProfile::FromDimensions(720, 900).layoutClass, LayoutClass::Wide);
    EXPECT_EQ(DisplayProfile::FromDimensions(1024, 600).layoutClass, LayoutClass::Wide);
}

}  // namespace
}  // namespace player::core
