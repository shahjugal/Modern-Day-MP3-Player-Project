#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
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
        if (detailId_.empty()) {
            return pickMode_ ? "Add Exercise" : "Exercises";
        }
        return "Exercise PRs";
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

    bool HandleBack() override {
        if (!detailId_.empty()) {
            detailId_.clear();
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
            SetFocusIndex(0U);
        }
    }

private:
    void Populate() {
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        MakeScrollBody(root_, theme_, isQvga ? 8 : 12, isQvga ? 6 : 8);

        if (!detailId_.empty()) {
            PopulateDetail(isQvga);
            ReplaceGroup(group_, focusables_);
            return;
        }

        // Dual-mode toggle: A-Z vs Muscle -> A-Z + muscle filter chip strip
        lv_obj_t* filterRow = MakeRow(root_, 4, LV_FLEX_ALIGN_START);
        lv_obj_set_flex_flow(filterRow, LV_FLEX_FLOW_ROW_WRAP);
        MakePillBtn(filterRow, theme_, byMuscle_ ? "Sort: Muscle" : "Sort: A-Z", true, false,
                    [this]() {
                        byMuscle_ = !byMuscle_;
                        pendingRebuild_ = true;
                    },
                    focusables_, true);
        MakePillBtn(filterRow, theme_, "All", filterMuscle_.empty(), false, [this]() {
            filterMuscle_.clear();
            pendingRebuild_ = true;
        }, focusables_, true);
        for (const std::string& m : service_.PrimaryMuscles()) {
            const std::string mCopy = m;
            MakePillBtn(filterRow, theme_, m.c_str(), filterMuscle_ == m, false,
                        [this, mCopy]() {
                            filterMuscle_ = mCopy;
                            pendingRebuild_ = true;
                        },
                        focusables_, true);
        }

        const auto list = service_.QueryExercises(byMuscle_, filterMuscle_);
        std::string lastMuscle;
        for (const core::ExerciseDef* ex : list) {
            if (ex == nullptr) {
                continue;
            }
            if (byMuscle_ && filterMuscle_.empty() && ex->primaryMuscle != lastMuscle) {
                lastMuscle = ex->primaryMuscle;
                MakeLabel(root_, lastMuscle.c_str(), theme_.LabelAccent(),
                          theme_.ScaleFont(&lv_font_montserrat_10));
            }
            const char* badge = ExerciseTypeBadge(ex->type);
            const std::string right =
                (badge[0] != '\0') ? badge : (byMuscle_ ? "" : ex->primaryMuscle);
            const std::string exId = ex->id;
            MakeActionRow(root_, theme_, ex->title.c_str(), right, theme_.MutedHex(),
                          [this, exId]() {
                              if (pickMode_) {
                                  service_.AddExerciseToSession(exId);
                                  pendingDonePick_ = true;
                              } else {
                                  detailId_ = exId;
                                  pendingRebuild_ = true;
                              }
                          },
                          focusables_, isQvga);
        }

        ReplaceGroup(group_, focusables_);
    }

    void PopulateDetail(bool isQvga) {
        const core::ExerciseDef* ex = service_.FindExerciseById(detailId_);
        if (ex == nullptr) {
            detailId_.clear();
            MakeBannerCard(root_, theme_, "Exercise not found.", WorkbenchColors::kDanger);
            return;
        }
        const bool metric = service_.Prefs().useMetricUnits;
        MakeLabel(root_, ex->title.c_str(), theme_.LabelPrimary(),
                  theme_.ScaleFont(&lv_font_montserrat_16), true);

        std::string meta = ex->primaryMuscle;
        const char* badge = ExerciseTypeBadge(ex->type);
        if (badge[0] != '\0') {
            meta += std::string("  |  ") + badge;
        }
        MakeLabel(root_, meta.c_str(), theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));

        const core::ExercisePr* pr = service_.FindPr(ex->id);
        lv_obj_t* prCard = lv_obj_create(root_);
        lv_obj_add_style(prCard, theme_.ContentCard(), LV_PART_MAIN);
        lv_obj_set_size(prCard, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(prCard, isQvga ? 8 : 10, LV_PART_MAIN);
        lv_obj_set_style_pad_row(prCard, 4, LV_PART_MAIN);
        lv_obj_set_flex_flow(prCard, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(prCard, false);

        if (pr == nullptr || (pr->bestWeightG == 0 && pr->bestReps == 0 && pr->lowestAssistG < 0)) {
            MakeLabel(prCard, "No recorded sets yet.", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_12));
        } else {
            auto line = [this, prCard](const char* k, const std::string& v) {
                lv_obj_t* r = MakeRow(prCard, 6);
                MakeLabel(r, k, theme_.LabelMuted(), theme_.ScaleFont(&lv_font_montserrat_12));
                MakeLabel(r, v.c_str(), theme_.LabelAccent(),
                          theme_.ScaleFont(&lv_font_montserrat_12));
            };
            if (ex->type == core::ExerciseType::AssistedBodyweight) {
                line("Lowest Assist", pr->lowestAssistG >= 0
                                          ? core::FormatWeight(pr->lowestAssistG, metric, ex->type)
                                          : "-");
            } else if (ex->type != core::ExerciseType::BodyweightReps) {
                line("Best Weight", core::FormatWeight(pr->bestWeightG, metric, ex->type));
                line("Est. 1RM", core::FormatWeight(pr->best1RmG, metric, ex->type));
                line("Best Volume",
                     core::FormatWeight(static_cast<int32_t>(std::min<uint64_t>(
                                            pr->bestSetVolumeG, 2000000000ULL)),
                                        metric, core::ExerciseType::WeightReps));
            }
            line("Best Reps", std::to_string(pr->bestReps));
        }

        if (pr != nullptr && !pr->lastSessionSets.empty()) {
            MakeLabel(root_, "LAST SESSION", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            lv_obj_t* lastCard = lv_obj_create(root_);
            lv_obj_add_style(lastCard, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(lastCard, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(lastCard, 8, LV_PART_MAIN);
            lv_obj_set_style_pad_row(lastCard, 3, LV_PART_MAIN);
            lv_obj_set_flex_flow(lastCard, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(lastCard, false);
            for (std::size_t i = 0; i < pr->lastSessionSets.size(); ++i) {
                const auto& s = pr->lastSessionSets[i];
                const std::string rowTxt =
                    std::to_string(i + 1U) + ". " +
                    core::FormatWeight(s.weightG, metric, ex->type) + " x " +
                    std::to_string(s.reps) + (s.type == core::SetType::Warmup ? " (W)" : "");
                MakeLabel(lastCard, rowTxt.c_str(), theme_.LabelPrimary(),
                          theme_.ScaleFont(&lv_font_montserrat_12));
            }
        }
        MakePillBtn(root_, theme_, "Back to List", false, false, [this]() {
            detailId_.clear();
            pendingRebuild_ = true;
        }, focusables_, isQvga);
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    bool pickMode_ = false;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    bool byMuscle_ = false;
    std::string filterMuscle_;
    std::string detailId_;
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
