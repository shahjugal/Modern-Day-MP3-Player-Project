#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/workout/WorkbenchBodyPartPicker.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

class WorkbenchWorkoutExercisesScreen final : public IScreen {
public:
    WorkbenchWorkoutExercisesScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                    bool pickForActiveSession, WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme),
          service_(service),
          pickMode_(pickForActiveSession),
          callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutExercisesScreen() override { DestroyView(); }

    std::string Title() const override {
        if (!detailId_.empty()) {
            return "Exercise PRs";
        }
        if (picker_.showingList) {
            return picker_.selectedAll ? "All Exercises"
                                       : core::BodyPartLabel(picker_.selectedPart);
        }
        return pickMode_ ? "Add Exercise" : "Exercise Library";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        pendingDonePick_ = false;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        Populate();
    }

    void DestroyView() override {
        focusables_.clear();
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
        if (focusables_.empty()) {
            savedFocus_ = 0U;
            return;
        }
        savedFocus_ = std::min(index, focusables_.size() - 1U);
        if (group_ != nullptr) {
            lv_group_focus_obj(focusables_[savedFocus_]);
        }
    }

    // Unwind cleanly: PR Detail -> Exercise List -> Paginated 2x3 Grid -> Pop screen.
    bool HandleBack() override {
        if (!detailId_.empty()) {
            detailId_.clear();
            restoreFocus_ = 0U;
            pendingRebuild_ = true;
            return true;
        }
        if (picker_.showingList) {
            picker_.showingList = false;
            restoreFocus_ = picker_.savedGridFocus;
            pendingRebuild_ = true;
            return true;
        }
        return false;
    }

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
        if (root_ == nullptr) {
            return;
        }
        if (pendingDonePick_) {
            pendingDonePick_ = false;
            if (callbacks_.onBack) {
                callbacks_.onBack();
            }
            return;
        }
        if (pendingRebuild_) {
            pendingRebuild_ = false;
            Populate();
            SetFocusIndex(restoreFocus_);
            restoreFocus_ = 0U;
        }
    }

