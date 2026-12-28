#include "workbench/workout/WorkbenchWorkoutActiveInternal.hpp"

namespace player::presentation {
using namespace wb_workout;
namespace wb_active {

WorkbenchWorkoutActiveScreen::WorkbenchWorkoutActiveScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                 WorkoutScreenCallbacks callbacks, bool templateMode,
                                 const core::Routine* initialDraft)
        : theme_(uiCtx.wbTheme),
          service_(service),
          callbacks_(std::move(callbacks)),
          templateMode_(templateMode) {
        if (templateMode_) {
            if (initialDraft != nullptr) {
                editingExisting_ = true;
                draft_ = *initialDraft;
                customTitleLocked_ = true;  // Preserve custom/imported title unless user taps cycler.
                draftExIdx_ = 0U;
            } else {
                editingExisting_ = false;
                draft_ = core::Routine{};
                draft_.title = service_.SuggestRoutineName(kRoutineTagPresets[tagIdx_]);
                draftExIdx_ = 0U;
            }
        }
    }

std::string WorkbenchWorkoutActiveScreen::Title() const {
        if (subMode_ == SubMode::Summary) return "Workout Summary";
        if (subMode_ == SubMode::PauseMenu) return "Workout Paused";
        if (subMode_ == SubMode::EmptyFinish) return "Empty Workout";
        if (showPicker_) return picker_.showingList ? "Select Exercise" : "Select Body Part";
        if (templateMode_) return editingExisting_ ? "Edit Routine" : "Create Routine";
        return "Active Workout";
    }


void WorkbenchWorkoutActiveScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        pendingExit_ = false;
        editTarget_ = EditTarget::None;
        showPicker_ = false;
        trashRowIdx_ = -1;
        cellMode_ = false;
        cellRow_ = -1;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        if (!templateMode_ && !service_.HasActiveSession() && subMode_ != SubMode::Summary) {
            pendingExit_ = true;
        }
        Populate();
    }


void WorkbenchWorkoutActiveScreen::DestroyView() {
        picker_.suppressPageFlip = true;
        ClearWidgetPtrs();
        root_ = nullptr;
        if (group_ != nullptr && lv_is_initialized()) {
            lv_group_delete(group_);
        }
        group_ = nullptr;
    }


std::size_t WorkbenchWorkoutActiveScreen::FocusIndex() const {
        if (group_ == nullptr) return savedFocus_;
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < focusables_.size(); ++i) {
            if (focusables_[i] == cur) return i;
        }
        return savedFocus_;
    }


