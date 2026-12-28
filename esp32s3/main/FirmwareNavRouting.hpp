#pragma once

#include <functional>
#include <string>

#include "FirmwareContext.hpp"
#include "common/navigation/Navigator.hpp"
#include "esp_log.h"
#include "shell/AppRegistry.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

namespace player::firmware {

inline void OpenFirmwareNowPlaying(presentation::Navigator& navigator,
                                   presentation::UiFactoryContext& uiCtx) {
    using presentation::UiScreenFactory;
    navigator.QueuePush(UiScreenFactory::MakeNowPlaying(
        uiCtx, [&navigator, &uiCtx]() { navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx)); },
        [&navigator]() { navigator.QueuePop(); }));
}

inline void OpenFirmwareAppById(const char* appId, presentation::AppRegistry& registry,
                                presentation::Navigator& navigator,
                                presentation::UiFactoryContext& uiCtx) {
    if (presentation::IAppModule* mod = registry.FindModuleById(appId)) {
        navigator.QueuePush(mod->MakeRootScreen(uiCtx.style, [&navigator]() {
            navigator.QueuePop();
        }));
    }
}

inline void OpenFirmwareWorkoutRoute(presentation::WorkoutRoute route, bool pickForActive,
                                     FirmwareContext* ctx, presentation::Navigator& navigator,
                                     presentation::UiFactoryContext& uiCtx,
                                     presentation::AppRegistry& registry, const char* logTag) {
    using presentation::WorkoutRoute;
    using presentation::WorkoutScreenCallbacks;
#if PLAYER_BOARD_PROFILE_QEMU
    ESP_LOGI(logTag, "WKOUT_NAV: route=%d pick=%d", static_cast<int>(route),
             pickForActive ? 1 : 0);
#else
    (void)logTag;
#endif
    auto makeCbs = [ctx, &navigator, &uiCtx, &registry, logTag](bool activeOrigin) {
        WorkoutScreenCallbacks cbs{};
        cbs.onBack = [&navigator]() { navigator.QueuePop(); };
        cbs.onNavigate = [ctx, &navigator, &uiCtx, &registry, logTag, activeOrigin](WorkoutRoute next) {
            OpenFirmwareWorkoutRoute(next, activeOrigin && next == WorkoutRoute::Exercises, ctx,
                                     navigator, uiCtx, registry, logTag);
        };
        cbs.onReplaceWith = [ctx, &navigator, &uiCtx, &registry, logTag](WorkoutRoute next) {
            if (next == WorkoutRoute::Active) {
                WorkoutScreenCallbacks ac{};
                ac.onBack = [&navigator]() { navigator.QueuePop(); };
                ac.onNavigate = [ctx, &navigator, &uiCtx, &registry, logTag](WorkoutRoute r) {
                    OpenFirmwareWorkoutRoute(r, r == WorkoutRoute::Exercises, ctx, navigator, uiCtx,
                                             registry, logTag);
                };
                navigator.QueueReplaceTop(presentation::MakeWorkbenchWorkoutActiveScreen(
                    uiCtx, *ctx->workoutService, std::move(ac)));
                return;
            }
            OpenFirmwareWorkoutRoute(next, false, ctx, navigator, uiCtx, registry, logTag);
        };
        cbs.onEditRoutine = [ctx, &navigator, &uiCtx, &registry, logTag](const core::Routine& draft) {
            WorkoutScreenCallbacks ec{};
            ec.onBack = [&navigator]() { navigator.QueuePop(); };
            ec.onNavigate = [ctx, &navigator, &uiCtx, &registry, logTag](WorkoutRoute next) {
                OpenFirmwareWorkoutRoute(next, false, ctx, navigator, uiCtx, registry, logTag);
            };
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutCreateRoutineScreen(
                uiCtx, *ctx->workoutService, std::move(ec), &draft));
        };
        return cbs;
    };
    switch (route) {
        case WorkoutRoute::Hub:
            OpenFirmwareAppById("workout", registry, navigator, uiCtx);
            return;
        case WorkoutRoute::Active:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutActiveScreen(
                uiCtx, *ctx->workoutService, makeCbs(true)));
            return;
        case WorkoutRoute::CreateRoutine:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutCreateRoutineScreen(
                uiCtx, *ctx->workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Routines:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutRoutinesScreen(
                uiCtx, *ctx->workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Exercises:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutExercisesScreen(
                uiCtx, *ctx->workoutService, pickForActive, makeCbs(false)));
            return;
        case WorkoutRoute::History:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutHistoryScreen(
                uiCtx, *ctx->workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Transfer:
            navigator.QueuePush(presentation::MakeWorkbenchWorkoutTransferScreen(
                uiCtx, *ctx->workoutService, *ctx->workoutTransfer, makeCbs(false)));
            return;
    }
}

}  // namespace player::firmware
