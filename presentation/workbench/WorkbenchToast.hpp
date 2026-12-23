#pragma once

#include <cstdint>
#include <string>

#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_timer_t lv_timer_t;
typedef struct _lv_anim_t lv_anim_t;

namespace player::presentation {

enum class ToastKind {
    Info,
    Success,
    Error,
};

// Bottom floating Liquid Glass fading toast capsule (SD, headphones, playlist, save errors).
class WorkbenchToast {
public:
    WorkbenchToast(lv_obj_t* screenRoot, WorkbenchTheme& theme);
    ~WorkbenchToast();

    WorkbenchToast(const WorkbenchToast&) = delete;
    WorkbenchToast& operator=(const WorkbenchToast&) = delete;

    void Show(const std::string& message, ToastKind kind = ToastKind::Info, uint32_t durationMs = 2200);
    void Hide();

private:
    void StartFadeOut();
    static void HideTimerCb(lv_timer_t* timer);
    static void FadeExecCb(void* obj, int32_t value);
    static void FadeDoneCb(lv_anim_t* anim);

    WorkbenchTheme& theme_;
    lv_obj_t* pill_ = nullptr;
    lv_obj_t* label_ = nullptr;
    lv_timer_t* timer_ = nullptr;
};

}  // namespace player::presentation
