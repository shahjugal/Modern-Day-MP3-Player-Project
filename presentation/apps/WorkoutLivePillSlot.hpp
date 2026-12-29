#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include "apps/WorkoutAppModule.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation::workout_slot {

std::unique_ptr<IHomeSlotInstance> CreateWorkoutLivePillSlot(
    lv_obj_t* parent, WorkbenchTheme& theme,
    std::function<int16_t()> getEffectiveTzOffsetMin, core::WorkoutService* svc,
    WorkoutModuleCallbacks& callbacks, HomeSlotSize size, const HomeSlotRenderContext& ctx);

}  // namespace player::presentation::workout_slot
