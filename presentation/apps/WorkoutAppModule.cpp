#include "apps/WorkoutAppModule.hpp"
#include "apps/WorkoutLivePillSlot.hpp"
#include "apps/WorkoutSlotUiHelpers.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workout/WorkoutHomeScreen.hpp"

namespace player::presentation {
using namespace workout_slot;
namespace {

// Legacy summary / last_session / status slot instance upgraded to read WorkoutService when wired.
class WorkoutSlotInstance final : public IHomeSlotInstance {
public:
    enum class Kind { Summary, LastSession, Status };

    WorkoutSlotInstance(lv_obj_t* parent, WorkbenchTheme& theme, const WorkoutViewState& state,
                        core::WorkoutService* svc, std::function<void()>& onOpen,
                        HomeSlotSize size, Kind kind, const HomeSlotRenderContext& ctx)
        : theme_(theme),
          state_(state),
          svc_(svc),
          size_(size),
          kind_(kind),
          openFn_(onOpen),
          previewMode_(ctx.previewMode) {
        root_ = MakeTransparentContainer(parent);

        const bool interactive = (kind_ != Kind::Status) && !previewMode_;
        if (size == HomeSlotSize::PillSmall) {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(root_, 1, LV_PART_MAIN);
            lv_obj_t* h = lv_label_create(root_);
            lv_label_set_text(h, "WORKOUT");
            lv_obj_add_style(h, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(h, theme_.ScaleFont(&lv_font_montserrat_10));
            valueLbl_ = lv_label_create(root_);
            lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
        } else if (size == HomeSlotSize::WidgetLarge) {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(root_, 10, LV_PART_MAIN);
            CreateMediaIcon(root_, MediaIcon::Dumbbell,
                            theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                 : AppBadgeColors::kWorkout,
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
        } else {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(root_, 8, LV_PART_MAIN);
            CreateMediaIcon(root_, MediaIcon::Dumbbell,
                            theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                 : AppBadgeColors::kWorkout,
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
        Sync(ctx.telemetry);
    }

    ~WorkoutSlotInstance() override {
        if (openBinding_ != nullptr) {
            openBinding_->fn = nullptr;
        }
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        std::string primary;
        std::string sub;
        if (svc_ != nullptr) {
            if (kind_ == Kind::LastSession) {
                if (svc_->History().empty()) {
                    primary = "No sessions yet";
                    sub = "Start a workout";
                } else {
                    const auto& rec = svc_->History().front();
                    primary = rec.title;
                    sub = core::WorkoutService::FormatClockMmSs(rec.durationSec) + " \xE2\x80\xA2 " +
                          std::to_string(rec.workingSets) + " sets";
                }
            } else if (svc_->HasActiveSession()) {
                if (svc_->IsRestActive()) {
                    primary = "Rest " + svc_->RestCountdownText();
                    sub = ActiveExerciseTag(*svc_);
                } else {
                    primary = (size_ == HomeSlotSize::PillSmall)
                                  ? ("Live " + svc_->ElapsedClockText())
                                  : ActiveExerciseTag(*svc_);
                    sub = "Active (" + svc_->ElapsedClockText() + ")";
                }
            } else {
                const auto count = svc_->History().size();
                primary = (size_ == HomeSlotSize::PillSmall)
                              ? (std::to_string(count) + " Saved")
                              : "Ready to Train";
                sub = std::to_string(count) + " saved sessions";
            }
        } else {
            if (kind_ == Kind::LastSession) {
                if (state_.history.empty()) {
                    primary = "No sessions yet";
                    sub = "Start a workout";
                } else {
                    const WorkoutSessionRecord& rec = state_.history.front();
                    primary = rec.title;
                    sub = rec.dateLabel + " \xE2\x80\xA2 " +
                          std::to_string(rec.completedSets) + " sets";
                }
            } else if (state_.session.active) {
                primary = (size_ == HomeSlotSize::PillSmall)
                              ? ("Active " + WorkoutViewState::FormatClock(state_.session.elapsedSec))
                              : state_.CurrentExercise();
                sub = "Active (" + WorkoutViewState::FormatClock(state_.session.elapsedSec) + ")";
            } else {
                primary = (size_ == HomeSlotSize::PillSmall)
                              ? (std::to_string(state_.history.size()) + " Saved")
                              : "Ready to Train";
                sub = std::to_string(state_.history.size()) + " saved sessions";
            }
        }
        SetIfChanged(valueLbl_, primary);
        SetIfChanged(subLbl_, sub);
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return controls_; }

private:
    void AddOpenButton(bool disabled, const char* label, bool wideBtn) {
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

        lv_obj_t* l = lv_label_create(btn);
        lv_label_set_text(l, label);
        lv_obj_set_style_text_color(l, lv_color_hex(0x0B0F19U), LV_PART_MAIN);
        lv_obj_set_style_text_font(l, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_center(l);

        if (disabled) {
            lv_obj_set_clickable(btn, false);
            return;
        }
        openBinding_ = new PillActionBinding{openFn_};
        lv_obj_add_event_cb(btn, &PillClickCb, LV_EVENT_CLICKED, openBinding_);
        lv_obj_add_event_cb(btn, &PillDeleteCb, LV_EVENT_DELETE, openBinding_);
        controls_.push_back(btn);
    }

    WorkbenchTheme& theme_;
    const WorkoutViewState& state_;
    core::WorkoutService* svc_ = nullptr;
    HomeSlotSize size_;
    Kind kind_;
    std::function<void()> openFn_;
    bool previewMode_ = false;
    PillActionBinding* openBinding_ = nullptr;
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
                    WorkoutSlotInstance::Kind kind, bool livePill)
        : uiCtx_(uiCtx),
          svc_(svc),
          callbacks_(callbacks),
          desc_(std::move(desc)),
          kind_(kind),
          livePill_(livePill) {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        if (livePill_) {
            return CreateWorkoutLivePillSlot(
                parent, uiCtx_.wbTheme, uiCtx_.settingsState, uiCtx_.getLocalTzOffsetMin, svc_,
                callbacks_, size, ctx);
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
      impl_(std::make_unique<Impl>(uiCtx_, workoutService_, callbacks_)) {}

WorkoutAppModule::~WorkoutAppModule() = default;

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
    return uiCtx_.workoutState.history.empty()
               ? "Ready"
               : (std::to_string(uiCtx_.workoutState.history.size()) +
                  (uiCtx_.workoutState.history.size() == 1U ? " log" : " logs"));
}

std::unique_ptr<IScreen> WorkoutAppModule::MakeRootScreen(core::UiStyle style,
                                                          std::function<void()> onBack) {
    if (style == core::UiStyle::Modern && workoutService_ != nullptr) {
        WorkoutScreenCallbacks sc{};
        sc.onNavigate = callbacks_.onNavigate;
        sc.onBack = std::move(onBack);
        return MakeWorkbenchWorkoutHubScreen(uiCtx_, *workoutService_, std::move(sc));
    }
    (void)onBack;
    return std::make_unique<WorkoutHomeScreen>(uiCtx_.classicTheme, uiCtx_.workoutState,
                                               callbacks_.onMenuAction);
}

std::vector<IHomeSlotProvider*> WorkoutAppModule::SlotProviders() {
    return {&impl_->summary, &impl_->lastSession, &impl_->status, &impl_->livePill};
}

}  // namespace player::presentation
