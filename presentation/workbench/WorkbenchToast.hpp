#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_timer_t lv_timer_t;
typedef struct _lv_anim_t lv_anim_t;

namespace player::presentation {

enum class ToastKind {
    Info,
    Success,
    Warning,
    Error,
};

// Bottom-center neutral frosted pill (Option 3A): glowing colored SDF icon badge + bold title
// + optional muted subtitle (auto-splits long "Title: path" messages cleanly).
class WorkbenchToast {
public:
    WorkbenchToast(lv_obj_t* screenRoot, WorkbenchTheme& theme);
    ~WorkbenchToast();

    WorkbenchToast(const WorkbenchToast&) = delete;
    WorkbenchToast& operator=(const WorkbenchToast&) = delete;

    void Show(const std::string& message, ToastKind kind = ToastKind::Info,
              uint32_t durationMs = 2300);
    void ShowDetail(const std::string& title, const std::string& detail,
                    ToastKind kind = ToastKind::Info, uint32_t durationMs = 2500);
    void Hide();

private:
    void StartFadeOut();
    static void HideTimerCb(lv_timer_t* timer);
    static void FadeExecCb(void* obj, int32_t value);
    static void FadeDoneCb(lv_anim_t* anim);

    WorkbenchTheme& theme_;
    lv_obj_t* screenRoot_ = nullptr;
    lv_obj_t* pill_ = nullptr;
    lv_obj_t* blurImg_ = nullptr;
    lv_obj_t* badgeHalo_ = nullptr;
    lv_obj_t* badgeCore_ = nullptr;
    lv_obj_t* badgeIcon_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* detailLbl_ = nullptr;
    lv_timer_t* timer_ = nullptr;
    struct BlurStorage;
    std::unique_ptr<BlurStorage> blurBuf_;
};

}  // namespace player::presentation
