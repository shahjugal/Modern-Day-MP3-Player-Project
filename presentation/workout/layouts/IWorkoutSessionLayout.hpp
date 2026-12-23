#pragma once

#include <array>
#include <functional>
#include <memory>

#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

enum class WorkoutAction {
    WeightDown,
    WeightUp,
    RepsDown,
    RepsUp,
    LogSet,
    RestAdd15,
    RestSkip,
    EndAndSave,
};

struct WorkoutSessionWidgets {
    lv_obj_t* timerLabel = nullptr;
    lv_obj_t* exerciseLabel = nullptr;
    lv_obj_t* setLabel = nullptr;
    lv_obj_t* weightLabel = nullptr;
    lv_obj_t* repsLabel = nullptr;
    lv_obj_t* restLabel = nullptr;
    lv_obj_t* restBar = nullptr;
    std::array<lv_obj_t*, 8> controls{};
};

using WorkoutActionCallback = std::function<void(WorkoutAction)>;

class IWorkoutSessionLayout {
public:
    virtual ~IWorkoutSessionLayout() = default;

    virtual void Build(lv_obj_t* root, lv_group_t* group, Theme& theme,
                       WorkoutSessionWidgets& outWidgets, WorkoutActionCallback onAction) = 0;
};

std::unique_ptr<IWorkoutSessionLayout> CreateWorkoutSessionLayout(core::LayoutClass layout);

}  // namespace player::presentation
