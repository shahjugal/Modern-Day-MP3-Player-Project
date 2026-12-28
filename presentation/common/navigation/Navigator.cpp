#include "common/navigation/Navigator.hpp"

#include <lvgl.h>

#include <algorithm>

namespace player::presentation {

namespace {

constexpr uint32_t kNavPushDurationMs = 230U;
constexpr uint32_t kNavPopDurationMs = 210U;
constexpr uint32_t kLaunchDurationMs = 220U;

int32_t NavEaseOutCubic(const lv_anim_t* a) {
    if (a == nullptr || a->duration <= 0) {
        return a != nullptr ? a->end_value : 0;
    }
    const int64_t t = std::clamp<int64_t>(
        (static_cast<int64_t>(a->act_time) * 1024LL) / a->duration, 0LL, 1024LL);
    const int64_t inv = 1024LL - t;
    const int64_t step = 1024LL - (inv * inv * inv) / (1024LL * 1024LL);
    return static_cast<int32_t>(
        a->start_value + ((static_cast<int64_t>(a->end_value - a->start_value) * step) / 1024LL));
}

void NavTranslateXCb(void* obj, int32_t v) {
    lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(obj), v, LV_PART_MAIN);
}

void NavZoomStepCb(void* obj, int32_t p) {
    auto* r = static_cast<lv_obj_t*>(obj);
    auto* data = static_cast<int32_t*>(lv_obj_get_user_data(r));
    if (data == nullptr) {
        return;
    }
    // data: [0..3]=start(x,y,w,h), [4..7]=end(x,y,w,h), [8]=startRad, [9]=endRad
    auto lerp = [p](int32_t a, int32_t b) {
        return a + static_cast<int32_t>((static_cast<int64_t>(b - a) * p) / 1024LL);
    };
    lv_obj_set_pos(r, lerp(data[0], data[4]), lerp(data[1], data[5]));
    lv_obj_set_size(r, std::max<int32_t>(1, lerp(data[2], data[6])),
                    std::max<int32_t>(1, lerp(data[3], data[7])));
    lv_obj_set_style_radius(r, std::max<int32_t>(0, lerp(data[8], data[9])), LV_PART_MAIN);
}

void NavZoomDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {
        auto* r = static_cast<lv_obj_t*>(lv_event_get_target(e));
        delete[] static_cast<int32_t*>(lv_obj_get_user_data(r));
        lv_obj_set_user_data(r, nullptr);
    }
}

void NavigatorEncoderReadCb(lv_indev_t* indev, lv_indev_data_t* data) {
    auto* self = static_cast<Navigator*>(lv_indev_get_user_data(indev));
    if (self == nullptr || data == nullptr) {
        return;
    }

    int16_t encDiff = 0;
    bool pressed = false;
    self->PollEncoder(encDiff, pressed);

    data->enc_diff = encDiff;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

}  // namespace

Navigator::Navigator(core::App& app, platform::IInput& input, Theme& theme, IStatusBar& statusBar,
                     lv_obj_t* contentHost)
    : app_(app),
      input_(input),
      theme_(theme),
      statusBar_(&statusBar),
      contentHost_(contentHost),
      profile_(app.State().displayProfile) {
    indev_ = lv_indev_create();
    lv_indev_set_type(indev_, LV_INDEV_TYPE_ENCODER);
    lv_indev_set_user_data(indev_, this);
    lv_indev_set_read_cb(indev_, &NavigatorEncoderReadCb);
}

Navigator::~Navigator() {
    FinishActiveTransition();
    TeardownActiveView();
    if (lv_is_initialized() && indev_ != nullptr) {
        lv_indev_delete(indev_);
        indev_ = nullptr;
    }
}

void Navigator::SetContentHost(lv_obj_t* host) {
    FinishActiveTransition();
    contentHost_ = host;
}

void Navigator::TransitionDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<Navigator*>(lv_anim_get_user_data(anim));
    if (self != nullptr) {
        self->FinishActiveTransition();
    }
}

