#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

enum class SentinelBoundaryMode : uint8_t {
    Clamp,             // Stay at 0 / count-1 and refocus anchor.
    Wrap,              // Wrap 0 <-> count-1 and refocus anchor.
    ExitTopThenClamp,  // Exit to external sibling only at index 0 moving up; clamp at bottom.
    ExitBothThenWrap,  // Try exiting to external sibling; wrap if none.
    ExitBothThenClamp, // Try exiting to external sibling; clamp if none.
};

// Reusable 3-sentinel (prev / anchor / next) LVGL encoder ring for virtualized lists & carousels.
// Keeps focus handling, transparent styling, LV_EVENT_CLICKED Enter activation, and safe teardown
// in one place so callers never duplicate sentinel plumbing.
class SentinelRing {
public:
    struct Callbacks {
        std::function<std::size_t()> itemCount;
        std::function<void(std::size_t newIndex)> onSelect;
        std::function<void(std::size_t index)> onActivate;
        // Optional explicit exit handler; return true if focus moved outside the ring.
        // When null in Exit* modes, SentinelRing probes lv_group_focus_prev/next automatically.
        std::function<bool(int direction)> onExit;
    };

    SentinelRing() = default;
    ~SentinelRing();

    SentinelRing(const SentinelRing&) = delete;
    SentinelRing& operator=(const SentinelRing&) = delete;
    SentinelRing(SentinelRing&&) = delete;
    SentinelRing& operator=(SentinelRing&&) = delete;

    void Attach(lv_obj_t* parent, lv_group_t* group, SentinelBoundaryMode mode,
                Callbacks callbacks);
    // Disarms event bindings immediately; deletes LVGL objects only when requested.
    void Detach(bool deleteWidgets);

    // Moves logical selection and focuses anchor (suppressing bounce), then invokes onSelect.
    void FocusRow(std::size_t row);
    void SetFocusedFlag(bool focused) { hasFocus_ = focused; }
    void SetSelectedRowSilent(std::size_t row) { selectedRow_ = row; }

    bool IsAttached() const { return anchor_ != nullptr; }
    bool IsAnchorFocused() const;
    bool OwnsFocus() const { return hasFocus_; }
    std::size_t SelectedRow() const { return selectedRow_; }
    lv_obj_t* Anchor() const { return anchor_; }

    void HandleSentinelFocus(int direction);
    void HandleAnchorFocus();
    void HandleAnchorActivate();

    static void UpdateScrollbarThumb(lv_obj_t* track, lv_obj_t* thumb,
                                     uint32_t totalRows, uint32_t poolSize, uint32_t topRow);

    struct Binding {
        SentinelRing* ring = nullptr;
        int direction = 0;  // -1 = prev, 0 = anchor, +1 = next
    };
    void OnWidgetDeleted(Binding* binding);

private:
    bool TryExitGroup(int direction);
    void RefocusAnchor();

    lv_group_t* group_ = nullptr;
    SentinelBoundaryMode mode_ = SentinelBoundaryMode::Clamp;
    Callbacks callbacks_{};

    lv_obj_t* prev_ = nullptr;
    lv_obj_t* anchor_ = nullptr;
    lv_obj_t* next_ = nullptr;
    Binding* prevBinding_ = nullptr;
    Binding* anchorBinding_ = nullptr;
    Binding* nextBinding_ = nullptr;

    std::size_t selectedRow_ = 0;
    bool suppress_ = false;
    bool hasFocus_ = false;
};

}  // namespace player::presentation
