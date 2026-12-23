#pragma once

#include <lvgl.h>

#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation {

// Input-blocking modal loading overlay supporting both:
// - Determinate progress bar (0..100% + percent label) when total work is known.
// - Indeterminate sliding bar animation when duration is unknown.
class WorkbenchLoadingOverlay {
public:
    WorkbenchLoadingOverlay(lv_obj_t* screenRoot, WorkbenchTheme& theme);
    ~WorkbenchLoadingOverlay();

    WorkbenchLoadingOverlay(const WorkbenchLoadingOverlay&) = delete;
    WorkbenchLoadingOverlay& operator=(const WorkbenchLoadingOverlay&) = delete;

    void ShowIndeterminate(const std::string& title, const std::string& subtitle,
                           const core::DisplayProfile& profile);
    void ShowProgress(const std::string& title, const std::string& subtitle, uint8_t percent,
                      const core::DisplayProfile& profile);
    void UpdateProgress(uint8_t percent, const std::string& subtitle = {});
    void Hide();

    bool IsVisible() const { return visible_; }

private:
    void ConfigureCommon(const std::string& title, const std::string& subtitle,
                         const core::DisplayProfile& profile, bool determinate);
    void StartIndeterminateAnim();
    void StopIndeterminateAnim();
    static void SlideExecCb(void* obj, int32_t value);

    WorkbenchTheme& theme_;
    lv_obj_t* backdrop_ = nullptr;
    lv_obj_t* card_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* subLbl_ = nullptr;
    lv_obj_t* track_ = nullptr;
    lv_obj_t* detBar_ = nullptr;
    lv_obj_t* indBar_ = nullptr;
    lv_obj_t* pctLbl_ = nullptr;
    int32_t trackWidthPx_ = 220;
    bool visible_ = false;
};

}  // namespace player::presentation