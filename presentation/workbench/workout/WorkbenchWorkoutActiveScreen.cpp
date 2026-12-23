#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

const char* SetTypeShort(core::SetType t) {
    switch (t) {
        case core::SetType::Warmup:
            return "W";
        case core::SetType::Dropset:
            return "D";
        case core::SetType::Failure:
            return "F";
        case core::SetType::Normal:
            return "N";
    }
    return "N";
}

const char* SetTypeName(core::SetType t) {
    switch (t) {
        case core::SetType::Warmup:
            return "Warmup";
        case core::SetType::Dropset:
            return "Dropset";
        case core::SetType::Failure:
            return "Failure";
        case core::SetType::Normal:
            return "Normal";
    }
    return "Normal";
}

struct EditStepBinding {
    std::function<void(int dir)> onStep;
    std::function<void()> onExit;
    int dir = 0;
};

void EditEventCb(lv_event_t* e) {
    auto* b = static_cast<EditStepBinding*>(lv_event_get_user_data(e));
    if (b == nullptr) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED && b->dir != 0 && b->onStep) {
        b->onStep(b->dir);
    } else if (code == LV_EVENT_CLICKED && b->dir == 0 && b->onExit) {
        b->onExit();
    }
}

void EditDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {
        delete static_cast<EditStepBinding*>(lv_event_get_user_data(e));
    }
}

class WorkbenchWorkoutActiveScreen final : public IScreen {
public:
    WorkbenchWorkoutActiveScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                 WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme), service_(service), callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutActiveScreen() override { DestroyView(); }

    std::string Title() const override {
        if (subMode_ == SubMode::Summary) {
            return "Workout Summary";
        }
        if (subMode_ == SubMode::More) {
            return "Workout Options";
        }
        if (subMode_ == SubMode::DiscardConfirm) {
            return "Discard Workout";
        }
        return "Active Workout";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        pendingNavExercises_ = false;
        pendingExit_ = false;
        editTarget_ = EditTarget::None;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        if (!service_.HasActiveSession() && subMode_ != SubMode::Summary) {
            pendingExit_ = true;
        }
        Populate();
    }

    void DestroyView() override {
        ClearWidgetPtrs();
        root_ = nullptr;
        if (group_ != nullptr && lv_is_initialized()) {
            lv_group_delete(group_);
        }
        group_ = nullptr;
    }

    lv_group_t* Group() const override { return group_; }

    std::size_t FocusIndex() const override {
        if (group_ == nullptr) {
            return savedFocus_;
        }
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < focusables_.size(); ++i) {
            if (focusables_[i] == cur) {
                return i;
            }
        }
        return savedFocus_;
    }

    void SetFocusIndex(std::size_t index) override {
        if (editTarget_ != EditTarget::None && editAnchor_ != nullptr && group_ != nullptr) {
            suppressEdit_ = true;
            lv_group_focus_obj(editAnchor_);
            suppressEdit_ = false;
            return;
        }
        if (focusables_.empty()) {
            savedFocus_ = 0U;
            return;
        }
        savedFocus_ = std::min(index, focusables_.size() - 1U);
        if (group_ != nullptr) {
            lv_group_focus_obj(focusables_[savedFocus_]);
        }
    }

    // Note 5: Exit rotary stepper edit mode before popping the screen!
    bool HandleBack() override {
        if (editTarget_ != EditTarget::None) {
            ExitEditMode();
            return true;
        }
        if (subMode_ == SubMode::More || subMode_ == SubMode::DiscardConfirm) {
            subMode_ = SubMode::Log;
            pendingRebuild_ = true;
            return true;
        }
        return false;
    }

    // Long-press Select toggles fine / standard rotary step size.
    bool HandleSelectLong() override {
        if (subMode_ != SubMode::Log) {
            return false;
        }
        fineStep_ = !fineStep_;
        UpdateDynamicLabels();
        return true;
    }

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
        if (root_ == nullptr) {
            return;
        }
        if (pendingExit_) {
            pendingExit_ = false;
            if (callbacks_.onBack) {
                callbacks_.onBack();
            }
            return;
        }
        if (pendingNavExercises_) {
            pendingNavExercises_ = false;
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(WorkoutRoute::Exercises);
            }
            return;
        }
        if (!service_.HasActiveSession() && subMode_ != SubMode::Summary) {
            if (callbacks_.onBack) {
                callbacks_.onBack();
            }
            return;
        }
        const bool curRest = service_.IsRestActive();
        const std::size_t curExCount =
            service_.HasActiveSession() ? service_.Active().session.exercises.size() : 0U;
        if (pendingRebuild_ || curRest != lastRestActive_ || curExCount != lastExCount_) {
            pendingRebuild_ = false;
            const std::size_t prevFocus = FocusIndex();
            Populate();
            if (editTarget_ == EditTarget::None) {
                SetFocusIndex(std::min(prevFocus, focusables_.empty() ? 0U : focusables_.size() - 1U));
            }
            return;
        }
        UpdateDynamicLabels();
    }

