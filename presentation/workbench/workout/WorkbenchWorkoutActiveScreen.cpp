#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/workout/WorkbenchBodyPartPicker.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

static constexpr std::array<const char*, 8> kRoutineTagPresets = {
    "Routine", "Push", "Pull", "Legs", "Upper", "Lower", "Full Body", "Core",
};

const char* SetTypeShort(core::SetType t) {
    switch (t) {
        case core::SetType::Warmup: return "W";
        case core::SetType::Dropset: return "D";
        case core::SetType::Failure: return "F";
        case core::SetType::Normal: return "N";
    }
    return "N";
}

const char* SetTypeWideLabel(core::SetType t) {
    switch (t) {
        case core::SetType::Warmup: return "Warm";
        case core::SetType::Dropset: return "Drop";
        case core::SetType::Failure: return "Fail";
        case core::SetType::Normal: return "Norm";
    }
    return "Norm";
}

struct EditStepBinding {
    std::function<void(int dir)> onStep;
    std::function<void()> onExit;
    int dir = 0;
};

void EditEventCb(lv_event_t* e) {
    auto* b = static_cast<EditStepBinding*>(lv_event_get_user_data(e));
    if (b == nullptr) return;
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

std::string FormatWeightCompact(int32_t weightG, bool metric, core::ExerciseType type,
                                bool isWide) {
    if (weightG <= 0 && type != core::ExerciseType::WeightReps) {
        return "BW";
    }
    if (weightG <= 0) {
        return isWide ? (metric ? "0 kg" : "0 lb") : "0";
    }
    const double disp = core::GramsToDisplay(weightG, metric);
    std::string num = core::FormatDecimalClean(disp, 1);
    if (isWide) {
        return num + (metric ? " kg" : " lb");
    }
    return num + (metric ? "k" : "l");
}

class WorkbenchWorkoutActiveScreen final : public IScreen {
public:
    WorkbenchWorkoutActiveScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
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

    ~WorkbenchWorkoutActiveScreen() override { DestroyView(); }

    std::string Title() const override {
        if (subMode_ == SubMode::Summary) return "Workout Summary";
        if (subMode_ == SubMode::PauseMenu) return "Workout Paused";
        if (subMode_ == SubMode::EmptyFinish) return "Empty Workout";
        if (showPicker_) return picker_.showingList ? "Select Exercise" : "Select Body Part";
        if (templateMode_) return editingExisting_ ? "Edit Routine" : "Create Routine";
        return "Active Workout";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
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

    void DestroyView() override {
        picker_.suppressPageFlip = true;
        ClearWidgetPtrs();
        root_ = nullptr;
        if (group_ != nullptr && lv_is_initialized()) {
            lv_group_delete(group_);
        }
        group_ = nullptr;
    }

    lv_group_t* Group() const override { return group_; }

    std::size_t FocusIndex() const override {
        if (group_ == nullptr) return savedFocus_;
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < focusables_.size(); ++i) {
            if (focusables_[i] == cur) return i;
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

    bool HandleBack() override {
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
    bool HandleSelectLong() override {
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

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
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

private:
    enum class EditTarget : uint8_t { None, Weight, Reps };
    enum class SubMode : uint8_t { Log, PauseMenu, EmptyFinish, Summary };
    enum class FocusToken : uint8_t {
        KeepFirst,
        Row,
        Cell,
        Trash,
        PlusBtn,
        PauseBtn,
        FinishBtn,
        Picker,
    };

    void RequestRebuild(FocusToken tok, int row = 0, int col = 0) {
        focusToken_ = tok;
        focusRow_ = row;
        focusCol_ = col;
        pendingRebuild_ = true;
    }

    void ClearWidgetPtrs() {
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

    std::size_t CurrentSetCount() const {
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

    int FocusedSetRowIndex() const {
        if (group_ == nullptr) return -1;
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < rowObjects_.size(); ++i) {
            if (rowObjects_[i] == cur) return static_cast<int>(i);
        }
        return -1;
    }

    std::size_t CountCompletedSets() const {
        if (templateMode_ || !service_.HasActiveSession()) return 0U;
        std::size_t n = 0U;
        for (const auto& ex : service_.Active().session.exercises) {
            for (const auto& s : ex.sets) {
                if (s.completed) ++n;
            }
        }
        return n;
    }

    void OnEditStep(int dir) {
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

    void AttachEditSteppers(lv_obj_t* anchor, const std::string& displayText) {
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

    void UpdateDynamicLabels() {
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

    void PickExerciseFromPopup(const std::string& exId) {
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

    void PopulatePauseMenu(bool isQvga) {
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

    void PopulateEmptyFinish(bool isQvga) {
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

    void PopulateSummary(bool isQvga) {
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

    lv_obj_t* MakeCellButton(lv_obj_t* parent, const char* text, int32_t widthPx, bool grow,
                             bool locked, bool isQvga, uint32_t textHex,
                             uint32_t bgHex, bool customBg, bool interactive,
                             std::function<void()> onClick, bool* outFocus = nullptr) {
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

    void Populate() {
        motion::CancelTranslate(root_);
        ClearWidgetPtrs();
        lv_obj_clean(root_);

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        if (subMode_ == SubMode::Summary) {
            PopulateSummary(isQvga);
            return;
        }
        if (!templateMode_ && !service_.HasActiveSession()) {
            return;
        }
        if (subMode_ == SubMode::PauseMenu) {
            PopulatePauseMenu(isQvga);
            return;
        }
        if (subMode_ == SubMode::EmptyFinish) {
            PopulateEmptyFinish(isQvga);
            return;
        }
        if (showPicker_) {
            // PopulateBodyPartPicker manages group_ directly (including page-edge sentinels).
            PopulateBodyPartPicker(
                root_, theme_, profile_, service_, picker_, "Insert", MediaIcon::Plus, group_,
                [this]() { RequestRebuild(FocusToken::Picker, 0, 0); },
                [this](const std::string& exId) { PickExerciseFromPopup(exId); },
                [this]() {
                    showPicker_ = false;
                    RequestRebuild(FocusToken::PlusBtn, 0, 0);
                },
                focusables_);
            return;
        }

        // Snapshot watched state for SyncFromState().
        lastRestActive_ = !templateMode_ && service_.IsRestActive();
        lastPaused_ = !templateMode_ && service_.Active().paused;
        lastRestStep_ = service_.Prefs().restAdjustStepSec;
        lastExCount_ = templateMode_ ? draft_.exercises.size()
                                     : service_.Active().session.exercises.size();
        lastExIdx_ = templateMode_ ? draftExIdx_ : service_.Active().activeExerciseIdx;
        lastSetCount_ = CurrentSetCount();

        if (templateMode_ && lastExCount_ > 0U && draftExIdx_ >= lastExCount_) {
            draftExIdx_ = lastExCount_ - 1U;
            lastExIdx_ = draftExIdx_;
        }

        // Main 72% / 28% Split
        lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root_, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_scrollable(root_, false);

        const bool isNarrow = (profile_.width <= 340U);
        lv_obj_t* leftPane = MakeCol(root_, isQvga ? 3 : 6);
        lv_obj_set_size(leftPane, LV_PCT(72), LV_PCT(100));
        lv_obj_set_style_pad_all(leftPane, isNarrow ? 4 : (isWide ? 10 : 6), LV_PART_MAIN);
        lv_obj_set_style_border_width(leftPane, 1, LV_PART_MAIN);
        lv_obj_set_style_border_side(leftPane, LV_BORDER_SIDE_RIGHT, LV_PART_MAIN);
        lv_obj_set_style_border_color(leftPane, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(leftPane, theme_.BorderOpa(), LV_PART_MAIN);

        lv_obj_t* rightPane = MakeCol(root_, isQvga ? 3 : 8);
        lv_obj_set_size(rightPane, LV_PCT(28), LV_PCT(100));
        lv_obj_set_style_pad_hor(rightPane, isNarrow ? 3 : (isWide ? 10 : 5), LV_PART_MAIN);
        lv_obj_set_style_pad_ver(rightPane, isQvga ? 8 : (isWide ? 14 : 8), LV_PART_MAIN);
        lv_obj_set_flex_align(rightPane, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        // ---- Left Top (~20%): <  Exercise Name  +  > ----
        lv_obj_t* exHdr = MakeRow(leftPane, isNarrow ? 2 : 5, LV_FLEX_ALIGN_SPACE_BETWEEN);
        lv_obj_set_height(exHdr, isQvga ? 26 : (isWide ? 36 : 30));

        const bool hasPrev = (lastExCount_ > 0U && lastExIdx_ > 0U);
        const bool hasNext = (lastExCount_ > 0U && lastExIdx_ + 1U < lastExCount_);
        auto makeNavBtn = [&](MediaIcon icon, bool visible, bool isPlus,
                              std::function<void()> onClick, bool recordPlus = false) {
            lv_obj_t* b = lv_button_create(exHdr);
            lv_obj_set_size(b, isNarrow ? 21 : (isWide ? 30 : 24),
                            isQvga ? 22 : (isWide ? 30 : 26));
            lv_obj_set_style_radius(b, isPlus ? LV_RADIUS_CIRCLE : 5, LV_PART_MAIN);
            lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
            if (!visible) {
                lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
                lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
                lv_obj_set_clickable(b, false);
                return b;
            }
            if (isPlus) {
                lv_obj_add_style(b, theme_.PrimaryBtn(), LV_PART_MAIN);
                theme_.ApplyPrimaryFocusable(b);
            } else {
                lv_obj_add_style(b, theme_.ContentCard(), LV_PART_MAIN);
                theme_.ApplyFocusable(b);
            }
            lv_obj_t* ic = CreateMediaIcon(
                b, icon, isPlus ? theme_.OnAccentTextHex() : theme_.TextHex(),
                isQvga ? 11 : (isWide ? 15 : 13));
            lv_obj_center(ic);
            BindClick(b, std::move(onClick));
            if (recordPlus && focusToken_ == FocusToken::PlusBtn) {
                rowFocusObj_ = b;
            }
            focusables_.push_back(b);
            return b;
        };

        makeNavBtn(MediaIcon::ChevronLeft, hasPrev, false, [this]() {
            trashRowIdx_ = -1;
            cellMode_ = false;
            exAnimDir_ = -1;
            if (templateMode_) {
                if (draftExIdx_ > 0U) --draftExIdx_;
            } else {
                service_.SelectSlot(service_.Active().activeExerciseIdx - 1U, 0U);
            }
            RequestRebuild(FocusToken::Row, 0, 0);
        });

        const std::string exTitle =
            (lastExCount_ == 0U)
                ? "Tap + to Add Exercise"
                : (templateMode_ ? draft_.exercises[draftExIdx_].titleSnapshot
                                 : service_.Active().session.exercises[lastExIdx_].titleSnapshot);
        lv_obj_t* titleLbl = MakeLabel(exHdr, exTitle.c_str(), theme_.LabelPrimary(),
                                       theme_.ScaleFont(isWide ? &lv_font_montserrat_16
                                                               : &lv_font_montserrat_12));
        lv_obj_set_flex_grow(titleLbl, 1);
        lv_obj_set_style_text_align(titleLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

        makeNavBtn(MediaIcon::Plus, true, true, [this]() {
            showPicker_ = true;
            picker_.showingList = false;
            picker_.sheetOpenAnim = true;
            RequestRebuild(FocusToken::Picker, 0, 0);
        }, true);

        makeNavBtn(MediaIcon::ChevronRight, hasNext, false, [this]() {
            trashRowIdx_ = -1;
            cellMode_ = false;
            exAnimDir_ = 1;
            if (templateMode_) {
                if (draftExIdx_ + 1U < draft_.exercises.size()) ++draftExIdx_;
            } else {
                service_.SelectSlot(service_.Active().activeExerciseIdx + 1U, 0U);
            }
            RequestRebuild(FocusToken::Row, 0, 0);
        });

        // ---- Left Bottom (~80%): Scrollable Set Table ----
        lv_obj_t* tblHdr = MakeRow(leftPane, 2, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_hor(tblHdr, 4, LV_PART_MAIN);
        auto addHdr = [&](const char* txt, int32_t w, bool grow) {
            lv_obj_t* h = lv_label_create(tblHdr);
            lv_label_set_text(h, txt);
            if (grow) {
                lv_obj_set_flex_grow(h, 1);
            } else {
                lv_obj_set_width(h, w);
            }
            lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_add_style(h, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(h, &lv_font_montserrat_10, LV_PART_MAIN);
        };
        const int32_t colNumW = isNarrow ? 16 : 24;
        const int32_t colTypeW = isNarrow ? 28 : (isWide ? 56 : 36);
        const int32_t colRepsW = isNarrow ? 32 : (isWide ? 58 : 42);
        const int32_t colChkW = isNarrow ? 24 : 34;
        addHdr("#", colNumW, false);
        if (isWide && !templateMode_) addHdr("PREV", 64, false);
        addHdr("TYP", colTypeW, false);
        addHdr(templateMode_ ? "TGT WT" : "WT", 0, true);
        addHdr("REP", colRepsW, false);
        if (!templateMode_) addHdr(LV_SYMBOL_OK, colChkW, false);
        if (isWide && templateMode_) addHdr("REST", 56, false);

        lv_obj_t* list = MakeCol(leftPane, isQvga ? 3 : 5);
        lv_obj_set_width(list, LV_PCT(100));
        lv_obj_set_flex_grow(list, 1);
        lv_obj_set_height(list, 0);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        EnableAutoFadeScrollbar(list, theme_.IsLightMode());

        const bool metric = service_.Prefs().useMetricUnits;
        lv_obj_t* editTargetObj = nullptr;
        std::string editInitVal;

        if (lastExCount_ > 0U) {
            const std::string prevHint =
                (!templateMode_ && isWide)
                    ? service_.LastSessionHint(
                          service_.Active().session.exercises[lastExIdx_].exerciseId)
                    : "";
            const std::string shortPrev =
                (prevHint.rfind("Last: ", 0) == 0) ? prevHint.substr(6) : prevHint;

            for (std::size_t si = 0; si < lastSetCount_; ++si) {
                const bool isDone =
                    !templateMode_ &&
                    service_.Active().session.exercises[lastExIdx_].sets[si].completed;
                const core::SetType stType =
                    templateMode_
                        ? draft_.exercises[draftExIdx_].sets[si].type
                        : service_.Active().session.exercises[lastExIdx_].sets[si].type;
                const int32_t weightG =
                    templateMode_
                        ? draft_.exercises[draftExIdx_].sets[si].targetWeightG
                        : service_.Active().session.exercises[lastExIdx_].sets[si].weightG;
                const uint16_t reps =
                    templateMode_
                        ? draft_.exercises[draftExIdx_].sets[si].targetReps
                        : service_.Active().session.exercises[lastExIdx_].sets[si].reps;
                const core::ExerciseType exType =
                    templateMode_
                        ? core::ExerciseType::WeightReps
                        : service_.Active().session.exercises[lastExIdx_].type;

                const bool thisCellMode = (cellMode_ && cellRow_ == static_cast<int>(si));
                const bool thisTrash = (trashRowIdx_ == static_cast<int>(si));

                lv_obj_t* rowBtn = lv_button_create(list);
                lv_obj_set_size(rowBtn, LV_PCT(100), isQvga ? 28 : 34);
                lv_obj_set_style_radius(rowBtn, isQvga ? 7 : 10, LV_PART_MAIN);
                lv_obj_set_style_pad_hor(rowBtn, 4, LV_PART_MAIN);
                lv_obj_set_style_pad_ver(rowBtn, 2, LV_PART_MAIN);
                lv_obj_set_style_pad_column(rowBtn, 2, LV_PART_MAIN);
                lv_obj_set_style_shadow_width(rowBtn, 0, LV_PART_MAIN);
                lv_obj_set_flex_flow(rowBtn, LV_FLEX_FLOW_ROW);
                lv_obj_set_flex_align(rowBtn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                                      LV_FLEX_ALIGN_CENTER);
                lv_obj_set_scroll_on_focus(rowBtn, true);

                if (isDone) {
                    lv_obj_set_style_bg_color(rowBtn, lv_color_hex(WorkbenchColors::kSuccess),
                                              LV_PART_MAIN);
                    lv_obj_set_style_bg_opa(rowBtn, theme_.IsLightMode() ? 28U : 46U, LV_PART_MAIN);
                    lv_obj_set_style_border_color(
                        rowBtn,
                        lv_color_hex(theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                          : WorkbenchColors::kSuccess),
                        LV_PART_MAIN);
                    lv_obj_set_style_border_width(rowBtn, 1, LV_PART_MAIN);
                    lv_obj_set_style_border_opa(rowBtn, LV_OPA_COVER, LV_PART_MAIN);
                } else {
                    lv_obj_add_style(rowBtn, theme_.ContentCard(), LV_PART_MAIN);
                }

                if (!thisCellMode && !thisTrash) {
                    theme_.ApplyInsetFocusRing(
                        rowBtn,
                        theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex());
                    lv_obj_set_clickable(rowBtn, true);
                    const int rowIdxInt = static_cast<int>(si);
                    BindClick(rowBtn, [this, rowIdxInt, isDone]() {
                        trashRowIdx_ = -1;
                        cellMode_ = true;
                        cellRow_ = rowIdxInt;
                        // Completed rows jump straight to ✓ (zero keyboard trap!).
                        cellCol_ = isDone ? 3 : 0;
                        RequestRebuild(FocusToken::Cell, rowIdxInt, cellCol_);
                    });
                    if (focusToken_ == FocusToken::Row && focusRow_ == rowIdxInt) {
                        rowFocusObj_ = rowBtn;
                    }
                    focusables_.push_back(rowBtn);
                    rowObjects_.push_back(rowBtn);
                } else {
                    lv_obj_set_clickable(rowBtn, false);
                    lv_obj_set_style_border_color(
                        rowBtn, lv_color_hex(theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU),
                        LV_PART_MAIN);
                    lv_obj_set_style_border_width(rowBtn, 1, LV_PART_MAIN);
                    lv_obj_set_style_border_opa(rowBtn, LV_OPA_COVER, LV_PART_MAIN);
                    rowObjects_.push_back(nullptr);
                }

                // Set #
                lv_obj_t* nLbl = lv_label_create(rowBtn);
                lv_label_set_text(nLbl, std::to_string(si + 1U).c_str());
                lv_obj_set_width(nLbl, colNumW);
                lv_obj_set_style_text_align(nLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
                lv_obj_add_style(nLbl, theme_.LabelMuted(), LV_PART_MAIN);
                lv_obj_set_style_text_font(nLbl, &lv_font_montserrat_10, LV_PART_MAIN);

                if (isWide && !templateMode_) {
                    lv_obj_t* pLbl = lv_label_create(rowBtn);
                    lv_label_set_text(pLbl, shortPrev.c_str());
                    lv_obj_set_width(pLbl, 64);
                    lv_label_set_long_mode(pLbl, LV_LABEL_LONG_DOT);
                    lv_obj_set_style_text_align(pLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
                    lv_obj_add_style(pLbl, theme_.LabelMuted(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(pLbl, &lv_font_montserrat_10, LV_PART_MAIN);
                }

                const uint32_t dimTxt = isDone ? theme_.MutedHex() : theme_.TextHex();
                const uint32_t typeBg =
                    theme_.IsLightMode()
                        ? ((stType == core::SetType::Warmup)
                               ? 0xFEF3C7U
                               : (stType == core::SetType::Dropset
                                      ? 0xEDE9FEU
                                      : (stType == core::SetType::Failure
                                             ? 0xFEE2E2U
                                             : theme_.AccentSoftHex())))
                        : ((stType == core::SetType::Warmup)
                               ? 0x452A0AU
                               : (stType == core::SetType::Dropset
                                      ? 0x2E2249U
                                      : (stType == core::SetType::Failure
                                             ? 0x471B1EU
                                             : theme_.AccentSoftHex())));
                const uint32_t typeTxt =
                    (stType == core::SetType::Warmup)
                        ? theme_.WarningTextHex()
                        : (stType == core::SetType::Dropset
                               ? (theme_.IsLightMode() ? 0x6D28D9U : 0xC4B5FDU)
                               : (stType == core::SetType::Failure
                                      ? (theme_.IsLightMode() ? theme_.DangerTextHex() : 0xFCA5A5U)
                                      : theme_.AccentTextHex()));
                const char* tStr = isWide ? SetTypeWideLabel(stType) : SetTypeShort(stType);
                const std::string wtStr = FormatWeightCompact(weightG, metric, exType, isWide);
                const std::string repStr = std::to_string(reps);

                // Col 0: Type
                lv_obj_t* typeBtn = MakeCellButton(
                    rowBtn, tStr, colTypeW, false, isDone, isQvga,
                    isDone ? theme_.MutedHex() : typeTxt, typeBg, !isDone, thisCellMode,
                    [this, si]() {
                        if (templateMode_) {
                            auto& s = draft_.exercises[draftExIdx_].sets[si];
                            s.type = static_cast<core::SetType>(
                                (static_cast<uint8_t>(s.type) + 1U) % 4U);
                        } else {
                            service_.CycleSetType(lastExIdx_, si);
                        }
                        RequestRebuild(FocusToken::Cell, static_cast<int>(si), 0);
                    });
                if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 0 && !isDone) {
                    rowFocusObj_ = typeBtn;
                }

                // Col 1: Weight
                lv_obj_t* wtBtn = MakeCellButton(
                    rowBtn, wtStr.c_str(), 0, true, isDone, isQvga, dimTxt, 0, false,
                    thisCellMode, [this, si]() {
                        cellRow_ = static_cast<int>(si);
                        cellCol_ = 1;
                        editTarget_ = EditTarget::Weight;
                        RequestRebuild(FocusToken::Cell, static_cast<int>(si), 1);
                    });
                if (thisCellMode && editTarget_ == EditTarget::Weight &&
                    cellRow_ == static_cast<int>(si)) {
                    editTargetObj = wtBtn;
                    editInitVal = wtStr + (fineStep_ ? "*" : "");
                } else if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 1 &&
                           !isDone) {
                    rowFocusObj_ = wtBtn;
                }

                // Col 2: Reps
                lv_obj_t* repBtn = MakeCellButton(
                    rowBtn, repStr.c_str(), colRepsW, false, isDone, isQvga, dimTxt, 0, false,
                    thisCellMode, [this, si]() {
                        cellRow_ = static_cast<int>(si);
                        cellCol_ = 2;
                        editTarget_ = EditTarget::Reps;
                        RequestRebuild(FocusToken::Cell, static_cast<int>(si), 2);
                    });
                if (thisCellMode && editTarget_ == EditTarget::Reps &&
                    cellRow_ == static_cast<int>(si)) {
                    editTargetObj = repBtn;
                    editInitVal = repStr;
                } else if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 2 &&
                           !isDone) {
                    rowFocusObj_ = repBtn;
                }

                // Col 3: Checkbox (Active only) OR REST col (Wide Template only)
                if (!templateMode_) {
                    lv_obj_t* chkBtn = MakeCellButton(
                        rowBtn, isDone ? LV_SYMBOL_OK : "", colChkW, false, false, isQvga,
                        isDone ? 0x052E16U : theme_.MutedHex(),
                        isDone ? WorkbenchColors::kSuccess
                               : (theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
                        true, thisCellMode, [this, si]() {
                            service_.ToggleSetComplete(lastExIdx_, si);
                            flashDoneRow_ = static_cast<int>(si);
                            cellMode_ = false;
                            cellRow_ = -1;
                            trashRowIdx_ = -1;
                            RequestRebuild(FocusToken::Row, static_cast<int>(si), 0);
                        });
                    if (!isDone) {
                        lv_obj_set_style_border_width(chkBtn, 1, LV_PART_MAIN);
                        lv_obj_set_style_border_color(chkBtn, lv_color_hex(theme_.MutedHex()),
                                                      LV_PART_MAIN);
                        lv_obj_set_style_border_opa(chkBtn, LV_OPA_COVER, LV_PART_MAIN);
                    }
                    if (thisCellMode &&
                        ((focusToken_ == FocusToken::Cell && focusCol_ == 3) || isDone)) {
                        rowFocusObj_ = chkBtn;
                    }
                } else if (isWide) {
                    const uint16_t rs = draft_.exercises[draftExIdx_].restSeconds;
                    lv_obj_t* rsLbl = lv_label_create(rowBtn);
                    lv_label_set_text(rsLbl, rs == 0U ? "Def" : (std::to_string(rs) + "s").c_str());
                    lv_obj_set_width(rsLbl, 56);
                    lv_obj_set_style_text_align(rsLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
                    lv_obj_add_style(rsLbl, theme_.LabelMuted(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(rsLbl, &lv_font_montserrat_10, LV_PART_MAIN);
                }

                // Long-press Trash button (instant delete, no extra confirm; Back hides).
                if (thisTrash) {
                    lv_obj_t* tr = lv_button_create(rowBtn);
                    lv_obj_set_size(tr, isQvga ? 20 : 26, isQvga ? 22 : 26);
                    lv_obj_set_style_radius(tr, 5, LV_PART_MAIN);
                    lv_obj_set_style_pad_all(tr, 0, LV_PART_MAIN);
                    lv_obj_set_style_bg_color(
                        tr, lv_color_hex(theme_.DangerBtnBgHex()), LV_PART_MAIN);
                    lv_obj_set_style_bg_opa(tr, LV_OPA_COVER, LV_PART_MAIN);
                    lv_obj_set_style_border_width(tr, 0, LV_PART_MAIN);
                    lv_obj_set_style_shadow_width(tr, 0, LV_PART_MAIN);
                    theme_.ApplyInsetFocusRing(tr, 0x0B0F19U);
                    CreateMediaIcon(tr, MediaIcon::Trash, 0xFFFFFFU, isQvga ? 12 : 14);
                    BindClick(tr, [this, si]() {
                        trashRowIdx_ = -1;
                        cellMode_ = false;
                        if (templateMode_) {
                            auto& sets = draft_.exercises[draftExIdx_].sets;
                            if (si < sets.size()) sets.erase(sets.begin() + static_cast<std::ptrdiff_t>(si));
                        } else {
                            service_.RemoveSet(lastExIdx_, si);
                        }
                        RequestRebuild(FocusToken::Row, std::max<int>(0, static_cast<int>(si) - 1), 0);
                    });
                    if (focusToken_ == FocusToken::Trash) {
                        rowFocusObj_ = tr;
                    }
                    motion::SlideInX(tr, 18, motion::kTrashSlideMs);
                    focusables_.push_back(tr);
                }
                if (static_cast<int>(si) == flashDoneRow_) {
                    motion::SlideInX(rowBtn, 6, motion::kMicroNudgeMs);
                    flashDoneRow_ = -1;
                } else if (static_cast<int>(si) == flashNewSetRow_) {
                    motion::SlideInX(rowBtn, 16, motion::kTrashSlideMs);
                    flashNewSetRow_ = -1;
                }
            }

            // + Add New Set footer row
            if (lastSetCount_ < core::WorkoutLimits::kMaxSetsPerExercise) {
                lv_obj_t* addSet = lv_button_create(list);
                lv_obj_set_size(addSet, LV_PCT(100), isQvga ? 24 : 30);
                lv_obj_set_style_radius(addSet, 6, LV_PART_MAIN);
                lv_obj_set_style_bg_opa(addSet, LV_OPA_TRANSP, LV_PART_MAIN);
                lv_obj_set_style_border_color(
                    addSet,
                    lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex()
                                                      : theme_.BorderHex()),
                    LV_PART_MAIN);
                lv_obj_set_style_border_width(addSet, 1, LV_PART_MAIN);
                lv_obj_set_style_border_opa(addSet, theme_.IsLightMode() ? 190U : 140U,
                                            LV_PART_MAIN);
                lv_obj_set_style_shadow_width(addSet, 0, LV_PART_MAIN);
                lv_obj_set_scroll_on_focus(addSet, true);
                theme_.ApplyFocusable(addSet);
                lv_obj_set_flex_flow(addSet, LV_FLEX_FLOW_ROW);
                lv_obj_set_flex_align(addSet, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                      LV_FLEX_ALIGN_CENTER);
                lv_obj_set_style_pad_column(addSet, 4, LV_PART_MAIN);
                CreateMediaIcon(addSet, MediaIcon::Plus, theme_.AccentTextHex(),
                                isQvga ? 10 : 12);
                lv_obj_t* al = lv_label_create(addSet);
                lv_label_set_text(al, "Add New Set");
                lv_obj_set_style_text_color(al, lv_color_hex(theme_.AccentTextHex()), LV_PART_MAIN);
                lv_obj_set_style_text_font(al, theme_.ScaleFont(&lv_font_montserrat_10),
                                           LV_PART_MAIN);
                BindClick(addSet, [this]() {
                    trashRowIdx_ = -1;
                    cellMode_ = false;
                    if (templateMode_) {
                        auto& sets = draft_.exercises[draftExIdx_].sets;
                        core::RoutineSetTemplate tmpl{};
                        if (!sets.empty()) {
                            tmpl = sets.back();
                        } else {
                            tmpl.targetReps = 8U;
                        }
                        sets.push_back(tmpl);
                        flashNewSetRow_ = static_cast<int>(sets.size() - 1U);
                        RequestRebuild(FocusToken::Row, static_cast<int>(sets.size() - 1U), 0);
                    } else {
                        if (service_.AddSet(lastExIdx_)) {
                            flashNewSetRow_ = static_cast<int>(service_.Active().activeSetIdx);
                            RequestRebuild(FocusToken::Row,
                                           static_cast<int>(service_.Active().activeSetIdx), 0);
                        }
                    }
                });
                focusables_.push_back(addSet);
            }
        } else {
            MakeBannerCard(list, theme_, "Tap + above to pick your first exercise.",
                           theme_.MutedHex());
        }
        if (exAnimDir_ != 0) {
            motion::SlideInX(list, exAnimDir_ * 38, motion::kPageSlideMs);
            motion::SlideInX(titleLbl, exAnimDir_ * 24, motion::kPageSlideMs);
            exAnimDir_ = 0;
        }

        // ---- Right Pane (28%) ----
        if (templateMode_) {
            // Routine Name Tag Cycler
            lv_obj_t* tagBtn = lv_button_create(rightPane);
            lv_obj_set_size(tagBtn, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_radius(tagBtn, 7, LV_PART_MAIN);
            lv_obj_set_style_bg_color(tagBtn, lv_color_hex(theme_.AccentSoftHex()), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(tagBtn, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_color(
                tagBtn,
                lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex()),
                LV_PART_MAIN);
            lv_obj_set_style_border_width(tagBtn, 1, LV_PART_MAIN);
            lv_obj_set_style_pad_all(tagBtn, isQvga ? 4 : 7, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(tagBtn, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(tagBtn, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(tagBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            theme_.ApplyInsetFocusRing(
                tagBtn, theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex());
            lv_obj_t* th = lv_label_create(tagBtn);
            lv_label_set_text(th, "NAME");
            lv_obj_add_style(th, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(th, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_t* tn = lv_label_create(tagBtn);
            lv_label_set_text(tn, draft_.title.c_str());
            lv_obj_set_width(tn, LV_PCT(100));
            lv_label_set_long_mode(tn, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_align(tn, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_set_style_text_color(tn, lv_color_hex(theme_.AccentTextHex()), LV_PART_MAIN);
            lv_obj_set_style_text_font(tn, &lv_font_montserrat_10, LV_PART_MAIN);
            BindClick(tagBtn, [this]() {
                tagIdx_ = (tagIdx_ + 1U) % kRoutineTagPresets.size();
                customTitleLocked_ = false;
                draft_.title = service_.SuggestRoutineName(kRoutineTagPresets[tagIdx_]);
                RequestRebuild(FocusToken::KeepFirst, 0, 0);
            });
            focusables_.push_back(tagBtn);

            // Totals Card
            std::size_t totalSets = 0U;
            for (const auto& ex : draft_.exercises) totalSets += ex.sets.size();
            lv_obj_t* stat = lv_obj_create(rightPane);
            lv_obj_add_style(stat, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(stat, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(stat, isQvga ? 3 : 7, LV_PART_MAIN);
            lv_obj_set_flex_flow(stat, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(stat, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(stat, false);
            MakeLabel(stat, (std::to_string(draft_.exercises.size()) + " ex").c_str(),
                      theme_.LabelPrimary(), &lv_font_montserrat_12);
            MakeLabel(stat, (std::to_string(totalSets) + " sets").c_str(), theme_.LabelMuted(),
                      &lv_font_montserrat_10);

            // Per-exercise rest stepper (0 = Default)
            if (!draft_.exercises.empty()) {
                const uint16_t rs = draft_.exercises[draftExIdx_].restSeconds;
                const std::string rTxt =
                    rs == 0U ? "REST Def" : ("REST " + std::to_string(rs) + "s");
                MakeLabel(rightPane, rTxt.c_str(), theme_.LabelMuted(), &lv_font_montserrat_10);
                lv_obj_t* rRow = MakeRow(rightPane, 3, LV_FLEX_ALIGN_CENTER);
                auto makeStep = [&](const char* txt, int delta) {
                    lv_obj_t* b = lv_button_create(rRow);
                    lv_obj_set_size(b, 0, isQvga ? 20 : 26);
                    lv_obj_set_flex_grow(b, 1);
                    lv_obj_set_style_radius(b, 5, LV_PART_MAIN);
                    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
                    lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
                    lv_obj_add_style(b, theme_.ContentCard(), LV_PART_MAIN);
                    theme_.ApplyFocusable(b);
                    lv_obj_t* l = lv_label_create(b);
                    lv_label_set_text(l, txt);
                    lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(l, &lv_font_montserrat_10, LV_PART_MAIN);
                    lv_obj_center(l);
                    BindClick(b, [this, delta]() {
                        int next = static_cast<int>(draft_.exercises[draftExIdx_].restSeconds) + delta;
                        next = std::clamp(next, 0, static_cast<int>(core::WorkoutLimits::kMaxRestSec));
                        draft_.exercises[draftExIdx_].restSeconds = static_cast<uint16_t>(next);
                        RequestRebuild(FocusToken::KeepFirst, 0, 0);
                    });
                    focusables_.push_back(b);
                };
                makeStep("-15", -15);
                makeStep("+15", +15);
            }

            // Save & Cancel
            lv_obj_t* saveBtn = lv_button_create(rightPane);
            lv_obj_set_size(saveBtn, LV_PCT(100), isQvga ? 26 : 34);
            lv_obj_set_style_radius(saveBtn, 6, LV_PART_MAIN);
            lv_obj_add_style(saveBtn, theme_.PrimaryBtn(), LV_PART_MAIN);
            theme_.ApplyPrimaryFocusable(saveBtn);
            lv_obj_t* sl = lv_label_create(saveBtn);
            lv_label_set_text(sl, "Save");
            lv_obj_set_style_text_color(sl, lv_color_hex(theme_.OnAccentTextHex()), LV_PART_MAIN);
            lv_obj_set_style_text_font(sl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(sl);
            BindClick(saveBtn, [this]() {
                if (editingExisting_) {
                    service_.SaveRoutine(draft_);
                } else {
                    service_.SaveNewRoutineDraft(draft_);
                }
                pendingExit_ = true;
            });
            focusables_.push_back(saveBtn);

            lv_obj_t* cancelBtn = lv_button_create(rightPane);
            lv_obj_set_size(cancelBtn, LV_PCT(100), isQvga ? 22 : 28);
            lv_obj_set_style_radius(cancelBtn, 6, LV_PART_MAIN);
            lv_obj_add_style(cancelBtn, theme_.ContentCard(), LV_PART_MAIN);
            theme_.ApplyFocusable(cancelBtn);
            lv_obj_t* cl = lv_label_create(cancelBtn);
            lv_label_set_text(cl, "Cancel");
            lv_obj_add_style(cl, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_set_style_text_font(cl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(cl);
            BindClick(cancelBtn, [this]() { pendingExit_ = true; });
            focusables_.push_back(cancelBtn);
        } else {
            // Active Mode Right Pane: circular grey-accent rest ring, -step | Skip | +step, Pause, Finish, HH:MM:SS
            const int32_t ringSz = isQvga ? 70 : (isWide ? 132 : (isNarrow ? 74 : 96));
            const int32_t arcW = isQvga ? 5 : (isWide ? 8 : (isNarrow ? 5 : 6));
            lastArcWidth_ = arcW;
            lv_obj_t* ringWrap = lv_obj_create(rightPane);
            lv_obj_set_size(ringWrap, ringSz, ringSz);
            lv_obj_set_style_bg_opa(ringWrap, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(ringWrap, false);
            lv_obj_set_clickable(ringWrap, false);

            restArc_ = lv_arc_create(ringWrap);
            lv_obj_set_size(restArc_, ringSz, ringSz);
            lv_obj_center(restArc_);
            lv_arc_set_rotation(restArc_, 270);
            lv_arc_set_bg_angles(restArc_, 0, 360);
            lv_arc_set_range(restArc_, 0, 1000);
            lv_obj_remove_style(restArc_, nullptr, LV_PART_KNOB);
            lv_obj_set_clickable(restArc_, false);
            lv_obj_set_style_arc_width(restArc_, arcW, LV_PART_MAIN);
            lv_obj_set_style_arc_width(restArc_, arcW, LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(restArc_, lv_color_hex(theme_.TrackHex()), LV_PART_MAIN);
            lv_obj_set_style_arc_color(
                restArc_,
                lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex()),
                LV_PART_INDICATOR);
            lv_obj_set_style_arc_rounded(restArc_, true, LV_PART_INDICATOR);
            {
                const uint32_t dur = std::max<uint32_t>(1U, service_.RestDurationMs());
                const uint32_t rem =
                    lastRestActive_ ? std::min(service_.RestRemainingMs(), dur) : 0U;
                lv_arc_set_value(
                    restArc_, static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur));
            }

            lv_obj_t* restBox = MakeCol(ringWrap, 0, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_size(restBox, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_center(restBox);
            MakeLabel(restBox, "REST", theme_.LabelMuted(), &lv_font_montserrat_10);
            restTimeLbl_ = lv_label_create(restBox);
            lv_label_set_text(restTimeLbl_,
                              lastRestActive_ ? service_.RestCountdownText().c_str() : "0:00");
            lv_obj_set_style_text_color(
                restTimeLbl_,
                lv_color_hex(lastRestActive_ ? theme_.AccentTextHex() : theme_.MutedHex()),
                LV_PART_MAIN);
            lv_obj_set_style_text_font(
                restTimeLbl_,
                isWide ? &lv_font_montserrat_24
                       : (isNarrow ? &lv_font_montserrat_14 : &lv_font_montserrat_18),
                LV_PART_MAIN);
            if (isWide) {
                stepHintLbl_ = MakeLabel(restBox, fineStep_ ? "FINE" : "STD",
                                         theme_.LabelMuted(), &lv_font_montserrat_10);
            }

            lv_obj_t* rCtrl = MakeRow(rightPane, 2, LV_FLEX_ALIGN_CENTER);
            const std::string minusTxt = "-" + std::to_string(lastRestStep_);
            const std::string plusTxt = "+" + std::to_string(lastRestStep_);
            auto makeRestBtn = [&](const char* txt, bool isSkip, std::function<void()> fn) {
                lv_obj_t* b = lv_button_create(rCtrl);
                lv_obj_set_size(b, 0, isQvga ? 24 : 30);
                lv_obj_set_flex_grow(b, 1);
                lv_obj_set_style_radius(b, 5, LV_PART_MAIN);
                lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
                lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
                lv_obj_add_style(b, theme_.ContentCard(), LV_PART_MAIN);
                theme_.ApplyFocusable(b);
                if (isSkip) {
                    lv_obj_t* ic = CreateMediaIcon(b, MediaIcon::Next, theme_.TextHex(),
                                                   isQvga ? 11 : 13);
                    lv_obj_center(ic);
                } else {
                    lv_obj_t* l = lv_label_create(b);
                    lv_label_set_text(l, txt);
                    lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(l, &lv_font_montserrat_10, LV_PART_MAIN);
                    lv_obj_center(l);
                }
                BindClick(b, std::move(fn));
                focusables_.push_back(b);
            };
            makeRestBtn(minusTxt.c_str(), false, [this]() {
                service_.AddRestSeconds(-static_cast<int>(service_.Prefs().restAdjustStepSec));
                UpdateDynamicLabels();
            });
            makeRestBtn("", true, [this]() {
                service_.SkipRest();
                UpdateDynamicLabels();
            });
            makeRestBtn(plusTxt.c_str(), false, [this]() {
                service_.AddRestSeconds(static_cast<int>(service_.Prefs().restAdjustStepSec));
                UpdateDynamicLabels();
            });

            lv_obj_t* pauseBtn = lv_button_create(rightPane);
            lv_obj_set_size(pauseBtn, LV_PCT(100), isQvga ? 24 : 32);
            lv_obj_set_style_radius(pauseBtn, isQvga ? 7 : 10, LV_PART_MAIN);
            lv_obj_add_style(pauseBtn, theme_.ContentCard(), LV_PART_MAIN);
            theme_.ApplyFocusable(pauseBtn);
            lv_obj_t* pl = lv_label_create(pauseBtn);
            lv_label_set_text(pl, lastPaused_ ? "Resume" : "Pause");
            lv_obj_add_style(pl, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_set_style_text_font(pl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(pl);
            BindClick(pauseBtn, [this]() {
                confirmDiscard_ = false;
                subMode_ = SubMode::PauseMenu;
                RequestRebuild(FocusToken::KeepFirst, 0, 0);
            });
            if (focusToken_ == FocusToken::PauseBtn) {
                rowFocusObj_ = pauseBtn;
            }
            focusables_.push_back(pauseBtn);

            lv_obj_t* finBtn = lv_button_create(rightPane);
            lv_obj_set_size(finBtn, LV_PCT(100), isQvga ? 24 : 34);
            lv_obj_set_style_radius(finBtn, isQvga ? 7 : 10, LV_PART_MAIN);
            lv_obj_set_style_bg_color(finBtn, lv_color_hex(WorkbenchColors::kSuccess),
                                      LV_PART_MAIN);
            lv_obj_set_style_bg_opa(finBtn, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(finBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(finBtn, 0, LV_PART_MAIN);
            theme_.ApplyInsetFocusRing(finBtn, 0x052E16U);
            lv_obj_t* fl = lv_label_create(finBtn);
            lv_label_set_text(fl, "Finish");
            lv_obj_set_style_text_color(fl, lv_color_hex(0x052E16U), LV_PART_MAIN);
            lv_obj_set_style_text_font(fl, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
            lv_obj_center(fl);
            BindClick(finBtn, [this]() {
                trashRowIdx_ = -1;
                if (CountCompletedSets() == 0U) {
                    subMode_ = SubMode::EmptyFinish;
                    RequestRebuild(FocusToken::KeepFirst, 0, 0);
                    return;
                }
                if (service_.FinishSession(summary_, summaryPrs_)) {
                    subMode_ = SubMode::Summary;
                    RequestRebuild(FocusToken::KeepFirst, 0, 0);
                }
            });
            if (focusToken_ == FocusToken::FinishBtn) {
                rowFocusObj_ = finBtn;
            }
            focusables_.push_back(finBtn);

            elapsedLbl_ = lv_label_create(rightPane);
            lv_label_set_text(elapsedLbl_, service_.ElapsedClockHhMmSs().c_str());
            lv_obj_add_style(elapsedLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_set_style_text_font(
                elapsedLbl_, isWide ? &lv_font_montserrat_16 : &lv_font_montserrat_10,
                LV_PART_MAIN);
        }

        if (editTarget_ != EditTarget::None && editTargetObj != nullptr) {
            AttachEditSteppers(editTargetObj, editInitVal);
            return;
        }

        if (cellMode_ && !cellFocusables_.empty()) {
            // Option A Drill-In: lock rotary wheel strictly inside the drilled-in row's cells.
            lv_group_set_wrap(group_, true);
            ReplaceGroup(group_, cellFocusables_);
        } else {
            lv_group_set_wrap(group_, true);
            ReplaceGroup(group_, focusables_);
        }
        if (rowFocusObj_ != nullptr && group_ != nullptr) {
            lv_group_focus_obj(rowFocusObj_);
        } else {
            SetFocusIndex(0U);
        }
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    bool templateMode_ = false;
    bool editingExisting_ = false;
    bool customTitleLocked_ = false;
    std::size_t tagIdx_ = 0U;
    core::Routine draft_{};
    std::size_t draftExIdx_ = 0U;

    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::vector<lv_obj_t*> cellFocusables_;
    std::vector<lv_obj_t*> rowObjects_;
    lv_obj_t* rowFocusObj_ = nullptr;
    lv_obj_t* editAnchor_ = nullptr;
    lv_obj_t* elapsedLbl_ = nullptr;
    lv_obj_t* restTimeLbl_ = nullptr;
    lv_obj_t* restArc_ = nullptr;
    lv_obj_t* stepHintLbl_ = nullptr;

    SubMode subMode_ = SubMode::Log;
    EditTarget editTarget_ = EditTarget::None;
    FocusToken focusToken_ = FocusToken::KeepFirst;
    int focusRow_ = 0;
    int focusCol_ = 0;
    bool cellMode_ = false;
    int cellRow_ = -1;
    int cellCol_ = 0;
    int trashRowIdx_ = -1;
    bool fineStep_ = false;
    bool confirmDiscard_ = false;
    bool showPicker_ = false;
    BodyPartPickerState picker_{};
    bool suppressEdit_ = false;
    std::size_t savedFocus_ = 0U;
    bool pendingRebuild_ = false;
    bool pendingExit_ = false;

    bool lastRestActive_ = false;
    bool lastPaused_ = false;
    uint16_t lastRestStep_ = 5U;
    std::size_t lastExCount_ = 0U;
    std::size_t lastExIdx_ = 0U;
    std::size_t lastSetCount_ = 0U;
    int8_t exAnimDir_ = 0;
    int flashDoneRow_ = -1;
    int flashNewSetRow_ = -1;
    int32_t lastArcWidth_ = 5;
    uint32_t lastPulseSec_ = 0U;

    core::WorkoutSession summary_{};
    std::vector<std::string> summaryPrs_;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutActiveScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutActiveScreen>(
        uiCtx, service, std::move(callbacks), /*templateMode=*/false, nullptr);
}

std::unique_ptr<IScreen> MakeWorkbenchWorkoutCreateRoutineScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks, const core::Routine* initialDraft) {
    return std::make_unique<WorkbenchWorkoutActiveScreen>(
        uiCtx, service, std::move(callbacks), /*templateMode=*/true, initialDraft);
}

}  // namespace player::presentation