void WorkbenchWorkoutActiveScreen::SetFocusIndex(std::size_t index) {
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


bool WorkbenchWorkoutActiveScreen::HandleBack() {
        if (editTarget_ != EditTarget::None) {
            editTarget_ = EditTarget::None;
            RequestRebuild(FocusToken::Cell, cellRow_, cellCol_);
            return true;
        }
        if (showPicker_) {
            if (picker_.showingList) {
                picker_.showingList = false;
                RequestRebuild(FocusToken::Picker, 0, static_cast<int>(picker_.savedGridFocus));
            } else {
                showPicker_ = false;
                RequestRebuild(FocusToken::PlusBtn, 0, 0);
            }
            return true;
        }
        if (subMode_ == SubMode::PauseMenu) {
            confirmDiscard_ = false;
            subMode_ = SubMode::Log;
            RequestRebuild(FocusToken::PauseBtn, 0, 0);
            return true;
        }
        if (subMode_ == SubMode::EmptyFinish) {
            subMode_ = SubMode::Log;
            RequestRebuild(FocusToken::FinishBtn, 0, 0);
            return true;
        }
        if (trashRowIdx_ >= 0) {
            const int prev = trashRowIdx_;
            trashRowIdx_ = -1;
            RequestRebuild(FocusToken::Row, prev, 0);
            return true;
        }
        if (cellMode_) {
            const int prev = cellRow_;
            cellMode_ = false;
            cellRow_ = -1;
            RequestRebuild(FocusToken::Row, prev, 0);
            return true;
        }
        return false;
    }

    // Long-press Enter:
    //  - Inside Wt edit mode -> toggle fine 1/2 step size.
    //  - On a focused set row (Row or Cell mode) -> reveal/hide red Trash icon.
    //  - On non-set rows -> no-op.

bool WorkbenchWorkoutActiveScreen::HandleSelectLong() {
        if (subMode_ != SubMode::Log || showPicker_) {
            return false;
        }
        if (editTarget_ == EditTarget::Weight) {
            fineStep_ = !fineStep_;
            UpdateDynamicLabels();
            return true;
        }
        if (editTarget_ != EditTarget::None) {
            return false;
        }
        const int targetRow = cellMode_ ? cellRow_ : FocusedSetRowIndex();
        if (targetRow < 0) {
            return false;
        }
        if (trashRowIdx_ == targetRow) {
            trashRowIdx_ = -1;
            RequestRebuild(FocusToken::Row, targetRow, 0);
        } else {
            cellMode_ = false;
            cellRow_ = -1;
            trashRowIdx_ = targetRow;
            RequestRebuild(FocusToken::Trash, targetRow, 0);
        }
        return true;
    }

void WorkbenchWorkoutActiveScreen::SyncFromState() {
        if (root_ == nullptr) return;
        if (pendingExit_) {
            pendingExit_ = false;
            if (callbacks_.onBack) callbacks_.onBack();
            return;
        }
        if (!templateMode_ && !service_.HasActiveSession() && subMode_ != SubMode::Summary) {
            if (callbacks_.onBack) callbacks_.onBack();
            return;
        }

        const bool curRest = !templateMode_ && service_.IsRestActive();
        const bool curPaused = !templateMode_ && service_.HasActiveSession() &&
                               service_.Active().paused;
        const uint16_t curStep = service_.Prefs().restAdjustStepSec;
        const std::size_t curExCount = templateMode_
                                           ? draft_.exercises.size()
                                           : (service_.HasActiveSession()
                                                  ? service_.Active().session.exercises.size()
                                                  : 0U);
        const std::size_t curExIdx = templateMode_
                                         ? draftExIdx_
                                         : (service_.HasActiveSession()
                                                ? service_.Active().activeExerciseIdx
                                                : 0U);
        const std::size_t curSetCount = CurrentSetCount();

        if (pendingRebuild_ || curRest != lastRestActive_ || curPaused != lastPaused_ ||
            curStep != lastRestStep_ || curExCount != lastExCount_ || curExIdx != lastExIdx_ ||
            curSetCount != lastSetCount_) {
            pendingRebuild_ = false;
            Populate();
            return;
        }
        UpdateDynamicLabels();
    }

void WorkbenchWorkoutActiveScreen::ClearWidgetPtrs() {
        focusables_.clear();
        cellFocusables_.clear();
        rowObjects_.clear();
        rowFocusObj_ = nullptr;
        editAnchor_ = nullptr;
        elapsedLbl_ = nullptr;
        restTimeLbl_ = nullptr;
        restArc_ = nullptr;
        stepHintLbl_ = nullptr;
    }


std::size_t WorkbenchWorkoutActiveScreen::CurrentSetCount() const {
        if (templateMode_) {
            if (draft_.exercises.empty() || draftExIdx_ >= draft_.exercises.size()) return 0U;
            return draft_.exercises[draftExIdx_].sets.size();
        }
        if (!service_.HasActiveSession()) return 0U;
        const auto& cp = service_.Active();
        if (cp.session.exercises.empty() || cp.activeExerciseIdx >= cp.session.exercises.size()) {
            return 0U;
        }
        return cp.session.exercises[cp.activeExerciseIdx].sets.size();
    }

int WorkbenchWorkoutActiveScreen::FocusedSetRowIndex() const {
        if (group_ == nullptr) return -1;
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < rowObjects_.size(); ++i) {
            if (rowObjects_[i] == cur) return static_cast<int>(i);
        }
        return -1;
    }


