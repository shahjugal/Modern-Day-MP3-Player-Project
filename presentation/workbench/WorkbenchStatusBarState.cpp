#include "workbench/WorkbenchStatusBar.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation {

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
