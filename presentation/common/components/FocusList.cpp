#include "common/components/FocusList.hpp"

#include <lvgl.h>

#include <algorithm>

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
    rows_.clear();
}

void FocusList::SetItems(const std::vector<FocusListItem>& items) {
    ClearRows();
    rows_.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        rows_.push_back(CreateRow(items[i], i));
    }
    ApplyLayout(layout_);
    if (hasActive_) {
        SetActiveIndex(activeIndex_, true);
    }
}

void FocusList::ClearRows() {
    for (const RowRef& ref : rows_) {
        if (ref.row != nullptr) {
            lv_obj_delete(ref.row);
        }
    }
    rows_.clear();
}

FocusList::RowRef FocusList::CreateRow(const FocusListItem& item, std::size_t index) {
    lv_obj_t* row = lv_button_create(list_);
    theme_.ApplyFocusableCard(row);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (!item.icon.empty()) {
        lv_obj_t* icon = lv_label_create(row);
        lv_label_set_text(icon, item.icon.c_str());
        lv_obj_add_style(icon, item.accentIcon ? theme_.AccentText() : theme_.LabelMuted(),
                         LV_PART_MAIN);
    }

    lv_obj_t* label = lv_label_create(row);
    lv_label_set_text(label, item.label.c_str());
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_add_style(label, theme_.LabelPrimary(), LV_PART_MAIN);

    if (!item.trailing.empty()) {
        lv_obj_t* trailing = lv_label_create(row);
        lv_label_set_text(trailing, item.trailing.c_str());
        lv_obj_add_style(trailing, theme_.LabelMuted(), LV_PART_MAIN);
    }

    auto* binding = new RowBinding{this, index};
    lv_obj_add_event_cb(row, &RowEventCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(row, &RowEventCb, LV_EVENT_FOCUSED, binding);
    lv_obj_add_event_cb(row, &RowDeleteCb, LV_EVENT_DELETE, binding);

    if (group_ != nullptr) {
        lv_group_add_obj(group_, row);
    }
    return RowRef{row, label};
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
    for (const RowRef& ref : rows_) {
        ApplyRowFontsAndSizes(ref.row, m, labelFont, metaFont);
    }
}

std::size_t FocusList::FocusedIndex() const {
    if (group_ == nullptr) {
        return 0;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].row == focused) {
            return i;
        }
    }
    return 0;
}

void FocusList::FocusIndex(std::size_t index) {
    if (rows_.empty() || group_ == nullptr) {
        return;
    }
    const std::size_t clamped = std::min(index, rows_.size() - 1);
    lv_group_focus_obj(rows_[clamped].row);
    lv_obj_scroll_to_view(rows_[clamped].row, LV_ANIM_OFF);
}

void FocusList::SetActiveIndex(std::size_t index, bool enabled) {
    hasActive_ = enabled;
    activeIndex_ = index;
    const uint32_t accentHex = theme_.Tokens().colors.accent.primary;
    const uint32_t primaryHex = theme_.Tokens().colors.textPrimary;

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].titleLabel == nullptr) {
            continue;
        }
        const bool isCurrent = enabled && (i == index);
        lv_obj_set_style_text_color(rows_[i].titleLabel,
                                    lv_color_hex(isCurrent ? accentHex : primaryHex), LV_PART_MAIN);
    }
}

void FocusList::HandleRowClicked(std::size_t index) {
    if (onActivate_) {
        onActivate_(index);
    }
}

void FocusList::HandleRowFocused(std::size_t index) {
    if (index < rows_.size() && rows_[index].row != nullptr) {
        lv_obj_scroll_to_view(rows_[index].row, LV_ANIM_OFF);
    }
    if (onFocusChange_) {
        onFocusChange_(index);
    }
}

}  // namespace player::presentation
