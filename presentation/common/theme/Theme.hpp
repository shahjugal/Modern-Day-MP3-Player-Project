#pragma once

#include <lvgl.h>

#include "common/theme/ThemeTokens.hpp"
#include "core/DisplayProfile.hpp"

namespace player::presentation {

class Theme {
public:
    explicit Theme(core::LayoutClass layout, AccentColor accent = AccentColor::Cyan);
    ~Theme();

    Theme(const Theme&) = delete;
    Theme& operator=(const Theme&) = delete;

    void ApplyLayout(core::LayoutClass layout);
    void SetAccent(AccentColor accent);
    void SetColorMode(core::ColorMode mode);
    void SetLargeText(bool enabled);
    core::ColorMode GetColorMode() const { return colorMode_; }
    bool IsLargeText() const { return largeText_; }

    const ThemeTokens& Tokens() const { return tokens_; }
    const lv_font_t* FontFor(FontRole role) const;

    lv_style_t* ScreenRoot() { return &screenRoot_; }
    lv_style_t* Bar() { return &bar_; }
    lv_style_t* Card() { return &card_; }
    lv_style_t* CardFocused() { return &cardFocused_; }
    lv_style_t* CardPressed() { return &cardPressed_; }
    lv_style_t* LabelPrimary() { return &labelPrimary_; }
    lv_style_t* LabelMuted() { return &labelMuted_; }
    lv_style_t* AccentText() { return &accentText_; }
    lv_style_t* Divider() { return &divider_; }
    lv_style_t* ProgressTrack() { return &progressTrack_; }
    lv_style_t* ProgressFill() { return &progressFill_; }
    lv_style_t* Pill() { return &pill_; }

    // Applies the dark card surface and single crisp accent ring (clears LVGL's
    // default LV_STATE_FOCUS_KEY outer outline so no double border renders).
    void ApplyFocusableCard(lv_obj_t* obj);

private:
    void InitStyles();
    void ResetStyles();
    void UpdateStyleProperties();
    void UpdateSurfaceStyles();
    void UpdateFocusStyles();
    void UpdateTextAndControlStyles();

    ThemeTokens tokens_;
    core::ColorMode colorMode_ = core::ColorMode::Dark;
    bool largeText_ = false;
    bool stylesInitialized_ = false;

    lv_style_t screenRoot_{};
    lv_style_t bar_{};
    lv_style_t card_{};
    lv_style_t cardFocused_{};
    lv_style_t cardPressed_{};
    lv_style_t labelPrimary_{};
    lv_style_t labelMuted_{};
    lv_style_t accentText_{};
    lv_style_t divider_{};
    lv_style_t progressTrack_{};
    lv_style_t progressFill_{};
    lv_style_t pill_{};
};

}  // namespace player::presentation
