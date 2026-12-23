#pragma once

#include <lvgl.h>

#include <cstdint>

#include "core/DisplayProfile.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation {

// Top-center floating volume pill (Dynamic-Island style) that auto-fades out
// smoothly after inactivity and displays a red mute state at 0%.
class WorkbenchVolumeHud {
public:
    WorkbenchVolumeHud(lv_obj_t* screenRoot, WorkbenchTheme& theme);
    ~WorkbenchVolumeHud();

    WorkbenchVolumeHud(const WorkbenchVolumeHud&) = delete;
    WorkbenchVolumeHud& operator=(const WorkbenchVolumeHud&) = delete;

    void Show(uint8_t volumePercent, const core::DisplayProfile& profile,
              uint32_t holdMs = 1300U);
    void ShowCharging(uint8_t batteryPercent, const core::DisplayProfile& profile,
                      uint32_t holdMs = 1500U);
    void Hide();

private:
    void PresentPill(const core::DisplayProfile& profile, uint8_t percent, uint32_t borderHex,
                     lv_opa_t borderOpa, const char* symbol, uint32_t iconHex, uint32_t barHex,
                     const char* valueText, uint32_t textHex, uint32_t holdMs);
    void StartFadeOut();
    static void HoldTimerCb(lv_timer_t* timer);
    static void FadeExecCb(void* obj, int32_t value);
    static void FadeDoneCb(lv_anim_t* anim);

    WorkbenchTheme& theme_;
    lv_obj_t* pill_ = nullptr;
    lv_obj_t* iconLbl_ = nullptr;
    lv_obj_t* bar_ = nullptr;
    lv_obj_t* valueLbl_ = nullptr;
    lv_timer_t* holdTimer_ = nullptr;
};

}  // namespace player::presentation