#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

namespace player::presentation {

WorkbenchStatusBar::WorkbenchStatusBar(lv_obj_t* parent, WorkbenchTheme& theme,
                                       const core::DisplayProfile& profile)
    : theme_(theme) {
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
    if (eqTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(eqTimer_);
    }
    eqTimer_ = nullptr;
}

void WorkbenchStatusBar::BuildWidgets() {
    lv_obj_set_width(root_, LV_PCT(100));
    lv_obj_add_style(root_, theme_.StatusBarStyle(), LV_PART_MAIN);
    lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root_, false);

    clockLabel_ = lv_label_create(root_);
    lv_obj_add_style(clockLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_pad_right(clockLabel_, 8, LV_PART_MAIN);

    titleLabel_ = lv_label_create(root_);
    lv_obj_add_style(titleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_label_set_long_mode(titleLabel_, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(titleLabel_, 1);
    lv_obj_set_style_pad_right(titleLabel_, 6, LV_PART_MAIN);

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

    // Compact rest-timer countdown pill pinned to montserrat_10 (15px tall inside QVGA 19px bar).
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

    eqWrap_ = CreateMiniEqBars(rightCluster_, eqBars_, theme_.AccentHex(), /*wrapHeight=*/9,
                               /*clickable=*/true);
    lv_obj_add_event_cb(eqWrap_, &WorkbenchStatusBar::EqClickCb, LV_EVENT_CLICKED, this);

    BuildHeadphonesIcon();

    sdIcon_ = lv_label_create(rightCluster_);
    lv_label_set_text(sdIcon_, LV_SYMBOL_SD_CARD);
    lv_obj_set_style_text_font(sdIcon_, &lv_font_montserrat_12, LV_PART_MAIN);

    volLabel_ = lv_label_create(rightCluster_);
    lv_obj_add_style(volLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(volLabel_, &lv_font_montserrat_12, LV_PART_MAIN);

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

    chargeIcon_ = lv_label_create(batCluster);
    lv_label_set_text(chargeIcon_, LV_SYMBOL_CHARGE);
    lv_obj_set_style_text_font(chargeIcon_, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(chargeIcon_, lv_color_hex(WorkbenchColors::kSuccess), LV_PART_MAIN);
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
    lv_obj_set_style_border_color(batBox_, lv_color_hex(WorkbenchColors::kMuted), LV_PART_MAIN);
    lv_obj_set_style_border_width(batBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(batBox_, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(batBox_, 1, LV_PART_MAIN);
    lv_obj_set_scrollable(batBox_, false);

    batFill_ = lv_obj_create(batBox_);
    lv_obj_set_size(batFill_, LV_PCT(84), LV_PCT(100));
    lv_obj_set_style_bg_color(batFill_, lv_color_hex(WorkbenchColors::kSuccess), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(batFill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(batFill_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(batFill_, 1, LV_PART_MAIN);

    batNub_ = lv_obj_create(batIconWrap);
    lv_obj_set_size(batNub_, 2, 4);
    lv_obj_set_style_bg_color(batNub_, lv_color_hex(WorkbenchColors::kMuted), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(batNub_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(batNub_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(batNub_, 1, LV_PART_MAIN);
    lv_obj_set_scrollable(batNub_, false);
}

void WorkbenchStatusBar::BuildHeadphonesIcon() {
    hpWrap_ = lv_obj_create(rightCluster_);
    lv_obj_set_size(hpWrap_, 11, 10);
    lv_obj_set_style_bg_opa(hpWrap_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(hpWrap_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(hpWrap_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(hpWrap_, false);
    lv_obj_set_clickable(hpWrap_, false);

    lv_obj_t* arch = lv_obj_create(hpWrap_);
    lv_obj_set_size(arch, 9, 7);
    lv_obj_set_pos(arch, 1, 0);
    lv_obj_set_style_bg_opa(arch, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(arch, lv_color_hex(WorkbenchColors::kText), LV_PART_MAIN);
    lv_obj_set_style_border_width(arch, 1, LV_PART_MAIN);
    lv_obj_set_style_border_side(
        arch, static_cast<lv_border_side_t>(LV_BORDER_SIDE_TOP | LV_BORDER_SIDE_LEFT |
                                            LV_BORDER_SIDE_RIGHT),
        LV_PART_MAIN);
    lv_obj_set_style_radius(arch, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_all(arch, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(arch, false);

    for (int i = 0; i < 2; ++i) {
        lv_obj_t* cup = lv_obj_create(hpWrap_);
        lv_obj_set_size(cup, 2, 5);
        lv_obj_set_pos(cup, i == 0 ? 0 : 9, 4);
        lv_obj_set_style_bg_color(cup, lv_color_hex(WorkbenchColors::kText), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(cup, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(cup, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(cup, 1, LV_PART_MAIN);
        lv_obj_set_scrollable(cup, false);
    }
    lv_obj_set_hidden(hpWrap_, true);
}

void WorkbenchStatusBar::ApplyProfile(const core::DisplayProfile& profile) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    isNarrow_ = (profile.width <= 320U);
    lv_obj_set_height(root_, isQvga ? 20 : 26);
    lv_obj_set_style_pad_hor(root_, isQvga ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(root_, 0, LV_PART_MAIN);
    lv_obj_set_style_text_font(clockLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_pad_right(clockLabel_, isQvga ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(rightCluster_, isQvga ? 5 : 7, LV_PART_MAIN);
    RefreshVolVisibility();
}

void WorkbenchStatusBar::SetTitle(const std::string& title) {
    if (title == lastTitle_) {
        return;
    }
    lastTitle_ = title;
    lv_label_set_text(titleLabel_, title.c_str());
}

void WorkbenchStatusBar::SetClockText(const std::string& text) {
    if (clockLabel_ == nullptr || text == lastClock_) {
        return;
    }
    lastClock_ = text;
    lv_label_set_text(clockLabel_, text.c_str());
}

void WorkbenchStatusBar::SetPlaying(bool playing) {
    const uint32_t accentHex = theme_.AccentHex();
    if (hasPlayingState_ && isPlaying_ == playing && lastEqAccentHex_ == accentHex) {
        return;
    }
    const bool playChanged = (!hasPlayingState_ || isPlaying_ != playing);
    hasPlayingState_ = true;
    isPlaying_ = playing;
    lastEqAccentHex_ = accentHex;
    SetMiniEqColor(eqBars_, accentHex);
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
}

void WorkbenchStatusBar::SetSdMounted(bool mounted) {
    if (hasSdState_ && lastSdMounted_ == mounted) {
        return;
    }
    hasSdState_ = true;
    lastSdMounted_ = mounted;
    lv_obj_set_style_text_color(
        sdIcon_, lv_color_hex(mounted ? theme_.TextHex() : theme_.DangerTextHex()),
        LV_PART_MAIN);
}

void WorkbenchStatusBar::RefreshThemeColors() {
    if (clockLabel_ != nullptr) {
        lv_obj_set_style_text_color(clockLabel_, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
    }
    if (sdIcon_ != nullptr) {
        lv_obj_set_style_text_color(
            sdIcon_, lv_color_hex(lastSdMounted_ ? theme_.TextHex() : theme_.DangerTextHex()),
            LV_PART_MAIN);
    }
    if (volLabel_ != nullptr) {
        lv_obj_set_style_text_color(
            volLabel_, lv_color_hex(lastVol_ == 0U ? theme_.DangerTextHex() : theme_.MutedHex()),
            LV_PART_MAIN);
    }
    if (chargeIcon_ != nullptr) {
        lv_obj_set_style_text_color(chargeIcon_, lv_color_hex(theme_.SuccessTextHex()),
                                    LV_PART_MAIN);
    }
    SetMiniEqColor(eqBars_, theme_.AccentHex());
    if (hpWrap_ != nullptr) {
        const uint32_t c = theme_.TextHex();
        const uint32_t count = lv_obj_get_child_count(hpWrap_);
        for (uint32_t i = 0; i < count; ++i) {
            lv_obj_t* part = lv_obj_get_child(hpWrap_, static_cast<int32_t>(i));
            if (i == 0U) {
                lv_obj_set_style_border_color(part, lv_color_hex(c), LV_PART_MAIN);
            } else {
                lv_obj_set_style_bg_color(part, lv_color_hex(c), LV_PART_MAIN);
            }
        }
    }
    RefreshRestPillStyle();
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetBatteryPercent(uint8_t percent) {
    const uint8_t clamped = std::min<uint8_t>(percent, 100U);
    if (lastBat_ == clamped) {
        return;
    }
    lastBat_ = clamped;
    RefreshRestPillStyle();
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetBatteryCharging(bool charging) {
    if (hasChargingState_ && batteryCharging_ == charging) {
        return;
    }
    hasChargingState_ = true;
    batteryCharging_ = charging;
    RefreshRestPillStyle();
    RefreshBatteryVisual();
}

void WorkbenchStatusBar::SetHeadphonesConnected(bool connected) {
    if (hasHeadphonesState_ && headphonesConnected_ == connected) {
        return;
    }
    hasHeadphonesState_ = true;
    headphonesConnected_ = connected;
    if (hpWrap_ != nullptr) {
        lv_obj_set_hidden(hpWrap_, !connected);
    }
}

void WorkbenchStatusBar::RefreshBatteryVisual() {
    const uint8_t pct = (lastBat_ == 255U) ? 84U : lastBat_;
    const bool low = (!batteryCharging_ && pct < 20U);
    const bool mid = (!batteryCharging_ && !low && pct < 60U);

    const uint32_t okHex = theme_.SuccessTextHex();
    const uint32_t warnHex = theme_.WarningTextHex();
    const uint32_t fillHex = batteryCharging_ ? WorkbenchColors::kSuccess
                             : low            ? WorkbenchColors::kDanger
                             : mid            ? WorkbenchColors::kWarning
                                              : WorkbenchColors::kSuccess;
    const uint32_t frameHex = batteryCharging_ ? okHex
                              : low            ? theme_.DangerTextHex()
                                               : theme_.MutedHex();
    const uint32_t textHex = batteryCharging_ ? okHex
                             : low            ? theme_.DangerTextHex()
                             : mid            ? warnHex
                                              : theme_.TextHex();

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

void WorkbenchStatusBar::SetVolumePercent(uint8_t percent) {
    const uint8_t clamped = std::min<uint8_t>(percent, 100U);
    if (lastVol_ == clamped) {
        return;
    }
    lastVol_ = clamped;
    if (clamped == 0U) {
        lv_label_set_text(volLabel_, LV_SYMBOL_MUTE);
        lv_obj_set_style_text_color(volLabel_, lv_color_hex(theme_.DangerTextHex()),
                                    LV_PART_MAIN);
        return;
    }
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(clamped));
    lv_label_set_text(volLabel_, buf);
    lv_obj_set_style_text_color(volLabel_, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
}

void WorkbenchStatusBar::SetVisible(bool visible) {
    lv_obj_set_hidden(root_, !visible);
}

void WorkbenchStatusBar::SetStatusVisibility(bool showBatteryPct, bool showSd, bool showVolume) {
    showVolumePref_ = showVolume;
    if (batLabel_ != nullptr) {
        lv_obj_set_hidden(batLabel_, !showBatteryPct);
    }
    if (sdIcon_ != nullptr) {
        lv_obj_set_hidden(sdIcon_, !showSd);
    }
    RefreshVolVisibility();
}

void WorkbenchStatusBar::SetRestTimerText(const std::string& text, bool paused) {
    const bool show = !text.empty();
    const uint32_t accentHex = theme_.AccentHex();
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
}

void WorkbenchStatusBar::RefreshVolVisibility() {
    if (volLabel_ == nullptr) {
        return;
    }
    // Hide Vol% when rest pill is shown on 320px-wide presets (both QVGA and Compact).
    const bool hide = !showVolumePref_ || (isNarrow_ && restVisible_);
    lv_obj_set_hidden(volLabel_, hide);
}

void WorkbenchStatusBar::RefreshRestPillStyle() {
    if (restPill_ == nullptr || restLabel_ == nullptr) {
        return;
    }
    const uint32_t accentHex = theme_.AccentHex();
    lastRestAccentHex_ = accentHex;
    const uint32_t bgHex = restPaused_ ? (theme_.IsLightMode() ? 0xE2E8F0U : 0x1E293BU)
                                       : theme_.AccentSoftHex();
    const uint32_t fgHex = restPaused_ ? theme_.MutedHex() : theme_.AccentTextHex();
    const uint32_t borderHex = restPaused_ ? theme_.BorderHex() : accentHex;
    lv_obj_set_style_bg_color(restPill_, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(restPill_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(restPill_, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(restPill_, restPaused_ ? 64U : LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_color(restLabel_, lv_color_hex(fgHex), LV_PART_MAIN);
}

void WorkbenchStatusBar::EqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchStatusBar*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->isPlaying_) {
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
