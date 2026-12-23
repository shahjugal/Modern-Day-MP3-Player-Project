#include "workout/WorkoutSessionScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

namespace player::presentation {

std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionQvgaLayout();
std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionCompactLayout();
std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionStandardLayout();
std::unique_ptr<IWorkoutSessionLayout> MakeWorkoutSessionWideLayout();

std::unique_ptr<IWorkoutSessionLayout> CreateWorkoutSessionLayout(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return MakeWorkoutSessionQvgaLayout();
        case core::LayoutClass::Compact:
            return MakeWorkoutSessionCompactLayout();
        case core::LayoutClass::Standard:
            return MakeWorkoutSessionStandardLayout();
        case core::LayoutClass::Wide:
            return MakeWorkoutSessionWideLayout();
    }
    return MakeWorkoutSessionStandardLayout();
}

WorkoutSessionScreen::WorkoutSessionScreen(Theme& theme, WorkoutViewState& state,
                                           FinishedCallback onFinished)
    : theme_(theme), state_(state), onFinished_(std::move(onFinished)) {}

WorkoutSessionScreen::~WorkoutSessionScreen() {
    DestroyView();
}

void WorkoutSessionScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);
    widgets_ = WorkoutSessionWidgets{};

    layout_ = CreateWorkoutSessionLayout(profile.layoutClass);
    layout_->Build(root, group_, theme_, widgets_,
                   [this](WorkoutAction action) { HandleAction(action); });

    RefreshWidgets(true);
    SetFocusIndex(savedFocusIndex_);
}

void WorkoutSessionScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    layout_.reset();
    widgets_ = WorkoutSessionWidgets{};
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkoutSessionScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < widgets_.controls.size(); ++i) {
        if (widgets_.controls[i] == focused) {
            return i;
        }
    }
    return savedFocusIndex_;
}

void WorkoutSessionScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = std::min<std::size_t>(index, widgets_.controls.size() - 1);
    if (group_ != nullptr && widgets_.controls[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(widgets_.controls[savedFocusIndex_]);
    }
}

void WorkoutSessionScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void WorkoutSessionScreen::SyncFromState() {
    RefreshWidgets(false);
}

void WorkoutSessionScreen::HandleAction(WorkoutAction action) {
    switch (action) {
        case WorkoutAction::WeightDown:
            state_.AdjustWeight(-5);
            break;
        case WorkoutAction::WeightUp:
            state_.AdjustWeight(5);
            break;
        case WorkoutAction::RepsDown:
            state_.AdjustReps(-1);
            break;
        case WorkoutAction::RepsUp:
            state_.AdjustReps(1);
            break;
        case WorkoutAction::LogSet:
            state_.LogSet();
            break;
        case WorkoutAction::RestAdd15:
            state_.AddRestSeconds(15);
            break;
        case WorkoutAction::RestSkip:
            state_.SkipRest();
            break;
        case WorkoutAction::EndAndSave:
            state_.EndAndSave();
            if (onFinished_) {
                onFinished_();
            }
            return;
    }
    RefreshWidgets(true);
}

void WorkoutSessionScreen::RefreshWidgets(bool force) {
    if (widgets_.timerLabel == nullptr) {
        return;
    }
    const ActiveWorkoutState& s = state_.session;
    const bool unchanged = !force && lastElapsed_ == s.elapsedSec &&
                           lastRest_ == s.restRemainingSec && lastWeight_ == s.weightKg &&
                           lastReps_ == s.reps && lastSet_ == s.completedSets &&
                           lastExIdx_ == s.exerciseIndex;
    if (unchanged) {
        return;
    }
    lastElapsed_ = s.elapsedSec;
    lastRest_ = s.restRemainingSec;
    lastWeight_ = s.weightKg;
    lastReps_ = s.reps;
    lastSet_ = s.completedSets;
    lastExIdx_ = s.exerciseIndex;

    lv_label_set_text(widgets_.timerLabel, WorkoutViewState::FormatClock(s.elapsedSec).c_str());
    lv_label_set_text(widgets_.exerciseLabel, state_.CurrentExercise().c_str());

    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "Set %u/%u", static_cast<unsigned>(s.completedSets),
                  static_cast<unsigned>(s.targetSets));
    lv_label_set_text(widgets_.setLabel, buf);

    std::snprintf(buf, sizeof(buf), "%u kg", static_cast<unsigned>(s.weightKg));
    lv_label_set_text(widgets_.weightLabel, buf);

    std::snprintf(buf, sizeof(buf), "%u reps", static_cast<unsigned>(s.reps));
    lv_label_set_text(widgets_.repsLabel, buf);

    if (s.restRemainingSec > 0) {
        std::snprintf(buf, sizeof(buf), "Rest: %s",
                      WorkoutViewState::FormatClock(s.restRemainingSec).c_str());
    } else {
        std::snprintf(buf, sizeof(buf), "Rest: Ready");
    }
    lv_label_set_text(widgets_.restLabel, buf);

    const int32_t maxRest = std::max<int32_t>(1, s.restMaxSec);
    lv_bar_set_range(widgets_.restBar, 0, maxRest);
    lv_bar_set_value(widgets_.restBar, static_cast<int32_t>(s.restRemainingSec), LV_ANIM_OFF);
}

}  // namespace player::presentation
