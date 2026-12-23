#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "common/components/FocusList.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "workout/WorkoutViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class WorkoutHistoryScreen final : public IScreen {
public:
    WorkoutHistoryScreen(Theme& theme, const WorkoutViewState& state);
    ~WorkoutHistoryScreen() override;

    std::string Title() const override { return "Workout > History"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;

private:
    Theme& theme_;
    const WorkoutViewState& state_;
    lv_group_t* group_ = nullptr;
    std::unique_ptr<FocusList> list_;
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation
