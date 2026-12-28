#pragma once

#include <cstdint>
#include <functional>
#include <memory>

#include "apps/WorkoutAppModule.hpp"

namespace player::presentation::workout_slot {

std::unique_ptr<IHomeSlotInstance> CreateWorkoutLivePillSlot(
    lv_obj_t* parent, WorkbenchTheme& theme, const SettingsViewState& settings,
    const std::function<int16_t()>& getLocalTzOffset, core::WorkoutService* svc,
    WorkoutModuleCallbacks& callbacks, HomeSlotSize size, const HomeSlotRenderContext& ctx);

}  // namespace player::presentation::workout_slot
