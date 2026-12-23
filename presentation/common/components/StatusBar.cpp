#include "common/components/StatusBar.hpp"

#include <lvgl.h>

namespace player::presentation {

namespace {

struct StatusBarLayoutSpec {
    int16_t padHor;
    int16_t itemGap;
    int16_t badgePadHor;
    int16_t badgePadVer;
};

StatusBarLayoutSpec LayoutSpecFor(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return StatusBarLayoutSpec{10, 6, 5, 1};
        case core::LayoutClass::Compact:
            return StatusBarLayoutSpec{12, 8, 6, 2};
        case core::LayoutClass::Standard:
            return StatusBarLayoutSpec{16, 10, 7, 2};
        case core::LayoutClass::Wide:
            return StatusBarLayoutSpec{24, 14, 9, 3};
    }
    return StatusBarLayoutSpec{16, 10, 7, 2};
}

const char* BatterySymbolFor(uint8_t percent) {
    if (percent >= 85) {
        return LV_SYMBOL_BATTERY_FULL;
    }
    if (percent >= 60) {
        return LV_SYMBOL_BATTERY_3;
    }
    if (percent >= 35) {
        return LV_SYMBOL_BATTERY_2;
    }
    if (percent >= 15) {
        return LV_SYMBOL_BATTERY_1;
    }
    return LV_SYMBOL_BATTERY_EMPTY;
}

}  // namespace

StatusBar::StatusBar(lv_obj_t* parent, Theme& theme, const core::DisplayProfile& profile)
    : theme_(theme) {
    root_ = lv_obj_create(parent);
    BuildWidgets();
    ApplyProfile(profile);
    SetTitle("Home");
    SetClockText("14:25");
    SetPlaying(false);
    SetSdMounted(true);
    SetHeadphonesConnected(false);
    SetBatteryCharging(false);
    SetBatteryPercent(85);
}

