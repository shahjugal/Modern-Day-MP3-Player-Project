#include "core/App.hpp"

#include <gtest/gtest.h>

namespace player::core {
namespace {

class FakeClock final : public platform::IClock {
public:
    uint64_t nowMs = 0;
    uint64_t NowMs() const override { return nowMs; }
    void SleepMs(uint32_t ms) override { nowMs += ms; }
};

class FakeDisplay final : public platform::IDisplay {
public:
    uint16_t width = 480;
    uint16_t height = 320;
    bool poweredOn = true;
    uint8_t backlight = 100;

    uint16_t Width() const override { return width; }
    uint16_t Height() const override { return height; }
    void SetDimensions(uint16_t w, uint16_t h) override {
        width = w;
        height = h;
    }
    void SetBacklight(uint8_t levelPercent) override { backlight = levelPercent; }
    void SetPower(bool on) override { poweredOn = on; }
    void RenderTick() override {}
};

TEST(AppTest, InitialStateMatchesDisplay) {
    FakeClock clock;
    FakeDisplay display;
    App app(clock, display);

    EXPECT_EQ(app.State().displayProfile.width, 480);
    EXPECT_EQ(app.State().displayProfile.height, 320);
    EXPECT_EQ(app.State().displayProfile.layoutClass, LayoutClass::Standard);
    EXPECT_TRUE(app.State().displayOn);
    EXPECT_EQ(app.State().volumePercent, 65);
    EXPECT_EQ(app.FormatWindowTitle(),
              "Modern Player [480x320 Standard] | Display: ON | Vol: 65%");
}

TEST(AppTest, PowerShortTogglesDisplayPower) {
    FakeClock clock;
    FakeDisplay display;
    App app(clock, display);

    app.HandleInput(platform::InputEvent::PowerShort);
    EXPECT_FALSE(app.State().displayOn);
    EXPECT_FALSE(display.poweredOn);
    EXPECT_EQ(app.FormatWindowTitle(),
              "Modern Player [480x320 Standard] | Display: OFF | Vol: 65%");

    app.HandleInput(platform::InputEvent::PowerShort);
    EXPECT_TRUE(app.State().displayOn);
    EXPECT_TRUE(display.poweredOn);
}

TEST(AppTest, VolumeAdjustmentsClampToRange) {
    FakeClock clock;
    FakeDisplay display;
    App app(clock, display);

    app.HandleInput(platform::InputEvent::VolUp);
    EXPECT_EQ(app.State().volumePercent, 70);

    app.HandleInput(platform::InputEvent::VolUpLong);
    EXPECT_EQ(app.State().volumePercent, 80);

    for (int i = 0; i < 5; ++i) {
        app.HandleInput(platform::InputEvent::VolUpLong);
    }
    EXPECT_EQ(app.State().volumePercent, 100);

    app.HandleInput(platform::InputEvent::VolDown);
    EXPECT_EQ(app.State().volumePercent, 95);

    for (int i = 0; i < 12; ++i) {
        app.HandleInput(platform::InputEvent::VolDownLong);
    }
    EXPECT_EQ(app.State().volumePercent, 0);
}

TEST(AppTest, ApplyDisplayPresetUpdatesProfileAndTitle) {
    FakeClock clock;
    FakeDisplay display;
    App app(clock, display);

    app.ApplyDisplayPreset(320, 480);
    EXPECT_EQ(display.width, 320);
    EXPECT_EQ(display.height, 480);
    EXPECT_EQ(app.State().displayProfile.layoutClass, LayoutClass::Compact);
    EXPECT_EQ(app.FormatWindowTitle(),
              "Modern Player [320x480 Compact] | Display: ON | Vol: 65%");

    app.ApplyDisplayPreset(800, 480);
    EXPECT_EQ(app.State().displayProfile.layoutClass, LayoutClass::Wide);
    EXPECT_EQ(app.FormatWindowTitle(),
              "Modern Player [800x480 Wide] | Display: ON | Vol: 65%");
}

TEST(AppTest, SelectEntryUpdatesStatus) {
    FakeClock clock;
    FakeDisplay display;
    App app(clock, display);

    app.SelectEntry(ShellEntry::Workout);
    EXPECT_EQ(app.State().lastStatus, "Selected: Workout");
}

}  // namespace
}  // namespace player::core
