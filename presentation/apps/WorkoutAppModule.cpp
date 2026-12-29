#include "apps/WorkoutAppModule.hpp"
#include "apps/WorkoutLivePillSlot.hpp"
#include "apps/WorkoutSlotUiHelpers.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "common/LvglCallback.hpp"
#include "domain/settings/UserSettings.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "shell/AppHost.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutExportScreen.hpp"
#include "workout/WorkoutHistoryScreen.hpp"
#include "workout/WorkoutHomeScreen.hpp"
#include "workout/WorkoutSessionScreen.hpp"

namespace player::presentation {
using namespace workout_slot;
namespace {

struct SlotDisplayText {
    std::string primary;
    std::string secondary;
};

SlotDisplayText ResolveLiveSlotText(const core::WorkoutService& service, const bool isLastSession,
                                    const HomeSlotSize slotSize) {
    if (isLastSession) {
        if (service.History().empty()) {
            return {"No sessions yet", "Start a workout"};
        }
        const auto& record = service.History().front();
        return {record.title,
                core::WorkoutService::FormatClockMmSs(record.durationSec) + " \xE2\x80\xA2 " +
                    std::to_string(record.workingSets) + " sets"};
    }
    if (!service.HasActiveSession()) {
        const auto count = service.History().size();
        return {(slotSize == HomeSlotSize::PillSmall) ? (std::to_string(count) + " Saved")
                                                      : "Ready to Train",
                std::to_string(count) + " saved sessions"};
    }
    if (service.IsRestActive()) {
        return {"Rest " + service.RestCountdownText(), ActiveExerciseTag(service)};
    }
    return {(slotSize == HomeSlotSize::PillSmall) ? ("Live " + service.ElapsedClockText())
                                                  : ActiveExerciseTag(service),
            "Active (" + service.ElapsedClockText() + ")"};
}

SlotDisplayText ResolveMockSlotText(const WorkoutViewState& state, const bool isLastSession,
                                    const HomeSlotSize slotSize) {
    if (isLastSession) {
        if (state.history.empty()) {
            return {"No sessions yet", "Start a workout"};
        }
        const WorkoutSessionRecord& record = state.history.front();
        return {record.title,
                record.dateLabel + " \xE2\x80\xA2 " + std::to_string(record.completedSets) +
                    " sets"};
    }
    if (!state.session.active) {
        const auto count = state.history.size();
        return {(slotSize == HomeSlotSize::PillSmall) ? (std::to_string(count) + " Saved")
                                                      : "Ready to Train",
                std::to_string(count) + " saved sessions"};
    }
    const std::string clockText = WorkoutViewState::FormatClock(state.session.elapsedSec);
    return {(slotSize == HomeSlotSize::PillSmall) ? ("Active " + clockText)
                                                  : state.CurrentExercise(),
            "Active (" + clockText + ")"};
}

// Legacy summary / last_session / status slot instance upgraded to read WorkoutService when wired.
class WorkoutSlotInstance final : public IHomeSlotInstance {
public:
    enum class Kind { Summary, LastSession, Status };

    WorkoutSlotInstance(lv_obj_t* parent, WorkbenchTheme& theme, const WorkoutViewState& state,
                        core::WorkoutService* svc, std::function<void()> onOpen, HomeSlotSize size,
                        Kind kind, const HomeSlotRenderContext& ctx)
        : theme_(theme),
          state_(state),
          svc_(svc),
          size_(size),
          kind_(kind),
          openFn_(std::move(onOpen)),
          previewMode_(ctx.previewMode) {
        root_ = MakeTransparentContainer(parent);
        const bool interactive = (kind_ != Kind::Status) && !previewMode_;
        if (size == HomeSlotSize::PillSmall) {
            BuildPillSmallLayout();
        } else if (size == HomeSlotSize::WidgetLarge) {
            BuildWidgetLargeLayout();
        } else {
            BuildRowLayout(interactive);
        }
        Sync(ctx.telemetry);
    }

    ~WorkoutSlotInstance() override = default;