std::size_t WorkbenchWorkoutActiveScreen::CountCompletedSets() const {
        if (templateMode_ || !service_.HasActiveSession()) return 0U;
        std::size_t n = 0U;
        for (const auto& ex : service_.Active().session.exercises) {
            for (const auto& s : ex.sets) {
                if (s.completed) ++n;
            }
        }
        return n;
    }


void WorkbenchWorkoutActiveScreen::OnEditStep(int dir) {
        if (suppressEdit_ || editTarget_ == EditTarget::None) return;
        if (templateMode_) {
            if (draft_.exercises.empty() || draftExIdx_ >= draft_.exercises.size()) return;
            auto& sets = draft_.exercises[draftExIdx_].sets;
            if (cellRow_ < 0 || static_cast<std::size_t>(cellRow_) >= sets.size()) return;
            auto& st = sets[static_cast<std::size_t>(cellRow_)];
            if (editTarget_ == EditTarget::Weight) {
                const bool metric = service_.Prefs().useMetricUnits;
                const int baseX10 = metric ? static_cast<int>(service_.Prefs().weightStepKgX10)
                                           : static_cast<int>(service_.Prefs().weightStepLbX10);
                const int effX10 = fineStep_ ? std::max(5, baseX10 / 2) : baseX10;
                st.targetWeightG = core::StepWeightG(st.targetWeightG, metric, dir * effX10);
            } else {
                const int next =
                    std::clamp<int>(static_cast<int>(st.targetReps) + dir, 0,
                                    static_cast<int>(core::WorkoutLimits::kMaxReps));
                st.targetReps = static_cast<uint16_t>(next);
            }
        } else {
            const auto& cp = service_.Active();
            if (cellRow_ < 0) return;
            if (editTarget_ == EditTarget::Weight) {
                service_.StepSetWeight(cp.activeExerciseIdx, static_cast<std::size_t>(cellRow_),
                                       dir, fineStep_);
            } else {
                service_.StepSetReps(cp.activeExerciseIdx, static_cast<std::size_t>(cellRow_), dir);
            }
        }
        UpdateDynamicLabels();
        if (editAnchor_ != nullptr) {
            suppressEdit_ = true;
            lv_group_focus_obj(editAnchor_);
            suppressEdit_ = false;
        }
    }


