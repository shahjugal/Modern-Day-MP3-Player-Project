#include "common/components/SentinelRing.hpp"

#include <lvgl.h>

#include <algorithm>

namespace player::presentation {
namespace {

void ApplyInvisibleStyle(lv_obj_t* obj, lv_style_selector_t sel) {
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, sel);
    lv_obj_set_style_border_width(obj, 0, sel);
    lv_obj_set_style_border_opa(obj, LV_OPA_TRANSP, sel);
    lv_obj_set_style_outline_width(obj, 0, sel);
    lv_obj_set_style_outline_opa(obj, LV_OPA_TRANSP, sel);
    lv_obj_set_style_shadow_width(obj, 0, sel);
    lv_obj_set_style_pad_all(obj, 0, sel);
}

void SentinelFocusCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* b = static_cast<SentinelRing::Binding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->ring == nullptr) {
        return;
    }
    if (b->direction == 0) {
        b->ring->HandleAnchorFocus();
    } else {
        b->ring->HandleSentinelFocus(b->direction);
    }
}

void SentinelClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<SentinelRing::Binding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->ring != nullptr && b->direction == 0) {
        b->ring->HandleAnchorActivate();
    }
}

void SentinelDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    auto* b = static_cast<SentinelRing::Binding*>(lv_event_get_user_data(e));
    if (b == nullptr) {
        return;
    }
    if (b->ring != nullptr) {
        b->ring->OnWidgetDeleted(b);
    }
    delete b;
}

lv_obj_t* MakeSentinelObj(lv_obj_t* parent, SentinelRing* ring, int direction,
                          SentinelRing::Binding*& outBinding) {
    lv_obj_t* s = lv_obj_create(parent);
    lv_obj_set_size(s, 1, 1);
    lv_obj_set_ignore_layout(s, true);
    lv_obj_set_pos(s, -10, -10);
    lv_obj_set_scrollable(s, false);
    ApplyInvisibleStyle(s, LV_PART_MAIN);
    ApplyInvisibleStyle(s, LV_PART_MAIN | LV_STATE_FOCUSED);
    ApplyInvisibleStyle(s, LV_PART_MAIN | LV_STATE_FOCUS_KEY);

    auto* b = new SentinelRing::Binding{ring, direction};
    outBinding = b;
    lv_obj_add_event_cb(s, &SentinelFocusCb, LV_EVENT_FOCUSED, b);
    if (direction == 0) {
        lv_obj_add_event_cb(s, &SentinelClickCb, LV_EVENT_CLICKED, b);
    }
    lv_obj_add_event_cb(s, &SentinelDeleteCb, LV_EVENT_DELETE, b);
    return s;
}

}  // namespace

SentinelRing::~SentinelRing() {
    Detach(/*deleteWidgets=*/false);
}

void SentinelRing::Attach(lv_obj_t* parent, lv_group_t* group, SentinelBoundaryMode mode,
                          Callbacks callbacks) {
    Detach(/*deleteWidgets=*/false);
    if (parent == nullptr) {
        return;
    }
    group_ = group;
    mode_ = mode;
    callbacks_ = std::move(callbacks);
    selectedRow_ = 0;
    hasFocus_ = false;
    suppress_ = true;

    prev_ = MakeSentinelObj(parent, this, -1, prevBinding_);
    anchor_ = MakeSentinelObj(parent, this, 0, anchorBinding_);
    next_ = MakeSentinelObj(parent, this, +1, nextBinding_);

    // Guard all three lv_group_add_obj calls: LVGL synchronously auto-focuses the 1st object
    // added to an empty group before anchor_ and next_ even exist.
    if (group_ != nullptr) {
        lv_group_add_obj(group_, prev_);
        lv_group_add_obj(group_, anchor_);
        lv_group_add_obj(group_, next_);
    }
    suppress_ = false;
}

void SentinelRing::Detach(bool deleteWidgets) {
    suppress_ = true;
    hasFocus_ = false;

    auto disarm = [this, deleteWidgets](lv_obj_t*& obj, Binding*& b) {
        if (b != nullptr) {
            b->ring = nullptr;
            b = nullptr;
        }
        if (obj != nullptr) {
            lv_obj_t* target = obj;
            obj = nullptr;
            if (lv_is_initialized()) {
                if (group_ != nullptr) {
                    lv_group_remove_obj(target);
                }
                if (deleteWidgets) {
                    lv_obj_delete(target);
                }
            }
        }
    };

    disarm(prev_, prevBinding_);
    disarm(anchor_, anchorBinding_);
    disarm(next_, nextBinding_);
    group_ = nullptr;
    callbacks_ = Callbacks{};
    suppress_ = false;
}

void SentinelRing::OnWidgetDeleted(Binding* binding) {
    if (binding == prevBinding_) {
        prevBinding_ = nullptr;
        prev_ = nullptr;
    } else if (binding == anchorBinding_) {
        anchorBinding_ = nullptr;
        anchor_ = nullptr;
    } else if (binding == nextBinding_) {
        nextBinding_ = nullptr;
        next_ = nullptr;
    }
}

