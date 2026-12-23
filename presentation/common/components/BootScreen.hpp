#pragma once

#include <lvgl.h>

#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"

namespace player::presentation {

// Lightweight theme-agnostic boot splash screen with an animated LVGL spinner.
// Destroyed before the interactive event loop starts so it retains zero runtime RAM.
class BootScreen {
public:
    BootScreen(lv_obj_t* screenRoot, const core::DisplayProfile& profile, uint32_t accentHex);
    ~BootScreen();

    BootScreen(const BootScreen&) = delete;
    BootScreen& operator=(const BootScreen&) = delete;

    void SetStatus(const std::string& text);

private:
    lv_obj_t* root_ = nullptr;
    lv_obj_t* spinner_ = nullptr;
    lv_obj_t* statusLbl_ = nullptr;
};

}  // namespace player::presentation
