#pragma once

#include <lvgl.h>

#include <functional>
#include <memory>
#include <utility>

namespace player::presentation::lvgl_cb {

// RAII Command binding for LVGL C event callbacks.
// Ownership transfers to the widget and is automatically released on LV_EVENT_DELETE,
// eliminating scattered manual new/delete pairs across screens.
template <typename Payload>
inline void AttachOwnedUserData(lv_obj_t* obj, const lv_event_code_t eventCode,
                                lv_event_cb_t handler, std::unique_ptr<Payload> payload) {
    if (obj == nullptr || !payload) {
        return;
    }
    auto deleter = [](lv_event_t* event) {
        if (lv_event_get_code(event) != LV_EVENT_DELETE) {
            return;
        }
        std::unique_ptr<Payload> owned(static_cast<Payload*>(lv_event_get_user_data(event)));
        owned.reset();
    };
    Payload* rawPtr = payload.release();
    lv_obj_add_event_cb(obj, handler, eventCode, rawPtr);
    lv_obj_add_event_cb(obj, deleter, LV_EVENT_DELETE, rawPtr);
}

inline void BindAction(lv_obj_t* obj, const lv_event_code_t eventCode,
                       std::function<void()> action) {
    if (obj == nullptr || !action) {
        return;
    }
    auto handler = [](lv_event_t* event) {
        auto* fn = static_cast<std::function<void()>*>(lv_event_get_user_data(event));
        if (fn == nullptr || !*fn) {
            return;
        }
        // Copy locally before invoking so synchronous widget teardown inside action cannot
        // destroy the active std::function object mid-call.
        std::function<void()> localAction = *fn;
        localAction();
    };
    AttachOwnedUserData(obj, eventCode, handler,
                        std::make_unique<std::function<void()>>(std::move(action)));
}

inline void BindClick(lv_obj_t* obj, std::function<void()> onClick) {
    BindAction(obj, LV_EVENT_CLICKED, std::move(onClick));
}

}  // namespace player::presentation::lvgl_cb
