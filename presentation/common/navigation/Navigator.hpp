#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/components/IStatusBar.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/navigation/NavigationStack.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "core/DisplayProfile.hpp"
#include "platform/IInput.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_indev_t lv_indev_t;
typedef struct _lv_anim_t lv_anim_t;

namespace player::presentation {

struct LaunchRect {
    int32_t x = 0;
    int32_t y = 0;
    int32_t w = 0;
    int32_t h = 0;
    uint32_t tintHex = 0x16161CU;
    bool valid = false;
};

class Navigator {
public:
    using EventLogCallback = std::function<void(platform::InputEvent)>;
    using NavigationLogCallback = std::function<void(const std::string&)>;
    // Return true to consume the event before encoder/app routing (e.g. wake-from-sleep).
    using InputInterceptCallback = std::function<bool(platform::InputEvent)>;
    using ErrorCallback = std::function<void(const std::string&)>;

    Navigator(core::App& app, platform::IInput& input, Theme& theme, IStatusBar& statusBar,
              lv_obj_t* contentHost);
    ~Navigator();

    Navigator(const Navigator&) = delete;
    Navigator& operator=(const Navigator&) = delete;

    void SetEventLogCallback(EventLogCallback cb) { eventLogCb_ = std::move(cb); }
    void SetNavigationLogCallback(NavigationLogCallback cb) { navLogCb_ = std::move(cb); }
    void SetInputInterceptCallback(InputInterceptCallback cb) { interceptCb_ = std::move(cb); }
    void SetErrorCallback(ErrorCallback cb) { errorCb_ = std::move(cb); }
    void SetStatusBar(IStatusBar& bar) { statusBar_ = &bar; }
    void SetContentHost(lv_obj_t* host);
    void SetAnimationsEnabled(bool enabled) { animationsEnabled_ = enabled; }
    bool AnimationsEnabled() const { return animationsEnabled_; }
    void SetNextLaunchOrigin(const LaunchRect& rect) { nextLaunchOrigin_ = rect; }
    void ClearNextLaunchOrigin() { nextLaunchOrigin_ = LaunchRect{}; }
    bool IsAnimating() const { return outgoingViewRoot_ != nullptr || launchRectObj_ != nullptr; }
    void FinishActiveTransition();

    void ResetToRoot(std::unique_ptr<IScreen> rootScreen);

    // Synchronous root/push/pop APIs (safe to call outside LVGL event/read callbacks).
    void Push(std::unique_ptr<IScreen> screen);
    void ReplaceTop(std::unique_ptr<IScreen> screen);
    bool Pop();
    bool PopToRoot();

    // Deferred APIs safe to invoke from inside LVGL click/event callbacks.
    void QueuePush(std::unique_ptr<IScreen> screen);
    void QueueReplaceTop(std::unique_ptr<IScreen> screen);
    void QueuePop();
    void QueuePopToRoot();
    void FlushPending();

    void ResizeActive(const core::DisplayProfile& profile);
    void SyncActive();

    IScreen* Current();
    const IScreen* Current() const;
    std::size_t Depth() const { return stack_.Depth(); }

    // Invoked by the shared LVGL encoder read callback.
    void PollEncoder(int16_t& outEncDiff, bool& outPressed);

private:
    void DrainInputEvents();
    bool RouteInputEvent(platform::InputEvent event);
    void TeardownActiveView();
    void MountActiveView(bool restoreFocus);
    void ResetPendingInputPulse();
    void StartSlideTransition(lv_obj_t* outgoing, lv_obj_t* incoming, bool isPop);
    void StartLaunchZoom(const LaunchRect& origin, bool isClosing);
    static void TransitionDoneCb(lv_anim_t* anim);

    core::App& app_;
    platform::IInput& input_;
    Theme& theme_;
    IStatusBar* statusBar_ = nullptr;
    lv_obj_t* contentHost_ = nullptr;
    lv_obj_t* activeViewRoot_ = nullptr;
    lv_obj_t* outgoingViewRoot_ = nullptr;
    lv_obj_t* launchRectObj_ = nullptr;
    IScreen* outgoingScreenRaw_ = nullptr;
    std::unique_ptr<IScreen> outgoingScreenOwned_;
    lv_indev_t* indev_ = nullptr;

    NavigationStack<std::unique_ptr<IScreen>> stack_;
    std::vector<LaunchRect> originStack_;
    LaunchRect nextLaunchOrigin_{};
    bool animationsEnabled_ = false;
    core::DisplayProfile profile_;

    EventLogCallback eventLogCb_;
    NavigationLogCallback navLogCb_;
    InputInterceptCallback interceptCb_;
    ErrorCallback errorCb_;

    int16_t pendingEncDiff_ = 0;
    bool pendingSelectPress_ = false;
    bool pendingSelectRelease_ = false;

    std::unique_ptr<IScreen> queuedPush_;
    std::unique_ptr<IScreen> queuedReplaceTop_;
    bool queuedPop_ = false;
    bool queuedPopToRoot_ = false;
};

}  // namespace player::presentation
