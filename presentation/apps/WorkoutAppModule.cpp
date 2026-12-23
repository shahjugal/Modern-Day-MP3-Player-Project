#include "apps/WorkoutAppModule.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workout/WorkoutHomeScreen.hpp"

namespace player::presentation {
namespace {

struct PillActionBinding {
    std::function<void()> fn;
};

void PillClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<PillActionBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

void PillDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<PillActionBinding*>(lv_event_get_user_data(e));
}

void SetLine(lv_obj_t* lbl, const lv_font_t* font, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

void SetIfChanged(lv_obj_t* lbl, const std::string& s) {
    if (lbl == nullptr) {
        return;
    }
    const char* cur = lv_label_get_text(lbl);
    if (cur == nullptr || s != cur) {
        lv_label_set_text(lbl, s.c_str());
    }
}

lv_obj_t* MakeTransparentContainer(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

std::string ActiveExerciseTag(const core::WorkoutService& svc) {
    const auto& cp = svc.Active();
    if (cp.session.exercises.empty() || cp.activeExerciseIdx >= cp.session.exercises.size()) {
        return "Empty workout";
    }
    const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
    const std::size_t setNo = ex.sets.empty() ? 0U : (std::min(cp.activeSetIdx, ex.sets.size() - 1U) + 1U);
    if (setNo == 0U) {
        return ex.titleSnapshot;
    }
    return ex.titleSnapshot + " (" + std::to_string(setNo) + ")";
}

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
            CreateMediaIcon(root_, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 36);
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
            CreateMediaIcon(root_, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 18);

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
        theme_.ApplyInsetFocusRing(btn, theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU);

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

// Dynamic interactive 3-state Hevy-style Live Workout pill/widget:
//   Rest   -> -5 | countdown | +5 | Skip (+ thin progress bar)
//   Active -> elapsed + exerciseName (setNo) | Open (WorkoutRoute::Active)
//   Idle   -> "No ongoing workout" | Open (WorkoutRoute::Hub)
// Pre-builds all 3 containers once (zero widget churn in Sync()).
class WorkoutLivePillInstance final : public IHomeSlotInstance {
public:
    enum class Mode : uint8_t { Idle, Active, Rest };

    WorkoutLivePillInstance(lv_obj_t* parent, WorkbenchTheme& theme, core::WorkoutService* svc,
                            WorkoutModuleCallbacks& callbacks, HomeSlotSize size,
                            const HomeSlotRenderContext& ctx)
        : theme_(theme),
          svc_(svc),
          callbacks_(callbacks),
          size_(size),
          profile_(ctx.profile),
          previewMode_(ctx.previewMode) {
        root_ = MakeTransparentContainer(parent);
        const bool isHero = (size_ == HomeSlotSize::WidgetMedium ||
                             size_ == HomeSlotSize::WidgetLarge);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const uint32_t ringHex = theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU;

        auto makeBtn = [this, ringHex](lv_obj_t* host, const char* text, bool primary, bool compact,
                                       std::function<void()> fn) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(host);
            lv_obj_set_size(btn, LV_SIZE_CONTENT, compact ? 24 : 26);
            lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(btn, compact ? 6 : 8, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, primary ? 0 : 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(btn, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
            lv_obj_set_style_border_opa(btn, theme_.BorderOpa(), LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            if (primary) {
                lv_obj_set_style_bg_color(btn, lv_color_hex(AppBadgeColors::kWorkout),
                                          LV_PART_MAIN);
                lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
            } else {
                lv_obj_set_style_bg_color(
                    btn,
                    lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
                    LV_PART_MAIN);
                lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
            }
            theme_.ApplyInsetFocusRing(btn, ringHex);

            lv_obj_t* lbl = lv_label_create(btn);
            lv_label_set_text(lbl, text);
            lv_obj_set_style_text_color(
                lbl, lv_color_hex(primary ? 0x0B0F19U : theme_.TextHex()), LV_PART_MAIN);
            lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(lbl);

            lv_obj_set_clickable(btn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{std::move(fn)};
                bindings_.push_back(b);
                lv_obj_add_event_cb(btn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(btn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            return btn;
        };

        auto navTo = [this](WorkoutRoute route) {
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(route);
            } else if (callbacks_.onOpenWorkout) {
                callbacks_.onOpenWorkout();
            }
        };

        // ---- REST container ----
        restRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(restRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(restRow_, 10, LV_PART_MAIN);
            CreateMediaIcon(restRow_, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 28);
            lv_obj_t* hdr = lv_label_create(restRow_);
            lv_label_set_text(hdr, "REST TIMER");
            lv_obj_add_style(hdr, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);
            restTimeLbl_ = lv_label_create(restRow_);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restTimeLbl_, &lv_font_montserrat_24, LV_PART_MAIN);
            restExLbl_ = lv_label_create(restRow_);
            lv_obj_add_style(restExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(restExLbl_, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);

            restBar_ = lv_bar_create(restRow_);
            lv_obj_set_size(restBar_, LV_PCT(85), 5);
            lv_obj_add_style(restBar_, theme_.ProgressTrack(), LV_PART_MAIN);
            lv_obj_add_style(restBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
            lv_bar_set_range(restBar_, 0, 1000);

            lv_obj_t* btns = lv_obj_create(restRow_);
            lv_obj_set_size(btns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(btns, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(btns, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(btns, false);
            lv_obj_t* bMinus = makeBtn(btns, "-5", false, false, [this]() {
                if (svc_ != nullptr) {
                    svc_->AddRestSeconds(-5);
                }
            });
            lv_obj_t* bPlus = makeBtn(btns, "+5", false, false, [this]() {
                if (svc_ != nullptr) {
                    svc_->AddRestSeconds(5);
                }
            });
            lv_obj_t* bSkip = makeBtn(btns, "Skip", true, false, [this]() {
                if (svc_ != nullptr) {
                    svc_->SkipRest();
                }
            });
            restControls_ = {bMinus, bPlus, bSkip};
        } else {
            lv_obj_set_flex_flow(restRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(restRow_, isQvga ? 4 : 6, LV_PART_MAIN);
            lv_obj_t* timerCluster = lv_obj_create(restRow_);
            lv_obj_set_size(timerCluster, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(timerCluster, 1);
            lv_obj_set_style_bg_opa(timerCluster, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(timerCluster, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(timerCluster, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(timerCluster, isQvga ? 6 : 10, LV_PART_MAIN);
            lv_obj_set_flex_flow(timerCluster, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(timerCluster, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(timerCluster, false);
            lv_obj_set_clickable(timerCluster, false);

            lv_obj_t* bMinus = makeBtn(timerCluster, "-5", false, isQvga, [this]() {
                if (svc_ != nullptr) {
                    svc_->AddRestSeconds(-5);
                }
            });
            restTimeLbl_ = lv_label_create(timerCluster);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restTimeLbl_, &lv_font_montserrat_12, LV_PART_MAIN);
            lv_obj_set_style_text_align(restTimeLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_set_width(restTimeLbl_, isQvga ? 50 : 62);
            lv_obj_t* bPlus = makeBtn(timerCluster, "+5", false, isQvga, [this]() {
                if (svc_ != nullptr) {
                    svc_->AddRestSeconds(5);
                }
            });
            lv_obj_t* bSkip = makeBtn(restRow_, "Skip", true, isQvga, [this]() {
                if (svc_ != nullptr) {
                    svc_->SkipRest();
                }
            });
            restBar_ = lv_bar_create(restRow_);
            lv_obj_set_ignore_layout(restBar_, true);
            lv_obj_set_size(restBar_, LV_PCT(70), 3);
            lv_obj_align(restBar_, LV_ALIGN_BOTTOM_MID, 0, 1);
            lv_obj_add_style(restBar_, theme_.ProgressTrack(), LV_PART_MAIN);
            lv_obj_add_style(restBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
            lv_bar_set_range(restBar_, 0, 1000);
            lv_obj_set_clickable(restBar_, false);
            restControls_ = {bMinus, bPlus, bSkip};
        }

        // ---- ACTIVE container ----
        activeRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(activeRow_, 10, LV_PART_MAIN);
            CreateMediaIcon(activeRow_, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 32);
            lv_obj_t* hdr = lv_label_create(activeRow_);
            lv_label_set_text(hdr, "ACTIVE WORKOUT");
            lv_obj_add_style(hdr, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);
            activeElapsedLbl_ = lv_label_create(activeRow_);
            lv_obj_add_style(activeElapsedLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(activeElapsedLbl_, &lv_font_montserrat_24, LV_PART_MAIN);
            activeExLbl_ = lv_label_create(activeRow_);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);
            lv_obj_t* bOpen = makeBtn(activeRow_, "Open Workout", true, false,
                                      [navTo]() { navTo(WorkoutRoute::Active); });
            activeControls_ = {bOpen};
        } else {
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(activeRow_, 6, LV_PART_MAIN);
            CreateMediaIcon(activeRow_, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 16);
            lv_obj_t* col = lv_obj_create(activeRow_);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_row(col, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(col, false);
            lv_obj_set_clickable(col, false);
            activeElapsedLbl_ = lv_label_create(col);
            lv_obj_add_style(activeElapsedLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            SetLine(activeElapsedLbl_, &lv_font_montserrat_10);
            activeExLbl_ = lv_label_create(col);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, &lv_font_montserrat_12);
            lv_obj_t* bOpen = makeBtn(activeRow_, "Open", true, isQvga,
                                      [navTo]() { navTo(WorkoutRoute::Active); });
            activeControls_ = {bOpen};
        }

        // ---- IDLE container ----
        idleRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(idleRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(idleRow_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(idleRow_, 10, LV_PART_MAIN);
            CreateMediaIcon(idleRow_, MediaIcon::Dumbbell, theme_.MutedHex(), 32);
            lv_obj_t* hdr = lv_label_create(idleRow_);
            lv_label_set_text(hdr, "WORKOUT");
            lv_obj_add_style(hdr, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_t* msg = lv_label_create(idleRow_);
            lv_label_set_text(msg, "No ongoing workout");
            lv_obj_add_style(msg, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(msg, theme_.ScaleFont(&lv_font_montserrat_12), LV_TEXT_ALIGN_CENTER);
            lv_obj_t* bOpen = makeBtn(idleRow_, "Open Workout", true, false,
                                      [navTo]() { navTo(WorkoutRoute::Hub); });
            idleControls_ = {bOpen};
        } else {
            lv_obj_set_flex_flow(idleRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(idleRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(idleRow_, 6, LV_PART_MAIN);
            CreateMediaIcon(idleRow_, MediaIcon::Dumbbell, theme_.MutedHex(), 16);
            lv_obj_t* msg = lv_label_create(idleRow_);
            lv_label_set_text(msg, "No ongoing workout");
            lv_obj_add_style(msg, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_flex_grow(msg, 1);
            SetLine(msg, &lv_font_montserrat_12);
            lv_obj_t* bOpen = makeBtn(idleRow_, "Open", true, isQvga,
                                      [navTo]() { navTo(WorkoutRoute::Hub); });
            idleControls_ = {bOpen};
        }

        ApplyMode(ComputeMode(), /*force=*/true);
        Sync(ctx.telemetry);
    }

    ~WorkoutLivePillInstance() override {
        for (PillActionBinding* b : bindings_) {
            if (b != nullptr) {
                b->fn = nullptr;
            }
        }
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        const Mode next = ComputeMode();
        if (next != mode_) {
            ApplyMode(next, /*force=*/false);
        }
        if (svc_ == nullptr) {
            return;
        }
        if (mode_ == Mode::Rest) {
            std::string t = svc_->RestCountdownText();
            if (svc_->IsRestPaused()) {
                t += " P";
            }
            SetIfChanged(restTimeLbl_, t);
            lv_obj_set_style_text_color(
                restTimeLbl_,
                lv_color_hex(svc_->IsRestPaused() ? theme_.MutedHex() : theme_.AccentTextHex()),
                LV_PART_MAIN);
            SetIfChanged(restExLbl_, ActiveExerciseTag(*svc_));
            if (restBar_ != nullptr) {
                const uint32_t dur = std::max<uint32_t>(1U, svc_->RestDurationMs());
                const uint32_t rem = std::min(svc_->RestRemainingMs(), dur);
                const int32_t val = static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur);
                lv_bar_set_value(restBar_, val, LV_ANIM_OFF);
            }
        } else if (mode_ == Mode::Active) {
            SetIfChanged(activeElapsedLbl_,
                         (size_ == HomeSlotSize::PillWide)
                             ? ("ACTIVE " + svc_->ElapsedClockText())
                             : svc_->ElapsedClockText());
            SetIfChanged(activeExLbl_, ActiveExerciseTag(*svc_));
        }
    }

    lv_obj_t* RootObject() const override { return root_; }

    const std::vector<lv_obj_t*>& Controls() const override {
        static const std::vector<lv_obj_t*> kEmpty;
        if (previewMode_) {
            return kEmpty;
        }
        switch (mode_) {
            case Mode::Rest:
                return restControls_;
            case Mode::Active:
                return activeControls_;
            case Mode::Idle:
                return idleControls_;
        }
        return kEmpty;
    }

    uint32_t ControlsVersion() const override { return controlsVersion_; }

    void SetAllControlsClickable(bool clickable) override {
        controlsInteractive_ = clickable;
        auto setAll = [](const std::vector<lv_obj_t*>& list, bool en) {
            for (lv_obj_t* o : list) {
                if (o != nullptr) {
                    lv_obj_set_clickable(o, en);
                }
            }
        };
        setAll(restControls_, false);
        setAll(activeControls_, false);
        setAll(idleControls_, false);
        if (!clickable || previewMode_) {
            return;
        }
        setAll(Controls(), true);
    }

private:
    Mode ComputeMode() const {
        if (svc_ == nullptr || !svc_->HasActiveSession()) {
            return Mode::Idle;
        }
        if (svc_->IsRestActive()) {
            return Mode::Rest;
        }
        return Mode::Active;
    }

    void ApplyMode(Mode next, bool force) {
        if (!force && next == mode_) {
            return;
        }
        mode_ = next;
        lv_obj_set_hidden(restRow_, mode_ != Mode::Rest);
        lv_obj_set_hidden(activeRow_, mode_ != Mode::Active);
        lv_obj_set_hidden(idleRow_, mode_ != Mode::Idle);
        if (!force) {
            ++controlsVersion_;
        }
        SetAllControlsClickable(controlsInteractive_);
    }

    WorkbenchTheme& theme_;
    core::WorkoutService* svc_ = nullptr;
    WorkoutModuleCallbacks& callbacks_;
    HomeSlotSize size_;
    core::DisplayProfile profile_;
    bool previewMode_ = false;
    bool controlsInteractive_ = false;
    Mode mode_ = Mode::Idle;
    uint32_t controlsVersion_ = 1U;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* restRow_ = nullptr;
    lv_obj_t* activeRow_ = nullptr;
    lv_obj_t* idleRow_ = nullptr;
    lv_obj_t* restTimeLbl_ = nullptr;
    lv_obj_t* restExLbl_ = nullptr;
    lv_obj_t* restBar_ = nullptr;
    lv_obj_t* activeElapsedLbl_ = nullptr;
    lv_obj_t* activeExLbl_ = nullptr;

    std::vector<lv_obj_t*> restControls_;
    std::vector<lv_obj_t*> activeControls_;
    std::vector<lv_obj_t*> idleControls_;
    std::vector<PillActionBinding*> bindings_;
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
            return std::make_unique<WorkoutLivePillInstance>(parent, uiCtx_.wbTheme, svc_,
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
        return count == 0U ? "Ready" : (std::to_string(count) + " logs");
    }
    if (uiCtx_.workoutState.session.active) {
        return WorkoutViewState::FormatClock(uiCtx_.workoutState.session.elapsedSec);
    }
    return uiCtx_.workoutState.history.empty()
               ? "Ready"
               : (std::to_string(uiCtx_.workoutState.history.size()) + " logs");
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
