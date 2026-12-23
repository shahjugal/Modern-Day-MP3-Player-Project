#pragma once

#include "common/components/IUiFeedback.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"

namespace player::presentation {

// Adapts the Modern Workbench overlay widgets (Toast, VolumeHud, LoadingOverlay) to IUiFeedback.
class WorkbenchUiFeedback final : public IUiFeedback {
public:
    WorkbenchUiFeedback(WorkbenchToast& toast, WorkbenchVolumeHud& volHud,
                        WorkbenchLoadingOverlay& loading)
        : toast_(toast), volHud_(volHud), loading_(loading) {}

    void ShowToast(const std::string& message, FeedbackKind kind,
                   uint32_t durationMs = 2400) override {
        ToastKind mapped = ToastKind::Info;
        if (kind == FeedbackKind::Success) {
            mapped = ToastKind::Success;
        } else if (kind == FeedbackKind::Error) {
            mapped = ToastKind::Error;
        }
        toast_.Show(message, mapped, durationMs);
    }

    void HideToast() override { toast_.Hide(); }

    void ShowVolumeHud(uint8_t percent, const core::DisplayProfile& profile) override {
        volHud_.Show(percent, profile);
    }

    void ShowChargingHud(uint8_t percent, const core::DisplayProfile& profile) override {
        volHud_.ShowCharging(percent, profile);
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
    WorkbenchToast& toast_;
    WorkbenchVolumeHud& volHud_;
    WorkbenchLoadingOverlay& loading_;
};

}  // namespace player::presentation
