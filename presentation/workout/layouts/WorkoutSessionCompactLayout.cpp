#include "workout/layouts/WorkoutSessionLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 320x480 Compact portrait: stacked exercise info, set controls, and rest timer.
class WorkoutSessionCompactLayout final : public IWorkoutSessionLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, WorkoutSessionWidgets& w,
               WorkoutActionCallback onAction) override {
        lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
        lv_obj_set_style_pad_row(root, 12, LV_PART_MAIN);
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* topCard = wk_detail::MakePaneCard(root, theme, 14, 10);
        lv_obj_set_size(topCard, LV_PCT(100), LV_SIZE_CONTENT);
        wk_detail::BuildExerciseInfo(topCard, theme, &lv_font_montserrat_20,
                                     &lv_font_montserrat_12, w);
        wk_detail::BuildWeightRepsControls(topCard, theme, group, 34, 8, &lv_font_montserrat_14, w,
                                           onAction);

        lv_obj_t* bottomCard = wk_detail::MakePaneCard(root, theme, 14, 10);
        lv_obj_set_width(bottomCard, LV_PCT(100));
        lv_obj_set_flex_grow(bottomCard, 1);
        wk_detail::BuildRestAndActions(bottomCard, theme, group, 36, 8, &lv_font_montserrat_12, w,
                                       onAction);
    }
};

}  // namespace

std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionCompactLayout() {
    return std::make_unique<WorkoutSessionCompactLayout>();
}

}  // namespace player::presentation
