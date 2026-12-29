#include "workbench/WorkbenchSettingsInternal.hpp"

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_settings;

void WorkbenchSettingsScreen::AddStepperCard(const char* label, uint8_t value, int minusAction,
                                             int plusAction, lv_obj_t*& outValLbl,
                                             lv_obj_t*& outBar) {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    lv_obj_t* top = MakeRow(card, 6);
    lv_obj_t* k = lv_label_create(top);
    lv_label_set_text(k, label);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, &lv_font_montserrat_12, LV_PART_MAIN);

    outValLbl = lv_label_create(top);
    lv_label_set_text(outValLbl, MakePercentText(value).c_str());
    lv_obj_add_style(outValLbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outValLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* ctrl = MakeRow(card, 6);
    auto makeStepBtn = [this, ctrl](const char* text, int action, int delta) {
        lv_obj_t* b = lv_button_create(ctrl);
        lv_obj_add_style(b, theme_.ContentRow(), LV_PART_MAIN);
        theme_.ApplyFocusable(b);
        lv_obj_set_style_bg_color(
            b, lv_color_hex(theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt),
            LV_PART_MAIN);
        lv_obj_set_style_pad_hor(b, 9, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(b, 3, LV_PART_MAIN);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, text);
        lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
        AttachClick(b, this, action, delta);
        detailFocusables_.push_back(b);
    };

    makeStepBtn("-", minusAction, minusAction == kActBrightStep ? -10 : -5);

    outBar = lv_bar_create(ctrl);
    lv_obj_set_height(outBar, 6);
    lv_obj_set_flex_grow(outBar, 1);
    lv_obj_add_style(outBar, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(outBar, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(outBar, 0, 100);
    lv_bar_set_value(outBar, value, LV_ANIM_OFF);

    makeStepBtn("+", plusAction, plusAction == kActBrightStep ? 10 : 5);
}

void WorkbenchSettingsScreen::AddSimpleButton(const char* label, int actionId) {
    lv_obj_t* btn = lv_button_create(detailHost_);
    lv_obj_add_style(btn, theme_.ContentRow(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_style_bg_color(
        btn, lv_color_hex(theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt),
        LV_PART_MAIN);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(btn, 8, LV_PART_MAIN);
    lv_obj_t* l = lv_label_create(btn);
    lv_label_set_text(l, label);
    lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_center(l);
    AttachClick(btn, this, actionId, 0);
    detailFocusables_.push_back(btn);
}

lv_obj_t* WorkbenchSettingsScreen::AddInfoLine(lv_obj_t* parent, const char* key,
                                               const std::string& value) {
    lv_obj_t* row = MakeRow(parent, 6);
    lv_obj_t* k = lv_label_create(row);
    lv_label_set_text(k, key);
    lv_obj_add_style(k, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);

    lv_obj_t* v = lv_label_create(row);
    lv_label_set_text(v, value.c_str());
    lv_obj_add_style(v, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(v, 1);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_height(v, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_12)));
    return v;
}

void WorkbenchSettingsScreen::AddUsageCard(const char* title, const std::string& rightText,
                                           uint32_t used, uint32_t total, uint32_t fillHex,
                                           uint32_t rightHex, const char* footer,
                                           lv_obj_t** outRight, lv_obj_t** outBar,
                                           lv_obj_t** outFooter, lv_obj_t** outTitle) {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    lv_obj_t* top = MakeRow(card, 6);
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    lv_obj_t* k = lv_label_create(top);
    lv_label_set_text(k, title);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                               LV_PART_MAIN);
    lv_obj_set_flex_grow(k, 1);
    lv_label_set_long_mode(k, LV_LABEL_LONG_DOT);
    lv_obj_set_height(k, lv_font_get_line_height(isQvga ? &lv_font_montserrat_10
                                                        : &lv_font_montserrat_12));
    if (outTitle != nullptr) {
        *outTitle = k;
    }

    lv_obj_t* r = lv_label_create(top);
    lv_label_set_text(r, rightText.c_str());
    lv_obj_set_style_text_color(r, lv_color_hex(rightHex), LV_PART_MAIN);
    lv_obj_set_style_text_font(r, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                               LV_PART_MAIN);
    if (outRight != nullptr) {
        *outRight = r;
    }

    lv_obj_t* bar = lv_bar_create(card);
    lv_obj_set_size(bar, LV_PCT(100), 6);
    lv_obj_add_style(bar, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(fillHex), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, static_cast<int32_t>(std::max<uint32_t>(1, total)));
    lv_bar_set_value(bar, static_cast<int32_t>(std::min(used, total)), LV_ANIM_OFF);
    if (outBar != nullptr) {
        *outBar = bar;
    }

    if (footer != nullptr) {
        lv_obj_t* f = lv_label_create(card);
        lv_label_set_text(f, footer);
        lv_obj_add_style(f, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(f, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                                   LV_PART_MAIN);
        lv_label_set_long_mode(f, LV_LABEL_LONG_DOT);
        lv_obj_set_width(f, LV_PCT(100));
        lv_obj_set_height(f, lv_font_get_line_height(isQvga ? &lv_font_montserrat_10
                                                            : &lv_font_montserrat_12));
        if (outFooter != nullptr) {
            *outFooter = f;
        }
    }
}

void WorkbenchSettingsScreen::BuildDisplayPane() {
    AddStepperCard("Brightness", settings_.brightnessPercent, kActBrightStep, kActBrightStep,
                   brightnessLbl_, brightnessBar_);

    lv_obj_t* sleepRow = lv_button_create(detailHost_);
    theme_.ApplyContentRowButton(sleepRow, /*compact=*/true);
    lv_obj_set_size(sleepRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sleepRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sleepRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t* k = lv_label_create(sleepRow);
    lv_label_set_text(k, "Sleep Timeout");
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_t* v = lv_label_create(sleepRow);
    lv_label_set_text(v, settings_.SleepTimeoutLabel());
    lv_obj_add_style(v, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachClick(sleepRow, this, kActSleepTimeout, 0);
    detailFocusables_.push_back(sleepRow);

    AddKvActionRow("Time Format", settings_.ClockFormatText(), kActToggleClock24h);
    AddKvActionRow("Timezone", settings_.ClockTimezoneText(), kActCycleTimezone);
    AddKvActionRow("Clock Offset", settings_.ClockManualOffsetText(), kActStepClockOffset);
    AddKvActionRow("Text Size", settings_.largeText ? "Large" : "Normal", kActToggleLargeText);
    AddKvActionRow("Reduce Motion", settings_.reduceMotion ? "ON" : "OFF", kActToggleReduceMotion);
    AddKvActionRow("Screen Rotation", settings_.screenRotated ? "180\xC2\xB0" : "0\xC2\xB0",
                   kActToggleRotation);
    AddKvActionRow("Status: Battery %", settings_.showStatusBatteryPct ? "ON" : "OFF",
                   kActToggleStatusBatPct);
    AddKvActionRow("Status: SD Icon", settings_.showStatusSd ? "ON" : "OFF", kActToggleStatusSd);
    AddKvActionRow("Status: Volume %", settings_.showStatusVolume ? "ON" : "OFF",
                   kActToggleStatusVol);
    AddSimpleButton("Sleep Display Now", kActSleepNow);
}

void WorkbenchSettingsScreen::BuildPowerPane() {
    AddKvActionRow("Battery Saver (<20%)", settings_.batterySaverEnabled ? "ON" : "OFF",
                   kActToggleBatSaver);
    AddKvActionRow("Keep Awake Charging", settings_.keepAwakeCharging ? "ON" : "OFF",
                   kActToggleKeepAwakeChg);
    AddKvActionRow("Music Sleep Timer", settings_.MusicSleepTimerText(), kActCycleSleepTimer);
    AddKvActionRow("Auto Power-Off", settings_.AutoPowerOffText(), kActCycleAutoPowerOff);
    AddKvActionRow("Long-Press Time", std::to_string(settings_.longPressMs) + " ms",
                   kActCycleLongPress);
    AddKvActionRow("Pocket Key Lock", settings_.pocketKeyLock ? "ON" : "OFF", kActTogglePocketLock);
}

void WorkbenchSettingsScreen::BuildAudioPane() {
    AddStepperCard("Master Volume", settings_.volumePercent, kActVolStep, kActVolStep, volumeLbl_,
                   volumeBar_);
    AddKvActionRow("Max Volume Cap", std::to_string(settings_.maxVolumeCap) + "%", kActCycleVolCap);
    AddKvActionRow("Volume Step", std::to_string(settings_.volumeStep) + "%", kActCycleVolStep);
    AddKvActionRow("EQ Preset", core::ToString(settings_.eqPreset), kActCycleEq);
    AddKvActionRow("L / R Balance", settings_.AudioBalanceText(), kActStepBalance);
    AddKvActionRow("Mono Audio", settings_.monoAudio ? "ON" : "OFF", kActToggleMono);
    AddKvActionRow("Key Click Sound", core::ToString(settings_.keyClickSound), kActCycleKeyClick);

    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    AddInfoLine(card, "Output Mode", "I2S DAC (Sim PCM)");
}

void WorkbenchSettingsScreen::BuildAppearancePane() {
    AddKvActionRow("Theme", core::ToString(settings_.uiStyle), kActToggleUiStyle);
    AddKvActionRow("Color Mode", settings_.ColorModeText(), kActToggleColorMode);

    lv_obj_t* swatchCard = lv_obj_create(detailHost_);
    lv_obj_add_style(swatchCard, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(swatchCard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(swatchCard, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(swatchCard, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(swatchCard, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(swatchCard, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(swatchCard, false);

    lv_obj_t* title = lv_label_create(swatchCard);
    lv_label_set_text(title, "Theme Accent");
    lv_obj_add_style(title, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* wrap = lv_obj_create(swatchCard);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(wrap, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(wrap, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_column(wrap, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_scrollable(wrap, false);

    for (AccentColor acc : SettingsViewState::AllAccents()) {
        const AccentPalette pal = ThemeTokens::ResolveAccent(acc);
        const bool active = (acc == settings_.accent);
        lv_obj_t* chip = lv_button_create(wrap);
        lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(chip, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(chip, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(chip, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_column(chip, 5, LV_PART_MAIN);
        lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(
            chip, lv_color_hex(active ? pal.primary : theme_.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(
            chip, active ? static_cast<lv_opa_t>(LV_OPA_COVER) : theme_.BorderOpa(), LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            chip,
            lv_color_hex(active ? theme_.AccentSoftHex()
                                : (theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt)),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(chip, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        theme_.ApplyFocusable(chip);

        lv_obj_t* dot = lv_obj_create(chip);
        lv_obj_set_size(dot, 10, 10);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(dot, lv_color_hex(pal.primary), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
        lv_obj_set_clickable(dot, false);

        lv_obj_t* lbl = lv_label_create(chip);
        lv_label_set_text(lbl, pal.name);
        lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachClick(chip, this, kActSetAccent, static_cast<int>(acc));
        detailFocusables_.push_back(chip);
    }

    lv_obj_t* gifBtn = lv_button_create(detailHost_);
    theme_.ApplyContentRowButton(gifBtn, /*compact=*/true);
    lv_obj_set_size(gifBtn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(gifBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(gifBtn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* leftCol = lv_obj_create(gifBtn);
    lv_obj_set_size(leftCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(leftCol, 1);
    lv_obj_set_style_bg_opa(leftCol, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(leftCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(leftCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(leftCol, 1, LV_PART_MAIN);
    lv_obj_set_flex_flow(leftCol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(leftCol, false);
    lv_obj_set_clickable(leftCol, false);

    lv_obj_t* gTitle = lv_label_create(leftCol);
    lv_label_set_text(gTitle, "Animated Artwork (GIF)");
    lv_obj_add_style(gTitle, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(gTitle, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
    lv_obj_set_width(gTitle, LV_PCT(100));
    lv_label_set_long_mode(gTitle, LV_LABEL_LONG_DOT);
    lv_obj_set_height(gTitle, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_12)));

    lv_obj_t* gSub = lv_label_create(leftCol);
    lv_label_set_text(gSub, "Turn off to save battery");
    lv_obj_add_style(gSub, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(gSub, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
    lv_obj_set_width(gSub, LV_PCT(100));
    lv_label_set_long_mode(gSub, LV_LABEL_LONG_DOT);
    lv_obj_set_height(gSub, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_10)));

    lv_obj_t* gState = lv_label_create(gifBtn);
    const bool on = settings_.animatedArtworkEnabled;
    lv_label_set_text(gState, on ? "ON" : "OFF");
    lv_obj_set_style_text_color(
        gState, lv_color_hex(on ? theme_.SuccessTextHex() : theme_.WarningTextHex()),
        LV_PART_MAIN);
    lv_obj_set_style_text_font(gState, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);

    AttachClick(gifBtn, this, kActToggleGif, 0);
    detailFocusables_.push_back(gifBtn);

    AddKvActionRow("Home Wallpaper", settings_.HomeWallpaperText(), kActCycleWallpaper);
    AddKvActionRow("Player Layout", settings_.NowPlayingLayoutText(), kActCyclePlayerLayout);
    AddKvActionRow(settings_.experimentalGaussianBlur ? "Surface (3-State)" : "Surface Style",
                   settings_.SurfaceStyleText(), kActToggleSurface);
    AddKvActionRow("Status Bar Style", settings_.StatusBarStyleText(), kActCycleStatusBarStyle);
    if (settings_.statusBarStyle == core::StatusBarStyle::Tinted) {
        AddKvActionRow("Status Bar Tint", settings_.StatusBarTintText(), kActCycleStatusBarTint);
    }

    lv_obj_t* slotHint = lv_label_create(detailHost_);
    lv_label_set_text(slotHint, "Tip: Hold Enter on any Home widget or pill to customize it.");
    lv_obj_set_width(slotHint, LV_PCT(100));
    lv_label_set_long_mode(slotHint, LV_LABEL_LONG_WRAP);
    lv_obj_add_style(slotHint, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(slotHint, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(slotHint, 4, LV_PART_MAIN);
}

}  // namespace player::presentation
