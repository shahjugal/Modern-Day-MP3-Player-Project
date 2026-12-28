#include "apps/WorkoutAppModule.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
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

// Exact v4 3-state Live Workout pill/widget:
//   PillWide:
//     Rest   -> countdown + -{step} | Skip (Next icon, +text >=400px) | +{step}
//     Active -> dumbbell + exercise name + HH:MM:SS + circular Pause/Play icon button (no "PAUSE", no cancel)
//     Idle   -> orange Flame + weekly streak (1-click opens Workout Hub)
//   WidgetLarge (266x372px inner safe on 800x480):
//     Rest   -> circular lv_arc countdown + -{step}s | Skip | +{step}s + Up Next card
//     Active -> Live HH:MM:SS + Pause icon + exercise + capped set pills (6 + "+N") + PR Chase + Open CTA
//     Idle   -> Flame weekly streak + mini blue-dot calendar + This Week/Last stats + Start CTA
// Pre-builds all 3 containers once; updates Pause icon & -{step}/+{step} labels in-place
// (ControlsVersion() NEVER bumps on Pause toggle or restAdjustStepSec change).
class WorkoutLivePillInstance final : public IHomeSlotInstance {
public:
    enum class Mode : uint8_t { Idle, Active, Rest };

    WorkoutLivePillInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                            const SettingsViewState& settings,
                            const std::function<int16_t()>& getLocalTzOffset,
                            core::WorkoutService* svc,
                            WorkoutModuleCallbacks& callbacks, HomeSlotSize size,
                            const HomeSlotRenderContext& ctx)
        : theme_(theme),
          settings_(settings),
          getLocalTzOffset_(getLocalTzOffset),
          svc_(svc),
          callbacks_(callbacks),
          size_(size),
          profile_(ctx.profile),
          previewMode_(ctx.previewMode) {
        root_ = MakeTransparentContainer(parent);
        const bool isHero = (size_ == HomeSlotSize::WidgetMedium ||
                             size_ == HomeSlotSize::WidgetLarge);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool showSkipText = isHero || (profile_.width >= 400U);
        const uint32_t ringHex = theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU;

        auto makeChipBtn = [this, ringHex](lv_obj_t* host, const char* text, MediaIcon icon,
                                           bool useIcon, bool primary, int32_t hPx, int32_t padH,
                                           lv_obj_t** outLbl, lv_obj_t** outIcon,
                                           std::function<void()> fn) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(host);
            lv_obj_set_size(btn, LV_SIZE_CONTENT, hPx);
            lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(btn, padH, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(btn, 4, LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, primary ? 0 : 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(btn, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
            lv_obj_set_style_border_opa(btn, theme_.BorderOpa(), LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            if (primary) {
                lv_obj_add_style(btn, theme_.PrimaryBtn(), LV_PART_MAIN);
                theme_.ApplyPrimaryFocusable(btn);
            } else {
                lv_obj_set_style_bg_color(
                    btn,
                    lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
                    LV_PART_MAIN);
                lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
                theme_.ApplyInsetFocusRing(btn, ringHex);
            }
            const uint32_t fg = primary ? theme_.OnAccentTextHex() : theme_.TextHex();
            if (useIcon) {
                lv_obj_t* ic = CreateMediaIcon(btn, icon, fg, 12);
                if (outIcon != nullptr) *outIcon = ic;
            }
            if (text != nullptr && text[0] != '\0') {
                lv_obj_t* lbl = lv_label_create(btn);
                lv_label_set_text(lbl, text);
                lv_obj_set_style_text_color(lbl, lv_color_hex(fg), LV_PART_MAIN);
                lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, LV_PART_MAIN);
                if (outLbl != nullptr) *outLbl = lbl;
            }
            lv_obj_set_clickable(btn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{std::move(fn)};
                bindings_.push_back(b);
                lv_obj_add_event_cb(btn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(btn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            return btn;
        };

        auto makeRoundIconBtn = [this, ringHex](lv_obj_t* host, int32_t sz, MediaIcon icon,
                                                lv_obj_t** outImg,
                                                std::function<void()> fn) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(host);
            lv_obj_set_size(btn, sz, sz);
            lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_add_style(btn, theme_.PrimaryBtn(), LV_PART_MAIN);
            theme_.ApplyPrimaryFocusable(btn);
            lv_obj_t* ic = CreateMediaIcon(btn, icon, theme_.OnAccentTextHex(),
                                           sz <= 28 ? 12 : 14);
            lv_obj_center(ic);
            if (outImg != nullptr) *outImg = ic;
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
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(restRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(restRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            restHeroElapsed_ = lv_label_create(top);
            lv_obj_add_style(restHeroElapsed_, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restHeroElapsed_, &lv_font_montserrat_10, LV_PART_MAIN);
            restSetBadgeLbl_ = lv_label_create(top);
            lv_obj_add_style(restSetBadgeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restSetBadgeLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* ringWrap = lv_obj_create(restRow_);
            lv_obj_set_size(ringWrap, 138, 138);
            lv_obj_set_style_bg_opa(ringWrap, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(ringWrap, false);
            lv_obj_set_clickable(ringWrap, false);

            restArc_ = lv_arc_create(ringWrap);
            lv_obj_set_size(restArc_, 134, 134);
            lv_obj_center(restArc_);
            lv_arc_set_rotation(restArc_, 270);
            lv_arc_set_bg_angles(restArc_, 0, 360);
            lv_arc_set_range(restArc_, 0, 1000);
            lv_obj_remove_style(restArc_, nullptr, LV_PART_KNOB);
            lv_obj_set_clickable(restArc_, false);
            lv_obj_set_style_arc_width(restArc_, 9, LV_PART_MAIN);
            lv_obj_set_style_arc_width(restArc_, 9, LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(restArc_, lv_color_hex(theme_.TrackHex()), LV_PART_MAIN);
            lv_obj_set_style_arc_color(
                restArc_,
                lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex()),
                LV_PART_INDICATOR);
            lv_obj_set_style_arc_rounded(restArc_, true, LV_PART_INDICATOR);

            lv_obj_t* centerCol = lv_obj_create(ringWrap);
            lv_obj_set_size(centerCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(centerCol, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(centerCol, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(centerCol, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(centerCol, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(centerCol, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(centerCol, false);
            lv_obj_set_clickable(centerCol, false);
            lv_obj_center(centerCol);
            restTimeLbl_ = lv_label_create(centerCol);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restTimeLbl_, &lv_font_montserrat_24, LV_PART_MAIN);
            lv_obj_t* rTag = lv_label_create(centerCol);
            lv_label_set_text(rTag, "REST");
            lv_obj_add_style(rTag, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(rTag, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* btns = lv_obj_create(restRow_);
            lv_obj_set_size(btns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(btns, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(btns, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(btns, false);
            lv_obj_t* bMinus = makeChipBtn(
                btns, "-5s", MediaIcon::Next, false, false, 30, 11, &restMinusLbl_, nullptr,
                [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(-static_cast<int>(CurrentRestStep()));
                    }
                });
            lv_obj_t* bSkip = makeChipBtn(
                btns, "Skip", MediaIcon::Next, true, true, 30, 14, nullptr, nullptr, [this]() {
                    if (svc_ != nullptr) svc_->SkipRest();
                });
            lv_obj_t* bPlus = makeChipBtn(
                btns, "+5s", MediaIcon::Next, false, false, 30, 11, &restPlusLbl_, nullptr,
                [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(static_cast<int>(CurrentRestStep()));
                    }
                });
            restControls_ = {bMinus, bSkip, bPlus};

            lv_obj_t* upNext = lv_obj_create(restRow_);
            lv_obj_set_size(upNext, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(upNext, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(upNext, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(upNext, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(upNext, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(upNext, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(upNext, false);
            lv_obj_set_clickable(upNext, false);
            lv_obj_t* uHdr = lv_label_create(upNext);
            lv_label_set_text(uHdr, "UP NEXT");
            lv_obj_add_style(uHdr, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(uHdr, &lv_font_montserrat_10, LV_PART_MAIN);
            restExLbl_ = lv_label_create(upNext);
            lv_obj_add_style(restExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(restExLbl_, &lv_font_montserrat_12);
        } else {
            // PillWide Rest: countdown + -{step} | Skip (icon, +text >=400px) | +{step}
            lv_obj_set_flex_flow(restRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(restRow_, 5, LV_PART_MAIN);
            lv_obj_set_style_pad_left(restRow_, 6, LV_PART_MAIN);

            lv_obj_t* leftCol = lv_obj_create(restRow_);
            lv_obj_set_height(leftCol, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(leftCol, 1);
            lv_obj_set_style_bg_opa(leftCol, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(leftCol, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(leftCol, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(leftCol, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(leftCol, false);
            lv_obj_set_clickable(leftCol, false);
            restTimeLbl_ = lv_label_create(leftCol);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            SetLine(restTimeLbl_, isQvga ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
            restExLbl_ = lv_label_create(leftCol);
            lv_obj_add_style(restExLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(restExLbl_, &lv_font_montserrat_10);

            lv_obj_t* ctrls = lv_obj_create(restRow_);
            lv_obj_set_size(ctrls, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(ctrls, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ctrls, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ctrls, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(ctrls, isQvga ? 3 : 5, LV_PART_MAIN);
            lv_obj_set_flex_flow(ctrls, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(ctrls, false);

            const int32_t btnH = isQvga ? 26 : 30;
            lv_obj_t* bMinus = makeChipBtn(
                ctrls, "-5", MediaIcon::Next, false, false, btnH, isQvga ? 7 : 9, &restMinusLbl_,
                nullptr, [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(-static_cast<int>(CurrentRestStep()));
                    }
                });
            lv_obj_t* bSkip = makeChipBtn(
                ctrls, showSkipText ? "Skip" : "", MediaIcon::Next, true, true, btnH,
                showSkipText ? 10 : 8, nullptr, nullptr, [this]() {
                    if (svc_ != nullptr) svc_->SkipRest();
                });
            lv_obj_t* bPlus = makeChipBtn(
                ctrls, "+5", MediaIcon::Next, false, false, btnH, isQvga ? 7 : 9, &restPlusLbl_,
                nullptr, [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(static_cast<int>(CurrentRestStep()));
                    }
                });
            restControls_ = {bMinus, bSkip, bPlus};
        }

        // ---- ACTIVE container (NOT resting) ----
        activeRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(activeRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(activeRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            activeElapsedLbl_ = lv_label_create(top);
            lv_obj_set_style_text_color(activeElapsedLbl_, lv_color_hex(theme_.SuccessTextHex()),
                                          LV_PART_MAIN);
            lv_obj_set_style_text_font(activeElapsedLbl_, &lv_font_montserrat_12, LV_PART_MAIN);
            lv_obj_t* bPause = makeRoundIconBtn(top, 30, MediaIcon::Pause, &heroPauseImg_,
                                                [this]() {
                                                    if (svc_ != nullptr) {
                                                        svc_->SetPaused(!svc_->Active().paused);
                                                    }
                                                });

            lv_obj_t* exBox = lv_obj_create(activeRow_);
            lv_obj_set_size(exBox, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(exBox, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(exBox, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(exBox, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_row(exBox, 3, LV_PART_MAIN);
            lv_obj_set_flex_flow(exBox, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(exBox, false);
            lv_obj_set_clickable(exBox, false);
            activeExLbl_ = lv_label_create(exBox);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, &lv_font_montserrat_18);
            activeSubLbl_ = lv_label_create(exBox);
            lv_obj_add_style(activeSubLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(activeSubLbl_, &lv_font_montserrat_10);

            heroSetChipsHost_ = lv_obj_create(activeRow_);
            lv_obj_set_size(heroSetChipsHost_, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(heroSetChipsHost_, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(heroSetChipsHost_, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(heroSetChipsHost_, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(heroSetChipsHost_, 5, LV_PART_MAIN);
            lv_obj_set_style_pad_row(heroSetChipsHost_, 5, LV_PART_MAIN);
            lv_obj_set_flex_flow(heroSetChipsHost_, LV_FLEX_FLOW_ROW_WRAP);
            lv_obj_set_scrollable(heroSetChipsHost_, false);
            lv_obj_set_clickable(heroSetChipsHost_, false);

            lv_obj_t* prBox = lv_obj_create(activeRow_);
            lv_obj_set_size(prBox, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(prBox, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(prBox, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(prBox, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(prBox, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(prBox, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(prBox, false);
            lv_obj_set_clickable(prBox, false);
            lv_obj_t* prH = lv_label_create(prBox);
            lv_label_set_text(prH, "PR CHASE");
            lv_obj_add_style(prH, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(prH, &lv_font_montserrat_10, LV_PART_MAIN);
            heroPrLbl_ = lv_label_create(prBox);
            lv_obj_add_style(heroPrLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(heroPrLbl_, &lv_font_montserrat_12);

            lv_obj_t* bOpen = makeChipBtn(
                activeRow_, "Open Active Workout", MediaIcon::Dumbbell, true, true, 34, 14, nullptr,
                nullptr, [navTo]() { navTo(WorkoutRoute::Active); });
            lv_obj_set_width(bOpen, LV_PCT(100));
            activeControls_ = {bPause, bOpen};
        } else {
            // PillWide Active: dumbbell badge | exercise name + HH:MM:SS | Pause icon (NO "PAUSE" word, NO cancel!)
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(activeRow_, 8, LV_PART_MAIN);
            CreateMediaIcon(activeRow_, MediaIcon::Dumbbell,
                            theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                 : AppBadgeColors::kWorkout,
                            16);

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
            activeExLbl_ = lv_label_create(col);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, &lv_font_montserrat_12);
            activeElapsedLbl_ = lv_label_create(col);
            lv_obj_add_style(activeElapsedLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(activeElapsedLbl_, &lv_font_montserrat_10);

            lv_obj_t* bPause = makeRoundIconBtn(
                activeRow_, isQvga ? 28 : 32, MediaIcon::Pause, &pillPauseImg_, [this]() {
                    if (svc_ != nullptr) {
                        svc_->SetPaused(!svc_->Active().paused);
                    }
                });
            activeControls_ = {bPause};
        }

        // ---- IDLE container ----
        idleRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(idleRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(idleRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(idleRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(idleRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            lv_obj_t* wkTitle = lv_label_create(top);
            lv_label_set_text(wkTitle, "WORKOUT");
            lv_obj_add_style(wkTitle, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(wkTitle, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* badge = lv_obj_create(top);
            lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            const uint32_t flameHex = theme_.IsLightMode() ? 0xEA580CU : 0xFF7A1AU;
            lv_obj_set_style_bg_color(badge, lv_color_hex(flameHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(badge, theme_.IsLightMode() ? 32U : 40U, LV_PART_MAIN);
            lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(badge, 8, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(badge, 3, LV_PART_MAIN);
            lv_obj_set_style_pad_column(badge, 4, LV_PART_MAIN);
            lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(badge, false);
            CreateMediaIcon(badge, MediaIcon::Flame, flameHex, 12);
            heroStreakLbl_ = lv_label_create(badge);
            lv_obj_set_style_text_color(
                heroStreakLbl_,
                lv_color_hex(theme_.IsLightMode() ? 0x9A3412U : 0xFF944DU), LV_PART_MAIN);
            lv_obj_set_style_text_font(heroStreakLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

            heroCalHost_ = lv_obj_create(idleRow_);
            lv_obj_set_size(heroCalHost_, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(heroCalHost_, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(heroCalHost_, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(heroCalHost_, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(heroCalHost_, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(heroCalHost_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(heroCalHost_, false);
            lv_obj_set_clickable(heroCalHost_, false);

            lv_obj_t* statsRow = lv_obj_create(idleRow_);
            lv_obj_set_size(statsRow, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(statsRow, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(statsRow, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(statsRow, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(statsRow, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(statsRow, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(statsRow, false);
            auto makeStat = [&](const char* k, lv_obj_t*& outV) {
                lv_obj_t* c = lv_obj_create(statsRow);
                lv_obj_set_size(c, 0, LV_SIZE_CONTENT);
                lv_obj_set_flex_grow(c, 1);
                lv_obj_add_style(c, theme_.CardSm(), LV_PART_MAIN);
                lv_obj_set_style_pad_hor(c, 8, LV_PART_MAIN);
                lv_obj_set_style_pad_ver(c, 6, LV_PART_MAIN);
                lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
                lv_obj_set_scrollable(c, false);
                lv_obj_t* kl = lv_label_create(c);
                lv_label_set_text(kl, k);
                lv_obj_add_style(kl, theme_.LabelMuted(), LV_PART_MAIN);
                lv_obj_set_style_text_font(kl, &lv_font_montserrat_10, LV_PART_MAIN);
                outV = lv_label_create(c);
                lv_obj_add_style(outV, theme_.LabelPrimary(), LV_PART_MAIN);
                SetLine(outV, &lv_font_montserrat_12);
            };
            makeStat("THIS WEEK", heroWeekLbl_);
            makeStat("LAST", heroLastLbl_);

            lv_obj_t* bOpen = makeChipBtn(
                idleRow_, "Start Workout", MediaIcon::Play, true, true, 34, 14, nullptr, nullptr,
                [navTo]() { navTo(WorkoutRoute::Hub); });
            lv_obj_set_width(bOpen, LV_PCT(100));
            idleControls_ = {bOpen};
        } else {
            // PillWide Idle: clickable full row with orange Flame + weekly streak
            lv_obj_t* rowBtn = lv_button_create(idleRow_);
            lv_obj_set_size(rowBtn, LV_PCT(100), LV_PCT(100));
            lv_obj_set_style_bg_opa(rowBtn, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(rowBtn, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(rowBtn, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(rowBtn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            theme_.ApplyInsetFocusRing(rowBtn, ringHex);
            CreateMediaIcon(rowBtn, MediaIcon::Flame,
                            theme_.IsLightMode() ? 0xEA580CU : 0xFF7A1AU, 16);

            lv_obj_t* col = lv_obj_create(rowBtn);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(col, false);
            lv_obj_set_clickable(col, false);
            idleStreakLbl_ = lv_label_create(col);
            lv_obj_add_style(idleStreakLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(idleStreakLbl_, &lv_font_montserrat_12);
            if (!isQvga) {
                lv_obj_t* sub = lv_label_create(col);
                lv_label_set_text(sub, "Open Workout");
                lv_obj_add_style(sub, theme_.LabelMuted(), LV_PART_MAIN);
                SetLine(sub, &lv_font_montserrat_10);
            }
            CreateMediaIcon(rowBtn, MediaIcon::ChevronRight, theme_.MutedHex(), 12);
            lv_obj_set_clickable(rowBtn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{[navTo]() { navTo(WorkoutRoute::Hub); }};
                bindings_.push_back(b);
                lv_obj_add_event_cb(rowBtn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(rowBtn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            idleControls_ = {rowBtn};
        }

        ApplyMode(ComputeMode(), /*force=*/true);
        Sync(ctx.telemetry);
    }

    ~WorkoutLivePillInstance() override {
        for (PillActionBinding* b : bindings_) {
            if (b != nullptr) b->fn = nullptr;
        }
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        const Mode next = ComputeMode();
        if (next != mode_) {
            ApplyMode(next, /*force=*/false);
        }
        const int16_t tzOff = EffectiveTzOffsetMin();
        const uint16_t step = CurrentRestStep();
        if (step != lastStep_) {
            lastStep_ = step;
            const bool isHero = (size_ == HomeSlotSize::WidgetMedium ||
                                 size_ == HomeSlotSize::WidgetLarge);
            SetIfChanged(restMinusLbl_, "-" + std::to_string(step) + (isHero ? "s" : ""));
            SetIfChanged(restPlusLbl_, "+" + std::to_string(step) + (isHero ? "s" : ""));
        }

        if (svc_ == nullptr) {
            SetIfChanged(idleStreakLbl_, "0 wk streak");
            SetIfChanged(heroStreakLbl_, "0 wk streak");
            return;
        }

        if (mode_ == Mode::Rest) {
            std::string t = svc_->RestCountdownText();
            if (svc_->IsRestPaused()) t += " (P)";
            SetIfChanged(restTimeLbl_, t);
            lv_obj_set_style_text_color(
                restTimeLbl_,
                lv_color_hex(svc_->IsRestPaused() ? theme_.MutedHex() : theme_.AccentTextHex()),
                LV_PART_MAIN);
            SetIfChanged(restExLbl_, ActiveExerciseTag(*svc_));
            SetIfChanged(restHeroElapsed_, "Rest  |  " + svc_->ElapsedClockHhMmSs());
            const auto& cp = svc_->Active();
            if (!cp.session.exercises.empty() && cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                SetIfChanged(restSetBadgeLbl_,
                             "Set " + std::to_string(std::min(cp.activeSetIdx + 1U, ex.sets.size())) +
                                 "/" + std::to_string(ex.sets.size()));
            }
            if (restArc_ != nullptr) {
                const uint32_t dur = std::max<uint32_t>(1U, svc_->RestDurationMs());
                const uint32_t rem = std::min(svc_->RestRemainingMs(), dur);
                const int32_t val =
                    static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur);
                lv_arc_set_value(restArc_, val);
            }
        } else if (mode_ == Mode::Active) {
            const bool paused = svc_->Active().paused;
            const std::string el = (paused ? "Paused  |  " : "") + svc_->ElapsedClockHhMmSs();
            SetIfChanged(activeElapsedLbl_, el);
            if (activeElapsedLbl_ != nullptr) {
                lv_obj_set_style_text_color(
                    activeElapsedLbl_,
                    lv_color_hex(paused ? theme_.MutedHex() : theme_.SuccessTextHex()),
                    LV_PART_MAIN);
            }
            SetIfChanged(activeExLbl_, ActiveExerciseTag(*svc_));
            const MediaIcon pIcon = paused ? MediaIcon::Play : MediaIcon::Pause;
            if (pillPauseImg_ != nullptr && paused != lastPaused_) {
                SetMediaIcon(pillPauseImg_, pIcon, theme_.OnAccentTextHex());
            }
            if (heroPauseImg_ != nullptr && paused != lastPaused_) {
                SetMediaIcon(heroPauseImg_, pIcon, theme_.OnAccentTextHex());
            }
            lastPaused_ = paused;

            const auto& cp = svc_->Active();
            if (heroSetChipsHost_ != nullptr && !cp.session.exercises.empty() &&
                cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                std::size_t done = 0U;
                for (const auto& s : ex.sets) {
                    if (s.completed) ++done;
                }
                SetIfChanged(activeSubLbl_,
                             std::to_string(done) + " of " + std::to_string(ex.sets.size()) +
                                 " sets logged  |  " + svc_->LastSessionHint(ex.exerciseId));
                if (const auto* pr = svc_->FindPr(ex.exerciseId)) {
                    SetIfChanged(
                        heroPrLbl_,
                        "Best: " + core::FormatWeight(pr->bestWeightG, svc_->Prefs().useMetricUnits,
                                                      ex.type));
                } else {
                    SetIfChanged(heroPrLbl_, "First logged session");
                }
                const std::size_t sig =
                    ex.sets.size() * 1000U + done * 10U + cp.activeExerciseIdx +
                    (theme_.IsLightMode() ? 500000U : 0U) +
                    ((theme_.AccentHex() & 0xFFU) * 1000000U);
                if (sig != lastChipsSig_) {
                    lastChipsSig_ = sig;
                    lv_obj_clean(heroSetChipsHost_);
                    const std::size_t showN = std::min<std::size_t>(ex.sets.size(), 6U);
                    for (std::size_t i = 0; i < showN; ++i) {
                        const auto& s = ex.sets[i];
                        lv_obj_t* chip = lv_obj_create(heroSetChipsHost_);
                        lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                        lv_obj_set_style_radius(chip, 6, LV_PART_MAIN);
                        lv_obj_set_style_pad_hor(chip, 6, LV_PART_MAIN);
                        lv_obj_set_style_pad_ver(chip, 3, LV_PART_MAIN);
                        lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
                        lv_obj_set_style_bg_color(
                            chip,
                            lv_color_hex(s.completed
                                             ? WorkbenchColors::kSuccess
                                             : (theme_.IsLightMode() ? 0xE2E8F0U
                                                                     : WorkbenchColors::kSurfaceAlt)),
                            LV_PART_MAIN);
                        lv_obj_set_style_bg_opa(
                            chip,
                            s.completed ? static_cast<lv_opa_t>(theme_.IsLightMode() ? 26U : 46U)
                                        : static_cast<lv_opa_t>(LV_OPA_COVER),
                            LV_PART_MAIN);
                        lv_obj_set_style_border_color(
                            chip,
                            lv_color_hex(s.completed
                                             ? (theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                                     : WorkbenchColors::kSuccess)
                                             : theme_.BorderHex()),
                            LV_PART_MAIN);
                        lv_obj_set_scrollable(chip, false);
                        lv_obj_t* cl = lv_label_create(chip);
                        const std::string t =
                            (s.completed ? LV_SYMBOL_OK " " : "") +
                            core::FormatDecimalClean(
                                core::GramsToDisplay(s.weightG, svc_->Prefs().useMetricUnits), 1) +
                            "x" + std::to_string(s.reps);
                        lv_label_set_text(cl, t.c_str());
                        lv_obj_set_style_text_color(
                            cl,
                            lv_color_hex(s.completed ? theme_.SuccessTextHex() : theme_.TextHex()),
                            LV_PART_MAIN);
                        lv_obj_set_style_text_font(cl, &lv_font_montserrat_10, LV_PART_MAIN);
                    }
                    if (ex.sets.size() > 6U) {
                        lv_obj_t* more = lv_label_create(heroSetChipsHost_);
                        lv_label_set_text(more, ("+" + std::to_string(ex.sets.size() - 6U)).c_str());
                        lv_obj_add_style(more, theme_.LabelMuted(), LV_PART_MAIN);
                        lv_obj_set_style_text_font(more, &lv_font_montserrat_10, LV_PART_MAIN);
                    }
                }
            }
        } else {
            const uint32_t streak = svc_->ComputeWeeklyStreak(tzOff);
            const std::string stTxt = std::to_string(streak) + " wk streak";
            SetIfChanged(idleStreakLbl_, stTxt);
            SetIfChanged(heroStreakLbl_, stTxt);
            if (heroWeekLbl_ != nullptr) {
                const uint32_t wk = svc_->WorkoutsThisWeek(tzOff);
                SetIfChanged(heroWeekLbl_,
                             std::to_string(wk) + (wk == 1U ? " session" : " sessions"));
            }
            if (heroLastLbl_ != nullptr) {
                SetIfChanged(heroLastLbl_,
                             svc_->History().empty() ? "None yet" : svc_->History().front().title);
            }
            if (heroCalHost_ != nullptr) {
                const auto now = svc_->CurrentWallClock();
                int y = 2026;
                unsigned m = 12U, d = 1U;
                if (now.hasWallClock && now.epochSecUtc > 0U) {
                    core::CivilFromDays(core::LocalEpochDay(now.epochSecUtc, tzOff), y, m, d);
                }
                const uint32_t mask = svc_->CompletedDaysInMonth(y, m, tzOff);
                const uint32_t sig = (static_cast<uint32_t>(y) << 16U) ^
                                     (static_cast<uint32_t>(m) << 8U) ^ mask ^
                                     (theme_.IsLightMode() ? 0x80000000U : 0U);
                if (sig != lastCalSig_) {
                    lastCalSig_ = sig;
                    lv_obj_clean(heroCalHost_);
                    static constexpr const char* kMonths[12] = {
                        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
                    };
                    lv_obj_t* moHdr = lv_label_create(heroCalHost_);
                    const std::string moTxt =
                        std::string((m >= 1U && m <= 12U) ? kMonths[m - 1U] : "Jan") + " " +
                        std::to_string(y);
                    lv_label_set_text(moHdr, moTxt.c_str());
                    lv_obj_add_style(moHdr, theme_.LabelPrimary(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(moHdr, &lv_font_montserrat_10, LV_PART_MAIN);
                    lv_obj_set_style_pad_bottom(moHdr, 2, LV_PART_MAIN);

                    lv_obj_t* wdRow = lv_obj_create(heroCalHost_);
                    lv_obj_set_size(wdRow, LV_PCT(100), 13);
                    lv_obj_set_style_bg_opa(wdRow, LV_OPA_TRANSP, LV_PART_MAIN);
                    lv_obj_set_style_border_width(wdRow, 0, LV_PART_MAIN);
                    lv_obj_set_style_pad_all(wdRow, 0, LV_PART_MAIN);
                    lv_obj_set_flex_flow(wdRow, LV_FLEX_FLOW_ROW);
                    lv_obj_set_flex_align(wdRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                          LV_FLEX_ALIGN_CENTER);
                    lv_obj_set_scrollable(wdRow, false);
                    static constexpr const char* kWd[7] = {"M", "T", "W", "T", "F", "S", "S"};
                    for (int i = 0; i < 7; ++i) {
                        lv_obj_t* wl = lv_label_create(wdRow);
                        lv_label_set_text(wl, kWd[i]);
                        lv_obj_set_width(wl, 19);
                        lv_obj_set_style_text_align(wl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
                        lv_obj_add_style(wl, theme_.LabelMuted(), LV_PART_MAIN);
                        lv_obj_set_style_text_font(wl, &lv_font_montserrat_10, LV_PART_MAIN);
                    }

                    const unsigned dim = core::DaysInMonth(y, m);
                    const uint8_t firstWd =
                        core::IsoWeekdayFromEpochDay(core::DaysFromCivil(y, m, 1U));
                    const int rows = (static_cast<int>(firstWd) + static_cast<int>(dim) + 6) / 7;
                    for (int r = 0; r < rows; ++r) {
                        lv_obj_t* row = lv_obj_create(heroCalHost_);
                        lv_obj_set_size(row, LV_PCT(100), 20);
                        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
                        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
                        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
                        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
                        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN,
                                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
                        lv_obj_set_scrollable(row, false);
                        for (int c = 0; c < 7; ++c) {
                            const int day = r * 7 + c - static_cast<int>(firstWd) + 1;
                            lv_obj_t* dot = lv_obj_create(row);
                            lv_obj_set_size(dot, 19, 19);
                            lv_obj_set_style_pad_all(dot, 0, LV_PART_MAIN);
                            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
                            lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
                            lv_obj_set_scrollable(dot, false);
                            if (day < 1 || day > static_cast<int>(dim)) {
                                lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, LV_PART_MAIN);
                                continue;
                            }
                            const bool gym = (mask & (1U << static_cast<unsigned>(day - 1))) != 0U;
                            lv_obj_set_style_bg_color(dot, lv_color_hex(0x0066CCU), LV_PART_MAIN);
                            lv_obj_set_style_bg_opa(
                                dot, static_cast<lv_opa_t>(gym ? LV_OPA_COVER : LV_OPA_TRANSP),
                                LV_PART_MAIN);
                            lv_obj_t* dl = lv_label_create(dot);
                            lv_label_set_text(dl, std::to_string(day).c_str());
                            lv_obj_set_style_text_color(
                                dl, lv_color_hex(gym ? 0xFFFFFFU : theme_.MutedHex()),
                                LV_PART_MAIN);
                            lv_obj_set_style_text_font(dl, &lv_font_montserrat_10, LV_PART_MAIN);
                            lv_obj_center(dl);
                        }
                    }
                }
            }
        }
    }

    lv_obj_t* RootObject() const override { return root_; }

    const std::vector<lv_obj_t*>& Controls() const override {
        static const std::vector<lv_obj_t*> kEmpty;
        if (previewMode_) return kEmpty;
        switch (mode_) {
            case Mode::Rest: return restControls_;
            case Mode::Active: return activeControls_;
            case Mode::Idle: return idleControls_;
        }
        return kEmpty;
    }

    uint32_t ControlsVersion() const override { return controlsVersion_; }

    void SetAllControlsClickable(bool clickable) override {
        controlsInteractive_ = clickable;
        auto setAll = [](const std::vector<lv_obj_t*>& list, bool en) {
            for (lv_obj_t* o : list) {
                if (o != nullptr) lv_obj_set_clickable(o, en);
            }
        };
        setAll(restControls_, false);
        setAll(activeControls_, false);
        setAll(idleControls_, false);
        if (!clickable || previewMode_) return;
        setAll(Controls(), true);
    }

private:
    int16_t EffectiveTzOffsetMin() const {
        if (settings_.clockTimezone == core::ClockTimezone::Local && getLocalTzOffset_) {
            return static_cast<int16_t>(getLocalTzOffset_() + settings_.clockManualOffsetMin);
        }
        return static_cast<int16_t>(core::ClockTimezoneOffsetMinutes(settings_.clockTimezone) +
                                    settings_.clockManualOffsetMin);
    }

    uint16_t CurrentRestStep() const {
        return (svc_ != nullptr) ? std::max<uint16_t>(1U, svc_->Prefs().restAdjustStepSec) : 5U;
    }

    Mode ComputeMode() const {
        if (svc_ == nullptr || !svc_->HasActiveSession()) return Mode::Idle;
        if (svc_->IsRestActive()) return Mode::Rest;
        return Mode::Active;
    }

    void ApplyMode(Mode next, bool force) {
        if (!force && next == mode_) return;
        mode_ = next;
        lv_obj_set_hidden(restRow_, mode_ != Mode::Rest);
        lv_obj_set_hidden(activeRow_, mode_ != Mode::Active);
        lv_obj_set_hidden(idleRow_, mode_ != Mode::Idle);
        if (!force) ++controlsVersion_;
        SetAllControlsClickable(controlsInteractive_);
    }

    WorkbenchTheme& theme_;
    const SettingsViewState& settings_;
    std::function<int16_t()> getLocalTzOffset_;
    core::WorkoutService* svc_ = nullptr;
    WorkoutModuleCallbacks& callbacks_;
    HomeSlotSize size_;
    core::DisplayProfile profile_;
    bool previewMode_ = false;
    bool controlsInteractive_ = false;
    Mode mode_ = Mode::Idle;
    uint32_t controlsVersion_ = 1U;
    uint16_t lastStep_ = 0U;
    bool lastPaused_ = false;
    std::size_t lastChipsSig_ = 0U;
    uint32_t lastCalSig_ = 0xFFFFFFFFU;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* restRow_ = nullptr;
    lv_obj_t* activeRow_ = nullptr;
    lv_obj_t* idleRow_ = nullptr;
    lv_obj_t* restTimeLbl_ = nullptr;
    lv_obj_t* restExLbl_ = nullptr;
    lv_obj_t* restHeroElapsed_ = nullptr;
    lv_obj_t* restSetBadgeLbl_ = nullptr;
    lv_obj_t* restMinusLbl_ = nullptr;
    lv_obj_t* restPlusLbl_ = nullptr;
    lv_obj_t* restArc_ = nullptr;
    lv_obj_t* activeElapsedLbl_ = nullptr;
    lv_obj_t* activeExLbl_ = nullptr;
    lv_obj_t* activeSubLbl_ = nullptr;
    lv_obj_t* heroPrLbl_ = nullptr;
    lv_obj_t* heroSetChipsHost_ = nullptr;
    lv_obj_t* pillPauseImg_ = nullptr;
    lv_obj_t* heroPauseImg_ = nullptr;
    lv_obj_t* idleStreakLbl_ = nullptr;
    lv_obj_t* heroStreakLbl_ = nullptr;
    lv_obj_t* heroCalHost_ = nullptr;
    lv_obj_t* heroWeekLbl_ = nullptr;
    lv_obj_t* heroLastLbl_ = nullptr;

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
            return std::make_unique<WorkoutLivePillInstance>(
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