void WorkbenchWorkoutActiveScreen::AttachEditSteppers(lv_obj_t* anchor, const std::string& displayText) {
        auto makeSentinel = [this](int dir) {
            lv_obj_t* s = lv_obj_create(root_);
            lv_obj_set_ignore_layout(s, true);
            lv_obj_set_pos(s, -200, -200);
            lv_obj_set_size(s, 1, 1);
            lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
            auto* b = new EditStepBinding{[this](int d) { OnEditStep(d); }, {}, dir};
            lv_obj_add_event_cb(s, &EditEventCb, LV_EVENT_FOCUSED, b);
            lv_obj_add_event_cb(s, &EditDeleteCb, LV_EVENT_DELETE, b);
            return s;
        };
        lv_obj_t* prevS = makeSentinel(-1);
        lv_obj_t* nextS = makeSentinel(+1);
        editAnchor_ = anchor;
        auto* eb = new EditStepBinding{{}, [this]() {
            editTarget_ = EditTarget::None;
            RequestRebuild(FocusToken::Cell, cellRow_, cellCol_);
        }, 0};
        lv_obj_add_event_cb(anchor, &EditEventCb, LV_EVENT_CLICKED, eb);
        lv_obj_add_event_cb(anchor, &EditDeleteCb, LV_EVENT_DELETE, eb);
        lv_obj_set_style_outline_color(anchor, lv_color_hex(theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_outline_width(anchor, 2, LV_PART_MAIN);
        lv_obj_set_style_outline_pad(anchor, -1, LV_PART_MAIN);
        if (lv_obj_get_child_count(anchor) > 0U) {
            lv_label_set_text(lv_obj_get_child(anchor, 0), displayText.c_str());
        }
        ReplaceGroup(group_, {prevS, anchor, nextS});
        suppressEdit_ = true;
        lv_group_focus_obj(anchor);
        suppressEdit_ = false;
    }


void WorkbenchWorkoutActiveScreen::UpdateDynamicLabels() {
        if (templateMode_) {
            if (editTarget_ != EditTarget::None && editAnchor_ != nullptr &&
                !draft_.exercises.empty() && draftExIdx_ < draft_.exercises.size() &&
                cellRow_ >= 0 && static_cast<std::size_t>(cellRow_) < draft_.exercises[draftExIdx_].sets.size()) {
                const auto& st = draft_.exercises[draftExIdx_].sets[static_cast<std::size_t>(cellRow_)];
                const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
                const bool metric = service_.Prefs().useMetricUnits;
                const std::string val =
                    (editTarget_ == EditTarget::Weight)
                        ? (FormatWeightCompact(st.targetWeightG, metric,
                                               core::ExerciseType::WeightReps, isWide) +
                           (fineStep_ ? "*" : ""))
                        : std::to_string(st.targetReps);
                if (lv_obj_get_child_count(editAnchor_) > 0U) {
                    lv_label_set_text(lv_obj_get_child(editAnchor_, 0), val.c_str());
                }
            }
            return;
        }
        if (!service_.HasActiveSession()) return;
        if (elapsedLbl_ != nullptr) {
            const std::string el = service_.ElapsedClockHhMmSs();
            const char* cur = lv_label_get_text(elapsedLbl_);
            if (cur == nullptr || el != cur) lv_label_set_text(elapsedLbl_, el.c_str());
        }
        if (restTimeLbl_ != nullptr) {
            const bool active = service_.IsRestActive();
            const std::string rt = active ? service_.RestCountdownText() : "0:00";
            const char* cur = lv_label_get_text(restTimeLbl_);
            if (cur == nullptr || rt != cur) lv_label_set_text(restTimeLbl_, rt.c_str());
            lv_obj_set_style_text_color(
                restTimeLbl_,
                lv_color_hex(active ? theme_.AccentTextHex() : theme_.MutedHex()),
                LV_PART_MAIN);
        }
        if (restArc_ != nullptr) {
            const bool active = service_.IsRestActive();
            const uint32_t dur = std::max<uint32_t>(1U, service_.RestDurationMs());
            const uint32_t rem = active ? std::min(service_.RestRemainingMs(), dur) : 0U;
            const int32_t val =
                static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur);
            motion::AnimateArcValue(restArc_, val, motion::kArcSmoothMs);
            const uint32_t remSec = active ? ((rem + 999U) / 1000U) : 0U;
            if (active && remSec >= 1U && remSec <= 3U && remSec != lastPulseSec_) {
                lastPulseSec_ = remSec;
                motion::PulseArcWidth(restArc_, lastArcWidth_, 2);
            } else if (!active || remSec > 3U) {
                lastPulseSec_ = 0U;
            }
        }
        if (editTarget_ != EditTarget::None && editAnchor_ != nullptr) {
            const auto& cp = service_.Active();
            if (!cp.session.exercises.empty() && cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                if (cellRow_ >= 0 && static_cast<std::size_t>(cellRow_) < ex.sets.size()) {
                    const auto& st = ex.sets[static_cast<std::size_t>(cellRow_)];
                    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
                    const bool metric = service_.Prefs().useMetricUnits;
                    const std::string val =
                        (editTarget_ == EditTarget::Weight)
                            ? (FormatWeightCompact(st.weightG, metric, ex.type, isWide) +
                               (fineStep_ ? "*" : ""))
                            : std::to_string(st.reps);
                    if (lv_obj_get_child_count(editAnchor_) > 0U) {
                        lv_label_set_text(lv_obj_get_child(editAnchor_, 0), val.c_str());
                    }
                }
            }
        }
        if (stepHintLbl_ != nullptr) {
            lv_label_set_text(stepHintLbl_, fineStep_ ? "FINE" : "STD");
        }
    }


void WorkbenchWorkoutActiveScreen::PickExerciseFromPopup(const std::string& exId) {
        const core::ExerciseDef* def = service_.FindExerciseById(exId);
        if (def == nullptr) return;
        if (templateMode_) {
            if (draft_.exercises.size() < core::WorkoutLimits::kMaxExercisesPerSession) {
                core::RoutineExercise re{};
                re.exerciseId = def->id;
                re.titleSnapshot = def->title;
                re.restSeconds = 0U;
                re.sets.push_back(core::RoutineSetTemplate{core::SetType::Normal, 8U, 0});
                const std::size_t pos = draft_.exercises.empty()
                                            ? 0U
                                            : std::min(draftExIdx_ + 1U, draft_.exercises.size());
                draft_.exercises.insert(
                    draft_.exercises.begin() + static_cast<std::ptrdiff_t>(pos), std::move(re));
                draftExIdx_ = pos;
            }
        } else {
            const std::size_t after =
                service_.Active().session.exercises.empty() ? 0U
                                                            : service_.Active().activeExerciseIdx;
            service_.InsertExerciseAfter(after, exId);
        }
        showPicker_ = false;
        picker_.showingList = false;
        trashRowIdx_ = -1;
        cellMode_ = false;
        RequestRebuild(FocusToken::Row, 0, 0);
    }


void WorkbenchWorkoutActiveScreen::PopulatePauseMenu(bool isQvga) {
        MakeScrollBody(root_, theme_, isQvga ? 8 : 14, isQvga ? 6 : 8);
        MakeLabel(root_, service_.Active().paused ? "Workout Paused" : "Workout Options",
                  theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_16));
        MakeLabel(root_, ("Elapsed: " + service_.ElapsedClockHhMmSs()).c_str(),
                  theme_.LabelAccent(), theme_.ScaleFont(&lv_font_montserrat_12));
        MakeActionRow(root_, theme_,
                      service_.Active().paused ? "Resume Timer" : "Pause Timer",
                      service_.Active().paused ? "Play" : "Pause", theme_.AccentTextHex(),
                      [this]() {
                          service_.SetPaused(!service_.Active().paused);
                          confirmDiscard_ = false;
                          subMode_ = SubMode::Log;
                          RequestRebuild(FocusToken::PauseBtn, 0, 0);
                      }, focusables_, isQvga);
        MakeActionRow(root_, theme_, "Exit to Hub (Keep Active)", "Hub", theme_.MutedHex(),
                      [this]() {
                          confirmDiscard_ = false;
                          pendingExit_ = true;
                      }, focusables_, isQvga);
        MakePillBtn(root_, theme_, confirmDiscard_ ? "Confirm Discard?" : "Discard Workout",
                    false, true, [this]() {
                        if (!confirmDiscard_) {
                            confirmDiscard_ = true;
                            RequestRebuild(FocusToken::KeepFirst, 0, 0);
                        } else {
                            confirmDiscard_ = false;
                            service_.DiscardSession();
                            pendingExit_ = true;
                        }
                    }, focusables_, isQvga);
        ReplaceGroup(group_, focusables_);
        SetFocusIndex(0U);
        motion::SlideInY(root_, static_cast<int32_t>(profile_.height / 2U), motion::kSheetInMs);
    }


