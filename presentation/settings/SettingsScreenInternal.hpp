#pragma once

#include "settings/SettingsScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {

std::unique_ptr<ISettingsLayout> MakeSettingsQvgaLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsCompactLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsStandardLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsWideLayout();

inline std::unique_ptr<ISettingsLayout> CreateSettingsLayout(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return MakeSettingsQvgaLayout();
        case core::LayoutClass::Compact:
            return MakeSettingsCompactLayout();
        case core::LayoutClass::Standard:
            return MakeSettingsStandardLayout();
        case core::LayoutClass::Wide:
            return MakeSettingsWideLayout();
    }
    return MakeSettingsStandardLayout();
}

namespace settings_ui {

enum DetailActionId {
    kActionSleepTimeout = 1,
    kActionDisplayPower = 2,
    kActionCycleAccent = 3,
    kActionToggleGif = 4,
    kActionToggleUiStyle = 5,
    kActionRebuildCache = 6,
    kActionClearCache = 7,
    kActionCycleLogLevel = 8,
    kActionExportLogs = 9,
    kActionClearLogs = 10,
    kActionMusicSeekStep = 11,
    kActionMusicAutoPlay = 12,
    kActionWorkoutRest = 13,
    kActionWorkoutUnit = 14,
    kActionWorkoutExportFmt = 15,
    kActionToggleClock24h = 16,
    kActionCycleTimezone = 17,
    kActionStepClockOffset = 18,
    kActionToggleLargeText = 19,
    kActionToggleRotation = 20,
    kActionToggleStatusBatPct = 21,
    kActionToggleStatusSd = 22,
    kActionCycleVolCap = 23,
    kActionCycleVolStep = 24,
    kActionCycleEq = 25,
    kActionStepBalance = 26,
    kActionToggleMono = 27,
    kActionCycleKeyClick = 28,
    kActionToggleBatSaver = 29,
    kActionToggleKeepAwakeChg = 30,
    kActionCycleSleepTimer = 31,
    kActionCycleAutoPowerOff = 32,
    kActionCycleLongPress = 33,
    kActionTogglePocketLock = 34,
    kActionCycleStartup = 35,
    kActionToggleLogAutoPrune = 36,
    kActionTogglePauseUnplug = 37,
    kActionCycleCrossfade = 38,
    kActionResetSettings = 39,
    kActionFactoryReset = 40,
    kActionToggleExpListThumbs = 41,
};

enum SliderId {
    kSliderBrightness = 1,
    kSliderVolume = 2,
};

struct ScreenIntBinding {
    SettingsScreen* screen;
    int id;
};

inline void CategoryClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->SelectCategory(static_cast<std::size_t>(b->id));
    }
}

inline void DetailClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->HandleDetailAction(b->id);
    }
}

inline void SliderValueCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    lv_obj_t* slider = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (b != nullptr && b->screen != nullptr && slider != nullptr) {
        b->screen->HandleSliderChanged(b->id, lv_slider_get_value(slider));
    }
}

inline void BindingDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
}

inline void ApplyCleanSliderStyle(Theme& theme, lv_obj_t* slider) {
    const ColorPalette& c = theme.Tokens().colors;
    lv_obj_add_style(slider, theme.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(slider, theme.ProgressFill(), LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(slider, lv_color_hex(c.textPrimary), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 4, LV_PART_KNOB);

    lv_obj_set_style_border_color(slider, lv_color_hex(c.accent.primary),
                                  LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(slider, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(slider, 0, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(slider, 0, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

inline void AdjustAppVolumeTo(core::App& app, uint8_t targetPercent) {
    int diff = static_cast<int>(targetPercent) - static_cast<int>(app.State().volumePercent);
    while (diff >= 5) {
        app.HandleInput(platform::InputEvent::VolUp);
        diff -= 5;
    }
    while (diff <= -5) {
        app.HandleInput(platform::InputEvent::VolDown);
        diff += 5;
    }
}

}  // namespace settings_ui
}  // namespace player::presentation
