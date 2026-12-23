#include "common/navigation/Navigator.hpp"

#include <lvgl.h>

namespace player::presentation {

namespace {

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
    TeardownActiveView();
    if (lv_is_initialized() && indev_ != nullptr) {
        lv_indev_delete(indev_);
        indev_ = nullptr;
    }
}

void Navigator::Push(std::unique_ptr<IScreen> screen) {
    if (screen == nullptr) {
        return;
    }

    std::size_t savedFocus = 0;
    if (auto* top = stack_.Top(); top != nullptr && top->screen != nullptr) {
        savedFocus = top->screen->FocusIndex();
        TeardownActiveView();
    }

    stack_.Push(std::move(screen), savedFocus);
    MountActiveView(false);
    if (navLogCb_) {
        navLogCb_("Push -> " + Current()->Title() + " (depth " + std::to_string(Depth()) + ")");
    }
}

bool Navigator::Pop() {
    if (!stack_.CanPop()) {
        return false;
    }

    TeardownActiveView();
    StackEntry<std::unique_ptr<IScreen>> removed{};
    stack_.Pop(removed);
    MountActiveView(true);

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

    TeardownActiveView();
    stack_.PopToRoot();
    MountActiveView(true);

    if (navLogCb_) {
        navLogCb_("PopToRoot -> " + Current()->Title() + " (focus " +
                  std::to_string(Current()->FocusIndex()) + ")");
    }
    return true;
}

void Navigator::QueuePush(std::unique_ptr<IScreen> screen) {
    queuedPush_ = std::move(screen);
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
        queuedPush_.reset();
        PopToRoot();
        return;
    }

    if (queuedPop_) {
        queuedPop_ = false;
        queuedPush_.reset();
        Pop();
        return;
    }

    if (queuedPush_ != nullptr) {
        Push(std::move(queuedPush_));
    }
}

void Navigator::ResizeActive(const core::DisplayProfile& profile) {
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
        if (activeViewRoot_ != nullptr && lv_is_initialized()) {
            lv_obj_clean(activeViewRoot_);
        }
        if (stack_.CanPop()) {
            TeardownActiveView();
            StackEntry<std::unique_ptr<IScreen>> dropped{};
            stack_.Pop(dropped);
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
        if (activeViewRoot_ != nullptr && lv_is_initialized()) {
            lv_obj_clean(activeViewRoot_);
        }
        if (stack_.CanPop()) {
            TeardownActiveView();
            StackEntry<std::unique_ptr<IScreen>> dropped{};
            stack_.Pop(dropped);
            MountActiveView(true);
            return;
        }
    }
    lv_obj_invalidate(contentHost_);
}

void Navigator::ResetToRoot(std::unique_ptr<IScreen> rootScreen) {
    TeardownActiveView();
    stack_.Clear();
    Push(std::move(rootScreen));
}

void Navigator::ResetPendingInputPulse() {
    pendingEncDiff_ = 0;
    pendingSelectPress_ = false;
    pendingSelectRelease_ = false;
}

}  // namespace player::presentation