void SentinelRing::RefocusAnchor() {
    if (group_ == nullptr || anchor_ == nullptr) {
        return;
    }
    suppress_ = true;
    lv_group_focus_obj(anchor_);
    suppress_ = false;
}

void SentinelRing::FocusRow(std::size_t row) {
    const std::size_t count = callbacks_.itemCount ? callbacks_.itemCount() : 0U;
    if (count == 0U) {
        selectedRow_ = 0U;
        return;
    }
    selectedRow_ = std::min(row, count - 1U);
    RefocusAnchor();
    hasFocus_ = true;
    if (callbacks_.onSelect) {
        callbacks_.onSelect(selectedRow_);
    }
}

bool SentinelRing::IsAnchorFocused() const {
    if (anchor_ == nullptr) {
        return false;
    }
    if (group_ == nullptr) {
        return hasFocus_;
    }
    return lv_group_get_focused(group_) == anchor_;
}

bool SentinelRing::TryExitGroup(int direction) {
    if (callbacks_.onExit) {
        const bool prevSuppress = suppress_;
        suppress_ = true;
        const bool moved = callbacks_.onExit(direction);
        suppress_ = prevSuppress;
        if (moved) {
            hasFocus_ = false;
        }
        return moved;
    }
    if (group_ == nullptr) {
        return false;
    }
    suppress_ = true;
    if (direction < 0) {
        lv_group_focus_prev(group_);
    } else {
        lv_group_focus_next(group_);
    }
    lv_obj_t* landed = lv_group_get_focused(group_);
    suppress_ = false;
    if (landed != nullptr && landed != prev_ && landed != anchor_ && landed != next_) {
        hasFocus_ = false;
        return true;
    }
    return false;
}

void SentinelRing::HandleAnchorFocus() {
    if (suppress_) {
        return;
    }
    hasFocus_ = true;
    if (callbacks_.onSelect) {
        callbacks_.onSelect(selectedRow_);
    }
}

void SentinelRing::HandleAnchorActivate() {
    if (suppress_) {
        return;
    }
    const std::size_t count = callbacks_.itemCount ? callbacks_.itemCount() : 0U;
    if (count == 0U || selectedRow_ >= count) {
        return;
    }
    if (callbacks_.onActivate) {
        callbacks_.onActivate(selectedRow_);
    }
}

void SentinelRing::HandleSentinelFocus(int direction) {
    if (suppress_) {
        return;
    }
    const std::size_t count = callbacks_.itemCount ? callbacks_.itemCount() : 0U;
    if (count == 0U) {
        return;
    }
    if (!hasFocus_) {
        FocusRow(direction < 0 ? 0U : (count - 1U));
        return;
    }

    const int64_t next = static_cast<int64_t>(selectedRow_) + static_cast<int64_t>(direction);
    if (next >= 0 && next < static_cast<int64_t>(count)) {
        FocusRow(static_cast<std::size_t>(next));
        return;
    }

    const bool atTop = (next < 0);
    if (mode_ == SentinelBoundaryMode::Clamp) {
        FocusRow(atTop ? 0U : (count - 1U));
        return;
    }
    if (mode_ == SentinelBoundaryMode::Wrap) {
        FocusRow(atTop ? (count - 1U) : 0U);
        return;
    }
    if (mode_ == SentinelBoundaryMode::ExitTopThenClamp) {
        if (atTop && TryExitGroup(direction)) {
            return;
        }
        FocusRow(atTop ? 0U : (count - 1U));
        return;
    }
    if (TryExitGroup(direction)) {
        return;
    }
    const std::size_t fallback =
        (mode_ == SentinelBoundaryMode::ExitBothThenWrap) ? (atTop ? (count - 1U) : 0U)
                                                          : (atTop ? 0U : (count - 1U));
    FocusRow(fallback);
}

void SentinelRing::UpdateScrollbarThumb(lv_obj_t* track, lv_obj_t* thumb,
                                        uint32_t totalRows, uint32_t poolSize, uint32_t topRow) {
    if (track == nullptr || thumb == nullptr) {
        return;
    }
    if (poolSize == 0U || totalRows <= poolSize) {
        lv_obj_set_hidden(track, true);
        return;
    }
    lv_obj_set_hidden(track, false);
    const int32_t rawH = lv_obj_get_style_height(track, LV_PART_MAIN);
    const int32_t trackH = std::max<int32_t>(16, rawH);
    const int32_t thumbH = std::clamp<int32_t>(
        static_cast<int32_t>((static_cast<uint64_t>(trackH) * poolSize) / totalRows), 14, trackH);
    const uint32_t maxTop = totalRows - poolSize;
    const uint32_t clampedTop = std::min(topRow, maxTop);
    const int32_t travel = trackH - thumbH;
    const int32_t y = (maxTop > 0U && travel > 0)
                          ? static_cast<int32_t>((static_cast<uint64_t>(travel) * clampedTop) /
                                                 maxTop)
                          : 0;
    lv_obj_set_height(thumb, thumbH);
    lv_obj_set_y(thumb, y);
}

}  // namespace player::presentation
