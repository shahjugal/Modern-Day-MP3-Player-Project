#include "common/components/FocusList.hpp"

#include <lvgl.h>

#include <algorithm>

#include "music/ListWindowMetrics.hpp"

namespace player::presentation {

namespace {

struct FocusListMetrics {
    int16_t rowHeight;
    int16_t rowGap;
    int16_t padHor;
    int16_t itemGap;
    int16_t radius;
};

FocusListMetrics MetricsFor(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return FocusListMetrics{34, 4, 8, 6, 8};
        case core::LayoutClass::Compact:
            return FocusListMetrics{46, 8, 12, 10, 10};
        case core::LayoutClass::Standard:
            return FocusListMetrics{38, 6, 12, 10, 10};
        case core::LayoutClass::Wide:
            return FocusListMetrics{48, 8, 16, 12, 12};
    }
    return FocusListMetrics{38, 6, 12, 10, 10};
}

struct RowBinding {
    FocusList* list;
    std::size_t index;
};

struct SentinelBinding {
    FocusList* list;
    int direction;
};

void RowEventCb(lv_event_t* e) {
    auto* binding = static_cast<RowBinding*>(lv_event_get_user_data(e));
    if (binding == nullptr || binding->list == nullptr) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED) {
        binding->list->HandleRowClicked(binding->index);
    } else if (code == LV_EVENT_FOCUSED) {
        binding->list->HandleRowFocused(binding->index);
    }
}

void RowDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<RowBinding*>(lv_event_get_user_data(e));
}

void SentinelFocusCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* binding = static_cast<SentinelBinding*>(lv_event_get_user_data(e));
    if (binding != nullptr && binding->list != nullptr) {
        binding->list->HandleSentinelFocus(binding->direction);
    }
}

void SentinelClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* binding = static_cast<SentinelBinding*>(lv_event_get_user_data(e));
    if (binding != nullptr && binding->list != nullptr) {
        binding->list->HandleSentinelActivate();
    }
}

void SentinelDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<SentinelBinding*>(lv_event_get_user_data(e));
}

lv_obj_t* MakeSentinel(lv_obj_t* parent, FocusList* list, int direction) {
    lv_obj_t* s = lv_obj_create(parent);
    lv_obj_set_size(s, 1, 1);
    lv_obj_set_ignore_layout(s, true);
    lv_obj_set_pos(s, -10, -10);
    lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s, false);
    auto* b = new SentinelBinding{list, direction};
    if (direction != 0) {
        lv_obj_add_event_cb(s, &SentinelFocusCb, LV_EVENT_FOCUSED, b);
    } else {
        lv_obj_add_event_cb(s, &SentinelClickCb, LV_EVENT_CLICKED, b);
    }
    lv_obj_add_event_cb(s, &SentinelDeleteCb, LV_EVENT_DELETE, b);
    return s;
}

void ApplyRowFontsAndSizes(lv_obj_t* row, const FocusListMetrics& m, const lv_font_t* labelFont,
                           const lv_font_t* metaFont) {
    lv_obj_set_size(row, LV_PCT(100), m.rowHeight);
    lv_obj_set_style_radius(row, m.radius, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(row, m.padHor, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, m.itemGap, LV_PART_MAIN);

    const uint32_t count = lv_obj_get_child_count(row);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t* child = lv_obj_get_child(row, static_cast<int32_t>(i));
        const bool isTrailing = (i + 1 == count && count > 1);
        lv_obj_set_style_text_font(child, isTrailing ? metaFont : labelFont, LV_PART_MAIN);
    }
}

}  // namespace