private:
    enum class EditTarget : uint8_t { None, Weight, Reps };
    enum class SubMode : uint8_t { Log, More, DiscardConfirm, Summary };

    void ClearWidgetPtrs() {
        focusables_.clear();
        editPrev_ = nullptr;
        editAnchor_ = nullptr;
        editNext_ = nullptr;
        elapsedLbl_ = nullptr;
        restTimeLbl_ = nullptr;
        restBar_ = nullptr;
        unsavedLbl_ = nullptr;
        weightLbl_ = nullptr;
        repsLbl_ = nullptr;
        stepModeLbl_ = nullptr;
    }

    void EnterEditMode(EditTarget target) {
        if (!service_.HasActiveSession()) {
            return;
        }
        const auto& cp = service_.Active();
        if (cp.session.exercises.empty() || cp.activeExerciseIdx >= cp.session.exercises.size()) {
            return;
        }
        const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
        if (ex.sets.empty()) {
            return;
        }
        savedFocus_ = FocusIndex();
        editTarget_ = target;
        pendingRebuild_ = true;
    }

    void ExitEditMode() {
        editTarget_ = EditTarget::None;
        pendingRebuild_ = true;
    }

    void ApplyEditStep(int dir) {
        if (suppressEdit_ || !service_.HasActiveSession()) {
            return;
        }
        const auto& cp = service_.Active();
        if (editTarget_ == EditTarget::Weight) {
            service_.StepSetWeight(cp.activeExerciseIdx, cp.activeSetIdx, dir, fineStep_);
        } else if (editTarget_ == EditTarget::Reps) {
            service_.StepSetReps(cp.activeExerciseIdx, cp.activeSetIdx, dir);
        }
        suppressEdit_ = true;
        if (editAnchor_ != nullptr && group_ != nullptr) {
            lv_group_focus_obj(editAnchor_);
        }
        suppressEdit_ = false;
        UpdateDynamicLabels();
    }

    void MountEditGroup(lv_obj_t* host) {
        lv_obj_t* ring = lv_obj_create(host);
        lv_obj_set_size(ring, 1, 1);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(ring, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(ring, 0, LV_PART_MAIN);
        lv_obj_set_ignore_layout(ring, true);
        lv_obj_set_pos(ring, -10, -10);

        auto mk = [this, ring](int dir) -> lv_obj_t* {
            lv_obj_t* o = lv_button_create(ring);
            lv_obj_set_size(o, 1, 1);
            lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(o, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(o, 0, LV_PART_MAIN);
            auto* b = new EditStepBinding{
                [this](int d) { ApplyEditStep(d); },
                [this]() { ExitEditMode(); },
                dir,
            };
            lv_obj_add_event_cb(o, &EditEventCb,
                                dir == 0 ? LV_EVENT_CLICKED : LV_EVENT_FOCUSED, b);
            lv_obj_add_event_cb(o, &EditDeleteCb, LV_EVENT_DELETE, b);
            return o;
        };
        editPrev_ = mk(-1);
        editAnchor_ = mk(0);
        editNext_ = mk(1);

        lv_group_remove_all_objs(group_);
        lv_group_add_obj(group_, editPrev_);
        lv_group_add_obj(group_, editAnchor_);
        lv_group_add_obj(group_, editNext_);
        suppressEdit_ = true;
        lv_group_focus_obj(editAnchor_);
        suppressEdit_ = false;
    }

    std::string FormatActiveWeight(const core::LoggedExercise& ex, const core::LoggedSet& s) const {
        return core::FormatWeight(s.weightG, service_.Prefs().useMetricUnits, ex.type);
    }

    std::string ComputeSummaryLine() const {
        const auto& cp = service_.Active();
        std::size_t done = 0U;
        std::size_t total = 0U;
        for (const auto& ex : cp.session.exercises) {
            total += ex.sets.size();
            for (const auto& s : ex.sets) {
                if (s.completed) {
                    ++done;
                }
            }
        }
        return service_.ElapsedClockText() + " | " + std::to_string(done) + "/" +
               std::to_string(total);
    }

    void UpdateDynamicLabels() {
        if (elapsedLbl_ != nullptr && service_.HasActiveSession()) {
            lv_label_set_text(elapsedLbl_, ComputeSummaryLine().c_str());
        }
        if (restTimeLbl_ != nullptr) {
            std::string rt = service_.IsRestActive()
                                 ? service_.RestCountdownText()
                                 : core::WorkoutService::FormatClockMmSs(
                                       service_.Prefs().defaultRestSec);
            if (service_.IsRestActive() && service_.IsRestPaused()) {
                rt += " P";
            }
            lv_label_set_text(restTimeLbl_, rt.c_str());
        }
        if (restBar_ != nullptr && service_.IsRestActive()) {
            const uint32_t dur = std::max<uint32_t>(1U, service_.RestDurationMs());
            const uint32_t rem = std::min(service_.RestRemainingMs(), dur);
            lv_bar_set_value(restBar_,
                             static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur),
                             LV_ANIM_OFF);
        }
        if (unsavedLbl_ != nullptr) {
            lv_obj_set_hidden(unsavedLbl_, !service_.SaveFailed());
        }
        if (stepModeLbl_ != nullptr) {
            lv_label_set_text(stepModeLbl_, fineStep_ ? "Step: Fine" : "Step: Std");
        }
        if (service_.HasActiveSession()) {
            const auto& cp = service_.Active();
            if (!cp.session.exercises.empty() &&
                cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                if (!ex.sets.empty() && cp.activeSetIdx < ex.sets.size()) {
                    const auto& s = ex.sets[cp.activeSetIdx];
                    if (weightLbl_ != nullptr) {
                        lv_label_set_text(weightLbl_, FormatActiveWeight(ex, s).c_str());
                    }
                    if (repsLbl_ != nullptr) {
                        lv_label_set_text(repsLbl_, (std::to_string(s.reps) + " reps").c_str());
                    }
                }
            }
        }
    }

    lv_obj_t* MakeStepperBtn(lv_obj_t* parent, const char* caption, const std::string& val,
                             bool editing, lv_obj_t*& outValLbl, std::function<void()> onEnter,
                             bool compact) {
        lv_obj_t* btn = lv_button_create(parent);
        lv_obj_add_style(btn, theme_.ContentRow(), LV_PART_MAIN);
        theme_.ApplyFocusable(btn);
        if (editing) {
            lv_obj_set_style_border_color(btn, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, 2, LV_PART_MAIN);
            lv_obj_set_style_border_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
        }
        lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(btn, compact ? 7 : 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, compact ? 5 : 7, LV_PART_MAIN);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scroll_on_focus(btn, true);

        const lv_font_t* f = theme_.ScaleFont(compact ? &lv_font_montserrat_12
                                                      : &lv_font_montserrat_12);
        MakeLabel(btn, editing ? (std::string(caption) + " *").c_str() : caption,
                  theme_.LabelMuted(), theme_.ScaleFont(&lv_font_montserrat_10));
        outValLbl = MakeLabel(btn, val.c_str(), theme_.LabelPrimary(), f);
        BindClick(btn, std::move(onEnter));
        focusables_.push_back(btn);
        return btn;
    }

    void BuildRestCard(lv_obj_t* parent, bool compact) {
        lv_obj_t* card = lv_obj_create(parent);
        lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
        lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(card, compact ? 6 : 9, LV_PART_MAIN);
        lv_obj_set_style_pad_row(card, compact ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(card, false);

        lv_obj_t* top = MakeRow(card, 4, LV_FLEX_ALIGN_SPACE_BETWEEN);
        MakeLabel(top, "REST", theme_.LabelMuted(), &lv_font_montserrat_10);
        restTimeLbl_ = MakeLabel(
            top, "0:00", service_.IsRestActive() ? theme_.LabelAccent() : theme_.LabelPrimary(),
            compact ? &lv_font_montserrat_12 : &lv_font_montserrat_16);

        if (service_.IsRestActive()) {
            restBar_ = lv_bar_create(card);
            lv_obj_set_size(restBar_, LV_PCT(100), 4);
            lv_obj_add_style(restBar_, theme_.ProgressTrack(), LV_PART_MAIN);
            lv_obj_add_style(restBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
            lv_bar_set_range(restBar_, 0, 1000);

            lv_obj_t* r1 = MakeRow(card, 4, LV_FLEX_ALIGN_START);
            lv_obj_set_flex_flow(r1, LV_FLEX_FLOW_ROW_WRAP);
            MakePillBtn(r1, theme_, "-15", false, false, [this]() {
                service_.AddRestSeconds(-15);
                UpdateDynamicLabels();
            }, focusables_, true);
            MakePillBtn(r1, theme_, "+15", false, false, [this]() {
                service_.AddRestSeconds(15);
                UpdateDynamicLabels();
            }, focusables_, true);
            MakePillBtn(r1, theme_, service_.IsRestPaused() ? "Res" : "Pause", false, false,
                        [this]() {
                            service_.ToggleRestPaused();
                            pendingRebuild_ = true;
                        },
                        focusables_, true);
            MakePillBtn(r1, theme_, "Skip", true, false, [this]() {
                service_.SkipRest();
                pendingRebuild_ = true;
            }, focusables_, true);
        } else {
            MakePillBtn(card, theme_, "Start Rest", false, false, [this]() {
                service_.StartRest(service_.Prefs().defaultRestSec);
                pendingRebuild_ = true;
            }, focusables_, true);
        }
    }

    void Populate() {
        ClearWidgetPtrs();
        lv_obj_clean(root_);

        lastRestActive_ = service_.IsRestActive();
        lastExCount_ =
            service_.HasActiveSession() ? service_.Active().session.exercises.size() : 0U;

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        if (subMode_ == SubMode::Summary) {
            MakeScrollBody(root_, theme_, isQvga ? 8 : 14, isQvga ? 6 : 10);
            MakeLabel(root_, "Session Saved!", theme_.LabelAccent(),
                      theme_.ScaleFont(&lv_font_montserrat_16));
            uint64_t volG = 0U;
            std::size_t doneSets = 0U;
            for (const auto& ex : finishedSession_.exercises) {
                for (const auto& s : ex.sets) {
                    if (s.completed) {
                        ++doneSets;
                        volG += core::ComputeWorkingVolumeG(ex.type, s);
                    }
                }
            }
            const bool metric = service_.Prefs().useMetricUnits;
            const std::string stats =
                finishedSession_.title + "\n" +
                core::WorkoutService::FormatClockMmSs(finishedSession_.durationSec) + "  |  " +
                std::to_string(doneSets) + " sets  |  " +
                core::FormatWeight(static_cast<int32_t>(std::min<uint64_t>(volG, 2000000000ULL)),
                                   metric, core::ExerciseType::WeightReps);
            MakeBannerCard(root_, theme_, stats.c_str(), theme_.TextHex());
            if (!finishedPrs_.empty()) {
                MakeLabel(root_, "NEW PERSONAL RECORDS", theme_.LabelAccent(),
                          theme_.ScaleFont(&lv_font_montserrat_10));
                for (const std::string& p : finishedPrs_) {
                    MakeBannerCard(root_, theme_, p.c_str(), theme_.SuccessTextHex());
                }
            }
            MakePillBtn(root_, theme_, "Done", true, false, [this]() {
                pendingExit_ = true;
            }, focusables_, isQvga);
            ReplaceGroup(group_, focusables_);
            return;
        }

        if (subMode_ == SubMode::DiscardConfirm) {
            MakeScrollBody(root_, theme_, isQvga ? 10 : 16, 10);
            MakeBannerCard(root_, theme_, "Discard this workout? Logged sets will be lost.",
                           theme_.DangerTextHex());
            lv_obj_t* r = MakeRow(root_, 8, LV_FLEX_ALIGN_START);
            MakePillBtn(r, theme_, "Discard", false, true, [this]() {
                service_.DiscardSession();
                pendingExit_ = true;
            }, focusables_, isQvga);
            MakePillBtn(r, theme_, "Cancel", false, false, [this]() {
                subMode_ = SubMode::Log;
                pendingRebuild_ = true;
            }, focusables_, isQvga);
            ReplaceGroup(group_, focusables_);
            return;
        }

        if (subMode_ == SubMode::More) {
            MakeScrollBody(root_, theme_, isQvga ? 8 : 12, isQvga ? 6 : 8);
            const auto& cp = service_.Active();
            MakeActionRow(root_, theme_, "+ Add Exercise", "", theme_.SuccessTextHex(),
                          [this]() { pendingNavExercises_ = true; }, focusables_, isQvga);
            if (!cp.session.exercises.empty() &&
                cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                if (!ex.sets.empty() && cp.activeSetIdx < ex.sets.size()) {
                    MakeActionRow(root_, theme_, "Cycle Set Type",
                                  SetTypeName(ex.sets[cp.activeSetIdx].type),
                                  theme_.AccentTextHex(),
                                  [this]() {
                                      const auto& c = service_.Active();
                                      service_.CycleSetType(c.activeExerciseIdx, c.activeSetIdx);
                                      subMode_ = SubMode::Log;
                                      pendingRebuild_ = true;
                                  },
                                  focusables_, isQvga);
                    MakeActionRow(root_, theme_, "+ Add Set", std::to_string(ex.sets.size()),
                                  theme_.MutedHex(),
                                  [this]() {
                                      service_.AddSet(service_.Active().activeExerciseIdx);
                                      subMode_ = SubMode::Log;
                                      pendingRebuild_ = true;
                                  },
                                  focusables_, isQvga);
                    MakeActionRow(root_, theme_, "Remove Set", "", theme_.WarningTextHex(),
                                  [this]() {
                                      const auto& c = service_.Active();
                                      service_.RemoveSet(c.activeExerciseIdx, c.activeSetIdx);
                                      subMode_ = SubMode::Log;
                                      pendingRebuild_ = true;
                                  },
                                  focusables_, isQvga);
                }
                MakeActionRow(root_, theme_, "Remove Exercise", "", theme_.DangerTextHex(),
                              [this]() {
                                  service_.RemoveExerciseFromSession(
                                      service_.Active().activeExerciseIdx);
                                  subMode_ = SubMode::Log;
                                  pendingRebuild_ = true;
                              },
                              focusables_, isQvga);
            }
            MakeActionRow(root_, theme_, fineStep_ ? "Weight Step: Fine" : "Weight Step: Std",
                          "Long OK", theme_.MutedHex(),
                          [this]() {
                              fineStep_ = !fineStep_;
                              subMode_ = SubMode::Log;
                              pendingRebuild_ = true;
                          },
                          focusables_, isQvga);
            MakeActionRow(root_, theme_, "Discard Workout", "", theme_.DangerTextHex(),
                          [this]() {
                              subMode_ = SubMode::DiscardConfirm;
                              pendingRebuild_ = true;
                          },
                          focusables_, isQvga);
            ReplaceGroup(group_, focusables_);
            return;
        }

        // ---- SubMode::Log ----
        if (!service_.HasActiveSession()) {
            return;
        }
        const auto& cp = service_.Active();
        lv_obj_t* leftHost = nullptr;
        lv_obj_t* rightHost = nullptr;

        const bool isStd = (profile_.layoutClass == core::LayoutClass::Standard);
        if (isQvga || isStd || isWide) {
            lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
            lv_obj_set_style_pad_all(root_, isQvga ? 6 : (isStd ? 8 : 14), LV_PART_MAIN);
            lv_obj_set_style_pad_column(root_, isQvga ? 6 : (isStd ? 10 : 14), LV_PART_MAIN);
            lv_obj_set_style_pad_row(root_, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_scrollable(root_, false);

            leftHost = MakeCol(root_, isQvga ? 4 : (isStd ? 6 : 8));
            lv_obj_set_size(leftHost, isQvga ? 152 : (isStd ? 248 : LV_PCT(50)), LV_PCT(100));
            lv_obj_set_scroll_dir(leftHost, LV_DIR_VER);
            EnableAutoFadeScrollbar(leftHost, theme_.IsLightMode());

            rightHost = MakeCol(root_, isQvga ? 4 : (isStd ? 6 : 8));
            lv_obj_set_height(rightHost, LV_PCT(100));
            lv_obj_set_flex_grow(rightHost, 1);
            lv_obj_set_scroll_dir(rightHost, LV_DIR_VER);
            EnableAutoFadeScrollbar(rightHost, theme_.IsLightMode());
        } else {
            MakeScrollBody(root_, theme_, 10, 7);
            leftHost = root_;
            rightHost = root_;
        }

        if (cp.session.exercises.empty()) {
            MakeBannerCard(leftHost, theme_, "No exercises yet. Add one to start logging.",
                           theme_.MutedHex());
            MakePillBtn(leftHost, theme_, "+ Add Exercise", true, false,
                        [this]() { pendingNavExercises_ = true; }, focusables_, isQvga);
        } else {
            const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
            const std::size_t setIdx =
                std::min(cp.activeSetIdx, ex.sets.empty() ? 0U : (ex.sets.size() - 1U));

            // Exercise header + prev/next switchers
            lv_obj_t* exHdr = MakeRow(leftHost, 4, LV_FLEX_ALIGN_SPACE_BETWEEN);
            if (cp.session.exercises.size() > 1U) {
                MakePillBtn(exHdr, theme_, "<", false, false, [this]() {
                    const auto& c = service_.Active();
                    const std::size_t n = c.session.exercises.size();
                    service_.SelectSlot((c.activeExerciseIdx + n - 1U) % n, 0U);
                    pendingRebuild_ = true;
                }, focusables_, true);
            }
            lv_obj_t* exName = MakeLabel(exHdr, ex.titleSnapshot.c_str(), theme_.LabelPrimary(),
                                         theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                                 : &lv_font_montserrat_16));
            lv_obj_set_flex_grow(exName, 1);
            if (cp.session.exercises.size() > 1U) {
                MakePillBtn(exHdr, theme_, ">", false, false, [this]() {
                    const auto& c = service_.Active();
                    service_.SelectSlot((c.activeExerciseIdx + 1U) % c.session.exercises.size(),
                                        0U);
                    pendingRebuild_ = true;
                }, focusables_, true);
            }

            // Previous-session inline hint (already prefixed with "Last: " by WorkoutService)
            const std::string lastHint = service_.LastSessionHint(ex.exerciseId);
            MakeLabel(leftHost, lastHint.c_str(), theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));

            // Set selector chips (compact cycle on QVGA, wrapped chips on larger presets)
            if (isQvga && !ex.sets.empty()) {
                const auto& curSet = ex.sets[setIdx];
                std::string chipTxt = "Set " + std::to_string(setIdx + 1U) + "/" +
                                      std::to_string(ex.sets.size()) + " " +
                                      SetTypeShort(curSet.type);
                if (curSet.completed) {
                    chipTxt += " OK";
                }
                if (curSet.isPrWeight || curSet.isPr1Rm || curSet.isPrVolume || curSet.isPrReps) {
                    chipTxt += " *PR";
                }
                MakePillBtn(leftHost, theme_, chipTxt.c_str(), curSet.completed, false, [this]() {
                    const auto& c = service_.Active();
                    const auto& e = c.session.exercises[c.activeExerciseIdx];
                    if (!e.sets.empty()) {
                        service_.SelectSlot(c.activeExerciseIdx,
                                            (c.activeSetIdx + 1U) % e.sets.size());
                        pendingRebuild_ = true;
                    }
                }, focusables_, true);
            } else {
                lv_obj_t* chips = MakeRow(leftHost, 4, LV_FLEX_ALIGN_START);
                lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
                for (std::size_t si = 0; si < ex.sets.size(); ++si) {
                    const auto& s = ex.sets[si];
                    std::string t = std::to_string(si + 1U) + SetTypeShort(s.type);
                    if (s.completed) {
                        t += " " LV_SYMBOL_OK;
                    }
                    if (s.isPrWeight || s.isPr1Rm || s.isPrVolume || s.isPrReps) {
                        t += "*";
                    }
                    MakePillBtn(chips, theme_, t.c_str(), si == setIdx, false, [this, si]() {
                        service_.SelectSlot(service_.Active().activeExerciseIdx, si);
                        pendingRebuild_ = true;
                    }, focusables_, true);
                }
            }

            if (!ex.sets.empty()) {
                const auto& s = ex.sets[setIdx];
                MakeStepperBtn(leftHost, "Wt", FormatActiveWeight(ex, s),
                               editTarget_ == EditTarget::Weight, weightLbl_,
                               [this]() { EnterEditMode(EditTarget::Weight); }, isQvga);
                MakeStepperBtn(leftHost, "Reps", std::to_string(s.reps) + " reps",
                               editTarget_ == EditTarget::Reps, repsLbl_,
                               [this]() { EnterEditMode(EditTarget::Reps); }, isQvga);
                MakePillBtn(leftHost, theme_,
                            s.completed ? "Undo Done" : "Complete Set",
                            !s.completed, false, [this]() {
                                const auto& c = service_.Active();
                                service_.ToggleSetComplete(c.activeExerciseIdx, c.activeSetIdx);
                                pendingRebuild_ = true;
                            }, focusables_, isQvga);
            }
        }

        // Right / bottom pane: UNSAVED badge, Rest Timer, summary, Finish, More
        unsavedLbl_ = MakeBannerCard(rightHost, theme_, "UNSAVED", theme_.DangerTextHex());
        lv_obj_set_hidden(unsavedLbl_, !service_.SaveFailed());

        BuildRestCard(rightHost, isQvga || isStd);

        lv_obj_t* sumRow = MakeRow(rightHost, 4, LV_FLEX_ALIGN_SPACE_BETWEEN);
        elapsedLbl_ = MakeLabel(sumRow, ComputeSummaryLine().c_str(), theme_.LabelMuted(),
                                theme_.ScaleFont(&lv_font_montserrat_10));
        stepModeLbl_ = MakeLabel(sumRow, fineStep_ ? "Step: Fine" : "Step: Std",
                                 theme_.LabelAccent(), &lv_font_montserrat_10);

        lv_obj_t* actRow = MakeRow(rightHost, 5, LV_FLEX_ALIGN_START);
        lv_obj_set_flex_flow(actRow, LV_FLEX_FLOW_ROW_WRAP);
        MakePillBtn(actRow, theme_, "Finish", true, false, [this]() {
            finishedPrs_.clear();
            if (service_.FinishSession(finishedSession_, finishedPrs_)) {
                subMode_ = SubMode::Summary;
                pendingRebuild_ = true;
            }
        }, focusables_, isQvga);
        MakePillBtn(actRow, theme_, "More...", false, false, [this]() {
            subMode_ = SubMode::More;
            pendingRebuild_ = true;
        }, focusables_, isQvga);

        // Wide 800x480 dashboard cards: exercise queue on left + active set table on right.
        if (isWide && !cp.session.exercises.empty()) {
            MakeLabel(leftHost, "WORKOUT EXERCISES", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            for (std::size_t ei = 0; ei < cp.session.exercises.size(); ++ei) {
                const auto& exItem = cp.session.exercises[ei];
                std::size_t doneEx = 0U;
                for (const auto& s : exItem.sets) {
                    if (s.completed) ++doneEx;
                }
                const std::string cnt =
                    std::to_string(doneEx) + "/" + std::to_string(exItem.sets.size());
                const bool isCur = (ei == cp.activeExerciseIdx);
                MakeActionRow(leftHost, theme_, exItem.titleSnapshot.c_str(), cnt,
                              isCur ? theme_.AccentTextHex() : theme_.MutedHex(),
                              [this, ei]() {
                                  service_.SelectSlot(ei, 0U);
                                  pendingRebuild_ = true;
                              },
                              focusables_, true);
            }

            const auto& curEx = cp.session.exercises[cp.activeExerciseIdx];
            if (!curEx.sets.empty()) {
                MakeLabel(rightHost, "CURRENT EXERCISE SETS", theme_.LabelMuted(),
                          theme_.ScaleFont(&lv_font_montserrat_10));
                for (std::size_t si = 0; si < curEx.sets.size(); ++si) {
                    const auto& s = curEx.sets[si];
                    std::string lhs = "Set " + std::to_string(si + 1U) + " (" +
                                      SetTypeShort(s.type) + ")  " +
                                      FormatActiveWeight(curEx, s) + " x " +
                                      std::to_string(s.reps);
                    std::string rhs;
                    if (s.completed) rhs = LV_SYMBOL_OK;
                    if (s.isPrWeight || s.isPr1Rm || s.isPrVolume || s.isPrReps) {
                        rhs += rhs.empty() ? "*PR" : " *PR";
                    }
                    if (rhs.empty() && si == cp.activeSetIdx) rhs = "Active";
                    MakeActionRow(rightHost, theme_, lhs.c_str(), rhs,
                                  (s.completed || si == cp.activeSetIdx) ? theme_.SuccessTextHex()
                                                                         : theme_.MutedHex(),
                                  [this, si]() {
                                      service_.SelectSlot(service_.Active().activeExerciseIdx, si);
                                      pendingRebuild_ = true;
                                  },
                                  focusables_, true);
                }
            }
        }

        if (editTarget_ != EditTarget::None) {
            MountEditGroup(root_);
        } else {
            ReplaceGroup(group_, focusables_);
        }
        UpdateDynamicLabels();
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;

    lv_obj_t* editPrev_ = nullptr;
    lv_obj_t* editAnchor_ = nullptr;
    lv_obj_t* editNext_ = nullptr;
    lv_obj_t* elapsedLbl_ = nullptr;
    lv_obj_t* restTimeLbl_ = nullptr;
    lv_obj_t* restBar_ = nullptr;
    lv_obj_t* unsavedLbl_ = nullptr;
    lv_obj_t* weightLbl_ = nullptr;
    lv_obj_t* repsLbl_ = nullptr;
    lv_obj_t* stepModeLbl_ = nullptr;

    SubMode subMode_ = SubMode::Log;
    EditTarget editTarget_ = EditTarget::None;
    bool suppressEdit_ = false;
    bool fineStep_ = false;
    bool lastRestActive_ = false;
    std::size_t lastExCount_ = 0U;
    bool pendingRebuild_ = false;
    bool pendingNavExercises_ = false;
    bool pendingExit_ = false;
    core::WorkoutSession finishedSession_{};
    std::vector<std::string> finishedPrs_;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutActiveScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutActiveScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
