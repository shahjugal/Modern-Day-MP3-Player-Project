#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "common/navigation/IScreen.hpp"
#include "workbench/UiScreenFactory.hpp"

typedef struct _lv_obj_t lv_obj_t;

namespace player::presentation {

enum class WorkoutRoute : uint8_t {
    Hub = 0,
    Active = 1,
    Routines = 2,
    Exercises = 3,
    History = 4,
    Transfer = 5,
    Settings = 6,
};

// Shared row builder used by both Settings -> Workout and WorkbenchWorkoutSettingsScreen.
// Row indices: 0=DefaultRest, 1=AutoStartRest, 2=RestCues, 3=WeightUnit, 4=StepKg, 5=StepLb, 6=ExportFmt.
void BuildWorkoutSettingsRows(
    lv_obj_t* host, WorkbenchTheme& theme, const SettingsViewState& settings,
    const std::function<void(lv_obj_t* rowObj, int rowIndex)>& registerRow,
    std::vector<lv_obj_t*>& outFocusables);

// Optional shared callbacks for the Modern Workbench Workout screens.
struct WorkoutScreenCallbacks {
    std::function<void(WorkoutRoute)> onNavigate{};
    std::function<void()> onBack{};
};

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHubScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutRoutinesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

// If pickForActiveSession is true, selecting an exercise adds it to the active session and pops back.
std::unique_ptr<IScreen> MakeWorkbenchWorkoutExercisesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    bool pickForActiveSession, WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutActiveScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHistoryScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutTransferScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    core::WorkoutTransferService& transfer, WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutSettingsScreen(
    UiFactoryContext& uiCtx, WorkoutScreenCallbacks callbacks);

}  // namespace player::presentation
