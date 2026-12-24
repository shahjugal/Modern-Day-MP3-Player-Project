#pragma once

#include <lvgl.h>

#include <functional>
#include <string>
#include <vector>

#include "shell/AppContracts.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation::wb_workout {

struct FnBinding {
    std::function<void()> fn;
};

inline void FnClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<FnBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

inline void FnDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<FnBinding*>(lv_event_get_user_data(e));
}

inline void BindClick(lv_obj_t* obj, std::function<void()> fn) {
    auto* b = new FnBinding{std::move(fn)};
    lv_obj_add_event_cb(obj, &FnClickCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &FnDeleteCb, LV_EVENT_DELETE, b);
}

inline lv_obj_t* MakeCol(lv_obj_t* parent, int32_t gap,
                         lv_flex_align_t mainAlign = LV_FLEX_ALIGN_START,
                         lv_flex_align_t crossAlign = LV_FLEX_ALIGN_START) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, crossAlign, crossAlign);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

inline lv_obj_t* MakeRow(lv_obj_t* parent, int32_t gap,
                         lv_flex_align_t mainAlign = LV_FLEX_ALIGN_SPACE_BETWEEN) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, mainAlign, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_clickable(row, false);
    return row;
}

inline lv_obj_t* MakeScrollBody(lv_obj_t* root, const WorkbenchTheme& theme, int32_t pad,
                                int32_t rowGap) {
    lv_obj_add_style(root, theme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(root, pad, LV_PART_MAIN);
    // Reserve right gutter for auto-fade scrollbar and bottom breathing room past last item.
    lv_obj_set_style_pad_right(root, pad + 6, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(root, pad + 6, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, rowGap, LV_PART_MAIN);
    lv_obj_set_style_pad_column(root, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    // Reset alignment explicitly so reused containers never inherit SPACE_BETWEEN collapse.
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(root, true);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    EnableAutoFadeScrollbar(root, theme.IsLightMode());
    return root;
}

inline std::string FormatMuscleName(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    bool capNext = true;
    for (char c : raw) {
        if (c == '_' || c == '-') {
            out.push_back(' ');
            capNext = true;
        } else if (capNext && c >= 'a' && c <= 'z') {
            out.push_back(static_cast<char>(c - ('a' - 'A')));
            capNext = false;
        } else {
            out.push_back(c);
            capNext = false;
        }
    }
    return out;
}

inline lv_obj_t* MakeLabel(lv_obj_t* parent, const char* text, const lv_style_t* style,
                           const lv_font_t* font, bool wrap = false) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    if (style != nullptr) {
        lv_obj_add_style(lbl, style, LV_PART_MAIN);
    }
    if (font != nullptr) {
        lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    }
    lv_label_set_long_mode(lbl, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    if (wrap) {
        lv_obj_set_width(lbl, LV_PCT(100));
    }
    return lbl;
}

inline lv_obj_t* MakeActionRow(lv_obj_t* parent, const WorkbenchTheme& theme, const char* title,
                               const std::string& rightText, uint32_t rightHex,
                               std::function<void()> onClick,
                               std::vector<lv_obj_t*>& focusables, bool compact = true,
                               MediaIcon rightIcon = MediaIcon::Count,
                               bool showChevron = false) {
    lv_obj_t* btn = lv_button_create(parent);
    theme.ApplyContentRowButton(btn, compact);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_scroll_on_focus(btn, true);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(btn, 6, LV_PART_MAIN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    const lv_font_t* f = theme.ScaleFont(&lv_font_montserrat_12);
    lv_obj_t* k = MakeLabel(btn, title, theme.LabelPrimary(), f, false);
    lv_obj_set_flex_grow(k, 1);
    lv_obj_set_height(k, lv_font_get_line_height(f) + 2);

    if (rightIcon != MediaIcon::Count) {
        CreateMediaIcon(btn, rightIcon, rightHex, compact ? 10 : 12);
    }
    if (!rightText.empty()) {
        lv_obj_t* v = lv_label_create(btn);
        lv_label_set_text(v, rightText.c_str());
        lv_obj_set_style_text_color(v, lv_color_hex(rightHex), LV_PART_MAIN);
        lv_obj_set_style_text_font(v, f, LV_PART_MAIN);
    }
    if (showChevron) {
        CreateMediaIcon(btn, MediaIcon::ChevronRight, theme.MutedHex(), compact ? 10 : 11);
    }
    BindClick(btn, std::move(onClick));
    focusables.push_back(btn);
    return btn;
}

inline lv_obj_t* MakeIconPillBtn(lv_obj_t* parent, const WorkbenchTheme& theme, MediaIcon icon,
                                 const char* text, bool primary, bool danger,
                                 std::function<void()> onClick,
                                 std::vector<lv_obj_t*>& focusables, bool compact = false) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, compact ? 24 : 28);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, compact ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_column(btn, 4, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_on_focus(btn, true);

    if (danger) {
        lv_obj_set_style_bg_color(
            btn, lv_color_hex(theme.IsLightMode() ? 0xDC2626U : WorkbenchColors::kDanger),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
        theme.ApplyInsetFocusRing(btn, theme.IsLightMode() ? 0x0F172AU : 0xFFFFFFU);
    } else if (primary) {
        lv_obj_add_style(btn, theme.PrimaryBtn(), LV_PART_MAIN);
        theme.ApplyPrimaryFocusable(btn);
    } else {
        lv_obj_add_style(btn, theme.ContentRow(), LV_PART_MAIN);
        theme.ApplyFocusable(btn);
    }

    const uint32_t txtHex = danger ? 0xFFFFFFU
                                   : (primary ? theme.OnAccentTextHex() : theme.TextHex());
    CreateMediaIcon(btn, icon, txtHex, compact ? 10 : 12);
    if (text != nullptr && text[0] != '\0') {
        lv_obj_t* l = lv_label_create(btn);
        lv_label_set_text(l, text);
        lv_obj_set_style_text_color(l, lv_color_hex(txtHex), LV_PART_MAIN);
        lv_obj_set_style_text_font(l, theme.ScaleFont(compact ? &lv_font_montserrat_10
                                                              : &lv_font_montserrat_12),
                                   LV_PART_MAIN);
    }

    BindClick(btn, std::move(onClick));
    focusables.push_back(btn);
    return btn;
}

inline lv_obj_t* MakePillBtn(lv_obj_t* parent, const WorkbenchTheme& theme, const char* text,
                             bool primary, bool danger, std::function<void()> onClick,
                             std::vector<lv_obj_t*>& focusables, bool compact = false) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, compact ? 24 : 28);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, compact ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_scroll_on_focus(btn, true);

    if (danger) {
        lv_obj_set_style_bg_color(
            btn, lv_color_hex(theme.IsLightMode() ? 0xDC2626U : WorkbenchColors::kDanger),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
        theme.ApplyInsetFocusRing(btn, theme.IsLightMode() ? 0x0F172AU : 0xFFFFFFU);
    } else if (primary) {
        lv_obj_add_style(btn, theme.PrimaryBtn(), LV_PART_MAIN);
        theme.ApplyPrimaryFocusable(btn);
    } else {
        lv_obj_add_style(btn, theme.ContentRow(), LV_PART_MAIN);
        theme.ApplyFocusable(btn);
    }

    lv_obj_t* l = lv_label_create(btn);
    lv_label_set_text(l, text);
    const uint32_t txtHex = (primary || danger) ? theme.OnAccentTextHex() : theme.TextHex();
    lv_obj_set_style_text_color(l, lv_color_hex(danger ? 0xFFFFFFU : txtHex), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, theme.ScaleFont(compact ? &lv_font_montserrat_10
                                                          : &lv_font_montserrat_12),
                               LV_PART_MAIN);
    lv_obj_center(l);

    BindClick(btn, std::move(onClick));
    focusables.push_back(btn);
    return btn;
}

inline lv_obj_t* MakeBannerCard(lv_obj_t* parent, const WorkbenchTheme& theme, const char* text,
                                uint32_t colorHex) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_add_style(card, theme.ContentCard(), LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 6, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_clickable(card, false);
    lv_obj_t* lbl = MakeLabel(card, text, nullptr, theme.ScaleFont(&lv_font_montserrat_10), true);
    lv_obj_set_style_text_color(lbl, lv_color_hex(colorHex), LV_PART_MAIN);
    return card;
}

inline void ReplaceGroup(lv_group_t* group, const std::vector<lv_obj_t*>& objs) {
    if (group == nullptr) {
        return;
    }
    lv_group_remove_all_objs(group);
    for (lv_obj_t* o : objs) {
        if (o != nullptr) {
            lv_group_add_obj(group, o);
        }
    }
}

}  // namespace player::presentation::wb_workout
