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
namespace {

uint32_t ResolveLightTagColor(const WorkbenchTheme& theme, uint32_t accentHex) {
    if (accentHex == theme.AccentHex()) {
        return theme.AccentTextHex();
    }
    if (accentHex == WorkbenchColors::kSuccess) {
        return theme.SuccessTextHex();
    }
    if (accentHex == WorkbenchColors::kWarning) {
        return theme.WarningTextHex();
    }
    if (accentHex == WorkbenchColors::kDanger) {
        return theme.DangerTextHex();
    }
    return theme.MutedHex();
}

void CreateStatusDot(lv_obj_t* parent, int32_t sizePx, uint32_t colorHex) {
    lv_obj_t* dot = lv_obj_create(parent);
    lv_obj_set_size(dot, sizePx, sizePx);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(dot, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(dot, false);
    lv_obj_set_clickable(dot, false);
}

void BuildQvgaBannerContent(lv_obj_t* banner, const WorkbenchTheme& theme, MediaIcon icon,
                            uint32_t accentHex, const std::string& title,
                            const std::string& rightTag, bool useBatteryRing, uint8_t batteryPct,
                            bool showDot, bool light) {
    // Option 2A: Compact Dynamic-Island single-line pill on QVGA (320x240).
    lv_obj_set_size(banner, LV_SIZE_CONTENT, 30);
    lv_obj_set_style_max_width(banner, 244, LV_PART_MAIN);
    lv_obj_set_style_radius(banner, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(banner, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(banner, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(banner, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(banner, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(banner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    CreateGlowBadge(banner, icon, accentHex, 22, 16, 10, light);

    lv_obj_t* titleLabel = lv_label_create(banner);
    lv_label_set_text(titleLabel, title.c_str());
    lv_obj_set_style_text_color(titleLabel, lv_color_hex(theme.TextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_label_set_long_mode(titleLabel, LV_LABEL_LONG_DOT);

    if (showDot) {
        CreateStatusDot(banner, 6, accentHex);
    }
    if (!rightTag.empty()) {
        const uint32_t tagHex = light ? ResolveLightTagColor(theme, accentHex) : accentHex;
        lv_obj_t* tagLabel = lv_label_create(banner);
        lv_label_set_text(tagLabel, rightTag.c_str());
        lv_obj_set_style_text_color(tagLabel, lv_color_hex(tagHex), LV_PART_MAIN);
        lv_obj_set_style_text_font(tagLabel, theme.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
    }
    if (useBatteryRing) {
        lv_obj_t* strip = lv_obj_create(banner);
        lv_obj_set_ignore_layout(strip, true);
        const int32_t widthPct = std::max<int32_t>(12, static_cast<int32_t>(batteryPct));
        lv_obj_set_size(strip, LV_PCT(widthPct), 2);
        lv_obj_align(strip, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        lv_obj_set_style_bg_color(strip, lv_color_hex(accentHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(strip, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(strip, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(strip, false);
        lv_obj_set_clickable(strip, false);
    }
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 24);
}

void CreateBatteryRing(lv_obj_t* banner, const WorkbenchTheme& theme, uint32_t accentHex,
                       uint8_t batteryPct, bool light, lv_anim_exec_xcb_t arcExecCb) {
    lv_obj_t* ringWrap = lv_obj_create(banner);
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
    lv_obj_set_style_arc_color(arc, lv_color_hex(light ? 0xCBD5E1U : 0x2B3345U), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(accentHex), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    const int32_t clampedPct = std::min<int32_t>(batteryPct, 100);
    if (motion::IsEnabled()) {
        lv_arc_set_value(arc, 0);
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, arc);
        lv_anim_set_exec_cb(&anim, arcExecCb);
        lv_anim_set_values(&anim, 0, clampedPct);
        lv_anim_set_duration(&anim, 260U);
        lv_anim_set_path_cb(&anim, &motion::EaseOutCubic);
        lv_anim_start(&anim);
    } else {
        lv_arc_set_value(arc, clampedPct);
    }

    lv_obj_t* pctLbl = lv_label_create(ringWrap);
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(clampedPct));
    lv_label_set_text(pctLbl, buf);
    lv_obj_set_style_text_color(pctLbl, lv_color_hex(theme.TextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(pctLbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(pctLbl);
}

void BuildCardBannerContent(lv_obj_t* banner, const WorkbenchTheme& theme, MediaIcon icon,
                            uint32_t accentHex, const std::string& title, const std::string& detail,
                            bool useBatteryRing, uint8_t batteryPct, bool showDot, bool isWide,
                            bool light, lv_anim_exec_xcb_t arcExecCb) {
    // Option 2B: Taller AirPods-style floating card on Compact / Standard / Wide.
    const int32_t cardWidth = isWide ? 292 : 254;
    lv_obj_set_size(banner, cardWidth, 64);
    lv_obj_set_style_radius(banner, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(banner, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(banner, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_column(banner, 11, LV_PART_MAIN);
    lv_obj_set_flex_flow(banner, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(banner, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (useBatteryRing) {
        CreateBatteryRing(banner, theme, accentHex, batteryPct, light, arcExecCb);
    } else {
        CreateGlowBadge(banner, icon, accentHex, 42, 34, 19, light);
    }

    lv_obj_t* textCol = lv_obj_create(banner);
    lv_obj_set_size(textCol, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(textCol, 1);
    lv_obj_set_style_bg_opa(textCol, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(textCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(textCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(textCol, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(textCol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(textCol, false);
    lv_obj_set_clickable(textCol, false);

    lv_obj_t* titleLabel = lv_label_create(textCol);
    lv_label_set_text(titleLabel, title.c_str());
    lv_obj_set_width(titleLabel, LV_PCT(100));
    lv_label_set_long_mode(titleLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(titleLabel, lv_color_hex(theme.TextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_14, LV_PART_MAIN);

    if (!detail.empty()) {
        lv_obj_t* detailLabel = lv_label_create(textCol);
        lv_label_set_text(detailLabel, detail.c_str());
        lv_obj_set_width(detailLabel, LV_PCT(100));
        lv_label_set_long_mode(detailLabel, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_color(detailLabel, lv_color_hex(theme.MutedHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(detailLabel, &lv_font_montserrat_10, LV_PART_MAIN);
    }

    if (showDot) {
        CreateStatusDot(banner, 8, accentHex);
    }
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 34);
}

}  // namespace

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
        BuildQvgaBannerContent(hwBanner_, theme_, icon, accentHex, title, rightTag, useBatteryRing,
                               batteryPct, showDot, light);
    } else {
        BuildCardBannerContent(hwBanner_, theme_, icon, accentHex, title, detail, useBatteryRing,
                               batteryPct, showDot, isWide, light, &ArcValExecCb);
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
