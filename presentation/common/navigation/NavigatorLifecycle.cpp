#include "common/navigation/Navigator.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "common/components/IStatusBar.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "platform/IInput.hpp"

namespace player::presentation {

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