private:
    void Populate() {
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        if (!detailId_.empty()) {
            MakeScrollBody(root_, theme_, isQvga ? 6 : (isWide ? 14 : 10), isQvga ? 5 : 7);
            PopulateDetail(isQvga, isWide);
            ReplaceGroup(group_, focusables_);
            return;
        }

        PopulateBodyPartPicker(
            root_, theme_, profile_, service_, picker_, pickMode_ ? "+ Add" : "",
            [this]() {
                restoreFocus_ = picker_.showingList ? 0U : picker_.savedGridFocus;
                pendingRebuild_ = true;
            },
            [this](const std::string& exId) {
                if (pickMode_) {
                    service_.AddExerciseToSession(exId);
                    pendingDonePick_ = true;
                } else {
                    detailId_ = exId;
                    restoreFocus_ = 0U;
                    pendingRebuild_ = true;
                }
            },
            []() {}, focusables_);
        ReplaceGroup(group_, focusables_);
    }

    void PopulateDetail(bool isQvga, bool isWide) {
        const core::ExerciseDef* ex = service_.FindExerciseById(detailId_);
        if (ex == nullptr) {
            detailId_.clear();
            MakeBannerCard(root_, theme_, "Exercise not found.", theme_.DangerTextHex());
            return;
        }
        const bool metric = service_.Prefs().useMetricUnits;
        MakeLabel(root_, ex->title.c_str(), theme_.LabelPrimary(),
                  theme_.ScaleFont(&lv_font_montserrat_16), true);

        std::string meta = FormatMuscleName(ex->primaryMuscle);
        const char* badge = core::ExerciseTypeBadge(ex->type);
        if (badge[0] != '\0') {
            meta += "  |  " + std::string(badge);
        }
        MakeLabel(root_, meta.c_str(), theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));

        const core::ExercisePr* pr = service_.FindPr(ex->id);
        lv_obj_t* card = lv_obj_create(root_);
        lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
        lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(card, isQvga ? 8 : 12, LV_PART_MAIN);
        lv_obj_set_style_pad_row(card, 4, LV_PART_MAIN);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(card, false);
        MakeLabel(card, "PERSONAL RECORDS", theme_.LabelMuted(), &lv_font_montserrat_10);

        if (pr == nullptr) {
            MakeLabel(card, "No logged sets yet.", theme_.LabelPrimary(),
                      theme_.ScaleFont(&lv_font_montserrat_12));
        } else if (ex->type == core::ExerciseType::AssistedBodyweight) {
            const std::string assist =
                (pr->lowestAssistG >= 0)
                    ? core::FormatWeight(pr->lowestAssistG, metric, ex->type)
                    : "None";
            MakeLabel(card, ("Lowest Assist: " + assist).c_str(), theme_.LabelAccent(),
                      theme_.ScaleFont(&lv_font_montserrat_12));
            MakeLabel(card, ("Best Reps: " + std::to_string(pr->bestReps)).c_str(),
                      theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_12));
        } else {
            MakeLabel(card,
                      ("Best Weight: " + core::FormatWeight(pr->bestWeightG, metric, ex->type))
                          .c_str(),
                      theme_.LabelAccent(), theme_.ScaleFont(&lv_font_montserrat_12));
            MakeLabel(card,
                      ("Est. 1RM: " + core::FormatWeight(pr->best1RmG, metric, ex->type)).c_str(),
                      theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_12));
            MakeLabel(card,
                      ("Best Set Vol: " +
                       core::FormatWeight(
                           static_cast<int32_t>(
                               std::min<uint64_t>(pr->bestSetVolumeG, 2000000000ULL)),
                           metric, core::ExerciseType::WeightReps))
                          .c_str(),
                      theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_12));
            MakeLabel(card, ("Best Reps: " + std::to_string(pr->bestReps)).c_str(),
                      theme_.LabelMuted(), theme_.ScaleFont(&lv_font_montserrat_10));
        }

        if (pr != nullptr && !pr->lastSessionSets.empty()) {
            lv_obj_t* lastCard = lv_obj_create(root_);
            lv_obj_add_style(lastCard, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(lastCard, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(lastCard, isQvga ? 8 : 12, LV_PART_MAIN);
            lv_obj_set_style_pad_row(lastCard, 3, LV_PART_MAIN);
            lv_obj_set_flex_flow(lastCard, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(lastCard, false);
            MakeLabel(lastCard, "LAST SESSION", theme_.LabelMuted(), &lv_font_montserrat_10);
            for (std::size_t i = 0; i < pr->lastSessionSets.size(); ++i) {
                const auto& s = pr->lastSessionSets[i];
                const std::string line =
                    std::to_string(i + 1U) + ". " +
                    core::FormatWeight(s.weightG, metric, ex->type) + " x " +
                    std::to_string(s.reps) + " (" + core::SetTypeShortBadge(s.type) + ")";
                MakeLabel(lastCard, line.c_str(), theme_.LabelPrimary(),
                          theme_.ScaleFont(&lv_font_montserrat_10));
            }
        }

        MakePillBtn(root_, theme_, "Back", false, false, [this]() {
            detailId_.clear();
            restoreFocus_ = 0U;
            pendingRebuild_ = true;
        }, focusables_, isQvga);
        (void)isWide;
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    bool pickMode_ = false;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    BodyPartPickerState picker_{};
    std::string detailId_;
    std::size_t savedFocus_ = 0U;
    std::size_t restoreFocus_ = 0U;
    bool pendingRebuild_ = false;
    bool pendingDonePick_ = false;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutExercisesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    bool pickForActiveSession, WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutExercisesScreen>(
        uiCtx, service, pickForActiveSession, std::move(callbacks));
}

}  // namespace player::presentation
