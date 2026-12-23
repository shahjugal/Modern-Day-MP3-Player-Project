#pragma once

#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"

namespace player::presentation {

enum class FeedbackKind {
    Info,
    Success,
    Error,
};

// Theme-agnostic transient feedback overlay interface (toast, volume/charge HUD, loading dialog).
// Allows Classic UI mode to run via NullUiFeedback without coupling shell helpers to Modern widgets.
class IUiFeedback {
public:
    virtual ~IUiFeedback() = default;

    virtual void ShowToast(const std::string& message, FeedbackKind kind, uint32_t durationMs = 2400) = 0;
    virtual void HideToast() = 0;

    virtual void ShowVolumeHud(uint8_t percent, const core::DisplayProfile& profile) = 0;
    virtual void ShowChargingHud(uint8_t percent, const core::DisplayProfile& profile) = 0;
    virtual void HideVolumeHud() = 0;

    virtual void ShowLoadingIndeterminate(const std::string& title, const std::string& detail,
                                          const core::DisplayProfile& profile) = 0;
    virtual void ShowLoadingProgress(const std::string& title, const std::string& detail,
                                     uint8_t percent, const core::DisplayProfile& profile) = 0;
    virtual void UpdateLoadingProgress(uint8_t percent, const std::string& detail) = 0;
    virtual void HideLoading() = 0;
    virtual bool IsLoadingVisible() const = 0;
};

// No-op feedback implementation used when Classic UI is active or overlays are suppressed.
class NullUiFeedback final : public IUiFeedback {
public:
    void ShowToast(const std::string&, FeedbackKind, uint32_t) override {}
    void HideToast() override {}
    void ShowVolumeHud(uint8_t, const core::DisplayProfile&) override {}
    void ShowChargingHud(uint8_t, const core::DisplayProfile&) override {}
    void HideVolumeHud() override {}
    void ShowLoadingIndeterminate(const std::string&, const std::string&,
                                  const core::DisplayProfile&) override {}
    void ShowLoadingProgress(const std::string&, const std::string&, uint8_t,
                             const core::DisplayProfile&) override {}
    void UpdateLoadingProgress(uint8_t, const std::string&) override {}
    void HideLoading() override {}
    bool IsLoadingVisible() const override { return false; }
};

}  // namespace player::presentation
