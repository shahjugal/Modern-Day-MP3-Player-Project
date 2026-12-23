#include "workout/layouts/WorkoutSessionLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 480x320 Standard landscape: balanced two-pane split.
class WorkoutSessionStandardLayout final : public IWorkoutSessionLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, WorkoutSessionWidgets& w,
               WorkoutActionCallback onAction) override {
        lv_obj_set_style_pad_all(root, 14, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root, 14, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* left = wk_detail::MakePaneCard(root, theme, 14, 12);
        lv_obj_set_size(left, 224, LV_PCT(100));
        wk_detail::BuildExerciseInfo(left, theme, &lv_font_montserrat_18, &lv_font_montserrat_12, w);
        wk_detail::BuildWeightRepsControls(left, theme, group, 34, 6, &lv_font_montserrat_14, w,
                                           onAction);

        lv_obj_t* right = wk_detail::MakePaneCard(root, theme, 14, 12);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_PCT(100));
        wk_detail::BuildRestAndActions(right, theme, group, 34, 8, &lv_font_montserrat_12, w,
                                       onAction);
    }
};

}  // namespace

std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionStandardLayout() {
    return std::make_unique<WorkoutSessionStandardLayout>();
}

}  // namespace player::presentation
