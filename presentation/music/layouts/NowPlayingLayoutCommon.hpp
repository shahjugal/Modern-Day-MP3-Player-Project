#pragma once

#include <lvgl.h>

#include "music/layouts/INowPlayingLayout.hpp"

namespace player::presentation::np_detail {

struct ActionBinding {
    NowPlayingActionCallback cb;
    NowPlayingAction action;
};

inline void ActionEventCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* binding = static_cast<ActionBinding*>(lv_event_get_user_data(e));
    if (binding != nullptr && binding->cb) {
        binding->cb(binding->action);
    }
}

inline void ActionDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ActionBinding*>(lv_event_get_user_data(e));
}

inline lv_obj_t* MakeControlButton(lv_obj_t* parent, Theme& theme, lv_group_t* group,
                                   const char* text, int16_t w, int16_t h, const lv_font_t* font,
                                   NowPlayingAction action, NowPlayingActionCallback cb,
                                   lv_obj_t*& outLabel) {
    lv_obj_t* btn = lv_button_create(parent);
    theme.ApplyFocusableCard(btn);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    outLabel = lv_label_create(btn);
    lv_label_set_text(outLabel, text);
    lv_obj_add_style(outLabel, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outLabel, font, LV_PART_MAIN);

    auto* binding = new ActionBinding{std::move(cb), action};
    lv_obj_add_event_cb(btn, &ActionEventCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &ActionDeleteCb, LV_EVENT_DELETE, binding);

    if (group != nullptr) {
        lv_group_add_obj(group, btn);
    }
    return btn;
}

inline lv_obj_t* MakeTransparentRow(lv_obj_t* parent, int16_t gap) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);
    return row;
}

inline lv_obj_t* BuildArtworkBlock(lv_obj_t* parent, Theme& theme, int16_t size,
                                   const lv_font_t* iconFont, lv_obj_t*& outBox,
                                   lv_obj_t*& outIcon, lv_obj_t*& outBadgeLabel) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(col, false);

    outBox = lv_obj_create(col);
    lv_obj_set_size(outBox, size, size);
    lv_obj_add_style(outBox, theme.Card(), LV_PART_MAIN);
    lv_obj_set_flex_align(outBox, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(outBox, false);

    outIcon = lv_label_create(outBox);
    lv_label_set_text(outIcon, LV_SYMBOL_AUDIO);
    lv_obj_add_style(outIcon, theme.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outIcon, iconFont, LV_PART_MAIN);

    outBadgeLabel = lv_label_create(col);
    lv_obj_add_style(outBadgeLabel, theme.Pill(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outBadgeLabel, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(outBadgeLabel, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(outBadgeLabel, 2, LV_PART_MAIN);
    return col;
}

inline void BuildProgressSection(lv_obj_t* parent, Theme& theme, NowPlayingWidgets& w) {
    w.progressBar = lv_bar_create(parent);
    lv_obj_set_width(w.progressBar, LV_PCT(100));
    lv_obj_add_style(w.progressBar, theme.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(w.progressBar, theme.ProgressFill(), LV_PART_INDICATOR);

    lv_obj_t* timeRow = MakeTransparentRow(parent, 0);
    lv_obj_set_flex_align(timeRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    w.elapsedLabel = lv_label_create(timeRow);
    lv_obj_add_style(w.elapsedLabel, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.elapsedLabel, theme.FontFor(FontRole::Meta), LV_PART_MAIN);

    w.durationLabel = lv_label_create(timeRow);
    lv_obj_add_style(w.durationLabel, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.durationLabel, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
}

struct ControlButtonSizes {
    int16_t transportW;
    int16_t transportH;
    int16_t modeW;
    int16_t modeH;
    int16_t gap;
};

inline void BuildControlRows(lv_obj_t* parent, Theme& theme, lv_group_t* group,
                             const ControlButtonSizes& sz, const lv_font_t* font,
                             NowPlayingWidgets& w, NowPlayingActionCallback onAction) {
    lv_obj_t* transport = MakeTransparentRow(parent, sz.gap);
    lv_obj_t* unused = nullptr;
    w.controls[0] = MakeControlButton(transport, theme, group, LV_SYMBOL_PREV, sz.transportW,
                                      sz.transportH, font, NowPlayingAction::Prev, onAction,
                                      unused);
    w.controls[1] = MakeControlButton(transport, theme, group, LV_SYMBOL_PLAY, sz.transportW + 8,
                                      sz.transportH, font, NowPlayingAction::PlayPause, onAction,
                                      w.playLabel);
    w.controls[2] = MakeControlButton(transport, theme, group, LV_SYMBOL_NEXT, sz.transportW,
                                      sz.transportH, font, NowPlayingAction::Next, onAction,
                                      unused);

    lv_obj_t* modes = MakeTransparentRow(parent, sz.gap);
    w.controls[3] = MakeControlButton(modes, theme, group, LV_SYMBOL_SHUFFLE, sz.modeW, sz.modeH,
                                      font, NowPlayingAction::Shuffle, onAction, w.shuffleLabel);
    w.controls[4] = MakeControlButton(modes, theme, group, "Rpt:Off", sz.modeW + 6, sz.modeH, font,
                                      NowPlayingAction::Repeat, onAction, w.repeatLabel);
    w.controls[5] = MakeControlButton(modes, theme, group, "Queue", sz.modeW, sz.modeH, font,
                                      NowPlayingAction::QueueAndRate, onAction, unused);
}

inline void BuildTrackHeader(lv_obj_t* parent, Theme& theme, const lv_font_t* titleFont,
                             lv_text_align_t align, NowPlayingWidgets& w) {
    w.titleLabel = lv_label_create(parent);
    lv_obj_set_width(w.titleLabel, LV_PCT(100));
    lv_label_set_long_mode(w.titleLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(w.titleLabel, align, LV_PART_MAIN);
    lv_obj_add_style(w.titleLabel, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.titleLabel, titleFont, LV_PART_MAIN);

    w.metaLabel = lv_label_create(parent);
    lv_obj_set_width(w.metaLabel, LV_PCT(100));
    lv_label_set_long_mode(w.metaLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(w.metaLabel, align, LV_PART_MAIN);
    lv_obj_add_style(w.metaLabel, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.metaLabel, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
}

inline lv_obj_t* BuildBackdropPanel(lv_obj_t* root, Theme& theme, int16_t outerPad,
                                    int16_t innerPad, lv_flex_flow_t flow, int16_t gap) {
    lv_obj_set_style_pad_all(root, outerPad, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    lv_obj_t* panel = lv_obj_create(root);
    lv_obj_set_size(panel, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(panel, theme.Card(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(panel, innerPad, LV_PART_MAIN);
    lv_obj_set_style_pad_row(panel, gap, LV_PART_MAIN);
    lv_obj_set_style_pad_column(panel, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(panel, flow);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(panel, false);
    return panel;
}

}  // namespace player::presentation::np_detail
