#pragma once

#include <lvgl.h>

#include <cstdio>
#include <string>

#include "workbench/WorkbenchSettingsScreen.hpp"

namespace player::presentation::wb_settings {

enum SettingsActionId {
    kActBrightStep = 1,
    kActVolStep = 2,
    kActSleepTimeout = 3,
    kActSleepNow = 4,
    kActSetAccent = 5,
    kActToggleGif = 6,
    kActRebuildCache = 7,
    kActToggleUiStyle = 8,
    kActExportLogs = 9,
    kActCycleLogLevel = 10,
    kActClearCache = 11,
    kActClearLogs = 12,
    kActCycleWallpaper = 13,
    kActToggleSurface = 14,
    kActMusicSeekStep = 15,
    kActMusicAutoPlay = 16,
    kActWorkoutRest = 17,
    kActWorkoutUnit = 18,
    kActWorkoutExportFmt = 19,
    kActToggleColorMode = 20,
    kActCyclePlayerLayout = 21,
    kActToggleExpGaussian = 22,
    kActToggleClock24h = 23,
    kActCycleTimezone = 24,
    kActStepClockOffset = 25,
    kActToggleLargeText = 26,
    kActToggleRotation = 27,
    kActToggleStatusBatPct = 28,
    kActToggleStatusSd = 29,
    kActToggleStatusVol = 30,
    kActCycleVolCap = 31,
    kActCycleVolStep = 32,
    kActCycleEq = 33,
    kActStepBalance = 34,
    kActToggleMono = 35,
    kActCycleKeyClick = 36,
    kActToggleBatSaver = 37,
    kActToggleKeepAwakeChg = 38,
    kActCycleSleepTimer = 39,
    kActCycleAutoPowerOff = 40,
    kActCycleLongPress = 41,
    kActTogglePocketLock = 42,
    kActCycleStartup = 43,
    kActToggleLogAutoPrune = 44,
    kActTogglePauseUnplug = 45,
    kActCycleCrossfade = 46,
    kActResetSettings = 47,
    kActFactoryReset = 48,
    kActToggleExpListThumbs = 49,
    kActWorkoutAutoRest = 50,
    kActWorkoutRestCues = 51,
    kActWorkoutStepKg = 52,
    kActWorkoutStepLb = 53,
    kActWorkoutRestAdjustStep = 54,
    kActWorkoutExportJson = 55,
    kActWorkoutExportCsv = 56,
    kActWorkoutOpenImport = 57,
    kActToggleReduceMotion = 58,
    kActCycleStatusBarStyle = 59,
    kActCycleStatusBarTint = 60,
};

struct SettingsBinding {
    WorkbenchSettingsScreen* screen = nullptr;
    int action = 0;
    int value = 0;
    bool isCategory = false;
};

inline void SettingsClickCb(lv_event_t* e) {
    const lv_event_code_t code = lv_event_get_code(e);
    auto* b = static_cast<SettingsBinding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->screen == nullptr) {
        return;
    }
    if (code == LV_EVENT_FOCUSED && b->isCategory) {
        b->screen->PreviewCategory(static_cast<std::size_t>(b->value));
        return;
    }
    if (code != LV_EVENT_CLICKED) {
        return;
    }
    if (b->isCategory) {
        b->screen->SelectCategory(static_cast<std::size_t>(b->value));
        return;
    }
    b->screen->HandleAction(b->action, b->value);
}

inline void SettingsDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<SettingsBinding*>(lv_event_get_user_data(e));
}

inline void AttachClick(lv_obj_t* obj, WorkbenchSettingsScreen* screen, int action, int value,
                        bool isCategory = false) {
    auto* b = new SettingsBinding{screen, action, value, isCategory};
    lv_obj_add_event_cb(obj, &SettingsClickCb, LV_EVENT_CLICKED, b);
    if (isCategory) {
        lv_obj_add_event_cb(obj, &SettingsClickCb, LV_EVENT_FOCUSED, b);
    }
    lv_obj_add_event_cb(obj, &SettingsDeleteCb, LV_EVENT_DELETE, b);
}

inline lv_obj_t* MakeRow(lv_obj_t* parent, int32_t colGap) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, colGap, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);
    return row;
}

inline std::string MakePercentText(uint8_t val) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(val));
    return buf;
}

}  // namespace player::presentation::wb_settings
