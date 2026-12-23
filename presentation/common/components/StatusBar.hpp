#pragma once

#include <cstdint>
#include <string>

#include "common/components/IStatusBar.hpp"
#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;

namespace player::presentation {

class StatusBar final : public IStatusBar {
public:
    StatusBar(lv_obj_t* parent, Theme& theme, const core::DisplayProfile& profile);

    void ApplyProfile(const core::DisplayProfile& profile) override;
    void SetTitle(const std::string& title) override;
    void SetClockText(const std::string& text) override;
    void SetPlaying(bool playing) override;
    void SetSdMounted(bool mounted) override;
    void SetBatteryPercent(uint8_t percent) override;
    void SetBatteryCharging(bool charging) override;
    void SetHeadphonesConnected(bool connected) override;
    void SetStatusVisibility(bool showSd);
    void SetVisible(bool visible);

private:
    void BuildWidgets();
    void RefreshBatteryVisual();

    Theme& theme_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* titleLabel_ = nullptr;
    lv_obj_t* rightCluster_ = nullptr;
    lv_obj_t* playingIcon_ = nullptr;
    lv_obj_t* hpBadge_ = nullptr;
    lv_obj_t* sdBadge_ = nullptr;
    lv_obj_t* clockLabel_ = nullptr;
    lv_obj_t* batteryIcon_ = nullptr;
    std::string lastTitle_;
    std::string lastClock_;
    bool hasPlaying_ = false;
    bool lastPlaying_ = false;
    bool hasSd_ = false;
    bool lastSdMounted_ = true;
    bool hasHeadphones_ = false;
    bool lastHeadphones_ = false;
    bool hasCharging_ = false;
    bool lastCharging_ = false;
    uint8_t lastBattery_ = 255;
};

}  // namespace player::presentation
