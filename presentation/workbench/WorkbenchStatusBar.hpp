#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>

#include "common/components/IStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

// Slim 26px (20px QVGA) OLED status bar matching modern_ipod_player_ui_mockup_workbench.html:
// Breadcrumb title | animated 3-bar EQ | SD icon | Volume % | Battery % + green fill bar.
class WorkbenchStatusBar final : public IStatusBar {
public:
    WorkbenchStatusBar(lv_obj_t* parent, WorkbenchTheme& theme,
                       const core::DisplayProfile& profile);
    ~WorkbenchStatusBar() override;

    void ApplyProfile(const core::DisplayProfile& profile) override;
    void SetTitle(const std::string& title) override;
    void SetClockText(const std::string& text) override;
    void SetPlaying(bool playing) override;
    void SetSdMounted(bool mounted) override;
    void SetBatteryPercent(uint8_t percent) override;
    void SetBatteryCharging(bool charging) override;
    void SetHeadphonesConnected(bool connected) override;
    void SetVolumePercent(uint8_t percent) override;
    void SetRestTimerText(const std::string& text, bool paused) override;
    void SetStatusVisibility(bool showBatteryPct, bool showSd, bool showVolume);
    void SetVisible(bool visible);
    void RefreshThemeColors();
    void SetEqClickCallback(std::function<void()> cb) { onEqClick_ = std::move(cb); }

    lv_obj_t* Root() const { return root_; }

private:
    void BuildWidgets();
    void BuildHeadphonesIcon();
    void RefreshBatteryVisual();
    void RefreshVolVisibility();
    void RefreshRestPillStyle();
    static void EqTimerCb(lv_timer_t* timer);
    static void EqClickCb(lv_event_t* e);

    WorkbenchTheme& theme_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* clockLabel_ = nullptr;
    lv_obj_t* titleLabel_ = nullptr;
    lv_obj_t* rightCluster_ = nullptr;
    lv_obj_t* restPill_ = nullptr;
    lv_obj_t* restLabel_ = nullptr;
    lv_obj_t* eqWrap_ = nullptr;
    std::array<lv_obj_t*, 3> eqBars_{};
    lv_obj_t* hpWrap_ = nullptr;
    lv_obj_t* sdIcon_ = nullptr;
    lv_obj_t* volLabel_ = nullptr;
    lv_obj_t* chargeIcon_ = nullptr;
    lv_obj_t* batLabel_ = nullptr;
    lv_obj_t* batBox_ = nullptr;
    lv_obj_t* batNub_ = nullptr;
    lv_obj_t* batFill_ = nullptr;
    lv_timer_t* eqTimer_ = nullptr;
    uint8_t eqPhase_ = 0;
    bool isPlaying_ = false;
    bool hasPlayingState_ = false;
    uint32_t lastEqAccentHex_ = 0;
    bool lastSdMounted_ = true;
    bool hasSdState_ = false;
    bool headphonesConnected_ = false;
    bool hasHeadphonesState_ = false;
    bool batteryCharging_ = false;
    bool hasChargingState_ = false;
    uint8_t lastVol_ = 255;
    uint8_t lastBat_ = 255;
    bool showVolumePref_ = true;
    bool isNarrow_ = false;
    bool restVisible_ = false;
    bool restPaused_ = false;
    bool restZeroPulsed_ = false;
    uint32_t lastRestAccentHex_ = 0;
    std::string lastRestText_;
    std::string lastTitle_;
    std::string lastClock_;
    std::function<void()> onEqClick_;
};

}  // namespace player::presentation
