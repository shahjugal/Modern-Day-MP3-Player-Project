#include "workbench/WorkbenchStatusBar.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"

namespace player::presentation {

struct WorkbenchStatusBar::GlassBlurStorage : public WorkbenchImageBuffer {};

namespace {

uint32_t ColorLuma(uint32_t hex) {
    const uint32_t r = (hex >> 16U) & 0xFFU;
    const uint32_t g = (hex >> 8U) & 0xFFU;
    const uint32_t b = hex & 0xFFU;
    return (299U * r + 587U * g + 114U * b) / 1000U;
}

uint32_t BlendHex(uint32_t baseHex, uint32_t tintHex, uint32_t tintPct) {
    const uint32_t inv = 100U - tintPct;
    const uint32_t r =
        (((baseHex >> 16U) & 0xFFU) * inv + ((tintHex >> 16U) & 0xFFU) * tintPct) / 100U;
    const uint32_t g =
        (((baseHex >> 8U) & 0xFFU) * inv + ((tintHex >> 8U) & 0xFFU) * tintPct) / 100U;
    const uint32_t b = ((baseHex & 0xFFU) * inv + (tintHex & 0xFFU) * tintPct) / 100U;
    return (r << 16U) | (g << 8U) | b;
}

uint32_t LightStatusEqHex(AccentColor accent) {
    switch (accent) {
        case AccentColor::Orange:
            return 0x9A3412U;
        case AccentColor::Cyan:
            return 0x155E75U;
        case AccentColor::Mint:
            return 0x065F46U;
        case AccentColor::Rose:
            return 0x9F1239U;
        case AccentColor::Violet:
            return 0x5B21B6U;
    }
    return 0x155E75U;
}

uint32_t SampleStripAverageLuma(const uint8_t* tightRgb565, int32_t w, int32_t h) {
    if (tightRgb565 == nullptr || w <= 0 || h <= 0) {
        return 0U;
    }
    uint64_t sum = 0U;
    uint64_t cnt = 0U;
    const int32_t stepX = std::max<int32_t>(1, w / 48);
    const int32_t stepY = std::max<int32_t>(1, h / 8);
    for (int32_t y = 0; y < h; y += stepY) {
        for (int32_t x = 0; x < w; x += stepX) {
            const std::size_t off = (static_cast<std::size_t>(y) * w + x) * 2U;
            const uint16_t px = static_cast<uint16_t>(tightRgb565[off]) |
                                (static_cast<uint16_t>(tightRgb565[off + 1U]) << 8U);
            const uint32_t r = ((px >> 11U) & 0x1FU) * 255U / 31U;
            const uint32_t g = ((px >> 5U) & 0x3FU) * 255U / 63U;
            const uint32_t b = (px & 0x1FU) * 255U / 31U;
            sum += (299U * r + 587U * g + 114U * b) / 1000U;
            ++cnt;
        }
    }
    return cnt > 0U ? static_cast<uint32_t>(sum / cnt) : 0U;
}

}  // namespace

WorkbenchStatusBar::WorkbenchStatusBar(lv_obj_t* parent, WorkbenchTheme& theme,
                                       const core::DisplayProfile& profile)
    : theme_(theme), glassBlurBuf_(std::make_unique<GlassBlurStorage>()) {
    root_ = lv_obj_create(parent);
    BuildWidgets();
    ApplyProfile(profile);
    SetTitle("Home");
    SetPlaying(false);
    SetSdMounted(true);
    SetHeadphonesConnected(false);
    SetVolumePercent(65);
    SetBatteryCharging(false);
    SetBatteryPercent(84);
    RefreshThemeColors();
}

WorkbenchStatusBar::~WorkbenchStatusBar() {
    ClearGlassBlur();
    if (eqTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(eqTimer_);
    }
    eqTimer_ = nullptr;
}

WorkbenchStatusBar::Palette WorkbenchStatusBar::ResolvePalette() const {
    Palette p{};
    const core::StatusBarStyle effectiveStyle =
        (style_ == core::StatusBarStyle::Transparent && !transparentEligible_)
            ? core::StatusBarStyle::Glass
            : style_;
    const bool useGlassBlur = (effectiveStyle == core::StatusBarStyle::Glass && hasGlassBlur_);
    const bool light = useGlassBlur ? !glassBackdropDark_ : (theme_.IsLightMode() && !darkStage_);
    const uint32_t accent = theme_.AccentHex();
    const uint32_t accentTxt = light ? theme_.AccentTextHex() : accent;
    const uint32_t lightEq = LightStatusEqHex(theme_.Accent());

    auto fillDarkInks = [&p](uint32_t eqHex) {
        p.primaryHex = 0xF8FAFCU;
        p.mutedHex = 0xCBD5E1U;
        p.eqHex = eqHex;
        p.okHex = 0x86EFACU;
        p.warnHex = 0xFDE68AU;
        p.dangerHex = 0xFECACAU;
        p.restBgHex = 0xFFFFFFU;
        p.restFgHex = 0x0B0F19U;
        p.restBorderHex = 0xFFFFFFU;
        p.restBorderOpa = 135U;
        p.restPausedBg = 0x1E293BU;
        p.restPausedFg = 0xE2E8F0U;
    };
    auto fillLightInks = [&p](uint32_t eqHex) {
        p.primaryHex = 0x0F172AU;
        p.mutedHex = 0x334155U;
        p.eqHex = eqHex;
        p.okHex = 0x166534U;
        p.warnHex = 0x92400EU;
        p.dangerHex = 0x991B1BU;
        p.restBgHex = 0x0F172AU;
        p.restFgHex = 0xF8FAFCU;
        p.restBorderHex = 0x0F172AU;
        p.restBorderOpa = 135U;
        p.restPausedBg = 0xCBD5E1U;
        p.restPausedFg = 0x1E293BU;
    };

    if (effectiveStyle == core::StatusBarStyle::Solid) {
        if (light) {
            p.bgHex = 0xE2E8F4U;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0x0F172AU;
            p.borderOpa = 34U;
            fillLightInks(lightEq);
            p.mutedHex = 0x475569U;
            p.restBgHex = BlendHex(0xFFFFFFU, accent, 18U);
            p.restFgHex = accentTxt;
            p.restBorderHex = accentTxt;
            p.restBorderOpa = LV_OPA_COVER;
        } else {
            p.bgHex = 0x070A11U;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0xFFFFFFU;
            p.borderOpa = 24U;
            fillDarkInks(accent);
            p.mutedHex = WorkbenchColors::kMuted;
            p.restBgHex = BlendHex(0x0D1320U, accent, 18U);
            p.restFgHex = accent;
            p.restBorderHex = accent;
            p.restBorderOpa = LV_OPA_COVER;
        }
        return p;
    }

    if (effectiveStyle == core::StatusBarStyle::Glass) {
        if (light) {
            p.bgHex = useGlassBlur ? 0xFFFFFFU : 0xF4F7FCU;
            p.bgOpa = useGlassBlur ? 42U : 220U;
            p.borderHex = 0x0F172AU;
            p.borderOpa = useGlassBlur ? 56U : 40U;
            fillLightInks(lightEq);
            p.restBgHex = BlendHex(0xFFFFFFU, accent, 18U);
            p.restFgHex = accentTxt;
            p.restBorderHex = accentTxt;
            p.restBorderOpa = LV_OPA_COVER;
        } else {
            p.bgHex = useGlassBlur ? 0xFFFFFFU : 0x101829U;
            p.bgOpa = useGlassBlur ? 30U : 204U;
            p.borderHex = 0xFFFFFFU;
            p.borderOpa = useGlassBlur ? 108U : 64U;
            fillDarkInks(accent);
            p.restBgHex = BlendHex(0x0D1320U, accent, 18U);
            p.restFgHex = accent;
            p.restBorderHex = accent;
            p.restBorderOpa = LV_OPA_COVER;
        }
        return p;
    }

    if (effectiveStyle == core::StatusBarStyle::Transparent) {
        p.useGradScrim = true;
        p.borderOpa = 0U;
        if (light) {
            p.bgHex = 0xEEF2F9U;
            p.bgOpa = 212U;
            p.bgGradOpa = 112U;
            fillLightInks(lightEq);
        } else {
            p.bgHex = 0x05070EU;
            p.bgOpa = 196U;
            p.bgGradOpa = 96U;
            fillDarkInks(accent);
        }
        return p;
    }

    // StatusBarStyle::Tinted — Blue / Accent / Neutral with full WCAG AA adaptive inks & EQ.
    if (tint_ == core::StatusBarTint::Blue) {
        if (light) {
            p.bgHex = 0xDBEAFEU;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0x1D4ED8U;
            p.borderOpa = 52U;
            fillLightInks(0x0369A1U);
            p.primaryHex = 0x0B1B3AU;
            p.mutedHex = 0x1E40AFU;
        } else {
            p.bgHex = 0x0D2242U;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0x7DD3FCU;
            p.borderOpa = 56U;
            fillDarkInks(0x7DD3FCU);
            p.mutedHex = 0xBFDBFEU;
        }
        return p;
    }

    if (tint_ == core::StatusBarTint::Neutral) {
        if (light) {
            p.bgHex = 0xDCE3EEU;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0x0F172AU;
            p.borderOpa = 40U;
            fillLightInks(lightEq);
        } else {
            p.bgHex = 0x1A2232U;
            p.bgOpa = LV_OPA_COVER;
            p.borderHex = 0xFFFFFFU;
            p.borderOpa = 36U;
            fillDarkInks(accent);
        }
        return p;
    }

    // Accent tint: blend softly so every status icon/text passes WCAG AA across all 5 accents.
    p.bgHex = light ? BlendHex(0xFFFFFFU, accent, 20U) : BlendHex(0x090D16U, accent, 32U);
    p.bgOpa = LV_OPA_COVER;
    p.borderHex = light ? accentTxt : accent;
    p.borderOpa = light ? 96U : 110U;
    if (ColorLuma(p.bgHex) >= 145U) {
        fillLightInks(lightEq);
    } else {
        fillDarkInks(0xFFFFFFU);
        p.mutedHex = 0xE2E8F0U;
    }
    return p;
}

void WorkbenchStatusBar::BuildWidgets() {
    lv_obj_set_width(root_, LV_PCT(100));
    lv_obj_add_style(root_, theme_.StatusBarStyle(), LV_PART_MAIN);
    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root_, false);

