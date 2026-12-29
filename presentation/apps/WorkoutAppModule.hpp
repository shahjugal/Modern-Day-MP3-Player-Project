#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "shell/AppContracts.hpp"

namespace player::core {
struct UserSettings;
class WorkoutService;
class WorkoutTransferService;
}  // namespace player::core

namespace player::presentation {

struct IAppHost;
struct UiFactoryContext;
struct WorkoutScreenCallbacks;
enum class WorkoutMenuAction;
enum class WorkoutRoute : uint8_t;

struct WorkoutModuleCallbacks {
    std::function<void()> onOpenWorkout;
    std::function<void(WorkoutMenuAction)> onMenuAction;
    std::function<void(WorkoutRoute)> onNavigate{};
};

// Built-in Workout app module (offline-ready; Music remains media-session owner).
// Owns internal Workout screen routing (Modern & Classic) via IAppHost and exposes 4 slot
// providers: workout.summary, workout.last_session, workout.status, workout.live_pill.
class WorkoutAppModule final : public IAppModule {
public:
    WorkoutAppModule(UiFactoryContext& uiCtx, WorkoutModuleCallbacks callbacks = {},
                     core::WorkoutService* workoutService = nullptr,
                     core::WorkoutTransferService* transferService = nullptr);
    ~WorkoutAppModule() override;

    WorkoutAppModule(const WorkoutAppModule&) = delete;
    WorkoutAppModule& operator=(const WorkoutAppModule&) = delete;
    WorkoutAppModule(WorkoutAppModule&&) = delete;
    WorkoutAppModule& operator=(WorkoutAppModule&&) = delete;

    void AttachHost(IAppHost* host) { host_ = host; }
    void OpenRoute(WorkoutRoute route, bool pickForActive = false);
    void OpenTransfer();
    void HandleMenuAction(WorkoutMenuAction action);

    static void SyncPrefsFromSettings(const core::UserSettings& cfg,
                                      core::WorkoutService& workoutService);

    const AppTileDescriptor& Describe() const override { return desc_; }
    std::string SubtitleForLayout(core::LayoutClass layout) const override;
    std::unique_ptr<IScreen> MakeRootScreen(core::UiStyle style,
                                            std::function<void()> onBack) override;
    void Launch(IAppHost& host) override;
    std::vector<IHomeSlotProvider*> SlotProviders() override;

private:
    WorkoutScreenCallbacks MakeScreenCallbacks(bool activeOrigin);

    struct Impl;
    UiFactoryContext& uiCtx_;
    IAppHost* host_ = nullptr;
    WorkoutModuleCallbacks callbacks_;
    core::WorkoutService* workoutService_ = nullptr;
    core::WorkoutTransferService* transferService_ = nullptr;
    AppTileDescriptor desc_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace player::presentation
