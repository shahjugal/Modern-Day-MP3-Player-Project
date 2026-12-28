#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "common/components/IStatusBar.hpp"
#include "domain/settings/UserSettings.hpp"
#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_timer_t lv_timer_t;

namespace player::presentation {

// Slim 26px (20px QVGA) OLED status bar supporting Solid, Glass, Transparent (edge-to-edge),
// and Tinted (Blue / Accent / Neutral) styles with full contrast-adaptive ink & SDF icons.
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
    void SetAppearance(core::StatusBarStyle style, core::StatusBarTint tint);
    void SetScreenBackdropContext(bool transparentEligible, bool darkStage);
    void ApplyFloatingState(bool floating);
    void CaptureGlassBackdrop(lv_obj_t* contentHost, uint32_t contentSig);
    void ClearGlassBlur();
    void SetVisible(bool visible);
    void SetDisplayAwake(bool awake) { displayAwake_ = awake; }
    void RefreshThemeColors();
    void SetEqClickCallback(std::function<void()> cb) { onEqClick_ = std::move(cb); }

    lv_obj_t* Root() const { return root_; }
    bool IsFloatingTransparent() const {
        return style_ == core::StatusBarStyle::Transparent && transparentEligible_;
    }
    bool IsFloatingOverlay() const {
        return (style_ == core::StatusBarStyle::Transparent ||
                style_ == core::StatusBarStyle::Glass) &&
               transparentEligible_;
    }
    bool HasGlassBlur() const { return hasGlassBlur_; }

private:
    struct Palette {
        uint32_t bgHex = 0x070A11U;
        lv_opa_t bgOpa = LV_OPA_COVER;
        lv_opa_t bgGradOpa = LV_OPA_COVER;
        bool useGradScrim = false;
        uint32_t borderHex = 0xFFFFFFU;
        lv_opa_t borderOpa = 24U;
        uint32_t primaryHex = 0xF4F7FCU;
        uint32_t mutedHex = 0x8C96A8U;
        uint32_t eqHex = 0x22D3EEU;
        uint32_t okHex = 0x22C55EU;
        uint32_t warnHex = 0xFBBF24U;
        uint32_t dangerHex = 0xEF4444U;
        uint32_t restBgHex = 0x1E293BU;
        uint32_t restFgHex = 0xF8FAFCU;
        uint32_t restBorderHex = 0x22D3EEU;
        lv_opa_t restBorderOpa = LV_OPA_COVER;
        uint32_t restPausedBg = 0x1E293BU;
        uint32_t restPausedFg = 0x94A3B8U;
    };

    struct GlassBlurStorage;

    Palette ResolvePalette() const;
    void BuildWidgets();
    void RefreshTitleLayout();
    void RefreshBatteryVisual();
    void RefreshVolumeVisual();
    void RefreshVolVisibility();
    void RefreshRestPillStyle();
    void RefreshSdVisual();
    static void EqTimerCb(lv_timer_t* timer);
    static void EqClickCb(lv_event_t* e);

    WorkbenchTheme& theme_;
    core::StatusBarStyle style_ = core::StatusBarStyle::Solid;
    core::StatusBarTint tint_ = core::StatusBarTint::Blue;
    bool transparentEligible_ = false;
    bool darkStage_ = false;
    bool isFloating_ = false;
    bool hasGlassBlur_ = false;
    bool glassBackdropDark_ = true;
    uint32_t lastGlassSig_ = 0;
    uint32_t lastBarAccentHex_ = 0;
    bool isQvga_ = false;
    bool isCenteredTitle_ = false;
    uint16_t profileWidth_ = 480U;
    Palette pal_{};

    lv_obj_t* root_ = nullptr;
    lv_obj_t* glassBlurImg_ = nullptr;
    std::unique_ptr<GlassBlurStorage> glassBlurBuf_;
    lv_obj_t* clockLabel_ = nullptr;
    lv_obj_t* titleLabel_ = nullptr;
    lv_obj_t* rightCluster_ = nullptr;
    lv_obj_t* restPill_ = nullptr;
    lv_obj_t* restLabel_ = nullptr;
    lv_obj_t* eqWrap_ = nullptr;
    std::array<lv_obj_t*, 3> eqBars_{};
    lv_obj_t* hpIcon_ = nullptr;
    lv_obj_t* sdWrap_ = nullptr;
    lv_obj_t* sdIcon_ = nullptr;
    lv_obj_t* sdWarnLbl_ = nullptr;
    lv_obj_t* volWrap_ = nullptr;
    lv_obj_t* muteIcon_ = nullptr;
    lv_obj_t* volLabel_ = nullptr;
    lv_obj_t* chargeIcon_ = nullptr;
    lv_obj_t* batLabel_ = nullptr;
    lv_obj_t* batBox_ = nullptr;
    lv_obj_t* batNub_ = nullptr;
    lv_obj_t* batFill_ = nullptr;
    lv_timer_t* eqTimer_ = nullptr;
    uint8_t eqPhase_ = 0;
    bool isPlaying_ = false;
    bool displayAwake_ = true;
    bool hasPlayingState_ = false;
    uint32_t lastEqHex_ = 0;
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