    // Child 0: Clock
    clockLabel_ = lv_label_create(root_);
    lv_obj_add_style(clockLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_pad_right(clockLabel_, 8, LV_PART_MAIN);

    // Child 1: Title (left-aligned on QVGA/Compact, dead-center on Standard/Wide).
    titleLabel_ = lv_label_create(root_);
    lv_obj_add_style(titleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_label_set_long_mode(titleLabel_, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(titleLabel_, 1);
    lv_obj_set_style_pad_right(titleLabel_, 6, LV_PART_MAIN);

    // Child 2: Right icon cluster (order: 0=restPill, 1=eqWrap, 2=hpIcon, 3=sdIcon, 4=volWrap, 5=batCluster).
    rightCluster_ = lv_obj_create(root_);
    lv_obj_set_size(rightCluster_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(rightCluster_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(rightCluster_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(rightCluster_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(rightCluster_, 7, LV_PART_MAIN);
    lv_obj_set_flex_flow(rightCluster_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rightCluster_, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(rightCluster_, false);

    // 0: Compact rest-timer countdown pill pinned to montserrat_10 (fits QVGA 20px bar).
    restPill_ = lv_obj_create(rightCluster_);
    lv_obj_set_size(restPill_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(restPill_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(restPill_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(restPill_, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(restPill_, 1, LV_PART_MAIN);
    lv_obj_set_scrollable(restPill_, false);
    lv_obj_set_clickable(restPill_, false);
    restLabel_ = lv_label_create(restPill_);
    lv_label_set_text(restLabel_, "");
    lv_obj_set_style_text_font(restLabel_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_hidden(restPill_, true);

    // 1: 3-bar equalizer
    eqWrap_ = CreateMiniEqBars(rightCluster_, eqBars_, theme_.AccentHex(), /*wrapHeight=*/9,
                               /*clickable=*/true);
    lv_obj_add_event_cb(eqWrap_, &WorkbenchStatusBar::EqClickCb, LV_EVENT_CLICKED, this);

    // 2: SDF Headphones icon
    hpIcon_ = CreateMediaIcon(rightCluster_, MediaIcon::Headphones, pal_.primaryHex, 12);
    lv_obj_set_hidden(hpIcon_, true);

    // 3: SDF microSD icon + non-color '!' warning cue when removed (stays at index 3).
    sdWrap_ = lv_obj_create(rightCluster_);
    lv_obj_set_size(sdWrap_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(sdWrap_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(sdWrap_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(sdWrap_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(sdWrap_, 1, LV_PART_MAIN);
    lv_obj_set_flex_flow(sdWrap_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sdWrap_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(sdWrap_, false);
    lv_obj_set_clickable(sdWrap_, false);
    sdIcon_ = CreateMediaIcon(sdWrap_, MediaIcon::SdCard, pal_.primaryHex, 11);
    sdWarnLbl_ = lv_label_create(sdWrap_);
    lv_label_set_text(sdWarnLbl_, "!");
    lv_obj_set_style_text_font(sdWarnLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(sdWarnLbl_, lv_color_hex(pal_.dangerHex), LV_PART_MAIN);
    lv_obj_set_hidden(sdWarnLbl_, true);

    // 4: Volume % label / SDF mute icon (kept at rightCluster index 4 for narrow auto-hide tests).
    volWrap_ = lv_obj_create(rightCluster_);
    lv_obj_set_size(volWrap_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(volWrap_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(volWrap_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(volWrap_, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(volWrap_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(volWrap_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(volWrap_, false);
    lv_obj_set_clickable(volWrap_, false);

    muteIcon_ = CreateMediaIcon(volWrap_, MediaIcon::SpeakerMute, pal_.dangerHex, 12);
    lv_obj_set_hidden(muteIcon_, true);

    volLabel_ = lv_label_create(volWrap_);
    lv_obj_add_style(volLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(volLabel_, &lv_font_montserrat_12, LV_PART_MAIN);

    // 5: Battery cluster (SDF bolt + % + icon)
    lv_obj_t* batCluster = lv_obj_create(rightCluster_);
    lv_obj_set_size(batCluster, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(batCluster, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(batCluster, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(batCluster, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(batCluster, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(batCluster, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(batCluster, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(batCluster, false);

    chargeIcon_ = CreateMediaIcon(batCluster, MediaIcon::Bolt, pal_.okHex, 10);
    lv_obj_set_hidden(chargeIcon_, true);

    batLabel_ = lv_label_create(batCluster);
    lv_obj_add_style(batLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(batLabel_, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* batIconWrap = lv_obj_create(batCluster);
    lv_obj_set_size(batIconWrap, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(batIconWrap, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(batIconWrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(batIconWrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(batIconWrap, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(batIconWrap, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(batIconWrap, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(batIconWrap, false);

    batBox_ = lv_obj_create(batIconWrap);
    lv_obj_set_size(batBox_, 14, 8);
    lv_obj_set_style_bg_opa(batBox_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(batBox_, lv_color_hex(pal_.mutedHex), LV_PART_MAIN);
    lv_obj_set_style_border_width(batBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(batBox_, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(batBox_, 1, LV_PART_MAIN);
    lv_obj_set_scrollable(batBox_, false);

    batFill_ = lv_obj_create(batBox_);
    lv_obj_set_size(batFill_, LV_PCT(84), LV_PCT(100));
    lv_obj_set_style_bg_color(batFill_, lv_color_hex(pal_.okHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(batFill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(batFill_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(batFill_, 1, LV_PART_MAIN);

    batNub_ = lv_obj_create(batIconWrap);
    lv_obj_set_size(batNub_, 2, 4);
    lv_obj_set_style_bg_color(batNub_, lv_color_hex(pal_.mutedHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(batNub_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(batNub_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(batNub_, 1, LV_PART_MAIN);
    lv_obj_set_scrollable(batNub_, false);
}

void WorkbenchStatusBar::RefreshTitleLayout() {
    if (titleLabel_ == nullptr) {
        return;
    }
    const bool center = (profileWidth_ >= 480U);
    isCenteredTitle_ = center;
    if (center) {
        int32_t clockW = 46;
        int32_t rightW = 110;
        if (root_ != nullptr && lv_is_initialized()) {
            if (clockLabel_ != nullptr) {
                clockW = std::max<int32_t>(38, lv_obj_get_width(clockLabel_));
            }
            if (rightCluster_ != nullptr) {
                rightW = std::max<int32_t>(60, lv_obj_get_width(rightCluster_));
            }
        }
        const int32_t symMax = static_cast<int32_t>(profileWidth_) - 2 * std::max(clockW, rightW) - 24;
        const int32_t capW = (profileWidth_ >= 700U) ? 340 : 210;
        const int32_t maxW = std::clamp<int32_t>(symMax, 60, capW);
        if (symMax < 64) {
            // Crowded narrow-Standard bar (e.g. rest + EQ + HP + SD + Vol + Bat): fall back left.
            isCenteredTitle_ = false;
            lv_obj_set_ignore_layout(titleLabel_, false);
            lv_obj_set_style_max_width(titleLabel_, LV_COORD_MAX, LV_PART_MAIN);
            lv_obj_set_flex_grow(titleLabel_, 1);
            lv_obj_set_style_pad_right(titleLabel_, 6, LV_PART_MAIN);
            lv_obj_set_style_text_align(titleLabel_, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
            return;
        }
        lv_obj_set_ignore_layout(titleLabel_, true);
        lv_obj_set_flex_grow(titleLabel_, 0);
        lv_obj_set_width(titleLabel_, LV_SIZE_CONTENT);
        lv_obj_set_style_max_width(titleLabel_, maxW, LV_PART_MAIN);
        lv_obj_set_style_pad_right(titleLabel_, 0, LV_PART_MAIN);
        lv_obj_set_style_text_align(titleLabel_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_align(titleLabel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_set_ignore_layout(titleLabel_, false);
        lv_obj_set_style_max_width(titleLabel_, LV_COORD_MAX, LV_PART_MAIN);
        lv_obj_set_flex_grow(titleLabel_, 1);
        lv_obj_set_style_pad_right(titleLabel_, 6, LV_PART_MAIN);
        lv_obj_set_style_text_align(titleLabel_, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    }
}

void WorkbenchStatusBar::ClearGlassBlur() {
    if (glassBlurImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(glassBlurImg_);
    }
    glassBlurImg_ = nullptr;
    if (glassBlurBuf_) {
        glassBlurBuf_->Clear();
    }
    hasGlassBlur_ = false;
    lastGlassSig_ = 0U;
}

void WorkbenchStatusBar::ApplyFloatingState(bool floating) {
    if (root_ == nullptr) {
        return;
    }
    if (!floating) {
        ClearGlassBlur();
    }
    if (floating != isFloating_) {
        isFloating_ = floating;
        if (floating) {
            lv_obj_set_ignore_layout(root_, true);
            lv_obj_align(root_, LV_ALIGN_TOP_MID, 0, 0);
            lv_obj_move_foreground(root_);
        } else {
            lv_obj_set_ignore_layout(root_, false);
            lv_obj_move_to_index(root_, 1);
        }
    } else if (floating) {
        lv_obj_move_foreground(root_);
    }
}

void WorkbenchStatusBar::CaptureGlassBackdrop(lv_obj_t* contentHost, uint32_t contentSig) {
    if (root_ == nullptr || contentHost == nullptr || !lv_is_initialized()) {
        return;
    }
    if (style_ != core::StatusBarStyle::Glass || !transparentEligible_ || !isFloating_) {
        if (hasGlassBlur_) {
            ClearGlassBlur();
            RefreshThemeColors();
        }
        return;
    }
    if (hasGlassBlur_ && lastGlassSig_ == contentSig) {
        return;
    }
    const int32_t barW = static_cast<int32_t>(profileWidth_);
    const int32_t barH = isQvga_ ? 20 : 26;
    if (barW < 8 || barH < 8) {
        return;
    }

    const bool wasHidden = lv_obj_is_hidden(root_);
    lv_obj_set_hidden(root_, true);
    lv_obj_update_layout(contentHost);
    lv_draw_buf_t* snap = lv_snapshot_take(contentHost, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_hidden(root_, wasHidden);

    if (snap == nullptr || snap->data == nullptr || snap->header.w < 8U ||
        static_cast<int32_t>(snap->header.h) < barH) {
        if (snap != nullptr) {
            lv_draw_buf_destroy(snap);
        }
        return;
    }

    const int32_t r = 7;
    const int32_t srcW = static_cast<int32_t>(snap->header.w);
    const int32_t srcH = static_cast<int32_t>(snap->header.h);
    const int32_t stride = static_cast<int32_t>(snap->header.stride);
    const int32_t cw = std::min(barW, srcW);
    const int32_t ch = std::min(barH + r, srcH);
    if (cw < 8 || ch < barH || stride < cw * 2) {
        lv_draw_buf_destroy(snap);
        return;
    }

    std::vector<uint8_t> tight(static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch) * 2U);
    for (int32_t ry = 0; ry < ch; ++ry) {
        std::memcpy(tight.data() + static_cast<std::size_t>(ry) * cw * 2U,
                    snap->data + static_cast<std::size_t>(ry) * stride,
                    static_cast<std::size_t>(cw) * 2U);
    }
    lv_draw_buf_destroy(snap);

    const uint32_t rawLuma = SampleStripAverageLuma(tight.data(), cw, barH);
    const bool backdropIsDark = (!theme_.IsLightMode()) || darkStage_ || (rawLuma < 130U);
    const uint32_t tintHex = backdropIsDark ? 0x1E293BU : 0xF8FAFCU;
    const uint8_t tintOpa = backdropIsDark ? 104U : 168U;

    DecodedCover patch{};
    if (!BlurRgb565RegionGaussian(tight.data(), static_cast<uint16_t>(cw),
                                  static_cast<uint16_t>(ch), 0, 0, static_cast<uint16_t>(cw),
                                  static_cast<uint16_t>(barH), static_cast<uint8_t>(r), tintHex,
                                  tintOpa, patch)) {
        return;
    }

    ClearGlassBlur();
    glassBackdropDark_ = backdropIsDark;
    hasGlassBlur_ = true;
    lastGlassSig_ = contentSig;
    glassBlurBuf_->Assign(std::move(patch));

    glassBlurImg_ = lv_image_create(root_);
    lv_obj_set_ignore_layout(glassBlurImg_, true);
    lv_obj_set_pos(glassBlurImg_, -lv_obj_get_style_pad_left(root_, LV_PART_MAIN), 0);
    lv_obj_set_size(glassBlurImg_, barW, barH);
    lv_image_set_inner_align(glassBlurImg_, LV_IMAGE_ALIGN_COVER);
    lv_obj_set_clickable(glassBlurImg_, false);
    lv_image_set_src(glassBlurImg_, &glassBlurBuf_->dsc);
    lv_obj_move_background(glassBlurImg_);
    RefreshThemeColors();
}

void WorkbenchStatusBar::ApplyProfile(const core::DisplayProfile& profile) {
    isQvga_ = (profile.layoutClass == core::LayoutClass::Qvga);
    isNarrow_ = (profile.width <= 320U);
    profileWidth_ = profile.width;
    lv_obj_set_height(root_, isQvga_ ? 20 : 26);
    lv_obj_set_style_pad_hor(root_, isQvga_ ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(root_, 0, LV_PART_MAIN);
    lv_obj_set_style_text_font(clockLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_pad_right(clockLabel_, isQvga_ ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(rightCluster_, isQvga_ ? 5 : 7, LV_PART_MAIN);
    RefreshTitleLayout();
    RefreshVolVisibility();
}

void WorkbenchStatusBar::SetAppearance(core::StatusBarStyle style, core::StatusBarTint tint) {
    if (style_ == style && tint_ == tint) {
        return;
    }
    style_ = style;
    tint_ = tint;
    if (style_ != core::StatusBarStyle::Glass) {
        ClearGlassBlur();
    } else {
        lastGlassSig_ = 0U;
    }
    RefreshThemeColors();
}

void WorkbenchStatusBar::SetScreenBackdropContext(bool transparentEligible, bool darkStage) {
    if (transparentEligible_ == transparentEligible && darkStage_ == darkStage) {
        return;
    }
    transparentEligible_ = transparentEligible;
    darkStage_ = darkStage;
    if (!transparentEligible_) {
        ClearGlassBlur();
    } else {
        lastGlassSig_ = 0U;
    }
    RefreshThemeColors();
}

void WorkbenchStatusBar::SetTitle(const std::string& title) {
    if (title == lastTitle_) {
        return;
    }
    lastTitle_ = title;
    lv_label_set_text(titleLabel_, title.c_str());
    if (isCenteredTitle_) {
        lv_obj_align(titleLabel_, LV_ALIGN_CENTER, 0, 0);
    }
}

void WorkbenchStatusBar::SetClockText(const std::string& text) {
    if (clockLabel_ == nullptr || text == lastClock_) {
        return;
    }
    lastClock_ = text;
    lv_label_set_text(clockLabel_, text.c_str());
}

void WorkbenchStatusBar::SetPlaying(bool playing) {
    if (lastBarAccentHex_ != theme_.AccentHex()) {
        RefreshThemeColors();
    }
    const uint32_t eqHex = pal_.eqHex;
    if (hasPlayingState_ && isPlaying_ == playing && lastEqHex_ == eqHex) {
        return;
    }
    const bool playChanged = (!hasPlayingState_ || isPlaying_ != playing);
    hasPlayingState_ = true;
    isPlaying_ = playing;
    lastEqHex_ = eqHex;
    SetMiniEqColor(eqBars_, eqHex);
    if (!playChanged) {
        return;
    }
    lv_obj_set_hidden(eqWrap_, !playing);
    if (playing) {
        motion::SlideInY(eqWrap_, -6, motion::kMicroNudgeMs);
    } else {
        motion::CancelTranslate(eqWrap_);
    }
    if (playing && eqTimer_ == nullptr) {
        eqTimer_ = lv_timer_create(&WorkbenchStatusBar::EqTimerCb, 160U, this);
    } else if (!playing && eqTimer_ != nullptr) {
        lv_timer_delete(eqTimer_);
        eqTimer_ = nullptr;
    }
    RefreshTitleLayout();
}

void WorkbenchStatusBar::RefreshSdVisual() {
    if (sdIcon_ != nullptr) {
        SetMediaIcon(sdIcon_, MediaIcon::SdCard, lastSdMounted_ ? pal_.primaryHex : pal_.dangerHex);
    }
    if (sdWarnLbl_ != nullptr) {
        lv_obj_set_style_text_color(sdWarnLbl_, lv_color_hex(pal_.dangerHex), LV_PART_MAIN);
        lv_obj_set_hidden(sdWarnLbl_, lastSdMounted_);
    }
}

void WorkbenchStatusBar::SetSdMounted(bool mounted) {
    if (hasSdState_ && lastSdMounted_ == mounted) {
        return;
    }
    hasSdState_ = true;
    lastSdMounted_ = mounted;
    RefreshSdVisual();
    RefreshTitleLayout();
}

void WorkbenchStatusBar::RefreshThemeColors() {
    lastBarAccentHex_ = theme_.AccentHex();
    pal_ = ResolvePalette();
    if (root_ != nullptr) {
        lv_obj_set_style_bg_color(root_, lv_color_hex(pal_.bgHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(root_, pal_.bgOpa, LV_PART_MAIN);
        if (pal_.useGradScrim) {
            lv_obj_set_style_bg_grad_color(root_, lv_color_hex(pal_.bgHex), LV_PART_MAIN);
            lv_obj_set_style_bg_grad_dir(root_, LV_GRAD_DIR_VER, LV_PART_MAIN);
            lv_obj_set_style_bg_main_opa(root_, pal_.bgOpa, LV_PART_MAIN);
            lv_obj_set_style_bg_grad_opa(root_, pal_.bgGradOpa, LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_grad_dir(root_, LV_GRAD_DIR_NONE, LV_PART_MAIN);
            lv_obj_set_style_bg_main_opa(root_, pal_.bgOpa, LV_PART_MAIN);
            lv_obj_set_style_bg_grad_opa(root_, pal_.bgOpa, LV_PART_MAIN);
        }
        lv_obj_set_style_border_color(root_, lv_color_hex(pal_.borderHex), LV_PART_MAIN);
        lv_obj_set_style_border_opa(root_, pal_.borderOpa, LV_PART_MAIN);
        lv_obj_set_style_border_width(root_, pal_.borderOpa > 0U ? 1 : 0, LV_PART_MAIN);
    }
    if (clockLabel_ != nullptr) {
        lv_obj_set_style_text_color(clockLabel_, lv_color_hex(pal_.mutedHex), LV_PART_MAIN);
    }
    if (titleLabel_ != nullptr) {
        lv_obj_set_style_text_color(titleLabel_, lv_color_hex(pal_.primaryHex), LV_PART_MAIN);
    }
    if (hpIcon_ != nullptr) {
        SetMediaIcon(hpIcon_, MediaIcon::Headphones, pal_.primaryHex);
    }
    RefreshSdVisual();
    if (chargeIcon_ != nullptr) {
        SetMediaIcon(chargeIcon_, MediaIcon::Bolt, pal_.okHex);
    }
    lastEqHex_ = pal_.eqHex;
    SetMiniEqColor(eqBars_, pal_.eqHex);
    RefreshVolumeVisual();
    RefreshRestPillStyle();
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetBatteryPercent(uint8_t percent) {
    const uint8_t clamped = std::min<uint8_t>(percent, 100U);
    if (lastBat_ == clamped) {
        return;
    }
    lastBat_ = clamped;
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetBatteryCharging(bool charging) {
    if (hasChargingState_ && batteryCharging_ == charging) {
        return;
    }
    hasChargingState_ = true;
    batteryCharging_ = charging;
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetHeadphonesConnected(bool connected) {
    if (hasHeadphonesState_ && headphonesConnected_ == connected) {
        return;
    }
    hasHeadphonesState_ = true;
    headphonesConnected_ = connected;
    if (hpIcon_ != nullptr) {
        lv_obj_set_hidden(hpIcon_, !connected);
    }
}

void WorkbenchStatusBar::RefreshBatteryVisual() {
    const uint8_t pct = (lastBat_ == 255U) ? 84U : lastBat_;
    const bool low = (!batteryCharging_ && pct < 20U);
    const bool mid = (!batteryCharging_ && !low && pct < 60U);

    const uint32_t fillHex = batteryCharging_ ? pal_.okHex
                             : low            ? pal_.dangerHex
                             : mid            ? pal_.warnHex
                                              : pal_.okHex;
    const uint32_t frameHex = batteryCharging_ ? pal_.okHex
                              : low            ? pal_.dangerHex
                                               : pal_.mutedHex;
    const uint32_t textHex = batteryCharging_ ? pal_.okHex
                             : low            ? pal_.dangerHex
                             : mid            ? pal_.warnHex
                                              : pal_.primaryHex;

    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    lv_label_set_text(batLabel_, buf);
    lv_obj_set_style_text_color(batLabel_, lv_color_hex(textHex), LV_PART_MAIN);
    const int32_t innerW = (batBox_ != nullptr) ? lv_obj_get_content_width(batBox_) : 0;
    if (innerW > 0 && motion::IsEnabled()) {
        const int32_t targetW = std::max<int32_t>(1, (innerW * static_cast<int32_t>(pct) + 50) / 100);
        motion::AnimateWidth(batFill_, targetW, motion::kBarSmoothMs);
    } else {
        lv_obj_set_width(batFill_, LV_PCT(std::max<uint8_t>(pct, 8U)));
    }
    lv_obj_set_style_bg_color(batFill_, lv_color_hex(fillHex), LV_PART_MAIN);
    lv_obj_set_style_border_color(batBox_, lv_color_hex(frameHex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(batNub_, lv_color_hex(frameHex), LV_PART_MAIN);
    lv_obj_set_hidden(chargeIcon_, !batteryCharging_);
}

void WorkbenchStatusBar::RefreshVolumeVisual() {
    if (volLabel_ == nullptr || muteIcon_ == nullptr) {
        return;
    }
    const uint8_t vol = (lastVol_ == 255U) ? 65U : lastVol_;
    if (vol == 0U) {
        lv_obj_set_hidden(volLabel_, true);
        lv_obj_set_hidden(muteIcon_, false);
        SetMediaIcon(muteIcon_, MediaIcon::SpeakerMute, pal_.dangerHex);
        return;
    }
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(vol));
    lv_obj_set_hidden(muteIcon_, true);
    lv_obj_set_hidden(volLabel_, false);
    lv_label_set_text(volLabel_, buf);
    lv_obj_set_style_text_color(volLabel_, lv_color_hex(pal_.mutedHex), LV_PART_MAIN);
}

void WorkbenchStatusBar::SetVolumePercent(uint8_t percent) {
    const uint8_t clamped = std::min<uint8_t>(percent, 100U);
    if (lastVol_ == clamped) {
        return;
    }
    lastVol_ = clamped;
    RefreshVolumeVisual();
}

void WorkbenchStatusBar::SetVisible(bool visible) {
    lv_obj_set_hidden(root_, !visible);
}

void WorkbenchStatusBar::SetStatusVisibility(bool showBatteryPct, bool showSd, bool showVolume) {
    showVolumePref_ = showVolume;
    if (batLabel_ != nullptr) {
        lv_obj_set_hidden(batLabel_, !showBatteryPct);
    }
    if (sdWrap_ != nullptr) {
        lv_obj_set_hidden(sdWrap_, !showSd);
    }
    RefreshVolVisibility();
    RefreshTitleLayout();
}

void WorkbenchStatusBar::SetRestTimerText(const std::string& text, bool paused) {
    const bool show = !text.empty();
    const uint32_t accentHex = pal_.restBorderHex;
    if (show == restVisible_ && paused == restPaused_ && text == lastRestText_ &&
        accentHex == lastRestAccentHex_) {
        return;
    }
    const bool wasVisible = restVisible_;
    restVisible_ = show;
    restPaused_ = paused;
    lastRestText_ = text;
    if (restPill_ != nullptr) {
        lv_obj_set_hidden(restPill_, !show);
        if (show && !wasVisible) {
            motion::SlideInY(restPill_, -8, motion::kMicroNudgeMs);
        } else if (!show) {
            motion::CancelTranslate(restPill_);
            lv_anim_delete(restPill_, &motion::BorderWidthExecCb);
            lv_obj_set_style_border_width(restPill_, 1, LV_PART_MAIN);
        }
    }
    if (show && restLabel_ != nullptr) {
        lv_label_set_text(restLabel_, text.c_str());
    }
    const bool isZero = show && !paused && text.size() >= 4U &&
                        text.compare(text.size() - 4U, 4U, "0:00") == 0;
    if (isZero && !restZeroPulsed_ && restPill_ != nullptr) {
        restZeroPulsed_ = true;
        motion::PulseBorderWidth(restPill_, 1, 1);
    } else if (!isZero) {
        restZeroPulsed_ = false;
    }
    RefreshRestPillStyle();
    RefreshVolVisibility();
    RefreshTitleLayout();
}

void WorkbenchStatusBar::RefreshVolVisibility() {
    if (volWrap_ == nullptr) {
        return;
    }
    // Hide Vol% when rest pill is shown on 320px-wide presets (both QVGA and Compact).
    const bool hide = !showVolumePref_ || (isNarrow_ && restVisible_);
    lv_obj_set_hidden(volWrap_, hide);
}

void WorkbenchStatusBar::RefreshRestPillStyle() {
    if (restPill_ == nullptr || restLabel_ == nullptr) {
        return;
    }
    lastRestAccentHex_ = pal_.restBorderHex;
    const uint32_t bgHex = restPaused_ ? pal_.restPausedBg : pal_.restBgHex;
    const uint32_t fgHex = restPaused_ ? pal_.restPausedFg : pal_.restFgHex;
    const uint32_t borderHex = restPaused_ ? pal_.borderHex : pal_.restBorderHex;
    lv_obj_set_style_bg_color(restPill_, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(restPill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(restPill_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(restPill_, restPaused_ ? 64U : pal_.restBorderOpa, LV_PART_MAIN);
    lv_obj_set_style_text_color(restLabel_, lv_color_hex(fgHex), LV_PART_MAIN);
}

void WorkbenchStatusBar::EqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchStatusBar*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->isPlaying_ || !self->displayAwake_) {
        return;
    }
    StepMiniEqBars(self->eqBars_, self->eqPhase_);
}

void WorkbenchStatusBar::EqClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* self = static_cast<WorkbenchStatusBar*>(lv_event_get_user_data(e));
    if (self != nullptr && self->onEqClick_) {
        self->onEqClick_();
    }
}

}  // namespace player::presentation
