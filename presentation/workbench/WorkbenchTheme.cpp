#include "workbench/WorkbenchTheme.hpp"

#include <lvgl.h>

#include <algorithm>

namespace player::presentation {

struct WorkbenchTheme::Impl {
    lv_style_t screenRoot{};
    lv_style_t statusBar{};
    lv_style_t card{};
    lv_style_t cardSm{};
    lv_style_t row{};
    lv_style_t contentCard{};
    lv_style_t contentRow{};
    lv_style_t focused{};
    lv_style_t primaryBtn{};
    lv_style_t accentTintRow{};
    lv_style_t successBtn{};
    lv_style_t labelPrimary{};
    lv_style_t labelMuted{};
    lv_style_t labelAccent{};
    lv_style_t progressTrack{};
    lv_style_t progressFill{};
    lv_style_t badgeGif{};
    lv_style_t badgeArt{};
    lv_style_t badgeNone{};
    lv_style_transition_dsc_t zeroTransition{};

    Impl() {
        static const lv_style_prop_t kInstantProps[] = {
            LV_STYLE_BG_COLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_OUTLINE_WIDTH,
            LV_STYLE_OUTLINE_COLOR, LV_STYLE_TEXT_COLOR, LV_STYLE_PROP_INV,
        };
        lv_style_transition_dsc_init(&zeroTransition, kInstantProps, lv_anim_path_linear, 0, 0,
                                     nullptr);
        lv_style_init(&screenRoot);
        lv_style_init(&statusBar);
        lv_style_init(&card);
        lv_style_init(&cardSm);
        lv_style_init(&row);
        lv_style_init(&contentCard);
        lv_style_init(&contentRow);
        lv_style_init(&focused);
        lv_style_init(&primaryBtn);
        lv_style_init(&accentTintRow);
        lv_style_init(&successBtn);
        lv_style_init(&labelPrimary);
        lv_style_init(&labelMuted);
        lv_style_init(&labelAccent);
        lv_style_init(&progressTrack);
        lv_style_init(&progressFill);
        lv_style_init(&badgeGif);
        lv_style_init(&badgeArt);
        lv_style_init(&badgeNone);
    }

