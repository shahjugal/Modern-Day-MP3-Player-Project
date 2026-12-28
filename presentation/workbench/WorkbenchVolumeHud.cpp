#include "workbench/WorkbenchVolumeHud.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchOverlaySurface.hpp"
#include "workbench/WorkbenchVolumeHudHelpers.hpp"

namespace player::presentation {
using namespace vol_hud;

namespace {

constexpr int32_t kSlimWidthPx = 8;
constexpr uint32_t kSlimHoldMs = 580U;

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

}  // namespace player::presentation