void StatusBar::BuildWidgets() {
    lv_obj_set_width(root_, LV_PCT(100));
    lv_obj_add_style(root_, theme_.Bar(), LV_PART_MAIN);
    lv_obj_set_style_border_side(root_, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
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
    lv_obj_set_style_pad_right(titleLabel_, 8, LV_PART_MAIN);

    rightCluster_ = lv_obj_create(root_);
    lv_obj_set_size(rightCluster_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(rightCluster_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(rightCluster_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(rightCluster_, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(rightCluster_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rightCluster_, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(rightCluster_, false);

    playingIcon_ = lv_label_create(rightCluster_);
    lv_label_set_text(playingIcon_, LV_SYMBOL_PLAY);
    lv_obj_add_style(playingIcon_, theme_.AccentText(), LV_PART_MAIN);

    hpBadge_ = lv_label_create(rightCluster_);
    lv_label_set_text(hpBadge_, "HP");
    lv_obj_add_style(hpBadge_, theme_.Pill(), LV_PART_MAIN);
    lv_obj_set_hidden(hpBadge_, true);

    sdBadge_ = lv_label_create(rightCluster_);
    lv_label_set_text(sdBadge_, "SD");
    lv_obj_add_style(sdBadge_, theme_.Pill(), LV_PART_MAIN);

    batteryIcon_ = lv_label_create(rightCluster_);
    lv_obj_add_style(batteryIcon_, theme_.LabelPrimary(), LV_PART_MAIN);
}

void StatusBar::ApplyProfile(const core::DisplayProfile& profile) {
    const SpacingMetrics& spacing = theme_.Tokens().spacing;
    const StatusBarLayoutSpec spec = LayoutSpecFor(profile.layoutClass);
    const lv_font_t* titleFont = theme_.FontFor(FontRole::Title);
    const lv_font_t* metaFont = theme_.FontFor(FontRole::Meta);

    lv_obj_set_height(root_, spacing.headerHeight);
    lv_obj_set_style_pad_hor(root_, spec.padHor, LV_PART_MAIN);
    lv_obj_set_style_pad_column(rightCluster_, spec.itemGap, LV_PART_MAIN);

    lv_obj_set_style_text_font(clockLabel_, metaFont, LV_PART_MAIN);
    lv_obj_set_style_pad_right(clockLabel_, spec.itemGap, LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel_, titleFont, LV_PART_MAIN);
    lv_obj_set_style_text_font(playingIcon_, metaFont, LV_PART_MAIN);
    lv_obj_set_style_text_font(hpBadge_, metaFont, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(hpBadge_, spec.badgePadHor, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(hpBadge_, spec.badgePadVer, LV_PART_MAIN);
    lv_obj_set_style_text_font(sdBadge_, metaFont, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(sdBadge_, spec.badgePadHor, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(sdBadge_, spec.badgePadVer, LV_PART_MAIN);
    lv_obj_set_style_text_font(batteryIcon_, metaFont, LV_PART_MAIN);
}

void StatusBar::SetTitle(const std::string& title) {
    if (title == lastTitle_) {
        return;
    }
    lastTitle_ = title;
    lv_label_set_text(titleLabel_, title.c_str());
}

void StatusBar::SetClockText(const std::string& text) {
    if (text == lastClock_) {
        return;
    }
    lastClock_ = text;
    lv_label_set_text(clockLabel_, text.c_str());
}

void StatusBar::SetPlaying(bool playing) {
    if (hasPlaying_ && lastPlaying_ == playing) {
        return;
    }
    hasPlaying_ = true;
    lastPlaying_ = playing;
    lv_obj_set_hidden(playingIcon_, !playing);
}

void StatusBar::SetSdMounted(bool mounted) {
    if (hasSd_ && lastSdMounted_ == mounted) {
        return;
    }
    hasSd_ = true;
    lastSdMounted_ = mounted;
    lv_obj_set_style_opa(sdBadge_, static_cast<lv_opa_t>(mounted ? LV_OPA_COVER : LV_OPA_40),
                         LV_PART_MAIN);
}

void StatusBar::SetBatteryPercent(uint8_t percent) {
    if (lastBattery_ == percent) {
        return;
    }
    lastBattery_ = percent;
    RefreshBatteryVisual();
}

void StatusBar::SetBatteryCharging(bool charging) {
    if (hasCharging_ && lastCharging_ == charging) {
        return;
    }
    hasCharging_ = true;
    lastCharging_ = charging;
    RefreshBatteryVisual();
}

void StatusBar::SetHeadphonesConnected(bool connected) {
    if (hasHeadphones_ && lastHeadphones_ == connected) {
        return;
    }
    hasHeadphones_ = true;
    lastHeadphones_ = connected;
    if (hpBadge_ != nullptr) {
        lv_obj_set_hidden(hpBadge_, !connected);
    }
}

void StatusBar::RefreshBatteryVisual() {
    const uint8_t pct = (lastBattery_ == 255U) ? 85U : lastBattery_;
    if (lastCharging_) {
        std::string txt(LV_SYMBOL_CHARGE);
        txt += " ";
        txt += BatterySymbolFor(pct);
        lv_label_set_text(batteryIcon_, txt.c_str());
        lv_obj_set_style_text_color(batteryIcon_, lv_color_hex(0x2EE58BU), LV_PART_MAIN);
        return;
    }
    lv_label_set_text(batteryIcon_, BatterySymbolFor(pct));
    if (pct < 20U) {
        lv_obj_set_style_text_color(batteryIcon_, lv_color_hex(0xF05252U), LV_PART_MAIN);
    } else {
        lv_obj_set_style_text_color(batteryIcon_, lv_color_hex(theme_.Tokens().colors.textPrimary),
                                    LV_PART_MAIN);
    }
}

void StatusBar::SetVisible(bool visible) {
    lv_obj_set_hidden(root_, !visible);
}

void StatusBar::SetStatusVisibility(bool showSd) {
    if (sdBadge_ != nullptr) {
        lv_obj_set_hidden(sdBadge_, !showSd);
    }
}

}  // namespace player::presentation