void Navigator::FinishActiveTransition() {
    const bool lvReady = lv_is_initialized();
    if (lvReady) {
        if (activeViewRoot_ != nullptr) {
            lv_anim_delete(activeViewRoot_, &NavTranslateXCb);
            lv_obj_set_style_translate_x(activeViewRoot_, 0, LV_PART_MAIN);
            lv_obj_set_hidden(activeViewRoot_, false);
        }
        if (outgoingViewRoot_ != nullptr) {
            lv_anim_delete(outgoingViewRoot_, &NavTranslateXCb);
        }
        if (launchRectObj_ != nullptr) {
            lv_anim_delete(launchRectObj_, &NavZoomStepCb);
            lv_obj_delete(launchRectObj_);
            launchRectObj_ = nullptr;
        }
    } else {
        launchRectObj_ = nullptr;
    }

    if (outgoingScreenRaw_ != nullptr) {
        outgoingScreenRaw_->DestroyView();
        outgoingScreenRaw_ = nullptr;
    }
    outgoingScreenOwned_.reset();

    if (lvReady && outgoingViewRoot_ != nullptr) {
        lv_obj_delete(outgoingViewRoot_);
    }
    outgoingViewRoot_ = nullptr;
}

void Navigator::StartSlideTransition(lv_obj_t* outgoing, lv_obj_t* incoming, bool isPop) {
    int32_t w = (contentHost_ != nullptr) ? lv_obj_get_width(contentHost_) : 0;
    if (w <= 0) {
        w = static_cast<int32_t>(profile_.width);
    }
    const int32_t parallax = std::max<int32_t>(24, w / 3);
    const uint32_t dur = isPop ? kNavPopDurationMs : kNavPushDurationMs;

    if (isPop) {
        lv_obj_move_foreground(outgoing);
        lv_obj_set_style_translate_x(incoming, -parallax, LV_PART_MAIN);
        lv_obj_set_style_translate_x(outgoing, 0, LV_PART_MAIN);
    } else {
        lv_obj_move_foreground(incoming);
        lv_obj_set_style_translate_x(outgoing, 0, LV_PART_MAIN);
        lv_obj_set_style_translate_x(incoming, w, LV_PART_MAIN);
    }

    lv_anim_t aOut;
    lv_anim_init(&aOut);
    lv_anim_set_var(&aOut, outgoing);
    lv_anim_set_exec_cb(&aOut, &NavTranslateXCb);
    lv_anim_set_values(&aOut, 0, isPop ? w : -parallax);
    lv_anim_set_duration(&aOut, dur);
    lv_anim_set_path_cb(&aOut, &NavEaseOutCubic);
    lv_anim_start(&aOut);

    lv_anim_t aIn;
    lv_anim_init(&aIn);
    lv_anim_set_var(&aIn, incoming);
    lv_anim_set_exec_cb(&aIn, &NavTranslateXCb);
    lv_anim_set_values(&aIn, isPop ? -parallax : w, 0);
    lv_anim_set_duration(&aIn, dur);
    lv_anim_set_path_cb(&aIn, &NavEaseOutCubic);
    lv_anim_set_user_data(&aIn, this);
    lv_anim_set_completed_cb(&aIn, &Navigator::TransitionDoneCb);
    lv_anim_start(&aIn);
}

