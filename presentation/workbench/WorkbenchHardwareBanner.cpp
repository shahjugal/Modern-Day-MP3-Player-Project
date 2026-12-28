#include "workbench/WorkbenchVolumeHud.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchOverlaySurface.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchVolumeHudHelpers.hpp"

namespace player::presentation {
using namespace vol_hud;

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
