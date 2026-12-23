#include "workout/layouts/WorkoutSessionLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 800x480 Wide landscape: spacious two-pane split with larger typography.
class WorkoutSessionWideLayout final : public IWorkoutSessionLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, WorkoutSessionWidgets& w,
               WorkoutActionCallback onAction) override {
        lv_obj_set_style_pad_all(root, 28, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root, 24, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* left = wk_detail::MakePaneCard(root, theme, 24, 18);
        lv_obj_set_size(left, 370, LV_PCT(100));
        wk_detail::BuildExerciseInfo(left, theme, &lv_font_montserrat_28, &lv_font_montserrat_14, w);
        wk_detail::BuildWeightRepsControls(left, theme, group, 44, 10, &lv_font_montserrat_16, w,
                                           onAction);

        lv_obj_t* right = wk_detail::MakePaneCard(root, theme, 24, 18);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_PCT(100));
        wk_detail::BuildRestAndActions(right, theme, group, 46, 12, &lv_font_montserrat_14, w,
                                       onAction);
    }
};

}  // namespace

std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionWideLayout() {
    return std::make_unique<WorkoutSessionWideLayout>();
}

}  // namespace player::presentation
