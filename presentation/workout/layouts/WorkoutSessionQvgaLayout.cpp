#include "workout/layouts/WorkoutSessionLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 320x240 QVGA: balanced two-pane split (info & set controls left, rest timer & actions right).
// Action buttons stack vertically so "Log Set" and "End & Save" never clip at 320px width.
class WorkoutSessionQvgaLayout final : public IWorkoutSessionLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, WorkoutSessionWidgets& w,
               WorkoutActionCallback onAction) override {
        lv_obj_set_style_pad_all(root, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root, 8, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* left = wk_detail::MakePaneCard(root, theme, 8, 8);
        lv_obj_set_size(left, 152, LV_PCT(100));
        wk_detail::BuildExerciseInfo(left, theme, &lv_font_montserrat_14, &lv_font_montserrat_12, w);
        wk_detail::BuildWeightRepsControls(left, theme, group, 28, 4, &lv_font_montserrat_12, w,
                                           onAction);

        lv_obj_t* right = wk_detail::MakePaneCard(root, theme, 8, 6);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_PCT(100));
        BuildRightPane(right, theme, group, w, std::move(onAction));
    }

private:
    static void BuildRightPane(lv_obj_t* pane, Theme& theme, lv_group_t* group,
                               WorkoutSessionWidgets& w, WorkoutActionCallback onAction) {
        w.restLabel = lv_label_create(pane);
        lv_obj_add_style(w.restLabel, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(w.restLabel, &lv_font_montserrat_12, LV_PART_MAIN);

        w.restBar = lv_bar_create(pane);
        lv_obj_set_width(w.restBar, LV_PCT(100));
        lv_obj_add_style(w.restBar, theme.ProgressTrack(), LV_PART_MAIN);
        lv_obj_add_style(w.restBar, theme.ProgressFill(), LV_PART_INDICATOR);

        lv_obj_t* restRow = wk_detail::MakeRow(pane, 4);
        w.controls[5] = wk_detail::MakeBtn(restRow, theme, group, "+15s", 26,
                                           &lv_font_montserrat_12, WorkoutAction::RestAdd15,
                                           onAction);
        w.controls[6] = wk_detail::MakeBtn(restRow, theme, group, "Skip", 26,
                                           &lv_font_montserrat_12, WorkoutAction::RestSkip,
                                           onAction);

        w.controls[4] = wk_detail::MakeBtn(pane, theme, group, "Log Set", 28,
                                           &lv_font_montserrat_12, WorkoutAction::LogSet, onAction,
                                           false);
        lv_obj_set_width(w.controls[4], LV_PCT(100));

        w.controls[7] = wk_detail::MakeBtn(pane, theme, group, "End & Save", 28,
                                           &lv_font_montserrat_12, WorkoutAction::EndAndSave,
                                           onAction, false);
        lv_obj_set_width(w.controls[7], LV_PCT(100));
    }
};

}  // namespace

std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionQvgaLayout() {
    return std::make_unique<WorkoutSessionQvgaLayout>();
}

}  // namespace player::presentation
