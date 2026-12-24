#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "common/navigation/IScreen.hpp"
#include "workbench/UiScreenFactory.hpp"

namespace player::presentation {

enum class WorkoutRoute : uint8_t {
    Hub = 0,
    Active = 1,
    Routines = 2,
    Exercises = 3,
    History = 4,
    Transfer = 5,       // Import from SD (Export lives in main Settings -> Workout)
    CreateRoutine = 6,  // Active 72/28 table reused in Template Mode
};

// Optional shared callbacks for the Modern Workbench Workout screens.
struct WorkoutScreenCallbacks {
    std::function<void(WorkoutRoute)> onNavigate{};
    std::function<void(WorkoutRoute)> onReplaceWith{};
    std::function<void()> onBack{};
    std::function<void(const core::Routine&)> onEditRoutine{};
};

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHubScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutRoutinesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

// Paginated 2x3 body-part library -> exercise list -> Exercise PR detail.
std::unique_ptr<IScreen> MakeWorkbenchWorkoutExercisesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    bool pickForActiveSession, WorkoutScreenCallbacks callbacks);

// Active workout (72/28 drill-in table, Hevy green lock, long-press Trash, 2x3 Body-Part popup).
std::unique_ptr<IScreen> MakeWorkbenchWorkoutActiveScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

// Template Mode (same 72/28 table without checkboxes) for Create / Edit Routine.
// If initialDraft is nullptr, creates a brand-new draft (persists ONLY on Save).
std::unique_ptr<IScreen> MakeWorkbenchWorkoutCreateRoutineScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks, const core::Routine* initialDraft = nullptr);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHistoryScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks);

std::unique_ptr<IScreen> MakeWorkbenchWorkoutTransferScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    core::WorkoutTransferService& transfer, WorkoutScreenCallbacks callbacks);

}  // namespace player::presentation
