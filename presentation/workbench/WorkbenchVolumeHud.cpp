#include "workbench/WorkbenchVolumeHud.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchOverlaySurface.hpp"

namespace player::presentation {

struct WorkbenchVolumeHud::BlurStorage : WorkbenchImageBuffer {};

namespace {

constexpr int32_t kSlimWidthPx = 8;
constexpr uint32_t kSlimHoldMs = 580U;
constexpr uint32_t kFadeOutMs = 240U;

uint32_t HighContrastOnColor(uint32_t hex) {
    return WorkbenchTheme::HighContrastOnColor(hex);
}

lv_obj_t* CreateGlowBadge(lv_obj_t* parent, MediaIcon icon, uint32_t colorHex, int32_t haloPx,
                          int32_t corePx, int32_t iconPx, bool lightMode) {
    lv_obj_t* halo = lv_obj_create(parent);
    lv_obj_set_size(halo, haloPx, haloPx);
    lv_obj_set_style_radius(halo, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(halo, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(halo, lightMode ? 32U : 46U, LV_PART_MAIN);
    lv_obj_set_style_border_width(halo, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(halo, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(halo, lightMode ? 76U : 96U, LV_PART_MAIN);
    lv_obj_set_style_pad_all(halo, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(halo, false);
    lv_obj_set_clickable(halo, false);

    lv_obj_t* core = lv_obj_create(halo);
    lv_obj_set_size(core, corePx, corePx);
    lv_obj_center(core);
    lv_obj_set_style_radius(core, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(core, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(core, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(core, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(core, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(core, false);
    lv_obj_set_clickable(core, false);

    lv_obj_t* ic = CreateMediaIcon(core, icon, HighContrastOnColor(colorHex), iconPx);
    lv_obj_center(ic);
    return halo;
}

}  // namespace

WorkbenchVolumeHud::WorkbenchVolumeHud(lv_obj_t* screenRoot, WorkbenchTheme& theme)
    : theme_(theme), screenRoot_(screenRoot), bannerBlurBuf_(std::make_unique<BlurStorage>()) {
    BuildVolumeCapsule(screenRoot);
    BuildHardwareBanner(screenRoot);
}

WorkbenchVolumeHud::~WorkbenchVolumeHud() {
    StopVolumeTimersAndAnims();
    StopBannerTimersAndAnims();
    if (bannerBlurBuf_) {
        overlay_surface::ClearBlur(bannerBlurImg_, *bannerBlurBuf_);
    }
    if (lv_is_initialized()) {
        if (volCapsule_ != nullptr) {
            lv_obj_delete(volCapsule_);
        }
        if (hwBanner_ != nullptr) {
            lv_obj_delete(hwBanner_);
        }
    }
    volCapsule_ = nullptr;
    volFill_ = nullptr;
    volPctLbl_ = nullptr;
    volIcon_ = nullptr;
    hwBanner_ = nullptr;
    bannerBlurBuf_.reset();
}

void WorkbenchVolumeHud::BuildVolumeCapsule(lv_obj_t* screenRoot) {
    volCapsule_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(volCapsule_, true);
    lv_obj_set_clickable(volCapsule_, false);
    lv_obj_set_scrollable(volCapsule_, false);
    lv_obj_set_style_clip_corner(volCapsule_, true, LV_PART_MAIN);
    lv_obj_set_style_radius(volCapsule_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(volCapsule_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(volCapsule_, 0, LV_PART_MAIN);
    lv_obj_set_size(volCapsule_, 34, 158);
    lv_obj_align(volCapsule_, LV_ALIGN_LEFT_MID, 8, 6);

    volFill_ = lv_obj_create(volCapsule_);
    lv_obj_set_width(volFill_, LV_PCT(100));
    lv_obj_set_height(volFill_, 0);
    lv_obj_set_style_border_width(volFill_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(volFill_, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(volFill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollable(volFill_, false);
    lv_obj_set_clickable(volFill_, false);
    lv_obj_align(volFill_, LV_ALIGN_BOTTOM_MID, 0, 0);

    volPctLbl_ = lv_label_create(volCapsule_);
    lv_obj_set_style_text_font(volPctLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_align(volPctLbl_, LV_ALIGN_TOP_MID, 0, 8);

    volIcon_ = CreateMediaIcon(volCapsule_, MediaIcon::Speaker, 0x0B0F19U, 15);
    lv_obj_align(volIcon_, LV_ALIGN_BOTTOM_MID, 0, -9);

    lv_obj_set_hidden(volCapsule_, true);
}

void WorkbenchVolumeHud::BuildHardwareBanner(lv_obj_t* screenRoot) {
    hwBanner_ = lv_obj_create(screenRoot);
    lv_obj_set_ignore_layout(hwBanner_, true);
    lv_obj_set_clickable(hwBanner_, false);
    lv_obj_set_scrollable(hwBanner_, false);
    lv_obj_set_style_border_width(hwBanner_, 1, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(hwBanner_, true, LV_PART_MAIN);
    lv_obj_set_hidden(hwBanner_, true);
}

void WorkbenchVolumeHud::StopVolumeTimersAndAnims() {
    if (volHoldTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(volHoldTimer_);
    }
    volHoldTimer_ = nullptr;
    if (volSlimTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(volSlimTimer_);
    }
    volSlimTimer_ = nullptr;
    if (lv_is_initialized()) {
        if (volCapsule_ != nullptr) {
            lv_anim_delete(volCapsule_, &OpaExecCb);
            lv_anim_delete(volCapsule_, &PosXExecCb);
            lv_anim_delete(volCapsule_, &motion::ObjWidthExecCb);
            motion::CancelTranslate(volCapsule_);
        }
        if (volFill_ != nullptr) {
            lv_anim_delete(volFill_, &BarHeightExecCb);
        }
        if (volPctLbl_ != nullptr) {
            lv_anim_delete(volPctLbl_, &motion::TextOpaExecCb);
        }
        if (volIcon_ != nullptr) {
            lv_anim_delete(volIcon_, &motion::ImageOpaExecCb);
        }
    }
}

void WorkbenchVolumeHud::StopBannerTimersAndAnims() {
    if (bannerHoldTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(bannerHoldTimer_);
    }
    bannerHoldTimer_ = nullptr;
    if (hwBanner_ != nullptr && lv_is_initialized()) {
        lv_anim_delete(hwBanner_, &OpaExecCb);
        motion::CancelTranslate(hwBanner_);
    }
}

void WorkbenchVolumeHud::Show(uint8_t volumePercent, const core::DisplayProfile& profile,
                              uint32_t holdMs) {
    ShowVolume(volumePercent, /*headphonesConnected=*/false, /*atLimit=*/false, profile, holdMs);
}

void WorkbenchVolumeHud::ShowVolume(uint8_t volumePercent, bool headphonesConnected, bool atLimit,
                                    const core::DisplayProfile& profile, uint32_t holdMs) {
    if (volCapsule_ == nullptr || volFill_ == nullptr) {
        return;
    }
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const bool light = theme_.IsLightMode();
    const bool glass = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    const uint8_t pct = std::min<uint8_t>(volumePercent, 100U);
    const bool muted = (pct == 0U);
    const bool wasHidden = lv_obj_is_hidden(volCapsule_);

    volMarginX_ = isQvga ? 6 : (isWide ? 14 : 9);
    volExpandedW_ = isQvga ? 28 : (isWide ? 40 : 34);
    volHeight_ = isQvga ? 124 : (isWide ? 196 : 158);
    const int32_t yOffset = isQvga ? 8 : 10;

    StopVolumeTimersAndAnims();

    const uint32_t trackBg = light ? 0xE8EEF6U : 0x1D2539U;
    const uint32_t trackGrad = light ? 0xD8E2F0U : 0x0E131FU;
    const uint32_t borderHex = light ? 0x0F172AU : 0xFFFFFFU;
    const lv_opa_t borderOpa = glass ? (light ? 56U : 88U) : (light ? 40U : 48U);
    // Clean iOS style: never turn border or fill red at 0%; swap only to the crisp Mute icon.
    const uint32_t fillHex = light ? 0x0F172AU : 0xF4F7FCU;
    const int32_t targetH =
        muted ? 0 : std::max<int32_t>(4, (volHeight_ * static_cast<int32_t>(pct) + 50) / 100);

    lv_obj_set_style_bg_color(volCapsule_, lv_color_hex(trackBg), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(volCapsule_, lv_color_hex(trackGrad), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(volCapsule_, glass ? LV_GRAD_DIR_VER : LV_GRAD_DIR_NONE,
                                 LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        volCapsule_, glass ? static_cast<lv_opa_t>(light ? 198U : 178U) : 248U, LV_PART_MAIN);
    lv_obj_set_style_border_color(volCapsule_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(volCapsule_, borderOpa, LV_PART_MAIN);
    lv_obj_set_style_opa(volCapsule_, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_set_height(volCapsule_, volHeight_);
    lv_obj_align(volCapsule_, LV_ALIGN_LEFT_MID, volMarginX_, yOffset);

    if (wasHidden || !volExpandedVisible_) {
        motion::AnimateWidthFromTo(volCapsule_, wasHidden ? kSlimWidthPx : lv_obj_get_width(volCapsule_),
                                   volExpandedW_, 200U);
        if (wasHidden && motion::IsEnabled()) {
            const int32_t startX = -volExpandedW_ - 4;
            lv_obj_set_x(volCapsule_, startX);
            lv_anim_t ax;
            lv_anim_init(&ax);
            lv_anim_set_var(&ax, volCapsule_);
            lv_anim_set_exec_cb(&ax, &PosXExecCb);
            lv_anim_set_values(&ax, startX, volMarginX_);
            lv_anim_set_duration(&ax, 210U);
            lv_anim_set_path_cb(&ax, &motion::EaseOutCubic);
            lv_anim_start(&ax);
        } else {
            lv_obj_set_x(volCapsule_, volMarginX_);
        }
    } else {
        lv_obj_set_width(volCapsule_, volExpandedW_);
        lv_obj_set_x(volCapsule_, volMarginX_);
    }

    lv_obj_set_style_bg_color(volFill_, lv_color_hex(fillHex), LV_PART_MAIN);
    const int32_t curH = wasHidden ? targetH : lv_obj_get_height(volFill_);
    lv_anim_delete(volFill_, &BarHeightExecCb);
    if (!wasHidden && motion::IsEnabled() && curH != targetH) {
        lv_anim_t ah;
        lv_anim_init(&ah);
        lv_anim_set_var(&ah, volFill_);
        lv_anim_set_exec_cb(&ah, &BarHeightExecCb);
        lv_anim_set_values(&ah, curH, targetH);
        lv_anim_set_duration(&ah, 145U);
        lv_anim_set_path_cb(&ah, &motion::EaseOutCubic);
        lv_anim_start(&ah);
    } else {
        lv_obj_set_height(volFill_, targetH);
    }

    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(pct));
    lv_label_set_text(volPctLbl_, muted ? "0" : buf);
    const uint32_t topTextHex = (pct >= (isQvga ? 78U : 84U))
                                    ? HighContrastOnColor(fillHex)
                                    : (muted ? theme_.MutedHex() : theme_.TextHex());
    lv_obj_set_style_text_color(volPctLbl_, lv_color_hex(topTextHex), LV_PART_MAIN);
    lv_obj_set_style_text_opa(volPctLbl_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_align(volPctLbl_, LV_ALIGN_TOP_MID, 0, isQvga ? 7 : 10);

    const MediaIcon ico = muted ? MediaIcon::SpeakerMute
                                : (headphonesConnected ? MediaIcon::Headphones
                                                       : MediaIcon::Speaker);
    const uint32_t icoHex = muted ? theme_.MutedHex()
                                  : ((pct >= 18U) ? HighContrastOnColor(fillHex) : theme_.TextHex());
    SetMediaIcon(volIcon_, ico, icoHex);
    const int32_t iconPx = isQvga ? 13 : (isWide ? 18 : 15);
    lv_image_set_scale(volIcon_, (iconPx * 256) / 24);
    lv_obj_set_size(volIcon_, iconPx, iconPx);
    lv_obj_set_style_image_opa(volIcon_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_align(volIcon_, LV_ALIGN_BOTTOM_MID, 0, isQvga ? -7 : -10);

    if (atLimit) {
        motion::BounceY(volCapsule_, muted ? 2 : -2, 140U);
    }

    lastVolPct_ = pct;
    volExpandedVisible_ = true;
    lv_obj_set_hidden(volCapsule_, false);
    lv_obj_move_foreground(volCapsule_);

    volHoldTimer_ = lv_timer_create(&VolHoldTimerCb, holdMs, this);
    lv_timer_set_repeat_count(volHoldTimer_, 1);
}

void WorkbenchVolumeHud::StartVolumeCollapse() {
    if (volCapsule_ == nullptr) {
        return;
    }
    volExpandedVisible_ = false;
    if (!motion::IsEnabled()) {
        StartVolumeExit();
        return;
    }
    motion::FadeTextOpa(volPctLbl_, LV_OPA_COVER, LV_OPA_TRANSP, 120U, true);
    motion::FadeImageOpa(volIcon_, LV_OPA_COVER, LV_OPA_TRANSP, 120U, true);
    motion::AnimateWidthFromTo(volCapsule_, lv_obj_get_width(volCapsule_), kSlimWidthPx, 200U);
    volSlimTimer_ = lv_timer_create(&VolSlimTimerCb, kSlimHoldMs, this);
    lv_timer_set_repeat_count(volSlimTimer_, 1);
}

void WorkbenchVolumeHud::StartVolumeExit() {
    if (volCapsule_ == nullptr) {
        return;
    }
    volExpandedVisible_ = false;
    if (!motion::IsEnabled()) {
        lv_obj_set_hidden(volCapsule_, true);
        return;
    }
    lv_anim_t ax;
    lv_anim_init(&ax);
    lv_anim_set_var(&ax, volCapsule_);
    lv_anim_set_exec_cb(&ax, &PosXExecCb);
    lv_anim_set_values(&ax, lv_obj_get_x(volCapsule_), -volExpandedW_ - 4);
    lv_anim_set_duration(&ax, kFadeOutMs);
    lv_anim_set_path_cb(&ax, &motion::EaseInCubic);
    lv_anim_start(&ax);

    lv_anim_t ao;
    lv_anim_init(&ao);
    lv_anim_set_var(&ao, volCapsule_);
    lv_anim_set_exec_cb(&ao, &OpaExecCb);
    lv_anim_set_values(&ao, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&ao, kFadeOutMs);
    lv_anim_set_user_data(&ao, this);
    lv_anim_set_completed_cb(&ao, &VolHideDoneCb);
    lv_anim_start(&ao);
}

void WorkbenchVolumeHud::PresentBanner(const core::DisplayProfile& profile, MediaIcon icon,
                                       uint32_t accentHex, const std::string& title,
                                       const std::string& detail, const std::string& rightTag,
                                       bool useBatteryRing, uint8_t batteryPct, bool showDot,
                                       uint32_t holdMs) {
    if (hwBanner_ == nullptr) {
        return;
    }
    StopBannerTimersAndAnims();
    if (bannerBlurBuf_) {
        overlay_surface::ClearBlur(bannerBlurImg_, *bannerBlurBuf_);
    }
    lv_obj_clean(hwBanner_);

    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const bool light = theme_.IsLightMode();
    lv_obj_set_style_opa(hwBanner_, LV_OPA_COVER, LV_PART_MAIN);

    if (isQvga) {
        // Option 2A: Compact Dynamic-Island single-line pill on QVGA (320x240).
        lv_obj_set_size(hwBanner_, LV_SIZE_CONTENT, 30);
        lv_obj_set_style_max_width(hwBanner_, 244, LV_PART_MAIN);
        lv_obj_set_style_radius(hwBanner_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(hwBanner_, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(hwBanner_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(hwBanner_, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(hwBanner_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(hwBanner_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        CreateGlowBadge(hwBanner_, icon, accentHex, 22, 16, 10, light);

        lv_obj_t* tl = lv_label_create(hwBanner_);
        lv_label_set_text(tl, title.c_str());
        lv_obj_set_style_text_color(tl, lv_color_hex(theme_.TextHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(tl, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);

        if (showDot) {
            lv_obj_t* dot = lv_obj_create(hwBanner_);
            lv_obj_set_size(dot, 6, 6);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_bg_color(dot, lv_color_hex(accentHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(dot, false);
            lv_obj_set_clickable(dot, false);
        }
        if (!rightTag.empty()) {
            uint32_t tagHex = accentHex;
            if (light) {
                if (accentHex == theme_.AccentHex()) {
                    tagHex = theme_.AccentTextHex();
                } else if (accentHex == WorkbenchColors::kSuccess) {
                    tagHex = theme_.SuccessTextHex();
                } else if (accentHex == WorkbenchColors::kWarning) {
                    tagHex = theme_.WarningTextHex();
                } else if (accentHex == WorkbenchColors::kDanger) {
                    tagHex = theme_.DangerTextHex();
                } else {
                    tagHex = theme_.MutedHex();
                }
            }
            lv_obj_t* rt = lv_label_create(hwBanner_);
            lv_label_set_text(rt, rightTag.c_str());
            lv_obj_set_style_text_color(rt, lv_color_hex(tagHex), LV_PART_MAIN);
            lv_obj_set_style_text_font(rt, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
        }
        if (useBatteryRing) {
            lv_obj_t* strip = lv_obj_create(hwBanner_);
            lv_obj_set_ignore_layout(strip, true);
            const int32_t wPct = std::max<int32_t>(12, static_cast<int32_t>(batteryPct));
            lv_obj_set_size(strip, LV_PCT(wPct), 2);
            lv_obj_align(strip, LV_ALIGN_BOTTOM_LEFT, 0, 0);
            lv_obj_set_style_bg_color(strip, lv_color_hex(accentHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(strip, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(strip, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(strip, false);
            lv_obj_set_clickable(strip, false);
        }
        lv_obj_align(hwBanner_, LV_ALIGN_TOP_MID, 0, 24);
    } else {
        // Option 2B: Taller AirPods-style floating card on Compact / Standard / Wide.
        const int32_t cardW = isWide ? 292 : 254;
        lv_obj_set_size(hwBanner_, cardW, 64);
        lv_obj_set_style_radius(hwBanner_, 16, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(hwBanner_, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(hwBanner_, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_column(hwBanner_, 11, LV_PART_MAIN);
        lv_obj_set_flex_flow(hwBanner_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(hwBanner_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        if (useBatteryRing) {
            lv_obj_t* ringWrap = lv_obj_create(hwBanner_);
            lv_obj_set_size(ringWrap, 44, 44);
            lv_obj_set_style_bg_opa(ringWrap, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(ringWrap, false);
            lv_obj_set_clickable(ringWrap, false);

            lv_obj_t* arc = lv_arc_create(ringWrap);
            lv_obj_set_size(arc, 42, 42);
            lv_obj_center(arc);
            lv_arc_set_rotation(arc, 270);
            lv_arc_set_bg_angles(arc, 0, 360);
            lv_arc_set_range(arc, 0, 100);
            lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
            lv_obj_set_clickable(arc, false);
            lv_obj_set_style_arc_width(arc, 4, LV_PART_MAIN);
            lv_obj_set_style_arc_width(arc, 4, LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(
                arc, lv_color_hex(light ? 0xCBD5E1U : 0x2B3345U), LV_PART_MAIN);
            lv_obj_set_style_arc_color(arc, lv_color_hex(accentHex), LV_PART_INDICATOR);
            lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
            const int32_t clamped = std::min<int32_t>(batteryPct, 100);
            if (motion::IsEnabled()) {
                lv_arc_set_value(arc, 0);
                lv_anim_t aa;
                lv_anim_init(&aa);
                lv_anim_set_var(&aa, arc);
                lv_anim_set_exec_cb(&aa, &ArcValExecCb);
                lv_anim_set_values(&aa, 0, clamped);
                lv_anim_set_duration(&aa, 260U);
                lv_anim_set_path_cb(&aa, &motion::EaseOutCubic);
                lv_anim_start(&aa);
            } else {
                lv_arc_set_value(arc, clamped);
            }

            lv_obj_t* pctLbl = lv_label_create(ringWrap);
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(clamped));
            lv_label_set_text(pctLbl, buf);
            lv_obj_set_style_text_color(pctLbl, lv_color_hex(theme_.TextHex()), LV_PART_MAIN);
            lv_obj_set_style_text_font(pctLbl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(pctLbl);
        } else {
            CreateGlowBadge(hwBanner_, icon, accentHex, 42, 34, 19, light);
        }

        lv_obj_t* col = lv_obj_create(hwBanner_);
        lv_obj_set_size(col, 0, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(col, 1);
        lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(col, 2, LV_PART_MAIN);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(col, false);
        lv_obj_set_clickable(col, false);

        lv_obj_t* tl = lv_label_create(col);
        lv_label_set_text(tl, title.c_str());
        lv_obj_set_width(tl, LV_PCT(100));
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_color(tl, lv_color_hex(theme_.TextHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(tl, &lv_font_montserrat_14, LV_PART_MAIN);

        if (!detail.empty()) {
            lv_obj_t* dl = lv_label_create(col);
            lv_label_set_text(dl, detail.c_str());
            lv_obj_set_width(dl, LV_PCT(100));
            lv_label_set_long_mode(dl, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_color(dl, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
            lv_obj_set_style_text_font(dl, &lv_font_montserrat_10, LV_PART_MAIN);
        }

        if (showDot) {
            lv_obj_t* dot = lv_obj_create(hwBanner_);
            lv_obj_set_size(dot, 8, 8);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_bg_color(dot, lv_color_hex(accentHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(dot, false);
            lv_obj_set_clickable(dot, false);
        }
        lv_obj_align(hwBanner_, LV_ALIGN_TOP_MID, 0, 34);
    }

    overlay_surface::Apply(hwBanner_, screenRoot_, theme_, bannerBlurImg_, *bannerBlurBuf_, 6U);
    lv_obj_set_hidden(hwBanner_, false);
    lv_obj_move_foreground(hwBanner_);
    motion::SlideInY(hwBanner_, -14, 200U);

    bannerHoldTimer_ = lv_timer_create(&BannerHoldTimerCb, holdMs, this);
    lv_timer_set_repeat_count(bannerHoldTimer_, 1);
}

void WorkbenchVolumeHud::ShowCharging(uint8_t batteryPercent, const core::DisplayProfile& profile,
                                      uint32_t holdMs) {
    ShowCharging(batteryPercent, /*batterySaverOn=*/false, profile, holdMs);
}

void WorkbenchVolumeHud::ShowCharging(uint8_t batteryPercent, bool batterySaverOn,
                                      const core::DisplayProfile& profile, uint32_t holdMs) {
    const uint8_t pct = std::min<uint8_t>(batteryPercent, 100U);
    char buf[12]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    PresentBanner(profile, MediaIcon::Bolt, WorkbenchColors::kSuccess, "Charging",
                  batterySaverOn ? "Battery Saver paused" : "Power connected", buf,
                  /*useBatteryRing=*/true, pct, /*showDot=*/false, holdMs);
}

void WorkbenchVolumeHud::ShowLowBattery(uint8_t batteryPercent,
                                        const core::DisplayProfile& profile, uint32_t holdMs) {
    const uint8_t pct = std::min<uint8_t>(batteryPercent, 100U);
    const uint32_t col = (pct <= 10U) ? WorkbenchColors::kDanger : WorkbenchColors::kWarning;
    char buf[12]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));
    PresentBanner(profile, MediaIcon::Bolt, col, "Low Battery", "Connect charger soon", buf,
                  /*useBatteryRing=*/true, pct, /*showDot=*/false, holdMs);
}

void WorkbenchVolumeHud::ShowHeadphones(bool connected, const std::string& detail,
                                        const core::DisplayProfile& profile, uint32_t holdMs) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const uint32_t col = connected ? theme_.AccentHex() : theme_.MutedHex();
    const std::string title = isQvga ? "Headphones"
                                     : (connected ? "Headphones Connected" : "Headphones Removed");
    const std::string tag = connected ? "Connected" : "Removed";
    PresentBanner(profile, MediaIcon::Headphones, col, title, detail, tag,
                  /*useBatteryRing=*/false, 0U, /*showDot=*/connected, holdMs);
}

void WorkbenchVolumeHud::ShowSdStatus(const std::string& title, const std::string& detail,
                                      uint32_t colorHex, bool okDot,
                                      const core::DisplayProfile& profile, uint32_t holdMs) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    std::string qTitle = title;
    std::string tag;
    if (isQvga && title.rfind("microSD ", 0) == 0 && title.size() > 8U) {
        qTitle = "microSD";
        tag = title.substr(8U);
    }
    PresentBanner(profile, MediaIcon::SdCard, colorHex, qTitle, detail, tag,
                  /*useBatteryRing=*/false, 0U, /*showDot=*/okDot && !isQvga, holdMs);
}

void WorkbenchVolumeHud::StartBannerExit() {
    if (hwBanner_ == nullptr) {
        return;
    }
    if (!motion::IsEnabled()) {
        lv_obj_set_hidden(hwBanner_, true);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, hwBanner_);
    lv_anim_set_exec_cb(&a, &OpaExecCb);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&a, kFadeOutMs);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_completed_cb(&a, &BannerHideDoneCb);
    lv_anim_start(&a);
    motion::SlideOutY(hwBanner_, -10, kFadeOutMs, nullptr, nullptr);
}

void WorkbenchVolumeHud::Hide() {
    StopVolumeTimersAndAnims();
    StopBannerTimersAndAnims();
    volExpandedVisible_ = false;
    if (lv_is_initialized()) {
        if (volCapsule_ != nullptr) {
            lv_obj_set_hidden(volCapsule_, true);
            lv_obj_set_style_opa(volCapsule_, LV_OPA_COVER, LV_PART_MAIN);
        }
        if (hwBanner_ != nullptr) {
            lv_obj_set_hidden(hwBanner_, true);
            lv_obj_set_style_opa(hwBanner_, LV_OPA_COVER, LV_PART_MAIN);
        }
    }
    if (bannerBlurBuf_) {
        overlay_surface::ClearBlur(bannerBlurImg_, *bannerBlurBuf_);
    }
}

void WorkbenchVolumeHud::VolHoldTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->volHoldTimer_ = nullptr;
        self->StartVolumeCollapse();
    }
}

void WorkbenchVolumeHud::VolSlimTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->volSlimTimer_ = nullptr;
        self->StartVolumeExit();
    }
}

void WorkbenchVolumeHud::VolHideDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_anim_get_user_data(anim));
    if (self != nullptr && self->volCapsule_ != nullptr) {
        lv_obj_set_hidden(self->volCapsule_, true);
        lv_obj_set_style_opa(self->volCapsule_, LV_OPA_COVER, LV_PART_MAIN);
    }
}

void WorkbenchVolumeHud::BannerHoldTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_timer_get_user_data(timer));
    if (self != nullptr) {
        self->bannerHoldTimer_ = nullptr;
        self->StartBannerExit();
    }
}

void WorkbenchVolumeHud::BannerHideDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<WorkbenchVolumeHud*>(lv_anim_get_user_data(anim));
    if (self != nullptr && self->hwBanner_ != nullptr) {
        motion::CancelTranslate(self->hwBanner_);
        lv_obj_set_hidden(self->hwBanner_, true);
        lv_obj_set_style_opa(self->hwBanner_, LV_OPA_COVER, LV_PART_MAIN);
        if (self->bannerBlurBuf_) {
            overlay_surface::ClearBlur(self->bannerBlurImg_, *self->bannerBlurBuf_);
        }
    }
}

void WorkbenchVolumeHud::OpaExecCb(void* obj, int32_t value) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

void WorkbenchVolumeHud::PosXExecCb(void* obj, int32_t value) {
    lv_obj_set_x(static_cast<lv_obj_t*>(obj), value);
}

void WorkbenchVolumeHud::BarHeightExecCb(void* obj, int32_t value) {
    lv_obj_set_height(static_cast<lv_obj_t*>(obj), value);
}

void WorkbenchVolumeHud::ArcValExecCb(void* obj, int32_t value) {
    lv_arc_set_value(static_cast<lv_obj_t*>(obj), value);
}

}  // namespace player::presentation
