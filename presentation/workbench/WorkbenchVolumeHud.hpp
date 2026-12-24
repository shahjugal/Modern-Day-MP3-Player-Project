#pragma once

#include <lvgl.h>

#include <cstdint>
#include <memory>
#include <string>

#include "core/DisplayProfile.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation {

// Two non-overlapping system overlays:
// 1. Left-edge iOS vertical Volume capsule (Option 1A): auto-switches Speaker/Headphones/Mute
//    SDF glyphs, collapses after 0.7s idle to an 8px bezel strip, then slides off-edge.
// 2. Top-center Hardware Banner: compact Dynamic-Island capsule on QVGA (Option 2A) and
//    taller AirPods-style card with glowing icon badge / battery ring on Compact/Standard/Wide
//    (Option 2B) for Headphones, Charging, Low Battery, and microSD events.
class WorkbenchVolumeHud {
public:
    WorkbenchVolumeHud(lv_obj_t* screenRoot, WorkbenchTheme& theme);
    ~WorkbenchVolumeHud();

    WorkbenchVolumeHud(const WorkbenchVolumeHud&) = delete;
    WorkbenchVolumeHud& operator=(const WorkbenchVolumeHud&) = delete;

    void Show(uint8_t volumePercent, const core::DisplayProfile& profile,
              uint32_t holdMs = 850U);
    void ShowVolume(uint8_t volumePercent, bool headphonesConnected, bool atLimit,
                    const core::DisplayProfile& profile, uint32_t holdMs = 850U);
    void ShowCharging(uint8_t batteryPercent, const core::DisplayProfile& profile,
                      uint32_t holdMs = 2000U);
    void ShowCharging(uint8_t batteryPercent, bool batterySaverOn,
                      const core::DisplayProfile& profile, uint32_t holdMs = 2000U);
    void ShowLowBattery(uint8_t batteryPercent, const core::DisplayProfile& profile,
                        uint32_t holdMs = 2200U);
    void ShowHeadphones(bool connected, const std::string& detail,
                        const core::DisplayProfile& profile, uint32_t holdMs = 2000U);
    void ShowSdStatus(const std::string& title, const std::string& detail, uint32_t colorHex,
                      bool okDot, const core::DisplayProfile& profile, uint32_t holdMs = 2100U);
    void Hide();

private:
    void BuildVolumeCapsule(lv_obj_t* screenRoot);
    void BuildHardwareBanner(lv_obj_t* screenRoot);
    void StopVolumeTimersAndAnims();
    void StopBannerTimersAndAnims();
    void StartVolumeCollapse();
    void StartVolumeExit();
    void StartBannerExit();
    void PresentBanner(const core::DisplayProfile& profile, MediaIcon icon, uint32_t accentHex,
                       const std::string& title, const std::string& detail,
                       const std::string& rightTag, bool useBatteryRing, uint8_t batteryPct,
                       bool showDot, uint32_t holdMs);

    static void VolHoldTimerCb(lv_timer_t* timer);
    static void VolSlimTimerCb(lv_timer_t* timer);
    static void VolHideDoneCb(lv_anim_t* anim);
    static void BannerHoldTimerCb(lv_timer_t* timer);
    static void BannerHideDoneCb(lv_anim_t* anim);
    static void OpaExecCb(void* obj, int32_t value);
    static void PosXExecCb(void* obj, int32_t value);
    static void BarHeightExecCb(void* obj, int32_t value);
    static void ArcValExecCb(void* obj, int32_t value);

    WorkbenchTheme& theme_;
    lv_obj_t* screenRoot_ = nullptr;

    // Left-edge vertical volume capsule (1A)
    lv_obj_t* volCapsule_ = nullptr;
    lv_obj_t* volFill_ = nullptr;
    lv_obj_t* volPctLbl_ = nullptr;
    lv_obj_t* volIcon_ = nullptr;
    lv_timer_t* volHoldTimer_ = nullptr;
    lv_timer_t* volSlimTimer_ = nullptr;
    int32_t volMarginX_ = 8;
    int32_t volExpandedW_ = 34;
    int32_t volHeight_ = 158;
    bool volExpandedVisible_ = false;
    uint8_t lastVolPct_ = 0;

    // Top-center hardware banner (2A QVGA / 2B Compact, Standard, Wide)
    lv_obj_t* hwBanner_ = nullptr;
    lv_obj_t* bannerBlurImg_ = nullptr;
    lv_timer_t* bannerHoldTimer_ = nullptr;
    struct BlurStorage;
    std::unique_ptr<BlurStorage> bannerBlurBuf_;
};

}  // namespace player::presentation