void Navigator::StartLaunchZoom(const LaunchRect& origin, bool isClosing) {
    if (contentHost_ == nullptr || !origin.valid) {
        FinishActiveTransition();
        return;
    }
    int32_t hostW = lv_obj_get_width(contentHost_);
    int32_t hostH = lv_obj_get_height(contentHost_);
    if (hostW <= 0) hostW = static_cast<int32_t>(profile_.width);
    if (hostH <= 0) hostH = static_cast<int32_t>(profile_.height);

    launchRectObj_ = lv_obj_create(contentHost_);
    lv_obj_set_ignore_layout(launchRectObj_, true);
    lv_obj_set_clickable(launchRectObj_, false);
    lv_obj_set_scrollable(launchRectObj_, false);
    lv_obj_set_style_bg_color(launchRectObj_, lv_color_hex(origin.tintHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(launchRectObj_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(launchRectObj_, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(launchRectObj_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(launchRectObj_, 42U, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(launchRectObj_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(launchRectObj_, 0, LV_PART_MAIN);

    auto* data = new int32_t[10]{
        isClosing ? 0 : origin.x,
        isClosing ? 0 : origin.y,
        isClosing ? hostW : origin.w,
        isClosing ? hostH : origin.h,
        isClosing ? origin.x : 0,
        isClosing ? origin.y : 0,
        isClosing ? origin.w : hostW,
        isClosing ? origin.h : hostH,
        isClosing ? 0 : 14,
        isClosing ? 14 : 0,
    };
    lv_obj_set_user_data(launchRectObj_, data);
    lv_obj_add_event_cb(launchRectObj_, &NavZoomDeleteCb, LV_EVENT_DELETE, nullptr);
    NavZoomStepCb(launchRectObj_, 0);
    lv_obj_move_foreground(launchRectObj_);

    // Hide incoming on open (covered by expanding card) or outgoing on close (covered by shrinking card).
    if (!isClosing && activeViewRoot_ != nullptr) {
        lv_obj_set_hidden(activeViewRoot_, true);
    } else if (isClosing && outgoingViewRoot_ != nullptr) {
        lv_obj_set_hidden(outgoingViewRoot_, true);
    }

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, launchRectObj_);
    lv_anim_set_exec_cb(&a, &NavZoomStepCb);
    lv_anim_set_values(&a, 0, 1024);
    lv_anim_set_duration(&a, kLaunchDurationMs);
    lv_anim_set_path_cb(&a, &NavEaseOutCubic);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_completed_cb(&a, &Navigator::TransitionDoneCb);
    lv_anim_start(&a);
}

void Navigator::Push(std::unique_ptr<IScreen> screen) {
    if (screen == nullptr) {
        return;
    }

    FinishActiveTransition();
    const LaunchRect origin = nextLaunchOrigin_;
    nextLaunchOrigin_ = LaunchRect{};

    std::size_t savedFocus = 0;
    const bool hasPrev = (stack_.Top() != nullptr && stack_.Top()->screen != nullptr);
    const bool animate = animationsEnabled_ && lv_is_initialized() && contentHost_ != nullptr &&
                         hasPrev && activeViewRoot_ != nullptr;

    if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
        savedFocus = top->screen->FocusIndex();
        if (animate) {
            if (indev_ != nullptr) {
                lv_indev_set_group(indev_, nullptr);
            }
            top->screen->OnHide();
            outgoingScreenRaw_ = top->screen.get();
            outgoingViewRoot_ = activeViewRoot_;
            activeViewRoot_ = nullptr;
            ResetPendingInputPulse();
        } else {
            TeardownActiveView();
        }
    }

    stack_.Push(std::move(screen), savedFocus);
    originStack_.push_back(origin);
    MountActiveView(false);

    if (animate && outgoingViewRoot_ != nullptr && activeViewRoot_ != nullptr) {
        if (origin.valid) {
            StartLaunchZoom(origin, /*isClosing=*/false);
        } else {
            StartSlideTransition(outgoingViewRoot_, activeViewRoot_, /*isPop=*/false);
        }
    }

    if (navLogCb_) {
        navLogCb_("Push -> " + Current()->Title() + " (depth " + std::to_string(Depth()) + ")");
    }
}

bool Navigator::Pop() {
    if (!stack_.CanPop()) {
        return false;
    }

    FinishActiveTransition();
    const bool animate = animationsEnabled_ && lv_is_initialized() && contentHost_ != nullptr &&
                         activeViewRoot_ != nullptr;
    const LaunchRect origin = originStack_.empty() ? LaunchRect{} : originStack_.back();
    if (!originStack_.empty()) {
        originStack_.pop_back();
    }

    StackEntry<std::unique_ptr<IScreen>> removed{};
    if (animate) {
        if (indev_ != nullptr) {
            lv_indev_set_group(indev_, nullptr);
        }
        if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
            top->screen->OnHide();
            outgoingScreenRaw_ = top->screen.get();
        }
        outgoingViewRoot_ = activeViewRoot_;
        activeViewRoot_ = nullptr;
        ResetPendingInputPulse();
        stack_.Pop(removed);
        outgoingScreenOwned_ = std::move(removed.screen);
    } else {
        TeardownActiveView();
        stack_.Pop(removed);
    }

    MountActiveView(true);
    if (animate && outgoingViewRoot_ != nullptr && activeViewRoot_ != nullptr) {
        if (origin.valid) {
            StartLaunchZoom(origin, /*isClosing=*/true);
        } else {
            StartSlideTransition(outgoingViewRoot_, activeViewRoot_, /*isPop=*/true);
        }
    }

    if (navLogCb_) {
        navLogCb_("Pop -> " + Current()->Title() + " (focus " +
                  std::to_string(Current()->FocusIndex()) + ", depth " + std::to_string(Depth()) +
                  ")");
    }
    return true;
}

bool Navigator::PopToRoot() {
    if (!stack_.CanPop()) {
        return false;
    }

    FinishActiveTransition();
    const bool animate = animationsEnabled_ && lv_is_initialized() && contentHost_ != nullptr &&
                         activeViewRoot_ != nullptr;
    const LaunchRect origin = (originStack_.size() >= 2U) ? originStack_[1] : LaunchRect{};
    if (originStack_.size() > 1U) {
        originStack_.resize(1U);
    }

    if (animate) {
        if (indev_ != nullptr) {
            lv_indev_set_group(indev_, nullptr);
        }
        if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
            top->screen->OnHide();
            outgoingScreenRaw_ = top->screen.get();
            outgoingScreenOwned_ = std::move(top->screen);
        }
        outgoingViewRoot_ = activeViewRoot_;
        activeViewRoot_ = nullptr;
        ResetPendingInputPulse();
    } else {
        TeardownActiveView();
    }

    stack_.PopToRoot();
    MountActiveView(true);

    if (animate && outgoingViewRoot_ != nullptr && activeViewRoot_ != nullptr) {
        if (origin.valid) {
            StartLaunchZoom(origin, /*isClosing=*/true);
        } else {
            StartSlideTransition(outgoingViewRoot_, activeViewRoot_, /*isPop=*/true);
        }
    }

    if (navLogCb_) {
        navLogCb_("PopToRoot -> " + Current()->Title() + " (focus " +
                  std::to_string(Current()->FocusIndex()) + ")");
    }
    return true;
}

void Navigator::QueuePush(std::unique_ptr<IScreen> screen) {
    queuedPush_ = std::move(screen);
}

void Navigator::QueueReplaceTop(std::unique_ptr<IScreen> screen) {
    queuedReplaceTop_ = std::move(screen);
}

void Navigator::ReplaceTop(std::unique_ptr<IScreen> screen) {
    if (screen == nullptr) {
        return;
    }
    if (!stack_.CanPop()) {
        Push(std::move(screen));
        return;
    }
    FinishActiveTransition();
    const bool animate = animationsEnabled_ && lv_is_initialized() && contentHost_ != nullptr &&
                         activeViewRoot_ != nullptr;
    StackEntry<std::unique_ptr<IScreen>> removed{};
    if (!originStack_.empty()) {
        originStack_.pop_back();
    }
    if (animate) {
        if (indev_ != nullptr) {
            lv_indev_set_group(indev_, nullptr);
        }
        if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
            top->screen->OnHide();
            outgoingScreenRaw_ = top->screen.get();
        }
        outgoingViewRoot_ = activeViewRoot_;
        activeViewRoot_ = nullptr;
        ResetPendingInputPulse();
        stack_.Pop(removed);
        outgoingScreenOwned_ = std::move(removed.screen);
    } else {
        TeardownActiveView();
        stack_.Pop(removed);
    }
    // Preserve parent screen's saved focus index so Pop later restores it cleanly.
    const std::size_t parentFocus = (stack_.Top() != nullptr) ? stack_.Top()->savedFocusIndex : 0U;
    stack_.Push(std::move(screen), parentFocus);
    originStack_.push_back(LaunchRect{});
    MountActiveView(false);
    if (animate && outgoingViewRoot_ != nullptr && activeViewRoot_ != nullptr) {
        StartSlideTransition(outgoingViewRoot_, activeViewRoot_, /*isPop=*/false);
    }
    if (navLogCb_) {
        navLogCb_("ReplaceTop -> " + Current()->Title() + " (depth " + std::to_string(Depth()) +
                  ")");
    }
}

void Navigator::QueuePop() {
    queuedPop_ = true;
}

void Navigator::QueuePopToRoot() {
    queuedPopToRoot_ = true;
}

void Navigator::FlushPending() {
    if (queuedPopToRoot_) {
        queuedPopToRoot_ = false;
        queuedPop_ = false;
        queuedReplaceTop_.reset();
        queuedPush_.reset();
        PopToRoot();
        return;
    }

    if (queuedPop_) {
        queuedPop_ = false;
        queuedReplaceTop_.reset();
        queuedPush_.reset();
        Pop();
        return;
    }

    if (queuedReplaceTop_ != nullptr) {
        queuedPush_.reset();
        ReplaceTop(std::move(queuedReplaceTop_));
        return;
    }

    if (queuedPush_ != nullptr) {
        Push(std::move(queuedPush_));
    }
}

void Navigator::ResizeActive(const core::DisplayProfile& profile) {
    FinishActiveTransition();
    profile_ = profile;
    auto* top = stack_.Top();
    if (top == nullptr || top->screen == nullptr) {
        return;
    }
    top->savedFocusIndex = top->screen->FocusIndex();
    TeardownActiveView();
    MountActiveView(true);
}

void Navigator::SyncActive() {
    IScreen* screen = Current();
    if (screen == nullptr) {
        return;
    }
#if defined(__cpp_exceptions)
    try {
        screen->SyncFromState();
    } catch (const std::exception& ex) {
        if (errorCb_) {
            errorCb_(std::string("Screen sync error: ") + ex.what());
        }
        if (stack_.CanPop()) {
            queuedPop_ = true;
        }
        return;
    } catch (...) {
        if (errorCb_) {
            errorCb_("Screen sync error: unknown exception");
        }
        if (stack_.CanPop()) {
            queuedPop_ = true;
        }
        return;
    }
#else
    screen->SyncFromState();
#endif
    // Re-bind encoder input group if an active screen rebuilt its view/group dynamically.
    if (indev_ != nullptr && lv_indev_get_group(indev_) != screen->Group()) {
        lv_indev_set_group(indev_, screen->Group());
    }
}

IScreen* Navigator::Current() {
    auto* top = stack_.Top();
    return top != nullptr ? top->screen.get() : nullptr;
}

const IScreen* Navigator::Current() const {
    const auto* top = stack_.Top();
    return top != nullptr ? top->screen.get() : nullptr;
}

void Navigator::DrainInputEvents() {
    platform::InputEvent event{};
    while (input_.PollEvent(event)) {
        if (RouteInputEvent(event)) {
            break;
        }
    }
}

bool Navigator::RouteInputEvent(platform::InputEvent event) {
    using platform::InputEvent;

    if (interceptCb_ && interceptCb_(event)) {
        if (eventLogCb_) {
            eventLogCb_(event);
        }
        return false;
    }

    bool stopDrain = false;
    switch (event) {
        case InputEvent::RotateCW:
            ++pendingEncDiff_;
            break;
        case InputEvent::RotateCCW:
            --pendingEncDiff_;
            break;
        case InputEvent::Select:
            pendingSelectPress_ = true;
            break;
        case InputEvent::SelectLong:
            if (auto* cur = Current(); cur != nullptr && cur->HandleSelectLong()) {
                ResetPendingInputPulse();
                stopDrain = true;
            }
            break;
        case InputEvent::Back:
            if (auto* cur = Current(); cur != nullptr && cur->HandleBack()) {
                ResetPendingInputPulse();
                stopDrain = true;
                break;
            }
            queuedPop_ = true;
            stopDrain = true;
            break;
        case InputEvent::BackLong:
            queuedPopToRoot_ = true;
            stopDrain = true;
            break;
        default:
            break;
    }

    app_.HandleInput(event);
    if (eventLogCb_) {
        eventLogCb_(event);
    }
    return stopDrain;
}

void Navigator::PollEncoder(int16_t& outEncDiff, bool& outPressed) {
    DrainInputEvents();

    outEncDiff = 0;
    outPressed = false;

    if (pendingEncDiff_ != 0) {
        outEncDiff = pendingEncDiff_;
        pendingEncDiff_ = 0;
        return;
    }

    if (pendingSelectPress_) {
        outPressed = true;
        pendingSelectPress_ = false;
        pendingSelectRelease_ = true;
        return;
    }

    if (pendingSelectRelease_) {
        outPressed = false;
        pendingSelectRelease_ = false;
    }
}

void Navigator::TeardownActiveView() {
    if (indev_ != nullptr && lv_is_initialized()) {
        lv_indev_set_group(indev_, nullptr);
    }

    if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
        top->screen->OnHide();
        top->screen->DestroyView();
    }

    if (activeViewRoot_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(activeViewRoot_);
        activeViewRoot_ = nullptr;
    }

    ResetPendingInputPulse();
}

void Navigator::MountActiveView(bool restoreFocus) {
    auto* top = stack_.Top();
    if (top == nullptr || top->screen == nullptr || contentHost_ == nullptr) {
        return;
    }

    activeViewRoot_ = lv_obj_create(contentHost_);
    lv_obj_set_size(activeViewRoot_, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(activeViewRoot_, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(activeViewRoot_, false);

#if defined(__cpp_exceptions)
    try {
        top->screen->BuildView(activeViewRoot_, profile_);
        if (restoreFocus) {
            top->screen->SetFocusIndex(top->savedFocusIndex);
        }
        if (indev_ != nullptr) {
            lv_indev_set_group(indev_, top->screen->Group());
        }
        if (statusBar_ != nullptr) {
            statusBar_->SetTitle(top->screen->Title());
        }
        top->screen->OnShow();
    } catch (const std::exception& ex) {
        if (errorCb_) {
            errorCb_(std::string("Screen mount error: ") + ex.what());
        }
        FinishActiveTransition();
        if (activeViewRoot_ != nullptr && lv_is_initialized()) {
            lv_obj_clean(activeViewRoot_);
        }
        if (stack_.CanPop()) {
            TeardownActiveView();
            StackEntry<std::unique_ptr<IScreen>> dropped{};
            stack_.Pop(dropped);
            if (!originStack_.empty()) {
                originStack_.pop_back();
            }
            MountActiveView(true);
            return;
        }
        if (activeViewRoot_ != nullptr) {
            lv_obj_t* msg = lv_label_create(activeViewRoot_);
            lv_label_set_text(msg, "Screen unavailable — please restart");
            lv_obj_add_style(msg, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_center(msg);
        }
    } catch (...) {
        if (errorCb_) {
            errorCb_("Screen mount error: unknown exception");
        }
        FinishActiveTransition();
        if (activeViewRoot_ != nullptr && lv_is_initialized()) {
            lv_obj_clean(activeViewRoot_);
        }
        if (stack_.CanPop()) {
            TeardownActiveView();
            StackEntry<std::unique_ptr<IScreen>> dropped{};
            stack_.Pop(dropped);
            if (!originStack_.empty()) {
                originStack_.pop_back();
            }
            MountActiveView(true);
            return;
        }
    }
#else
    top->screen->BuildView(activeViewRoot_, profile_);
    if (restoreFocus) {
        top->screen->SetFocusIndex(top->savedFocusIndex);
    }
    if (indev_ != nullptr) {
        lv_indev_set_group(indev_, top->screen->Group());
    }
    if (statusBar_ != nullptr) {
        statusBar_->SetTitle(top->screen->Title());
    }
    top->screen->OnShow();
#endif
    lv_obj_invalidate(contentHost_);
}

void Navigator::ResetToRoot(std::unique_ptr<IScreen> rootScreen) {
    FinishActiveTransition();
    TeardownActiveView();
    stack_.Clear();
    originStack_.clear();
    nextLaunchOrigin_ = LaunchRect{};
    Push(std::move(rootScreen));
}

void Navigator::ResetPendingInputPulse() {
    pendingEncDiff_ = 0;
    pendingSelectPress_ = false;
    pendingSelectRelease_ = false;
}

}  // namespace player::presentation
