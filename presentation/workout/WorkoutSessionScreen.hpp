#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "workout/WorkoutViewState.hpp"
#include "workout/layouts/IWorkoutSessionLayout.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class WorkoutSessionScreen final : public IScreen {
public:
    using FinishedCallback = std::function<void()>;

    WorkoutSessionScreen(Theme& theme, WorkoutViewState& state, FinishedCallback onFinished);
    ~WorkoutSessionScreen() override;

    std::string Title() const override { return "Active Session"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

private:
    void HandleAction(WorkoutAction action);
    void RefreshWidgets(bool force);

    Theme& theme_;
    WorkoutViewState& state_;
    FinishedCallback onFinished_;

    lv_group_t* group_ = nullptr;
    std::unique_ptr<IWorkoutSessionLayout> layout_;
    WorkoutSessionWidgets widgets_{};
    std::size_t savedFocusIndex_ = 4;  // Default focus on Log Set

    uint32_t lastElapsed_ = static_cast<uint32_t>(-1);
    uint16_t lastRest_ = static_cast<uint16_t>(-1);
    uint16_t lastWeight_ = static_cast<uint16_t>(-1);
    uint8_t lastReps_ = 255;
    uint8_t lastSet_ = 255;
    std::size_t lastExIdx_ = static_cast<std::size_t>(-1);
};

}  // namespace player::presentation