void WorkbenchWorkoutActiveScreen::PopulateEmptyFinish(bool isQvga) {
        MakeScrollBody(root_, theme_, isQvga ? 8 : 14, isQvga ? 6 : 8);
        MakeBannerCard(root_, theme_,
                       "No completed sets logged yet. Discard this empty workout or go back to log a set.",
                       theme_.WarningTextHex());
        MakePillBtn(root_, theme_, "Back to Workout", true, false, [this]() {
            subMode_ = SubMode::Log;
            RequestRebuild(FocusToken::FinishBtn, 0, 0);
        }, focusables_, isQvga);
        MakePillBtn(root_, theme_, "Discard Empty Workout", false, true, [this]() {
            service_.DiscardSession();
            pendingExit_ = true;
        }, focusables_, isQvga);
        ReplaceGroup(group_, focusables_);
        SetFocusIndex(0U);
        motion::SlideInY(root_, static_cast<int32_t>(profile_.height / 2U), motion::kSheetInMs);
    }


void WorkbenchWorkoutActiveScreen::PopulateSummary(bool isQvga) {
        MakeScrollBody(root_, theme_, isQvga ? 8 : 14, isQvga ? 6 : 8);
        MakeLabel(root_, "Workout Saved!", theme_.LabelAccent(),
                  theme_.ScaleFont(&lv_font_montserrat_16));
        MakeLabel(root_,
                  (summary_.title + "  |  " + core::FormatClockHhMmSs(summary_.durationSec)).c_str(),
                  theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_12), true);
        if (!summaryPrs_.empty()) {
            lv_obj_t* card = lv_obj_create(root_);
            lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(card, 8, LV_PART_MAIN);
            lv_obj_set_style_pad_row(card, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(card, false);
            MakeLabel(card, "NEW PERSONAL RECORDS", theme_.LabelAccent(), &lv_font_montserrat_10);
            for (const auto& name : summaryPrs_) {
                MakeLabel(card, ("* " + name).c_str(), theme_.LabelPrimary(),
                          theme_.ScaleFont(&lv_font_montserrat_10), true);
            }
        }
        MakePillBtn(root_, theme_, "Done", true, false, [this]() { pendingExit_ = true; },
                    focusables_, isQvga);
        ReplaceGroup(group_, focusables_);
        SetFocusIndex(0U);
        motion::SlideInY(root_, static_cast<int32_t>(profile_.height / 2U), motion::kSheetInMs);
    }