FocusList::FocusList(lv_obj_t* parent, Theme& theme, lv_group_t* group)
    : theme_(theme), group_(group) {
    list_ = lv_obj_create(parent);
    lv_obj_set_size(list_, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(list_, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(list_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_all(list_, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_right(list_, 8, LV_PART_MAIN);
}

FocusList::~FocusList() {
    pool_.clear();
}

void FocusList::SetItems(const std::vector<FocusListItem>& items) {
    ClearRows();
    items_ = items;
    const std::size_t cap = ListWindowMetrics::ForLayout(layout_).maxVisibleRows;
    windowed_ = (items_.size() > cap);
    selectedRow_ = 0;
    topRow_ = 0;

    if (!windowed_) {
        pool_.reserve(items_.size());
        for (std::size_t i = 0; i < items_.size(); ++i) {
            pool_.push_back(CreateRow(items_[i], i));
        }
        ApplyLayout(layout_);
        if (hasActive_) {
            SetActiveIndex(activeIndex_, true);
        }
        return;
    }

    lv_obj_set_scroll_dir(list_, LV_DIR_NONE);
    prevSentinel_ = MakeSentinel(list_, this, -1);
    anchorSentinel_ = MakeSentinel(list_, this, 0);
    nextSentinel_ = MakeSentinel(list_, this, +1);
    if (group_ != nullptr) {
        lv_group_add_obj(group_, prevSentinel_);
        lv_group_add_obj(group_, anchorSentinel_);
        lv_group_add_obj(group_, nextSentinel_);
    }

    pool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        pool_.push_back(CreateRow(FocusListItem{" ", "", " "}, s));
    }
    ApplyLayout(layout_);
    BindPoolWindow();
}

void FocusList::ClearRows() {
    for (const RowRef& ref : pool_) {
        if (ref.row != nullptr) {
            lv_obj_delete(ref.row);
        }
    }
    pool_.clear();
    if (prevSentinel_ != nullptr) {
        lv_obj_delete(prevSentinel_);
        prevSentinel_ = nullptr;
    }
    if (anchorSentinel_ != nullptr) {
        lv_obj_delete(anchorSentinel_);
        anchorSentinel_ = nullptr;
    }
    if (nextSentinel_ != nullptr) {
        lv_obj_delete(nextSentinel_);
        nextSentinel_ = nullptr;
    }
    windowed_ = false;
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);
}

FocusList::RowRef FocusList::CreateRow(const FocusListItem& item, std::size_t index) {
    lv_obj_t* row = lv_button_create(list_);
    theme_.ApplyFocusableCard(row);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* icon = nullptr;
    if (windowed_ || !item.icon.empty()) {
        icon = lv_label_create(row);
        lv_label_set_text(icon, item.icon.c_str());
        lv_obj_add_style(icon, item.accentIcon ? theme_.AccentText() : theme_.LabelMuted(),
                         LV_PART_MAIN);
    }

    lv_obj_t* label = lv_label_create(row);
    lv_label_set_text(label, item.label.c_str());
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_add_style(label, theme_.LabelPrimary(), LV_PART_MAIN);

    lv_obj_t* trailing = nullptr;
    if (windowed_ || !item.trailing.empty()) {
        trailing = lv_label_create(row);
        lv_label_set_text(trailing, item.trailing.c_str());
        lv_obj_add_style(trailing, theme_.LabelMuted(), LV_PART_MAIN);
    }

    auto* binding = new RowBinding{this, index};
    lv_obj_add_event_cb(row, &RowEventCb, LV_EVENT_CLICKED, binding);
    if (!windowed_) {
        lv_obj_add_event_cb(row, &RowEventCb, LV_EVENT_FOCUSED, binding);
    }
    lv_obj_add_event_cb(row, &RowDeleteCb, LV_EVENT_DELETE, binding);

    if (group_ != nullptr && !windowed_) {
        lv_group_add_obj(group_, row);
    }
    return RowRef{row, icon, label, trailing, windowed_ ? -1 : static_cast<int32_t>(index)};
}

void FocusList::BindPoolWindow() {
    if (!windowed_) {
        return;
    }
    const uint32_t accentHex = theme_.Tokens().colors.accent.primary;
    const uint32_t primaryHex = theme_.Tokens().colors.textPrimary;
    const uint32_t mutedHex = theme_.Tokens().colors.textMuted;

    const bool poolFocused = (group_ == nullptr || anchorSentinel_ == nullptr ||
                              lv_group_get_focused(group_) == anchorSentinel_);
    for (std::size_t s = 0; s < pool_.size(); ++s) {
        RowRef& ref = pool_[s];
        const int32_t logical = topRow_ + static_cast<int32_t>(s);
        if (logical < 0 || static_cast<std::size_t>(logical) >= items_.size()) {
            lv_obj_set_hidden(ref.row, true);
            ref.boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(ref.row, false);
        const FocusListItem& item = items_[static_cast<std::size_t>(logical)];
        if (ref.boundLogicalRow != logical) {
            if (ref.iconLabel != nullptr) {
                lv_obj_set_hidden(ref.iconLabel, item.icon.empty());
                lv_label_set_text(ref.iconLabel, item.icon.c_str());
                lv_obj_set_style_text_color(
                    ref.iconLabel, lv_color_hex(item.accentIcon ? accentHex : mutedHex),
                    LV_PART_MAIN);
            }
            lv_label_set_text(ref.titleLabel, item.label.c_str());
            if (ref.trailingLabel != nullptr) {
                lv_obj_set_hidden(ref.trailingLabel, item.trailing.empty());
                lv_label_set_text(ref.trailingLabel, item.trailing.c_str());
            }
            ref.boundLogicalRow = logical;
        }

        const bool isFocused = poolFocused && (logical == selectedRow_);
        const bool isCurrent = hasActive_ && (static_cast<std::size_t>(logical) == activeIndex_);
        lv_obj_set_style_text_color(ref.titleLabel,
                                    lv_color_hex(isCurrent ? accentHex : primaryHex), LV_PART_MAIN);
        if (isFocused) {
            lv_obj_add_state(ref.row, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(ref.row, LV_STATE_FOCUSED);
        }
    }
}

void FocusList::ApplyProfile(const core::DisplayProfile& profile) {
    ApplyLayout(profile.layoutClass);
}

void FocusList::ApplyLayout(core::LayoutClass layout) {
    layout_ = layout;
    const FocusListMetrics m = MetricsFor(layout_);
    const lv_font_t* labelFont =
        (layout_ == core::LayoutClass::Qvga) ? theme_.FontFor(FontRole::Meta)
                                             : theme_.FontFor(FontRole::Body);
    const lv_font_t* metaFont = theme_.FontFor(FontRole::Meta);

    lv_obj_set_style_pad_row(list_, m.rowGap, LV_PART_MAIN);
    for (const RowRef& ref : pool_) {
        ApplyRowFontsAndSizes(ref.row, m, labelFont, metaFont);
    }
}

std::size_t FocusList::FocusedIndex() const {
    if (windowed_) {
        return static_cast<std::size_t>(std::max<int32_t>(0, selectedRow_));
    }
    if (group_ == nullptr) {
        return 0;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < pool_.size(); ++i) {
        if (pool_[i].row == focused) {
            return i;
        }
    }
    return 0;
}

void FocusList::FocusIndex(std::size_t index) {
    if (items_.empty()) {
        return;
    }
    const std::size_t clamped = std::min(index, items_.size() - 1U);
    if (windowed_) {
        selectedRow_ = static_cast<int32_t>(clamped);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(items_.size()) - poolSz);
        if (selectedRow_ < topRow_) {
            topRow_ = selectedRow_;
        } else if (selectedRow_ >= topRow_ + poolSz) {
            topRow_ = selectedRow_ - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        if (group_ != nullptr && anchorSentinel_ != nullptr) {
            suppressSentinel_ = true;
            lv_group_focus_obj(anchorSentinel_);
            suppressSentinel_ = false;
            poolHasFocus_ = true;
        }
        BindPoolWindow();
        if (onFocusChange_) {
            onFocusChange_(clamped);
        }
        return;
    }
    if (group_ == nullptr || pool_.empty()) {
        return;
    }
    lv_group_focus_obj(pool_[clamped].row);
    lv_obj_scroll_to_view(pool_[clamped].row, LV_ANIM_OFF);
}

void FocusList::SetActiveIndex(std::size_t index, bool enabled) {
    hasActive_ = enabled;
    activeIndex_ = index;
    if (windowed_) {
        BindPoolWindow();
        return;
    }
    const uint32_t accentHex = theme_.Tokens().colors.accent.primary;
    const uint32_t primaryHex = theme_.Tokens().colors.textPrimary;

    for (std::size_t i = 0; i < pool_.size(); ++i) {
        if (pool_[i].titleLabel == nullptr) {
            continue;
        }
        const bool isCurrent = enabled && (i == index);
        lv_obj_set_style_text_color(pool_[i].titleLabel,
                                    lv_color_hex(isCurrent ? accentHex : primaryHex), LV_PART_MAIN);
    }
}

void FocusList::HandleRowClicked(std::size_t slotOrIndex) {
    if (!onActivate_) {
        return;
    }
    if (windowed_) {
        const std::size_t logical = static_cast<std::size_t>(std::max<int32_t>(0, topRow_)) +
                                    slotOrIndex;
        if (logical < items_.size()) {
            selectedRow_ = static_cast<int32_t>(logical);
            onActivate_(logical);
        }
        return;
    }
    onActivate_(slotOrIndex);
}

void FocusList::HandleRowFocused(std::size_t index) {
    if (!windowed_ && index < pool_.size() && pool_[index].row != nullptr) {
        lv_obj_scroll_to_view(pool_[index].row, LV_ANIM_OFF);
    }
    if (onFocusChange_) {
        onFocusChange_(index);
    }
}

void FocusList::HandleSentinelActivate() {
    if (!windowed_ || !onActivate_ || items_.empty()) {
        return;
    }
    const std::size_t idx = static_cast<std::size_t>(std::max<int32_t>(0, selectedRow_));
    if (idx < items_.size()) {
        onActivate_(idx);
    }
}

void FocusList::HandleSentinelFocus(int direction) {
    if (suppressSentinel_ || !windowed_ || items_.empty()) {
        return;
    }
    // Entering from an external sibling (e.g., Star 5 on QueueAndRateScreen): land cleanly
    // on row 0 (from prevSentinel_) or last row (from nextSentinel_) instead of bouncing back.
    if (!poolHasFocus_) {
        FocusIndex(direction < 0 ? 0U : (items_.size() - 1U));
        return;
    }
    const int32_t next = selectedRow_ + direction;
    if (next < 0 || next >= static_cast<int32_t>(items_.size())) {
        poolHasFocus_ = false;
        if (group_ != nullptr) {
            suppressSentinel_ = true;
            if (direction < 0) {
                lv_group_focus_prev(group_);
            } else {
                lv_group_focus_next(group_);
            }
            lv_obj_t* landed = lv_group_get_focused(group_);
            suppressSentinel_ = false;
            if (landed == prevSentinel_ || landed == nextSentinel_ || landed == anchorSentinel_) {
                FocusIndex(direction < 0 ? (items_.size() - 1U) : 0U);
                return;
            }
            BindPoolWindow();
        }
        return;
    }
    FocusIndex(static_cast<std::size_t>(next));
}

}  // namespace player::presentation
