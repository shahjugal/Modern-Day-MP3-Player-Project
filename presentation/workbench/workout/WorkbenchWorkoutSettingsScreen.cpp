#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {

void BuildWorkoutSettingsRows(
    lv_obj_t* host, WorkbenchTheme& theme, const SettingsViewState& settings,
    const std::function<void(lv_obj_t* rowObj, int rowIndex)>& registerRow,
    std::vector<lv_obj_t*>& outFocusables) {
    struct RowSpec {
        const char* label;
        std::string value;
    };
    const RowSpec rows[7] = {
        {"Default Rest Timer", std::to_string(settings.workoutRestSeconds) + "s"},
        {"Auto-Start Rest", settings.workoutAutoStartRest ? "ON" : "OFF"},
        {"Rest Audio Cues", settings.workoutRestCuesEnabled ? "ON" : "OFF"},
        {"Weight Unit", settings.workoutUnitMetric ? "kg" : "lb"},
        {"Weight Step (kg)", settings.WorkoutWeightStepKgText()},
        {"Weight Step (lb)", settings.WorkoutWeightStepLbText()},
        {"Export Format", core::ToString(settings.workoutExportFormat)},
    };
    for (int i = 0; i < 7; ++i) {
        lv_obj_t* row = lv_button_create(host);
        theme.ApplyContentRowButton(row, /*compact=*/true);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_scroll_on_focus(row, true);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, 6, LV_PART_MAIN);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* k = lv_label_create(row);
        lv_label_set_text(k, rows[i].label);
        lv_obj_add_style(k, theme.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(k, theme.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_set_flex_grow(k, 1);
        lv_label_set_long_mode(k, LV_LABEL_LONG_DOT);
        lv_obj_set_height(k, lv_font_get_line_height(theme.ScaleFont(&lv_font_montserrat_12)) + 2);

        lv_obj_t* v = lv_label_create(row);
        lv_label_set_text(v, rows[i].value.c_str());
        lv_obj_add_style(v, theme.LabelAccent(), LV_PART_MAIN);
        lv_obj_set_style_text_font(v, theme.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);

        if (registerRow) {
            registerRow(row, i);
        }
        outFocusables.push_back(row);
    }

    lv_obj_t* card = lv_obj_create(host);
    lv_obj_add_style(card, theme.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    lv_obj_t* note = lv_label_create(card);
    lv_label_set_text(
        note, "Shared across Workout app & microSD exports (volume/mute applies to cues).");
    lv_obj_add_style(note, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(note, theme.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
    lv_obj_set_width(note, LV_PCT(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
}

namespace {

using namespace wb_workout;

class WorkbenchWorkoutSettingsScreen final : public IScreen {
public:
    WorkbenchWorkoutSettingsScreen(UiFactoryContext& uiCtx, WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme),
          settings_(uiCtx.settingsState),
          presenter_(uiCtx.settingsPresenter),
          callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutSettingsScreen() override { DestroyView(); }

    std::string Title() const override { return "Workout Settings"; }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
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

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
        if (root_ == nullptr || !pendingRebuild_) {
            return;
        }
        pendingRebuild_ = false;
        const std::size_t f = FocusIndex();
        Populate();
        SetFocusIndex(f);
    }

private:
    void ApplyRow(int idx) {
        switch (idx) {
            case 0:
                presenter_.OnCycleWorkoutRestSeconds();
                break;
            case 1:
                presenter_.OnToggleWorkoutAutoStartRest();
                break;
            case 2:
                presenter_.OnToggleWorkoutRestCues();
                break;
            case 3:
                presenter_.OnToggleWorkoutUnit();
                break;
            case 4:
                presenter_.OnCycleWorkoutWeightStepKg();
                break;
            case 5:
                presenter_.OnCycleWorkoutWeightStepLb();
                break;
            case 6:
                presenter_.OnToggleWorkoutExportFormat();
                break;
            default:
                return;
        }
        pendingRebuild_ = true;
    }

    void Populate() {
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isStd = (profile_.layoutClass == core::LayoutClass::Standard);
        MakeScrollBody(root_, theme_, isQvga ? 6 : (isStd ? 8 : 12),
                       isQvga ? 5 : (isStd ? 4 : 8));

        BuildWorkoutSettingsRows(
            root_, theme_, settings_,
            [this](lv_obj_t* rowObj, int rowIndex) {
                BindClick(rowObj, [this, rowIndex]() { ApplyRow(rowIndex); });
            },
            focusables_);

        if (!settings_.saveToast.empty()) {
            MakeBannerCard(root_, theme_, settings_.saveToast.c_str(), WorkbenchColors::kDanger);
        }
        ReplaceGroup(group_, focusables_);
        SetFocusIndex(savedFocus_);
    }

    WorkbenchTheme& theme_;
    SettingsViewState& settings_;
    SettingsPresenter& presenter_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    bool pendingRebuild_ = false;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutSettingsScreen(
    UiFactoryContext& uiCtx, WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutSettingsScreen>(uiCtx, std::move(callbacks));
}

}  // namespace player::presentation
