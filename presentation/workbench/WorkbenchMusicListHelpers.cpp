#include "workbench/WorkbenchMusicListHelpers.hpp"

#include <lvgl.h>

#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation::music_list_helpers {
namespace {

struct IndexBinding {
    void* screen = nullptr;
    std::size_t index = 0;
    void (*fn)(void*, std::size_t) = nullptr;
};

void BindingClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<IndexBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn != nullptr) {
        b->fn(b->screen, b->index);
    }
}

void BindingDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<IndexBinding*>(lv_event_get_user_data(e));
}

}  // namespace

bool ParsePagedGroupFilter(const std::string& filter, uint32_t& outIdx, std::string& outName) {
    if (filter.compare(0, 5, "#grp:") != 0) {
        return false;
    }
    const std::size_t sep = filter.find(':', 5);
    if (sep == std::string::npos || sep == 5) {
        return false;
    }
    uint64_t idx = 0;
    for (std::size_t i = 5; i < sep; ++i) {
        const char ch = filter[i];
        if (ch < '0' || ch > '9') {
            return false;
        }
        idx = idx * 10U + static_cast<uint64_t>(ch - '0');
    }
    outIdx = static_cast<uint32_t>(idx);
    outName = filter.substr(sep + 1);
    return true;
}

void AttachClick(lv_obj_t* obj, void* screen, std::size_t index,
                 void (*fn)(void*, std::size_t)) {
    auto* b = new IndexBinding{screen, index, fn};
    lv_obj_add_event_cb(obj, &BindingClickCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &BindingDeleteCb, LV_EVENT_DELETE, b);
}

void SetSingleLineLabel(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font));
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

lv_obj_t* MakeScrollColumn(lv_obj_t* parent, int32_t pad, int32_t gap, bool lightMode) {
    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_size(scroll, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, pad, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, pad + 6, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    EnableAutoFadeScrollbar(scroll, lightMode);
    return scroll;
}

lv_obj_t* MakeTextColumn(lv_obj_t* parent) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_right(col, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

void ApplyTierBadge(lv_obj_t* badge, lv_obj_t* lbl, const WorkbenchTheme& theme,
                    const TrackInfo& track, bool animEnabled) {
    lv_obj_remove_style(badge, theme.BadgeGif(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeArt(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    if (track.hasGif && animEnabled) {
        lv_obj_add_style(badge, theme.BadgeGif(), LV_PART_MAIN);
        lv_label_set_text(lbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        lv_obj_add_style(badge, theme.BadgeArt(), LV_PART_MAIN);
        lv_label_set_text(lbl, "ART");
        return;
    }
    lv_obj_add_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    lv_label_set_text(lbl, "NO ART");
}

void BuildSdCardRemovedPane(lv_obj_t* root, const WorkbenchTheme& theme, lv_group_t* group,
                            std::vector<lv_obj_t*>& focusables, void* screen,
                            void (*backFn)(void*, std::size_t), bool hasBack) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

    lv_obj_t* title = lv_label_create(root);
    lv_label_set_text(title, "microSD Card Not Inserted");
    lv_obj_set_style_text_color(title, lv_color_hex(theme.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, theme.ScaleFont(&lv_font_montserrat_14), LV_PART_MAIN);

    lv_obj_t* body = lv_label_create(root);
    lv_label_set_text(
        body, "Insert a microSD card to browse and play music.\nWorkout and Settings remain "
              "available offline.");
    lv_obj_add_style(body, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(body, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_width(body, LV_PCT(90));

    if (!hasBack) {
        return;
    }
    lv_obj_t* btn = lv_button_create(root);
    lv_obj_add_style(btn, theme.CardSm(), LV_PART_MAIN);
    theme.ApplyFocusable(btn);
    lv_obj_set_style_pad_hor(btn, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 7, LV_PART_MAIN);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "Back");
    lv_obj_add_style(lbl, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachClick(btn, screen, 0, backFn);
    lv_group_add_obj(group, btn);
    focusables.push_back(btn);
}

std::size_t FindFocused(lv_group_t* group, const std::vector<lv_obj_t*>& focusables,
                        std::size_t fallback) {
    if (group == nullptr) {
        return fallback;
    }
    lv_obj_t* focused = lv_group_get_focused(group);
    for (std::size_t i = 0; i < focusables.size(); ++i) {
        if (focusables[i] == focused) {
            return i;
        }
    }
    return fallback;
}

}  // namespace player::presentation::music_list_helpers