    void Sync(const HomeTelemetrySnapshot*) override {
        const bool isLastSession = (kind_ == Kind::LastSession);
        const SlotDisplayText text =
            (svc_ != nullptr) ? ResolveLiveSlotText(*svc_, isLastSession, size_)
                              : ResolveMockSlotText(state_, isLastSession, size_);
        SetIfChanged(valueLbl_, text.primary);
        SetIfChanged(subLbl_, text.secondary);
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return controls_; }

private:
    void BuildPillSmallLayout() {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_row(root_, 1, LV_PART_MAIN);
        lv_obj_t* header = lv_label_create(root_);
        lv_label_set_text(header, "WORKOUT");
        lv_obj_add_style(header, theme_.LabelMuted(), LV_PART_MAIN);
        SetLine(header, theme_.ScaleFont(&lv_font_montserrat_10));
        valueLbl_ = lv_label_create(root_);
        lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
    }

    void BuildWidgetLargeLayout() {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(root_, 10, LV_PART_MAIN);
        CreateMediaIcon(root_, MediaIcon::Dumbbell,
                        theme_.IsLightMode() ? theme_.SuccessTextHex() : AppBadgeColors::kWorkout,
                        36);
        titleLbl_ = lv_label_create(root_);
        lv_label_set_text(titleLbl_, kind_ == Kind::LastSession ? "Last Session" : "Workout");
        lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetLine(titleLbl_, theme_.ScaleFont(&lv_font_montserrat_16), LV_TEXT_ALIGN_CENTER);
        valueLbl_ = lv_label_create(root_);
        lv_obj_add_style(valueLbl_, theme_.LabelAccent(), LV_PART_MAIN);
        SetLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_16), LV_TEXT_ALIGN_CENTER);
        subLbl_ = lv_label_create(root_);
        lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetLine(subLbl_, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);
        if (kind_ != Kind::Status) {
            AddOpenButton(previewMode_, "Open Workout", /*wideBtn=*/true);
        }
    }

