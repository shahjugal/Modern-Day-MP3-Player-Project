#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "shell/AppContracts.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutHomeScreen.hpp"

namespace player::core {
class WorkoutService;
class WorkoutTransferService;
}  // namespace player::core

namespace player::presentation {

struct WorkoutModuleCallbacks {
    std::function<void()> onOpenWorkout;
    std::function<void(WorkoutMenuAction)> onMenuAction;
    // Appended with default so legacy aggregate initializers compile cleanly.
    std::function<void(WorkoutRoute)> onNavigate{};
};

// Built-in Workout app module (offline-ready; Music remains media-session owner).
// Exposes 4 slot providers: workout.summary, workout.last_session, workout.status, workout.live_pill.
class WorkoutAppModule final : public IAppModule {
public:
    WorkoutAppModule(UiFactoryContext& uiCtx, WorkoutModuleCallbacks callbacks,
                     core::WorkoutService* workoutService = nullptr,
                     core::WorkoutTransferService* transferService = nullptr);
    ~WorkoutAppModule() override;

    WorkoutAppModule(const WorkoutAppModule&) = delete;
    WorkoutAppModule& operator=(const WorkoutAppModule&) = delete;
    WorkoutAppModule(WorkoutAppModule&&) = delete;
    WorkoutAppModule& operator=(WorkoutAppModule&&) = delete;

    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass layout) const override;
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                            std::function<void()> onBack) override;
    std::vector<IHomeSlotProvider*> SlotProviders() override;

private:
    struct Impl;
    UiFactoryContext& uiCtx_;
    WorkoutModuleCallbacks callbacks_;
    core::WorkoutService* workoutService_ = nullptr;
    core::WorkoutTransferService* transferService_ = nullptr;
    AppTileDescriptor desc_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace player::presentation
