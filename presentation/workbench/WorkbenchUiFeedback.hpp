#pragma once

#include "common/components/IUiFeedback.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::presentation {

// Adapts the Modern Workbench overlay widgets (Toast, VolumeHud, HardwareBanner, LoadingOverlay)
// to IUiFeedback.
class WorkbenchUiFeedback final : public IUiFeedback {
public:
    WorkbenchUiFeedback(WorkbenchToast& toast, WorkbenchVolumeHud& volHud,
                        WorkbenchLoadingOverlay& loading)
        : toast_(toast), volHud_(volHud), loading_(loading) {}

    void ShowToast(const std::string& message, FeedbackKind kind,
                   uint32_t durationMs = 2400) override {
        toast_.Show(message, MapKind(kind), durationMs);
    }

    void ShowToastDetail(const std::string& title, const std::string& detail, FeedbackKind kind,
                         uint32_t durationMs = 2500) override {
        toast_.ShowDetail(title, detail, MapKind(kind), durationMs);
    }

    void HideToast() override { toast_.Hide(); }

    void ShowVolumeHud(uint8_t percent, const core::DisplayProfile& profile) override {
        volHud_.Show(percent, profile);
    }

    void ShowVolumeHud(uint8_t percent, bool headphones, bool atLimit,
                       const core::DisplayProfile& profile) override {
        volHud_.ShowVolume(percent, headphones, atLimit, profile);
    }

    void ShowChargingHud(uint8_t percent, const core::DisplayProfile& profile) override {
        volHud_.ShowCharging(percent, profile);
    }

    void ShowChargingHud(uint8_t percent, bool batterySaverOn,
                         const core::DisplayProfile& profile) override {
        volHud_.ShowCharging(percent, batterySaverOn, profile);
    }

    void ShowLowBatteryHud(uint8_t percent, const core::DisplayProfile& profile) override {
        volHud_.ShowLowBattery(percent, profile);
    }

    void ShowHeadphonesHud(bool connected, const std::string& detail,
                           const core::DisplayProfile& profile) override {
        volHud_.ShowHeadphones(connected, detail, profile);
    }

    void ShowSdHud(const std::string& title, const std::string& detail, FeedbackKind kind,
                   const core::DisplayProfile& profile) override {
        uint32_t colorHex = WorkbenchColors::kSuccess;
        if (kind == FeedbackKind::Warning) {
            colorHex = WorkbenchColors::kWarning;
        } else if (kind == FeedbackKind::Error) {
            colorHex = WorkbenchColors::kDanger;
        } else if (kind == FeedbackKind::Info) {
            colorHex = WorkbenchColors::kMuted;
        }
        volHud_.ShowSdStatus(title, detail, colorHex, kind == FeedbackKind::Success, profile);
    }

    void HideVolumeHud() override { volHud_.Hide(); }

    void ShowLoadingIndeterminate(const std::string& title, const std::string& detail,
                                  const core::DisplayProfile& profile) override {
        loading_.ShowIndeterminate(title, detail, profile);
    }

    void ShowLoadingProgress(const std::string& title, const std::string& detail, uint8_t percent,
                             const core::DisplayProfile& profile) override {
        loading_.ShowProgress(title, detail, percent, profile);
    }

    void UpdateLoadingProgress(uint8_t percent, const std::string& detail) override {
        loading_.UpdateProgress(percent, detail);
    }

    void HideLoading() override { loading_.Hide(); }
    bool IsLoadingVisible() const override { return loading_.IsVisible(); }

private:
    static ToastKind MapKind(FeedbackKind kind) {
        if (kind == FeedbackKind::Success) {
            return ToastKind::Success;
        }
        if (kind == FeedbackKind::Warning) {
            return ToastKind::Warning;
        }
        if (kind == FeedbackKind::Error) {
            return ToastKind::Error;
        }
        return ToastKind::Info;
    }

    WorkbenchToast& toast_;
    WorkbenchVolumeHud& volHud_;
    WorkbenchLoadingOverlay& loading_;
};

}  // namespace player::presentation
