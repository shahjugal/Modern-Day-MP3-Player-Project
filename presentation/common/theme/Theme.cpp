#include "common/theme/Theme.hpp"

namespace player::presentation {

namespace {

const lv_font_t* ResolveMontserratFont(uint8_t sizePx) {
    switch (sizePx) {
        case 12:
            return &lv_font_montserrat_12;
        case 14:
            return &lv_font_montserrat_14;
        case 16:
            return &lv_font_montserrat_16;
        case 18:
            return &lv_font_montserrat_18;
        case 20:
            return &lv_font_montserrat_20;
        case 22:
            return &lv_font_montserrat_22;
        case 24:
            return &lv_font_montserrat_24;
        case 28:
            return &lv_font_montserrat_28;
        case 32:
            return &lv_font_montserrat_32;
        default:
            return &lv_font_montserrat_14;
    }
}

void ClearOutline(lv_style_t* style) {
    lv_style_set_outline_width(style, 0);
    lv_style_set_outline_pad(style, 0);
    lv_style_set_outline_opa(style, LV_OPA_TRANSP);
}

}  // namespace

Theme::Theme(core::LayoutClass layout, AccentColor accent)
    : tokens_(ThemeTokens::ForLayout(layout, accent)) {
    InitStyles();
    UpdateStyleProperties();
}

Theme::~Theme() {
    ResetStyles();
}

void Theme::ApplyLayout(core::LayoutClass layout) {
    if (tokens_.layoutClass == layout) {
        return;
    }
    tokens_ = ThemeTokens::ForLayout(layout, tokens_.colors.accent.id, colorMode_);
    UpdateStyleProperties();
    lv_obj_report_style_change(nullptr);
}

void Theme::SetAccent(AccentColor accent) {
    if (tokens_.colors.accent.id == accent) {
        return;
    }
    tokens_ = ThemeTokens::ForLayout(tokens_.layoutClass, accent, colorMode_);
    UpdateStyleProperties();
    lv_obj_report_style_change(nullptr);
}

void Theme::SetColorMode(core::ColorMode mode) {
    if (colorMode_ == mode) {
        return;
    }
    colorMode_ = mode;
    tokens_ = ThemeTokens::ForLayout(tokens_.layoutClass, tokens_.colors.accent.id, colorMode_);
    UpdateStyleProperties();
    lv_obj_report_style_change(nullptr);
}

void Theme::SetLargeText(bool enabled) {
    if (largeText_ == enabled) {
        return;
    }
    largeText_ = enabled;
    lv_obj_report_style_change(nullptr);
}

const lv_font_t* Theme::FontFor(FontRole role) const {
    uint8_t sz = ThemeTokens::FontSizeForRole(tokens_.fonts, role);
    if (largeText_ && role != FontRole::Icon && sz < 22U) {
        sz = static_cast<uint8_t>(sz + 2U);
    }
    return ResolveMontserratFont(sz);
}

void Theme::ApplyFocusableCard(lv_obj_t* obj) {
    if (obj == nullptr) {
        return;
    }
    lv_obj_add_style(obj, &card_, LV_PART_MAIN);
    lv_obj_add_style(obj, &cardFocused_, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_add_style(obj, &cardFocused_, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_add_style(obj, &cardPressed_, LV_PART_MAIN | LV_STATE_PRESSED);
}

void Theme::InitStyles() {
    if (stylesInitialized_) {
        return;
    }
    lv_style_init(&screenRoot_);
    lv_style_init(&bar_);
    lv_style_init(&card_);
    lv_style_init(&cardFocused_);
    lv_style_init(&cardPressed_);
    lv_style_init(&labelPrimary_);
    lv_style_init(&labelMuted_);
    lv_style_init(&accentText_);
    lv_style_init(&divider_);
    lv_style_init(&progressTrack_);
    lv_style_init(&progressFill_);
    lv_style_init(&pill_);
    stylesInitialized_ = true;
}

void Theme::ResetStyles() {
    if (!stylesInitialized_ || !lv_is_initialized()) {
        return;
    }
    lv_style_reset(&screenRoot_);
    lv_style_reset(&bar_);
    lv_style_reset(&card_);
    lv_style_reset(&cardFocused_);
    lv_style_reset(&cardPressed_);
    lv_style_reset(&labelPrimary_);
    lv_style_reset(&labelMuted_);
    lv_style_reset(&accentText_);
    lv_style_reset(&divider_);
    lv_style_reset(&progressTrack_);
    lv_style_reset(&progressFill_);
    lv_style_reset(&pill_);
    stylesInitialized_ = false;
}

void Theme::UpdateStyleProperties() {
    UpdateSurfaceStyles();
    UpdateFocusStyles();
    UpdateTextAndControlStyles();
}

void Theme::UpdateSurfaceStyles() {
    const ColorPalette& c = tokens_.colors;
    const SpacingMetrics& s = tokens_.spacing;

    lv_style_set_bg_color(&screenRoot_, lv_color_hex(c.background));
    lv_style_set_bg_opa(&screenRoot_, LV_OPA_COVER);
    lv_style_set_border_width(&screenRoot_, 0);
    lv_style_set_radius(&screenRoot_, 0);
    lv_style_set_pad_all(&screenRoot_, 0);

    lv_style_set_bg_color(&bar_, lv_color_hex(c.barSurface));
    lv_style_set_bg_opa(&bar_, c.surfaceOverlayAlpha);
    lv_style_set_border_color(&bar_, lv_color_hex(c.borderSubtle));
    lv_style_set_border_opa(&bar_, c.borderAlpha);
    lv_style_set_border_width(&bar_, s.borderWidth);
    lv_style_set_radius(&bar_, 0);

    lv_style_set_bg_color(&card_, lv_color_hex(c.cardSurface));
    lv_style_set_bg_opa(&card_, LV_OPA_COVER);
    lv_style_set_border_color(&card_, lv_color_hex(c.borderSubtle));
    lv_style_set_border_opa(&card_, c.borderAlpha);
    lv_style_set_border_width(&card_, s.borderWidth);
    lv_style_set_radius(&card_, s.radiusCard);
    lv_style_set_shadow_width(&card_, 0);
    ClearOutline(&card_);
}

void Theme::UpdateFocusStyles() {
    const ColorPalette& c = tokens_.colors;
    const SpacingMetrics& s = tokens_.spacing;

    lv_style_set_bg_color(&cardFocused_, lv_color_hex(c.accent.focusSurface));
    lv_style_set_bg_opa(&cardFocused_, LV_OPA_COVER);
    lv_style_set_border_color(&cardFocused_, lv_color_hex(c.accent.primary));
    lv_style_set_border_opa(&cardFocused_, LV_OPA_COVER);
    lv_style_set_border_width(&cardFocused_, s.focusBorderWidth);
    lv_style_set_shadow_width(&cardFocused_, 0);
    ClearOutline(&cardFocused_);

    lv_style_set_bg_color(&cardPressed_, lv_color_hex(c.accent.pressedSurface));
    lv_style_set_bg_opa(&cardPressed_, LV_OPA_COVER);
    lv_style_set_border_color(&cardPressed_, lv_color_hex(c.accent.primary));
    lv_style_set_border_opa(&cardPressed_, LV_OPA_COVER);
    lv_style_set_border_width(&cardPressed_, s.focusBorderWidth);
    lv_style_set_shadow_width(&cardPressed_, 0);
    ClearOutline(&cardPressed_);
}

void Theme::UpdateTextAndControlStyles() {
    const ColorPalette& c = tokens_.colors;
    const SpacingMetrics& s = tokens_.spacing;

    lv_style_set_text_color(&labelPrimary_, lv_color_hex(c.textPrimary));
    lv_style_set_text_color(&labelMuted_, lv_color_hex(c.textMuted));
    lv_style_set_text_color(&accentText_, lv_color_hex(c.accent.primary));

    lv_style_set_bg_color(&divider_, lv_color_hex(c.divider));
    lv_style_set_bg_opa(&divider_, c.dividerAlpha);
    lv_style_set_border_width(&divider_, 0);
    lv_style_set_radius(&divider_, 0);
    lv_style_set_height(&divider_, 1);

    lv_style_set_bg_color(&progressTrack_, lv_color_hex(c.trackBg));
    lv_style_set_bg_opa(&progressTrack_, LV_OPA_COVER);
    lv_style_set_radius(&progressTrack_, LV_RADIUS_CIRCLE);
    lv_style_set_height(&progressTrack_, s.progressHeight);

    lv_style_set_bg_color(&progressFill_, lv_color_hex(c.accent.primary));
    lv_style_set_bg_opa(&progressFill_, LV_OPA_COVER);
    lv_style_set_radius(&progressFill_, LV_RADIUS_CIRCLE);

    lv_style_set_bg_color(&pill_, lv_color_hex(c.cardElevated));
    lv_style_set_bg_opa(&pill_, LV_OPA_COVER);
    lv_style_set_border_color(&pill_, lv_color_hex(c.borderSubtle));
    lv_style_set_border_opa(&pill_, c.borderAlpha);
    lv_style_set_border_width(&pill_, s.borderWidth);
    lv_style_set_radius(&pill_, s.radiusPill);
    lv_style_set_pad_hor(&pill_, 10);
    lv_style_set_pad_ver(&pill_, 4);
    lv_style_set_text_color(&pill_, lv_color_hex(c.textPrimary));
}

}  // namespace player::presentation
