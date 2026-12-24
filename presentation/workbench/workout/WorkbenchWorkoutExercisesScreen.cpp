#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMotion.hpp"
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
        picker_.suppressPageFlip = true;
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
            picker_.pageAnimDir = -1;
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
        motion::CancelTranslate(root_);
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        if (!detailId_.empty()) {
            lv_group_set_wrap(group_, true);
            MakeScrollBody(root_, theme_, isQvga ? 6 : (isWide ? 14 : 10), isQvga ? 5 : 7);
            PopulateDetail(isQvga, isWide);
            ReplaceGroup(group_, focusables_);
            motion::SlideInX(root_, std::max<int32_t>(48, static_cast<int32_t>(profile_.width) / 2),
                             motion::kPageSlideMs);
            return;
        }

        // PopulateBodyPartPicker manages group_ directly (including page-edge sentinels).
        PopulateBodyPartPicker(
            root_, theme_, profile_, service_, picker_, pickMode_ ? "Add" : "",
            pickMode_ ? MediaIcon::Plus : MediaIcon::Count, group_,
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
        const bool hasLast = (pr != nullptr && !pr->lastSessionSets.empty());
        lv_obj_t* sectionsHost = (isWide && hasLast) ? MakeRow(root_, 12, LV_FLEX_ALIGN_START) : root_;
        if (isWide && hasLast) {
            lv_obj_set_flex_align(sectionsHost, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
        }

        auto makeKvRow = [&](lv_obj_t* parent, const char* key, const std::string& value,
                             uint32_t valHex) {
            lv_obj_t* row = lv_button_create(parent);
            theme_.ApplyContentRowButton(row, isQvga);
            lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_scroll_on_focus(row, true);
            lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
            lv_obj_set_style_pad_column(row, 6, LV_PART_MAIN);
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            const lv_font_t* f = theme_.ScaleFont(&lv_font_montserrat_12);
            lv_obj_t* k = MakeLabel(row, key, theme_.LabelPrimary(), f, false);
            lv_obj_set_flex_grow(k, 1);
            lv_obj_set_height(k, lv_font_get_line_height(f) + 2);
            lv_obj_t* v = lv_label_create(row);
            lv_label_set_text(v, value.c_str());
            lv_obj_set_style_text_color(v, lv_color_hex(valHex), LV_PART_MAIN);
            lv_obj_set_style_text_font(v, f, LV_PART_MAIN);
            focusables_.push_back(row);
        };

        lv_obj_t* prCol = sectionsHost;
        if (isWide && hasLast) {
            prCol = MakeCol(sectionsHost, isQvga ? 4 : 6);
            lv_obj_set_size(prCol, 0, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(prCol, 1);
        }
        MakeLabel(prCol, "PERSONAL RECORDS", theme_.LabelMuted(), &lv_font_montserrat_10);

        if (pr == nullptr) {
            MakeBannerCard(prCol, theme_, "No logged sets yet.", theme_.MutedHex());
        } else if (ex->type == core::ExerciseType::AssistedBodyweight) {
            const std::string assist =
                (pr->lowestAssistG >= 0)
                    ? core::FormatWeight(pr->lowestAssistG, metric, ex->type)
                    : "None";
            makeKvRow(prCol, "Lowest Assist", assist, theme_.AccentTextHex());
            makeKvRow(prCol, "Best Reps", std::to_string(pr->bestReps), theme_.TextHex());
        } else {
            makeKvRow(prCol, "Best Weight",
                      core::FormatWeight(pr->bestWeightG, metric, ex->type),
                      theme_.AccentTextHex());
            makeKvRow(prCol, "Est. 1RM", core::FormatWeight(pr->best1RmG, metric, ex->type),
                      theme_.TextHex());
            makeKvRow(prCol, "Best Set Vol",
                      core::FormatWeight(
                          static_cast<int32_t>(
                              std::min<uint64_t>(pr->bestSetVolumeG, 2000000000ULL)),
                          metric, core::ExerciseType::WeightReps),
                      theme_.TextHex());
            makeKvRow(prCol, "Best Reps", std::to_string(pr->bestReps), theme_.TextHex());
        }

        if (hasLast) {
            lv_obj_t* lastCol = sectionsHost;
            if (isWide) {
                lastCol = MakeCol(sectionsHost, isQvga ? 4 : 6);
                lv_obj_set_size(lastCol, 0, LV_SIZE_CONTENT);
                lv_obj_set_flex_grow(lastCol, 1);
            }
            lv_obj_t* lastHdr =
                MakeLabel(lastCol, "LAST SESSION", theme_.LabelMuted(), &lv_font_montserrat_10);
            if (!isWide) {
                lv_obj_set_style_pad_top(lastHdr, isQvga ? 4 : 6, LV_PART_MAIN);
            }
            for (std::size_t i = 0; i < pr->lastSessionSets.size(); ++i) {
                const auto& s = pr->lastSessionSets[i];
                const std::string key = "Set " + std::to_string(i + 1U);
                const std::string val = core::FormatWeight(s.weightG, metric, ex->type) + " x " +
                                        std::to_string(s.reps) + " (" +
                                        core::SetTypeShortBadge(s.type) + ")";
                makeKvRow(lastCol, key.c_str(), val, theme_.TextHex());
            }
        }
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
