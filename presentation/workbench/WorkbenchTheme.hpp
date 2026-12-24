#pragma once

#include <lvgl.h>

#include <cstdint>

#include "common/theme/ThemeTokens.hpp"
#include "core/DisplayProfile.hpp"

namespace player::presentation {

// Exact OLED design tokens & styles matching modern_ipod_player_ui_mockup_workbench.html.
// Kept isolated from Classic Theme so Classic golden tests never drift.
struct WorkbenchColors {
    static constexpr uint32_t kBg = 0x0E0E12U;
    static constexpr uint32_t kStatusBg = 0x09090DU;
    static constexpr uint32_t kSurface = 0x16161CU;
    static constexpr uint32_t kSurfaceAlt = 0x1F2029U;
    static constexpr uint32_t kText = 0xF4F7FCU;
    static constexpr uint32_t kMuted = 0x8C96A8U;
    static constexpr uint32_t kSuccess = 0x22C55EU;
    static constexpr uint32_t kWarning = 0xFBBF24U;
    static constexpr uint32_t kDanger = 0xEF4444U;
    static constexpr uint32_t kBorderHex = 0xFFFFFFU;
    static constexpr uint8_t kBorderOpa = 23U;  // ~9% crisp hairline
};

class WorkbenchTheme {
public:
    WorkbenchTheme(core::LayoutClass layout, AccentColor accent);
    ~WorkbenchTheme();

    WorkbenchTheme(const WorkbenchTheme&) = delete;
    WorkbenchTheme& operator=(const WorkbenchTheme&) = delete;

    void ApplyLayout(core::LayoutClass layout);
    void SetAccent(AccentColor accent);
    void SetSurfaceStyle(core::SurfaceStyle style);
    void SetColorMode(core::ColorMode mode);
    void SetStatusBarStyle(core::StatusBarStyle style) { statusBarStyle_ = style; }
    void SetLargeText(bool enabled);

    AccentColor Accent() const { return accent_; }
    core::SurfaceStyle GetSurfaceStyle() const { return surfaceStyle_; }
    core::ColorMode GetColorMode() const { return colorMode_; }
    core::StatusBarStyle GetStatusBarStyle() const { return statusBarStyle_; }
    bool IsLightMode() const { return colorMode_ == core::ColorMode::Light; }
    bool IsLargeText() const { return largeText_; }
    const lv_font_t* ScaleFont(const lv_font_t* base) const;
    static uint32_t HighContrastOnColor(uint32_t bgHex);
    uint32_t SurfaceHex() const;
    uint32_t ContentCardHex() const;
    uint32_t TrackHex() const;
    uint32_t DangerBtnBgHex() const;
    uint32_t TextHex() const;
    uint32_t MutedHex() const;
    uint32_t BorderHex() const;
    uint8_t BorderOpa() const;
    uint32_t AccentSoftHex() const;
    uint32_t AccentHex() const { return ThemeTokens::ResolveAccent(accent_).primary; }
    uint32_t AccentTextHex() const;
    uint32_t SuccessTextHex() const;
    uint32_t WarningTextHex() const;
    uint32_t DangerTextHex() const;
    uint32_t OnAccentTextHex() const;
    core::LayoutClass Layout() const { return layout_; }

    const lv_style_t* ScreenRoot() const;
    const lv_style_t* StatusBarStyle() const;
    const lv_style_t* Card() const;
    const lv_style_t* CardSm() const;
    const lv_style_t* Row() const;
    // Opaque content-layer styles per iOS 26 guidelines (Settings rows, forms, list views).
    const lv_style_t* ContentCard() const;
    const lv_style_t* ContentRow() const;
    const lv_style_t* FocusState() const;
    const lv_style_t* PrimaryBtn() const;
    const lv_style_t* AccentTintRow() const;
    const lv_style_t* SuccessBtn() const;
    const lv_style_t* LabelPrimary() const;
    const lv_style_t* LabelMuted() const;
    const lv_style_t* LabelAccent() const;
    const lv_style_t* ProgressTrack() const;
    const lv_style_t* ProgressFill() const;
    const lv_style_t* BadgeGif() const;
    const lv_style_t* BadgeArt() const;
    const lv_style_t* BadgeNone() const;

    // Clears LVGL's default delayed button transitions so focus/state updates snap instantly.
    void ApplyZeroTransition(lv_obj_t* obj) const;
    // Keeps a button's custom fill while applying an inset focus ring for FOCUSED and FOCUS_KEY.
    void ApplyInsetFocusRing(lv_obj_t* obj, uint32_t ringHex) const;
    // Applies crisp single focus ring + soft tinted accent fill (zero double-border outline).
    void ApplyFocusable(lv_obj_t* obj) const;
    // Keeps solid accent fill on primary buttons while adding a crisp white focus ring.
    void ApplyPrimaryFocusable(lv_obj_t* obj) const;
    void ApplyRowButton(lv_obj_t* obj, bool compact = false) const;
    void ApplyContentRowButton(lv_obj_t* obj, bool compact = false) const;

    // Shared mockup art helpers (vinyl fallback disc + compact bottom-right cover badge).
    lv_obj_t* CreateVinylPlaceholder(lv_obj_t* artBox, uint16_t sizePx,
                                     bool forceDark = false) const;
    void CreateCoverCornerBadge(lv_obj_t* artBox, lv_obj_t*& outBadge,
                                lv_obj_t*& outLabel) const;
    void UpdateCoverCornerBadge(lv_obj_t* badge, lv_obj_t* label, const char* text) const;

private:
    struct Impl;
    void RefreshStyles();

    core::LayoutClass layout_;
    AccentColor accent_;
    core::SurfaceStyle surfaceStyle_ = core::SurfaceStyle::Solid;
    core::ColorMode colorMode_ = core::ColorMode::Dark;
    core::StatusBarStyle statusBarStyle_ = core::StatusBarStyle::Solid;
    bool largeText_ = false;
    Impl* impl_ = nullptr;
};

}  // namespace player::presentation
