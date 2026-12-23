#pragma once

#include <vector>

#include "domain/workout/WorkoutTypes.hpp"

namespace player::core {

std::vector<ExerciseDef> BuildStarterExercises();
std::vector<Routine> BuildStarterRoutines();

}  // namespace player::core