lv_obj_t* WorkbenchWorkoutActiveScreen::MakeCellButton(lv_obj_t* parent, const char* text, int32_t widthPx, bool grow,
                             bool locked, bool isQvga, uint32_t textHex,
                             uint32_t bgHex, bool customBg, bool interactive,
                             std::function<void()> onClick, bool* outFocus) {
        lv_obj_t* cell = lv_button_create(parent);
        if (grow) {
            lv_obj_set_size(cell, 0, isQvga ? 22 : 28);
            lv_obj_set_flex_grow(cell, 1);
        } else {
            lv_obj_set_size(cell, widthPx, isQvga ? 22 : 28);
        }
        lv_obj_set_style_radius(cell, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_all(cell, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(cell, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(cell, 0, LV_PART_MAIN);
        if (customBg) {
            lv_obj_set_style_bg_color(cell, lv_color_hex(bgHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, LV_PART_MAIN);
        }
        if (interactive && !locked) {
            theme_.ApplyInsetFocusRing(
                cell, theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex());
            lv_obj_set_clickable(cell, true);
            BindClick(cell, std::move(onClick));
            if (outFocus != nullptr) *outFocus = true;
            cellFocusables_.push_back(cell);
            focusables_.push_back(cell);
        } else {
            lv_obj_set_clickable(cell, false);
        }
        lv_obj_t* l = lv_label_create(cell);
        lv_label_set_text(l, text);
        lv_obj_set_style_text_color(l, lv_color_hex(textHex), LV_PART_MAIN);
        lv_obj_set_style_text_font(
            l, theme_.ScaleFont(isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12),
            LV_PART_MAIN);
        lv_obj_center(l);
        return cell;
    }


}  // namespace wb_active

std::unique_ptr<IScreen> MakeWorkbenchWorkoutActiveScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<wb_active::WorkbenchWorkoutActiveScreen>(
        uiCtx, service, std::move(callbacks), /*templateMode=*/false, nullptr);
}

std::unique_ptr<IScreen> MakeWorkbenchWorkoutCreateRoutineScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks, const core::Routine* initialDraft) {
    return std::make_unique<wb_active::WorkbenchWorkoutActiveScreen>(
        uiCtx, service, std::move(callbacks), /*templateMode=*/true, initialDraft);
}

}  // namespace player::presentation
