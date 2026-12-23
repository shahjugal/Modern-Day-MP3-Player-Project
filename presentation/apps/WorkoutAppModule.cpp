#include "apps/WorkoutAppModule.hpp"

#include <lvgl.h>

#include <string>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workout/WorkoutHomeScreen.hpp"

namespace player::presentation {
namespace {

constexpr uint32_t kWorkoutBadgeHex = 0x30D158U;

struct OpenBinding {
    std::function<void()>* fn = nullptr;
};

void OpenClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<OpenBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn != nullptr && *b->fn) {
        (*b->fn)();
    }
}

void OpenDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<OpenBinding*>(lv_event_get_user_data(e));
}

void SetLine(lv_obj_t* lbl, const lv_font_t* font, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

class WorkoutSlotInstance final : public IHomeSlotInstance {
public:
    enum class Kind { Summary, LastSession, Status };

    WorkoutSlotInstance(lv_obj_t* parent, WorkbenchTheme& theme, const WorkoutViewState& state,
                        std::function<void()>& onOpen, HomeSlotSize size, Kind kind,
                        const HomeSlotRenderContext& ctx)
        : theme_(theme), state_(state), size_(size), kind_(kind), openFn_(onOpen) {
        root_ = lv_obj_create(parent);
        lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_opa(root_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(root_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root_, false);
        lv_obj_set_clickable(root_, false);

        const bool interactive = (kind_ != Kind::Status) && !ctx.previewMode;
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
            CreateMediaIcon(root_, MediaIcon::Heartbeat, kWorkoutBadgeHex, 36);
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
                AddOpenButton(ctx.previewMode, "Open Workout", /*wideBtn=*/true);
            }
        } else {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(root_, 8, LV_PART_MAIN);
            CreateMediaIcon(root_, MediaIcon::Heartbeat, kWorkoutBadgeHex, 18);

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

    void Sync(const HomeTelemetrySnapshot*) override {
        std::string primary;
        std::string sub;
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
        SetIfChanged(valueLbl_, primary);
        SetIfChanged(subLbl_, sub);
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return controls_; }

private:
    static void SetIfChanged(lv_obj_t* lbl, const std::string& s) {
        if (lbl == nullptr) {
            return;
        }
        const char* cur = lv_label_get_text(lbl);
        if (cur == nullptr || s != cur) {
            lv_label_set_text(lbl, s.c_str());
        }
    }

    void AddOpenButton(bool disabled, const char* label, bool wideBtn) {
        lv_obj_t* btn = lv_button_create(root_);
        lv_obj_set_size(btn, wideBtn ? LV_SIZE_CONTENT : LV_SIZE_CONTENT, wideBtn ? 30 : 26);
        lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(btn, wideBtn ? 14 : 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
        lv_obj_set_style_bg_color(btn, lv_color_hex(kWorkoutBadgeHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_style_outline_width(btn, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(btn, -2, LV_PART_MAIN | LV_STATE_FOCUSED);
        lv_obj_set_style_outline_color(btn, lv_color_hex(0xFFFFFFU),
                                       LV_PART_MAIN | LV_STATE_FOCUSED);
        lv_obj_set_style_outline_opa(btn, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUSED);

        lv_obj_t* l = lv_label_create(btn);
        lv_label_set_text(l, label);
        lv_obj_set_style_text_color(l, lv_color_hex(0x0B1016U), LV_PART_MAIN);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_center(l);

        if (disabled) {
            lv_obj_set_clickable(btn, false);
            return;
        }
        auto* b = new OpenBinding{&openFn_};
        lv_obj_add_event_cb(btn, &OpenClickCb, LV_EVENT_CLICKED, b);
        lv_obj_add_event_cb(btn, &OpenDeleteCb, LV_EVENT_DELETE, b);
        controls_.push_back(btn);
    }

    WorkbenchTheme& theme_;
    const WorkoutViewState& state_;
    HomeSlotSize size_;
    Kind kind_;
    std::function<void()> openFn_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* valueLbl_ = nullptr;
    lv_obj_t* subLbl_ = nullptr;
    std::vector<lv_obj_t*> controls_;
};

class WorkoutProvider final : public IHomeSlotProvider {
public:
    WorkoutProvider(UiFactoryContext& uiCtx, std::function<void()>& onOpen,
                    HomeSlotDescriptor desc, WorkoutSlotInstance::Kind kind)
        : uiCtx_(uiCtx), onOpen_(onOpen), desc_(std::move(desc)), kind_(kind) {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        return std::make_unique<WorkoutSlotInstance>(parent, uiCtx_.wbTheme, uiCtx_.workoutState,
                                                   onOpen_, size, kind_, ctx);
    }

private:
    UiFactoryContext& uiCtx_;
    std::function<void()>& onOpen_;
    HomeSlotDescriptor desc_;
    WorkoutSlotInstance::Kind kind_;
};

}  // namespace

struct WorkoutAppModule::Impl {
    WorkoutProvider summary;
    WorkoutProvider lastSession;
    WorkoutProvider status;

    Impl(UiFactoryContext& uiCtx, std::function<void()>& onOpen)
        : summary(uiCtx, onOpen,
                  HomeSlotDescriptor{"workout.summary",
                                     "Workout",
                                     "Workout",
                                     kWorkoutBadgeHex,
                                     static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                                          SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                          SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                     /*isInteractive=*/true,
                                     /*requiresRemovableStorage=*/false,
                                     SlotWireframeKind::PulseSummary},
                  WorkoutSlotInstance::Kind::Summary),
          lastSession(
              uiCtx, onOpen,
              HomeSlotDescriptor{"workout.last_session",
                                 "Last Session",
                                 "Workout",
                                 kWorkoutBadgeHex,
                                 static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                                      SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                                      SlotSizeBit(HomeSlotSize::WidgetLarge)),
                                 /*isInteractive=*/true,
                                 /*requiresRemovableStorage=*/false,
                                 SlotWireframeKind::ListLines},
              WorkoutSlotInstance::Kind::LastSession),
          status(uiCtx, onOpen,
                 HomeSlotDescriptor{"workout.status",
                                    "Workout",
                                    "Workout",
                                    kWorkoutBadgeHex,
                                    static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                                         SlotSizeBit(HomeSlotSize::PillWide)),
                                    /*isInteractive=*/false,
                                    /*requiresRemovableStorage=*/false,
                                    SlotWireframeKind::PulseSummary},
                 WorkoutSlotInstance::Kind::Status) {}
};

WorkoutAppModule::WorkoutAppModule(UiFactoryContext& uiCtx, WorkoutModuleCallbacks callbacks)
    : uiCtx_(uiCtx),
      callbacks_(std::move(callbacks)),
      desc_{"workout", "Workout", LV_SYMBOL_CHARGE, kWorkoutBadgeHex},
      impl_(std::make_unique<Impl>(uiCtx_, callbacks_.onOpenWorkout)) {}

WorkoutAppModule::~WorkoutAppModule() = default;

std::string WorkoutAppModule::SubtitleForLayout(core::LayoutClass) const {
    if (uiCtx_.workoutState.session.active) {
        return WorkoutViewState::FormatClock(uiCtx_.workoutState.session.elapsedSec);
    }
    return uiCtx_.workoutState.history.empty()
               ? "Ready"
               : (std::to_string(uiCtx_.workoutState.history.size()) + " logs");
}

std::unique_ptr<IScreen> WorkoutAppModule::MakeRootScreen(core::UiStyle,
                                                          std::function<void()> onBack) {
    (void)onBack;
    return std::make_unique<WorkoutHomeScreen>(uiCtx_.classicTheme, uiCtx_.workoutState,
                                               callbacks_.onMenuAction);
}

std::vector<IHomeSlotProvider*> WorkoutAppModule::SlotProviders() {
    return {&impl_->summary, &impl_->lastSession, &impl_->status};
}

}  // namespace player::presentation