    ~Impl() {
        if (!lv_is_initialized()) {
            return;
        }
        lv_style_reset(&screenRoot);
        lv_style_reset(&statusBar);
        lv_style_reset(&card);
        lv_style_reset(&cardSm);
        lv_style_reset(&row);
        lv_style_reset(&contentCard);
        lv_style_reset(&contentRow);
        lv_style_reset(&focused);
        lv_style_reset(&primaryBtn);
        lv_style_reset(&accentTintRow);
        lv_style_reset(&successBtn);
        lv_style_reset(&labelPrimary);
        lv_style_reset(&labelMuted);
        lv_style_reset(&labelAccent);
        lv_style_reset(&progressTrack);
        lv_style_reset(&progressFill);
        lv_style_reset(&badgeGif);
        lv_style_reset(&badgeArt);
        lv_style_reset(&badgeNone);
    }
};

WorkbenchTheme::WorkbenchTheme(core::LayoutClass layout, AccentColor accent)
    : layout_(layout), accent_(accent), impl_(new Impl()) {
    RefreshStyles();
}

WorkbenchTheme::~WorkbenchTheme() {
    delete impl_;
    impl_ = nullptr;
}

void WorkbenchTheme::ApplyLayout(core::LayoutClass layout) {
    if (layout_ == layout) {
        return;
    }
    layout_ = layout;
    RefreshStyles();
}

void WorkbenchTheme::SetAccent(AccentColor accent) {
    if (accent_ == accent) {
        return;
    }
    accent_ = accent;
    RefreshStyles();
}

void WorkbenchTheme::SetSurfaceStyle(core::SurfaceStyle style) {
    if (surfaceStyle_ == style) {
        return;
    }
    surfaceStyle_ = style;
    RefreshStyles();
}

void WorkbenchTheme::SetColorMode(core::ColorMode mode) {
    if (colorMode_ == mode) {
        return;
    }
    colorMode_ = mode;
    RefreshStyles();
}

void WorkbenchTheme::SetLargeText(bool enabled) {
    if (largeText_ == enabled) {
        return;
    }
    largeText_ = enabled;
    RefreshStyles();
}

const lv_font_t* WorkbenchTheme::ScaleFont(const lv_font_t* base) const {
    if (!largeText_ || base == nullptr) {
        return base;
    }
    if (base == &lv_font_montserrat_10) return &lv_font_montserrat_12;
    if (base == &lv_font_montserrat_12) return &lv_font_montserrat_14;
    if (base == &lv_font_montserrat_14) return &lv_font_montserrat_16;
    if (base == &lv_font_montserrat_16) return &lv_font_montserrat_18;
    if (base == &lv_font_montserrat_18) return &lv_font_montserrat_20;
    if (base == &lv_font_montserrat_20) return &lv_font_montserrat_22;
    return base;
}

uint32_t WorkbenchTheme::AccentTextHex() const {
    if (!IsLightMode()) {
        return AccentHex();
    }
    switch (accent_) {
        case AccentColor::Orange:
            return 0x9A3412U;
        case AccentColor::Cyan:
            return 0x0E7490U;
        case AccentColor::Mint:
            return 0x047857U;
        case AccentColor::Rose:
            return 0xBE123CU;
        case AccentColor::Violet:
            return 0x6D28D9U;
    }
    return 0x9A3412U;
}

uint32_t WorkbenchTheme::SuccessTextHex() const {
    return IsLightMode() ? 0x15803DU : WorkbenchColors::kSuccess;
}

uint32_t WorkbenchTheme::WarningTextHex() const {
    return IsLightMode() ? 0x92400EU : WorkbenchColors::kWarning;
}

uint32_t WorkbenchTheme::DangerTextHex() const {
    return IsLightMode() ? 0xB91C1CU : WorkbenchColors::kDanger;
}

uint32_t WorkbenchTheme::HighContrastOnColor(uint32_t bgHex) {
    const uint32_t r = (bgHex >> 16U) & 0xFFU;
    const uint32_t g = (bgHex >> 8U) & 0xFFU;
    const uint32_t b = bgHex & 0xFFU;
    const uint32_t luma = (299U * r + 587U * g + 114U * b) / 1000U;
    // Threshold 128 picks dark ink on all 5 Workbench accents (luma 143-161) and bright
    // green/warning fills, giving 5.1:1-11.5:1 contrast instead of 1.8:1-2.8:1.
    return (luma >= 128U) ? 0x0B0F19U : 0xFFFFFFU;
}

uint32_t WorkbenchTheme::OnAccentTextHex() const {
    return HighContrastOnColor(AccentHex());
}

uint32_t WorkbenchTheme::SurfaceHex() const {
    return IsLightMode() ? 0xFFFFFFU : WorkbenchColors::kSurface;
}

uint32_t WorkbenchTheme::ContentCardHex() const {
    return IsLightMode() ? 0xFFFFFFU : 0x141822U;
}

uint32_t WorkbenchTheme::TrackHex() const {
    return IsLightMode() ? 0x94A3B8U : 0x64748BU;
}

uint32_t WorkbenchTheme::DangerBtnBgHex() const {
    return 0xDC2626U;
}

uint32_t WorkbenchTheme::TextHex() const {
    return IsLightMode() ? 0x0F172AU : WorkbenchColors::kText;
}

uint32_t WorkbenchTheme::MutedHex() const {
    return IsLightMode() ? 0x52607AU : WorkbenchColors::kMuted;
}

uint32_t WorkbenchTheme::BorderHex() const {
    return IsLightMode() ? 0x0F172AU : WorkbenchColors::kBorderHex;
}

uint8_t WorkbenchTheme::BorderOpa() const {
    return IsLightMode() ? 38U : WorkbenchColors::kBorderOpa;
}

uint32_t WorkbenchTheme::AccentSoftHex() const {
    if (!IsLightMode()) {
        return ThemeTokens::ResolveAccent(accent_).focusSurface;
    }
    // Soft pastel blend over white for readable light-mode selection state.
    const uint32_t p = ThemeTokens::ResolveAccent(accent_).primary;
    const uint32_t r = (((p >> 16U) & 0xFFU) * 20U + 255U * 80U) / 100U;
    const uint32_t g = (((p >> 8U) & 0xFFU) * 20U + 255U * 80U) / 100U;
    const uint32_t b = ((p & 0xFFU) * 20U + 255U * 80U) / 100U;
    return (r << 16U) | (g << 8U) | b;
}

void WorkbenchTheme::RefreshStyles() {
    const AccentPalette acc = ThemeTokens::ResolveAccent(accent_);
    const bool light = IsLightMode();
    const bool glass = (surfaceStyle_ == core::SurfaceStyle::Glass);
    const bool gaussian = (surfaceStyle_ == core::SurfaceStyle::Gaussian);
    const bool anyGlass = glass || gaussian;

    const uint32_t bgHex = light ? 0xEEF2F9U : 0x090C14U;
    const uint32_t statusHex = light ? 0xE2E8F4U : 0x070A11U;
    const uint32_t textHex = TextHex();
    const uint32_t mutedHex = MutedHex();
    const uint32_t borderHex = light ? 0x0F172AU : 0xFFFFFFU;
    const uint32_t solidSurf = SurfaceHex();

    lv_style_set_bg_color(&impl_->screenRoot, lv_color_hex(bgHex));
    lv_style_set_bg_opa(&impl_->screenRoot, LV_OPA_COVER);
    lv_style_set_border_width(&impl_->screenRoot, 0);
    lv_style_set_radius(&impl_->screenRoot, 0);
    lv_style_set_pad_all(&impl_->screenRoot, 0);

    lv_style_set_bg_color(&impl_->statusBar, lv_color_hex(statusHex));
    lv_style_set_bg_opa(&impl_->statusBar, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->statusBar, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->statusBar, static_cast<lv_opa_t>(BorderOpa()));
    lv_style_set_border_width(&impl_->statusBar, 1);
    lv_style_set_border_side(&impl_->statusBar, LV_BORDER_SIDE_BOTTOM);
    lv_style_set_radius(&impl_->statusBar, 0);

    const uint32_t surfHex = anyGlass ? (light ? 0xFFFFFFU : 0x1D2539U) : solidSurf;
    const uint32_t surfGradHex = anyGlass ? (light ? 0xE8EFFAU : 0x101626U) : solidSurf;
    const lv_grad_dir_t surfGradDir = anyGlass ? LV_GRAD_DIR_VER : LV_GRAD_DIR_NONE;
    const lv_opa_t surfOpa = gaussian ? static_cast<lv_opa_t>(light ? 210U : 56U)
                             : glass  ? static_cast<lv_opa_t>(light ? 232U : 156U)
                                      : LV_OPA_COVER;
    const lv_opa_t borderOpa =
        static_cast<lv_opa_t>(anyGlass ? (light ? 92U : 88U) : BorderOpa());

    lv_style_set_bg_color(&impl_->card, lv_color_hex(surfHex));
    lv_style_set_bg_grad_color(&impl_->card, lv_color_hex(surfGradHex));
    lv_style_set_bg_grad_dir(&impl_->card, surfGradDir);
    lv_style_set_bg_opa(&impl_->card, surfOpa);
    lv_style_set_border_color(&impl_->card, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->card, borderOpa);
    lv_style_set_border_width(&impl_->card, 1);
    lv_style_set_radius(&impl_->card, anyGlass ? 16 : 12);

    lv_style_set_bg_color(&impl_->cardSm, lv_color_hex(surfHex));
    lv_style_set_bg_grad_color(&impl_->cardSm, lv_color_hex(surfGradHex));
    lv_style_set_bg_grad_dir(&impl_->cardSm, surfGradDir);
    lv_style_set_bg_opa(&impl_->cardSm, surfOpa);
    lv_style_set_border_color(&impl_->cardSm, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->cardSm, borderOpa);
    lv_style_set_border_width(&impl_->cardSm, 1);
    lv_style_set_radius(&impl_->cardSm, anyGlass ? 12 : 9);

    lv_style_set_bg_color(&impl_->row, lv_color_hex(surfHex));
    lv_style_set_bg_grad_color(&impl_->row, lv_color_hex(surfGradHex));
    lv_style_set_bg_grad_dir(&impl_->row, surfGradDir);
    lv_style_set_bg_opa(&impl_->row, surfOpa);
    lv_style_set_border_color(&impl_->row, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->row, borderOpa);
    lv_style_set_border_width(&impl_->row, 1);
    lv_style_set_radius(&impl_->row, anyGlass ? 12 : 10);
    lv_style_set_shadow_width(&impl_->row, 0);

    // Opaque matte content-layer styles (iOS 26: Settings rows, forms, and lists never use glass).
    const uint32_t contentHex = light ? 0xFFFFFFU : 0x141822U;
    const lv_opa_t contentBorderOpa = static_cast<lv_opa_t>(light ? 34U : 24U);
    lv_style_set_bg_color(&impl_->contentCard, lv_color_hex(contentHex));
    lv_style_set_bg_grad_dir(&impl_->contentCard, LV_GRAD_DIR_NONE);
    lv_style_set_bg_opa(&impl_->contentCard, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->contentCard, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->contentCard, contentBorderOpa);
    lv_style_set_border_width(&impl_->contentCard, 1);
    lv_style_set_radius(&impl_->contentCard, 12);
    lv_style_set_shadow_width(&impl_->contentCard, 0);

    lv_style_set_bg_color(&impl_->contentRow, lv_color_hex(contentHex));
    lv_style_set_bg_grad_dir(&impl_->contentRow, LV_GRAD_DIR_NONE);
    lv_style_set_bg_opa(&impl_->contentRow, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->contentRow, lv_color_hex(borderHex));
    lv_style_set_border_opa(&impl_->contentRow, contentBorderOpa);
    lv_style_set_border_width(&impl_->contentRow, 1);
    lv_style_set_radius(&impl_->contentRow, 10);
    lv_style_set_shadow_width(&impl_->contentRow, 0);

    // Zero-twitch focus ring: constant border_width + inset outline using contrast-safe accent.
    const uint32_t focusRingHex = light ? AccentTextHex() : acc.primary;
    lv_style_set_bg_color(&impl_->focused, lv_color_hex(AccentSoftHex()));
    lv_style_set_bg_grad_dir(&impl_->focused, LV_GRAD_DIR_NONE);
    lv_style_set_bg_opa(&impl_->focused, anyGlass ? static_cast<lv_opa_t>(light ? 228U : 198U)
                                                  : LV_OPA_COVER);
    lv_style_set_border_color(&impl_->focused, lv_color_hex(focusRingHex));
    lv_style_set_border_opa(&impl_->focused, LV_OPA_COVER);
    lv_style_set_border_width(&impl_->focused, 1);
    lv_style_set_outline_width(&impl_->focused, 2);
    lv_style_set_outline_pad(&impl_->focused, -2);
    lv_style_set_outline_color(&impl_->focused, lv_color_hex(focusRingHex));
    lv_style_set_outline_opa(&impl_->focused, LV_OPA_COVER);
    lv_style_set_shadow_width(&impl_->focused, 0);
    lv_style_set_transition(&impl_->focused, &impl_->zeroTransition);
    lv_style_set_transition(&impl_->row, &impl_->zeroTransition);
    lv_style_set_transition(&impl_->card, &impl_->zeroTransition);
    lv_style_set_transition(&impl_->cardSm, &impl_->zeroTransition);
    lv_style_set_transition(&impl_->primaryBtn, &impl_->zeroTransition);

    lv_style_set_bg_color(&impl_->primaryBtn, lv_color_hex(acc.primary));
    lv_style_set_bg_opa(&impl_->primaryBtn, LV_OPA_COVER);
    lv_style_set_border_width(&impl_->primaryBtn, 0);
    lv_style_set_outline_width(&impl_->primaryBtn, 0);
    lv_style_set_outline_pad(&impl_->primaryBtn, 0);
    lv_style_set_radius(&impl_->primaryBtn, 8);
    lv_style_set_text_color(&impl_->primaryBtn, lv_color_hex(OnAccentTextHex()));
    lv_style_set_shadow_width(&impl_->primaryBtn, 0);

    lv_style_set_bg_color(&impl_->accentTintRow, lv_color_hex(AccentSoftHex()));
    lv_style_set_bg_opa(&impl_->accentTintRow, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->accentTintRow, lv_color_hex(acc.primary));
    lv_style_set_border_opa(&impl_->accentTintRow, LV_OPA_COVER);
    lv_style_set_border_width(&impl_->accentTintRow, 1);
    lv_style_set_radius(&impl_->accentTintRow, 7);
    lv_style_set_shadow_width(&impl_->accentTintRow, 0);

    lv_style_set_bg_color(&impl_->successBtn, lv_color_hex(light ? 0xE6F9EEU : 0x0E2819U));
    lv_style_set_bg_opa(&impl_->successBtn, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->successBtn, lv_color_hex(WorkbenchColors::kSuccess));
    lv_style_set_border_opa(&impl_->successBtn, LV_OPA_COVER);
    lv_style_set_border_width(&impl_->successBtn, 1);
    lv_style_set_radius(&impl_->successBtn, 7);
    lv_style_set_text_color(&impl_->successBtn, lv_color_hex(SuccessTextHex()));
    lv_style_set_shadow_width(&impl_->successBtn, 0);

    lv_style_set_text_color(&impl_->labelPrimary, lv_color_hex(textHex));
    lv_style_set_text_color(&impl_->labelMuted, lv_color_hex(mutedHex));
    lv_style_set_text_color(&impl_->labelAccent, lv_color_hex(AccentTextHex()));

    lv_style_set_bg_color(&impl_->progressTrack, lv_color_hex(light ? 0x0F172AU : 0xFFFFFFU));
    lv_style_set_bg_opa(&impl_->progressTrack, static_cast<lv_opa_t>(light ? 44 : 44));
    lv_style_set_radius(&impl_->progressTrack, LV_RADIUS_CIRCLE);
    lv_style_set_border_width(&impl_->progressTrack, 0);

    lv_style_set_bg_color(&impl_->progressFill, lv_color_hex(light ? AccentTextHex() : acc.primary));
    lv_style_set_bg_opa(&impl_->progressFill, LV_OPA_COVER);
    lv_style_set_radius(&impl_->progressFill, LV_RADIUS_CIRCLE);

    lv_style_set_bg_color(&impl_->badgeGif, lv_color_hex(light ? 0xFFF1E8U : 0x3D1F12U));
    lv_style_set_bg_opa(&impl_->badgeGif, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->badgeGif, lv_color_hex(light ? 0xEA580CU : 0xFF6B2BU));
    lv_style_set_border_opa(&impl_->badgeGif, LV_OPA_60);
    lv_style_set_border_width(&impl_->badgeGif, 1);
    lv_style_set_radius(&impl_->badgeGif, 4);
    lv_style_set_pad_hor(&impl_->badgeGif, 4);
    lv_style_set_pad_ver(&impl_->badgeGif, 1);
    lv_style_set_text_color(&impl_->badgeGif, lv_color_hex(light ? 0x9A3412U : 0xFDBA74U));

    lv_style_set_bg_color(&impl_->badgeArt, lv_color_hex(light ? 0xE0F2FEU : 0x102838U));
    lv_style_set_bg_opa(&impl_->badgeArt, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->badgeArt, lv_color_hex(light ? 0x0284C7U : 0x38BDF8U));
    lv_style_set_border_opa(&impl_->badgeArt, LV_OPA_60);
    lv_style_set_border_width(&impl_->badgeArt, 1);
    lv_style_set_radius(&impl_->badgeArt, 4);
    lv_style_set_pad_hor(&impl_->badgeArt, 4);
    lv_style_set_pad_ver(&impl_->badgeArt, 1);
    lv_style_set_text_color(&impl_->badgeArt, lv_color_hex(light ? 0x075985U : 0x7DD3FCU));

    lv_style_set_bg_color(&impl_->badgeNone, lv_color_hex(light ? 0xEEF2F7U : 0x1F242FU));
    lv_style_set_bg_opa(&impl_->badgeNone, LV_OPA_COVER);
    lv_style_set_border_color(&impl_->badgeNone, lv_color_hex(light ? 0x64748BU : 0x94A3B8U));
    lv_style_set_border_opa(&impl_->badgeNone, LV_OPA_40);
    lv_style_set_border_width(&impl_->badgeNone, 1);
    lv_style_set_radius(&impl_->badgeNone, 4);
    lv_style_set_pad_hor(&impl_->badgeNone, 4);
    lv_style_set_pad_ver(&impl_->badgeNone, 1);
    lv_style_set_text_color(&impl_->badgeNone, lv_color_hex(light ? 0x475569U : 0x94A3B8U));

    lv_obj_report_style_change(nullptr);
}

void WorkbenchTheme::ApplyZeroTransition(lv_obj_t* obj) const {
    if (obj == nullptr) {
        return;
    }
    lv_obj_set_style_transition(obj, &impl_->zeroTransition, LV_PART_MAIN);
}

void WorkbenchTheme::ApplyInsetFocusRing(lv_obj_t* obj, uint32_t ringHex) const {
    if (obj == nullptr) {
        return;
    }
    ApplyZeroTransition(obj);
    lv_obj_set_style_outline_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_color(obj, lv_color_hex(ringHex), LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(obj, -2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(obj, lv_color_hex(ringHex), LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(obj, -2, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

void WorkbenchTheme::ApplyFocusable(lv_obj_t* obj) const {
    if (obj == nullptr) {
        return;
    }
    ApplyZeroTransition(obj);
    lv_obj_set_style_outline_width(obj, 0, LV_PART_MAIN);
    lv_obj_add_style(obj, &impl_->focused, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_add_style(obj, &impl_->focused, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

void WorkbenchTheme::ApplyPrimaryFocusable(lv_obj_t* obj) const {
    if (obj == nullptr) {
        return;
    }
    lv_obj_add_style(obj, &impl_->primaryBtn, LV_PART_MAIN);
    // Dark ink ring contrasts strongly against all 5 bright Workbench accents (6.7:1-10.6:1).
    ApplyInsetFocusRing(obj, OnAccentTextHex());
}

void WorkbenchTheme::ApplyRowButton(lv_obj_t* obj, bool compact) const {
    if (obj == nullptr) {
        return;
    }
    lv_obj_add_style(obj, &impl_->row, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, compact ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(obj, compact ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(obj, compact ? 5 : 9, LV_PART_MAIN);
    ApplyFocusable(obj);
}

void WorkbenchTheme::ApplyContentRowButton(lv_obj_t* obj, bool compact) const {
    if (obj == nullptr) {
        return;
    }
    lv_obj_add_style(obj, &impl_->contentRow, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, compact ? 8 : 10, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(obj, compact ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(obj, compact ? 5 : 9, LV_PART_MAIN);
    ApplyFocusable(obj);
}

lv_obj_t* WorkbenchTheme::CreateVinylPlaceholder(lv_obj_t* artBox, uint16_t sizePx,
                                                 bool forceDark) const {
    const bool light = IsLightMode() && !forceDark;
    lv_obj_t* disc = lv_obj_create(artBox);
    lv_obj_set_size(disc, sizePx, sizePx);
    lv_obj_set_style_bg_color(disc, lv_color_hex(light ? 0xCBD5E1U : 0x0F121AU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(disc, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(disc, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(disc, false);
    lv_obj_set_clickable(disc, false);
    lv_obj_center(disc);

    auto makeRing = [disc](int32_t dim, uint32_t borderHex, lv_opa_t borderOpa, int32_t bw,
                           uint32_t bgHex, lv_opa_t bgOpa) {
        lv_obj_t* c = lv_obj_create(disc);
        lv_obj_set_size(c, dim, dim);
        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(c, lv_color_hex(bgHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(c, bgOpa, LV_PART_MAIN);
        lv_obj_set_style_border_color(c, lv_color_hex(borderHex), LV_PART_MAIN);
        lv_obj_set_style_border_opa(c, borderOpa, LV_PART_MAIN);
        lv_obj_set_style_border_width(c, bw, LV_PART_MAIN);
        lv_obj_set_style_pad_all(c, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(c, false);
        lv_obj_set_clickable(c, false);
        lv_obj_center(c);
    };

    const uint32_t ringHex = light ? 0x0F172AU : 0xFFFFFFU;
    const int32_t outer = std::max<int32_t>(18, (sizePx * 74) / 100);
    const int32_t mid = std::max<int32_t>(12, (sizePx * 44) / 100);
    const int32_t label = std::max<int32_t>(8, (sizePx * 22) / 100);
    const int32_t hole = std::max<int32_t>(3, (sizePx * 7) / 100);
    makeRing(outer, ringHex, light ? 60U : 56U, sizePx <= 40 ? 1 : 2, 0x000000U, LV_OPA_TRANSP);
    makeRing(mid, ringHex, light ? 40U : 36U, 1, 0x000000U, LV_OPA_TRANSP);
    makeRing(label, 0x000000U, LV_OPA_TRANSP, 0, AccentHex(), LV_OPA_COVER);
    makeRing(hole, 0x000000U, LV_OPA_TRANSP, 0, light ? 0xEEF2F9U : WorkbenchColors::kBg,
             LV_OPA_COVER);
    return disc;
}

void WorkbenchTheme::CreateCoverCornerBadge(lv_obj_t* artBox, lv_obj_t*& outBadge,
                                            lv_obj_t*& outLabel) const {
    outBadge = lv_obj_create(artBox);
    lv_obj_set_size(outBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(outBadge, lv_color_hex(0x000000U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(outBadge, 185U, LV_PART_MAIN);
    lv_obj_set_style_border_width(outBadge, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(outBadge, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(outBadge, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(outBadge, 1, LV_PART_MAIN);
    lv_obj_align(outBadge, LV_ALIGN_BOTTOM_RIGHT, -4, -4);
    lv_obj_set_scrollable(outBadge, false);
    lv_obj_set_clickable(outBadge, false);

    outLabel = lv_label_create(outBadge);
    lv_obj_set_style_text_color(outLabel, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_text_font(outLabel, &lv_font_montserrat_10, LV_PART_MAIN);
}

void WorkbenchTheme::UpdateCoverCornerBadge(lv_obj_t* badge, lv_obj_t* label,
                                            const char* text) const {
    if (badge == nullptr || label == nullptr) {
        return;
    }
    const bool show = (text != nullptr && text[0] != '\0');
    lv_obj_set_hidden(badge, !show);
    if (show) {
        lv_label_set_text(label, text);
    }
}

const lv_style_t* WorkbenchTheme::ScreenRoot() const { return &impl_->screenRoot; }
const lv_style_t* WorkbenchTheme::StatusBarStyle() const { return &impl_->statusBar; }
const lv_style_t* WorkbenchTheme::Card() const { return &impl_->card; }
const lv_style_t* WorkbenchTheme::CardSm() const { return &impl_->cardSm; }
const lv_style_t* WorkbenchTheme::Row() const { return &impl_->row; }
const lv_style_t* WorkbenchTheme::ContentCard() const { return &impl_->contentCard; }
const lv_style_t* WorkbenchTheme::ContentRow() const { return &impl_->contentRow; }
const lv_style_t* WorkbenchTheme::FocusState() const { return &impl_->focused; }
const lv_style_t* WorkbenchTheme::PrimaryBtn() const { return &impl_->primaryBtn; }
const lv_style_t* WorkbenchTheme::AccentTintRow() const { return &impl_->accentTintRow; }
const lv_style_t* WorkbenchTheme::SuccessBtn() const { return &impl_->successBtn; }
const lv_style_t* WorkbenchTheme::LabelPrimary() const { return &impl_->labelPrimary; }
const lv_style_t* WorkbenchTheme::LabelMuted() const { return &impl_->labelMuted; }
const lv_style_t* WorkbenchTheme::LabelAccent() const { return &impl_->labelAccent; }
const lv_style_t* WorkbenchTheme::ProgressTrack() const { return &impl_->progressTrack; }
const lv_style_t* WorkbenchTheme::ProgressFill() const { return &impl_->progressFill; }
const lv_style_t* WorkbenchTheme::BadgeGif() const { return &impl_->badgeGif; }
const lv_style_t* WorkbenchTheme::BadgeArt() const { return &impl_->badgeArt; }
const lv_style_t* WorkbenchTheme::BadgeNone() const { return &impl_->badgeNone; }

}  // namespace player::presentation