    void BuildRowLayout(const bool interactive) {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(root_, 8, LV_PART_MAIN);
        CreateMediaIcon(root_, MediaIcon::Dumbbell,
                        theme_.IsLightMode() ? theme_.SuccessTextHex() : AppBadgeColors::kWorkout,
                        18);

        lv_obj_t* col = lv_obj_create(root_);
        lv_obj_set_height(col, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(col, 1);
        lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(col, 1, LV_PART_MAIN);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(col, false);
        lv_obj_set_clickable(col, false);

        valueLbl_ = lv_label_create(col);
        lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
        subLbl_ = lv_label_create(col);
        lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetLine(subLbl_, theme_.ScaleFont(&lv_font_montserrat_10));

        if (kind_ != Kind::Status) {
            AddOpenButton(!interactive, "Open", /*wideBtn=*/false);
        }
    }

    void AddOpenButton(const bool disabled, const char* labelText, const bool wideBtn) {
        lv_obj_t* btn = lv_button_create(root_);
        lv_obj_set_size(btn, LV_SIZE_CONTENT, wideBtn ? 30 : 26);
        lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(btn, wideBtn ? 14 : 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
        lv_obj_set_style_bg_color(btn, lv_color_hex(AppBadgeColors::kWorkout), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
        theme_.ApplyInsetFocusRing(btn, 0x0B0F19U);

        lv_obj_t* btnLabel = lv_label_create(btn);
        lv_label_set_text(btnLabel, labelText);
        lv_obj_set_style_text_color(btnLabel, lv_color_hex(0x0B0F19U), LV_PART_MAIN);
        lv_obj_set_style_text_font(btnLabel, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_center(btnLabel);

        if (disabled) {
            lv_obj_set_clickable(btn, false);
            return;
        }
        lvgl_cb::BindClick(btn, openFn_);
        controls_.push_back(btn);
    }

    WorkbenchTheme& theme_;
    const WorkoutViewState& state_;
    core::WorkoutService* svc_ = nullptr;
    HomeSlotSize size_;
    Kind kind_;
    std::function<void()> openFn_;
    bool previewMode_ = false;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* valueLbl_ = nullptr;
    lv_obj_t* subLbl_ = nullptr;
    std::vector<lv_obj_t*> controls_;
};

class WorkoutProvider final : public IHomeSlotProvider {
public:
    WorkoutProvider(UiFactoryContext& uiCtx, core::WorkoutService* svc,
                    WorkoutModuleCallbacks& callbacks, HomeSlotDescriptor desc,
                    WorkoutSlotInstance::Kind kind, const bool livePill)
        : uiCtx_(uiCtx),
          svc_(svc),
          callbacks_(callbacks),
          desc_(std::move(desc)),
          kind_(kind),
          livePill_(livePill) {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, const HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        if (livePill_) {
            auto getEffectiveTz = [this_ctx = &uiCtx_]() -> int16_t {
                const auto& settings = this_ctx->settingsState;
                if (settings.clockTimezone == core::ClockTimezone::Local &&
                    this_ctx->getLocalTzOffsetMin) {
                    return static_cast<int16_t>(this_ctx->getLocalTzOffsetMin() +
                                                settings.clockManualOffsetMin);
                }
                return static_cast<int16_t>(
                    core::ClockTimezoneOffsetMinutes(settings.clockTimezone) +
                    settings.clockManualOffsetMin);
            };
            return CreateWorkoutLivePillSlot(parent, uiCtx_.wbTheme, std::move(getEffectiveTz),
                                             svc_, callbacks_, size, ctx);
        }
        return std::make_unique<WorkoutSlotInstance>(parent, uiCtx_.wbTheme, uiCtx_.workoutState,
                                                     svc_, callbacks_.onOpenWorkout, size, kind_,
                                                     ctx);
    }

private:
    UiFactoryContext& uiCtx_;
    core::WorkoutService* svc_ = nullptr;
    WorkoutModuleCallbacks& callbacks_;
    HomeSlotDescriptor desc_;
    WorkoutSlotInstance::Kind kind_;
    bool livePill_ = false;
};

}  // namespace

struct WorkoutAppModule::Impl {
    WorkoutProvider summary;
    WorkoutProvider lastSession;
    WorkoutProvider status;
    WorkoutProvider livePill;

    Impl(UiFactoryContext& uiCtx, core::WorkoutService* svc, WorkoutModuleCallbacks& callbacks)
        : summary(uiCtx, svc, callbacks,
                  HomeSlotDescriptor{"workout.summary",
                                     "Workout",
                                     "Workout",
                                     AppBadgeColors::kWorkout,
                                     static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                                          SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                          SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                     /*isInteractive=*/true,
                                     /*requiresRemovableStorage=*/false,
                                     SlotWireframeKind::PulseSummary},
                  WorkoutSlotInstance::Kind::Summary, false),
          lastSession(
              uiCtx, svc, callbacks,
              HomeSlotDescriptor{"workout.last_session",
                                 "Last Session",
                                 "Workout",
                                 AppBadgeColors::kWorkout,
                                 static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                                      SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                      SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                 /*isInteractive=*/true,
                                 /*requiresRemovableStorage=*/false,
                                 SlotWireframeKind::ListLines},
              WorkoutSlotInstance::Kind::LastSession, false),
          status(uiCtx, svc, callbacks,
                 HomeSlotDescriptor{"workout.status",
                                    "Workout",
                                    "Workout",
                                    AppBadgeColors::kWorkout,
                                    static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                                         SlotSizeBit(HomeSlotSize::PillWide)),
                                    /*isInteractive=*/false,
                                    /*requiresRemovableStorage=*/false,
                                    SlotWireframeKind::PulseSummary},
                 WorkoutSlotInstance::Kind::Status, false),
          livePill(uiCtx, svc, callbacks,
                   HomeSlotDescriptor{"workout.live_pill",
                                      "Live Workout",
                                      "Workout",
                                      AppBadgeColors::kWorkout,
                                      static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                                           SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                           SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                      /*isInteractive=*/true,
                                      /*requiresRemovableStorage=*/false,
                                      SlotWireframeKind::ActionPill},
                   WorkoutSlotInstance::Kind::Summary, true) {}
};

WorkoutAppModule::WorkoutAppModule(UiFactoryContext& uiCtx, WorkoutModuleCallbacks callbacks,
                                   core::WorkoutService* workoutService,
                                   core::WorkoutTransferService* transferService)
    : uiCtx_(uiCtx),
      callbacks_(std::move(callbacks)),
      workoutService_(workoutService),
      transferService_(transferService),
      desc_{"workout", "Workout", "", AppBadgeColors::kWorkout,
            static_cast<int>(MediaIcon::Dumbbell)},
      impl_(std::make_unique<Impl>(uiCtx_, workoutService_, callbacks_)) {
    if (!callbacks_.onOpenWorkout) {
        callbacks_.onOpenWorkout = [this]() {
            if (host_ != nullptr) {
                host_->LaunchApp("workout");
            }
        };
    }
    if (!callbacks_.onNavigate) {
        callbacks_.onNavigate = [this](WorkoutRoute route) { OpenRoute(route, false); };
    }
    if (!callbacks_.onMenuAction) {
        callbacks_.onMenuAction = [this](WorkoutMenuAction action) { HandleMenuAction(action); };
    }
}

WorkoutAppModule::~WorkoutAppModule() = default;

void WorkoutAppModule::SyncPrefsFromSettings(const core::UserSettings& cfg,
                                             core::WorkoutService& workoutService) {
    core::WorkoutPrefs prefs{};
    prefs.defaultRestSec = cfg.workout_rest_seconds;
    prefs.restAdjustStepSec = cfg.workout_rest_adjust_step_sec;
    prefs.useMetricUnits = cfg.workout_unit_metric;
    prefs.preferCsvExport = (cfg.workout_export_format == core::WorkoutExportFormat::Csv);
    prefs.autoStartRest = cfg.workout_auto_start_rest;
    prefs.restCuesEnabled = cfg.workout_rest_cues_enabled;
    prefs.weightStepKgX10 = cfg.workout_weight_step_kg_x10;
    prefs.weightStepLbX10 = cfg.workout_weight_step_lb_x10;
    workoutService.SetPrefs(prefs);
}

WorkoutScreenCallbacks WorkoutAppModule::MakeScreenCallbacks(const bool activeOrigin) {
    WorkoutScreenCallbacks screenCbs{};
    screenCbs.onBack = [this]() {
        if (host_ != nullptr) {
            host_->Pop();
        }
    };
    screenCbs.onNavigate = [this, activeOrigin](WorkoutRoute next) {
        OpenRoute(next, activeOrigin && next == WorkoutRoute::Exercises);
    };
    screenCbs.onReplaceWith = [this](WorkoutRoute next) {
        if (next == WorkoutRoute::Active && host_ != nullptr && workoutService_ != nullptr) {
            host_->ReplaceTop(MakeWorkbenchWorkoutActiveScreen(
                uiCtx_, *workoutService_, MakeScreenCallbacks(/*activeOrigin=*/true)));
            return;
        }
        OpenRoute(next, false);
    };
    screenCbs.onEditRoutine = [this](const core::Routine& draft) {
        if (host_ == nullptr || workoutService_ == nullptr) {
            return;
        }
        host_->Push(MakeWorkbenchWorkoutCreateRoutineScreen(
            uiCtx_, *workoutService_, MakeScreenCallbacks(/*activeOrigin=*/false), &draft));
    };
    return screenCbs;
}

void WorkoutAppModule::OpenRoute(const WorkoutRoute route, const bool pickForActive) {
    if (host_ == nullptr || workoutService_ == nullptr) {
        return;
    }
    uiCtx_.style = host_->CurrentStyle();
    switch (route) {
        case WorkoutRoute::Hub:
            host_->LaunchApp("workout");
            return;
        case WorkoutRoute::Active:
            host_->Push(MakeWorkbenchWorkoutActiveScreen(uiCtx_, *workoutService_,
                                                         MakeScreenCallbacks(true)));
            return;
        case WorkoutRoute::CreateRoutine:
            host_->Push(MakeWorkbenchWorkoutCreateRoutineScreen(uiCtx_, *workoutService_,
                                                                MakeScreenCallbacks(false)));
            return;
        case WorkoutRoute::Routines:
            host_->Push(MakeWorkbenchWorkoutRoutinesScreen(uiCtx_, *workoutService_,
                                                           MakeScreenCallbacks(false)));
            return;
        case WorkoutRoute::Exercises:
            host_->Push(MakeWorkbenchWorkoutExercisesScreen(uiCtx_, *workoutService_, pickForActive,
                                                            MakeScreenCallbacks(false)));
            return;
        case WorkoutRoute::History:
            host_->Push(MakeWorkbenchWorkoutHistoryScreen(uiCtx_, *workoutService_,
                                                          MakeScreenCallbacks(false)));
            return;
        case WorkoutRoute::Transfer:
            if (transferService_ != nullptr) {
                host_->Push(MakeWorkbenchWorkoutTransferScreen(
                    uiCtx_, *workoutService_, *transferService_, MakeScreenCallbacks(false)));
            }
            return;
    }
}

void WorkoutAppModule::OpenTransfer() {
    OpenRoute(WorkoutRoute::Transfer, false);
}

void WorkoutAppModule::HandleMenuAction(const WorkoutMenuAction action) {
    if (host_ == nullptr) {
        return;
    }
    if (action == WorkoutMenuAction::StartOrResume) {
        host_->Push(std::make_unique<WorkoutSessionScreen>(
            uiCtx_.classicTheme, uiCtx_.workoutState, [this]() {
                if (host_ != nullptr) {
                    host_->Pop();
                }
            }));
        return;
    }
    if (action == WorkoutMenuAction::History) {
        host_->Push(
            std::make_unique<WorkoutHistoryScreen>(uiCtx_.classicTheme, uiCtx_.workoutState));
        return;
    }
    host_->Push(std::make_unique<WorkoutExportScreen>(uiCtx_.classicTheme, uiCtx_.workoutState));
}

void WorkoutAppModule::Launch(IAppHost& host) {
    host_ = &host;
    host.Push(MakeRootScreen(host.CurrentStyle(), [&host]() { host.Pop(); }));
}

std::string WorkoutAppModule::SubtitleForLayout(core::LayoutClass) const {
    if (workoutService_ != nullptr) {
        if (workoutService_->HasActiveSession()) {
            return workoutService_->IsRecoveredSession() ? "Resume"
                                                         : workoutService_->ElapsedClockText();
        }
        const auto count = workoutService_->History().size();
        return count == 0U ? "Ready"
                           : (std::to_string(count) + (count == 1U ? " log" : " logs"));
    }
    if (uiCtx_.workoutState.session.active) {
        return WorkoutViewState::FormatClock(uiCtx_.workoutState.session.elapsedSec);
    }
    const auto count = uiCtx_.workoutState.history.size();
    return count == 0U ? "Ready" : (std::to_string(count) + (count == 1U ? " log" : " logs"));
}

std::unique_ptr<IScreen> WorkoutAppModule::MakeRootScreen(const core::UiStyle style,
                                                          std::function<void()> onBack) {
    if (style == core::UiStyle::Modern && workoutService_ != nullptr) {
        WorkoutScreenCallbacks screenCallbacks{};
        screenCallbacks.onNavigate = callbacks_.onNavigate;
        screenCallbacks.onBack = std::move(onBack);
        return MakeWorkbenchWorkoutHubScreen(uiCtx_, *workoutService_, std::move(screenCallbacks));
    }
    (void)onBack;
    return std::make_unique<WorkoutHomeScreen>(uiCtx_.classicTheme, uiCtx_.workoutState,
                                               callbacks_.onMenuAction);
}

std::vector<IHomeSlotProvider*> WorkoutAppModule::SlotProviders() {
    return {&impl_->summary, &impl_->lastSession, &impl_->status, &impl_->livePill};
}

}  // namespace player::presentation
