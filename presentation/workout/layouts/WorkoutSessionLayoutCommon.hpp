#pragma once

#include <lvgl.h>

#include "workout/layouts/IWorkoutSessionLayout.hpp"

namespace player::presentation::wk_detail {

struct WkActionBinding {
    WorkoutActionCallback cb;
    WorkoutAction action;
};

inline void WkActionCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<WkActionBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->cb) {
        b->cb(b->action);
    }
}

inline void WkActionDelCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<WkActionBinding*>(lv_event_get_user_data(e));
}

inline lv_obj_t* MakeRow(lv_obj_t* parent, int16_t gap) {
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

inline lv_obj_t* MakeBtn(lv_obj_t* parent, Theme& theme, lv_group_t* group, const char* text,
                         int16_t h, const lv_font_t* font, WorkoutAction action,
                         WorkoutActionCallback cb, bool flexGrow = true) {
    lv_obj_t* btn = lv_button_create(parent);
    theme.ApplyFocusableCard(btn);
    if (flexGrow) {
        lv_obj_set_flex_grow(btn, 1);
    }
    lv_obj_set_height(btn, h);
    lv_obj_set_style_pad_hor(btn, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 0, LV_PART_MAIN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_add_style(lbl, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);

    auto* binding = new WkActionBinding{std::move(cb), action};
    lv_obj_add_event_cb(btn, &WkActionCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &WkActionDelCb, LV_EVENT_DELETE, binding);
    if (group != nullptr) {
        lv_group_add_obj(group, btn);
    }
    return btn;
}

inline lv_obj_t* MakePaneCard(lv_obj_t* parent, Theme& theme, int16_t pad, int16_t gap) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_add_style(card, theme.Card(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, pad, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(card, false);
    return card;
}

inline void BuildExerciseInfo(lv_obj_t* pane, Theme& theme, const lv_font_t* titleFont,
                              const lv_font_t* metaFont, WorkoutSessionWidgets& w) {
    lv_obj_t* topRow = MakeRow(pane, 6);
    lv_obj_set_flex_align(topRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    w.setLabel = lv_label_create(topRow);
    lv_obj_add_style(w.setLabel, theme.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.setLabel, metaFont, LV_PART_MAIN);

    w.timerLabel = lv_label_create(topRow);
    lv_obj_add_style(w.timerLabel, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.timerLabel, metaFont, LV_PART_MAIN);

    w.exerciseLabel = lv_label_create(pane);
    lv_obj_set_width(w.exerciseLabel, LV_PCT(100));
    lv_label_set_long_mode(w.exerciseLabel, LV_LABEL_LONG_DOT);
    lv_obj_add_style(w.exerciseLabel, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.exerciseLabel, titleFont, LV_PART_MAIN);
}

inline void BuildWeightRepsControls(lv_obj_t* pane, Theme& theme, lv_group_t* group, int16_t btnH,
                                    int16_t gap, const lv_font_t* metaFont,
                                    WorkoutSessionWidgets& w, WorkoutActionCallback onAction) {
    lv_obj_t* wRow = MakeRow(pane, gap);
    w.weightLabel = lv_label_create(wRow);
    lv_obj_set_flex_grow(w.weightLabel, 1);
    lv_obj_add_style(w.weightLabel, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.weightLabel, metaFont, LV_PART_MAIN);
    w.controls[0] = MakeBtn(wRow, theme, group, "-5", btnH, metaFont, WorkoutAction::WeightDown,
                            onAction, false);
    w.controls[1] = MakeBtn(wRow, theme, group, "+5", btnH, metaFont, WorkoutAction::WeightUp,
                            onAction, false);

    lv_obj_t* rRow = MakeRow(pane, gap);
    w.repsLabel = lv_label_create(rRow);
    lv_obj_set_flex_grow(w.repsLabel, 1);
    lv_obj_add_style(w.repsLabel, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.repsLabel, metaFont, LV_PART_MAIN);
    w.controls[2] = MakeBtn(rRow, theme, group, "-1", btnH, metaFont, WorkoutAction::RepsDown,
                            onAction, false);
    w.controls[3] = MakeBtn(rRow, theme, group, "+1", btnH, metaFont, WorkoutAction::RepsUp,
                            onAction, false);
}

inline void BuildRestAndActions(lv_obj_t* pane, Theme& theme, lv_group_t* group, int16_t btnH,
                                int16_t gap, const lv_font_t* metaFont, WorkoutSessionWidgets& w,
                                WorkoutActionCallback onAction) {
    w.restLabel = lv_label_create(pane);
    lv_obj_add_style(w.restLabel, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(w.restLabel, metaFont, LV_PART_MAIN);

    w.restBar = lv_bar_create(pane);
    lv_obj_set_width(w.restBar, LV_PCT(100));
    lv_obj_add_style(w.restBar, theme.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(w.restBar, theme.ProgressFill(), LV_PART_INDICATOR);

    lv_obj_t* restRow = MakeRow(pane, gap);
    w.controls[5] = MakeBtn(restRow, theme, group, "+15s", btnH, metaFont, WorkoutAction::RestAdd15,
                            onAction);
    w.controls[6] = MakeBtn(restRow, theme, group, "Skip", btnH, metaFont, WorkoutAction::RestSkip,
                            onAction);

    lv_obj_t* saveRow = MakeRow(pane, gap);
    w.controls[4] = MakeBtn(saveRow, theme, group, "Log Set", btnH, metaFont, WorkoutAction::LogSet,
                            onAction);
    w.controls[7] = MakeBtn(saveRow, theme, group, "End & Save", btnH, metaFont,
                            WorkoutAction::EndAndSave, onAction);
}

}  // namespace player::presentation::wk_detail
