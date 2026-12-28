#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/workout/WorkbenchBodyPartPicker.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation::wb_active {

inline constexpr std::array<const char*, 8> kRoutineTagPresets = {
    "Routine", "Push", "Pull", "Legs", "Upper", "Lower", "Full Body", "Core",
};

inline const char* SetTypeShort(core::SetType t) {
    switch (t) {
        case core::SetType::Warmup: return "W";
        case core::SetType::Dropset: return "D";
        case core::SetType::Failure: return "F";
        case core::SetType::Normal: return "N";
    }
    return "N";
}

inline const char* SetTypeWideLabel(core::SetType t) {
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

inline void EditEventCb(lv_event_t* e) {
    auto* b = static_cast<EditStepBinding*>(lv_event_get_user_data(e));
    if (b == nullptr) return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED && b->dir != 0 && b->onStep) {
        b->onStep(b->dir);
    } else if (code == LV_EVENT_CLICKED && b->dir == 0 && b->onExit) {
        b->onExit();
    }
}

inline void EditDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {
        delete static_cast<EditStepBinding*>(lv_event_get_user_data(e));
    }
}

inline std::string FormatWeightCompact(int32_t weightG, bool metric, core::ExerciseType type,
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
                                 const core::Routine* initialDraft);
    ~WorkbenchWorkoutActiveScreen() override { DestroyView(); }

    std::string Title() const override;
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;
    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    bool HandleBack() override;
    bool HandleSelectLong() override;
    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }
    void SyncFromState() override;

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

    void ClearWidgetPtrs();
    std::size_t CurrentSetCount() const;
    int FocusedSetRowIndex() const;
    std::size_t CountCompletedSets() const;
    void OnEditStep(int dir);
    void AttachEditSteppers(lv_obj_t* anchor, const std::string& displayText);
    void UpdateDynamicLabels();
    void PickExerciseFromPopup(const std::string& exId);
    void PopulatePauseMenu(bool isQvga);
    void PopulateEmptyFinish(bool isQvga);
    void PopulateSummary(bool isQvga);
    lv_obj_t* MakeCellButton(lv_obj_t* parent, const char* text, int32_t widthPx, bool grow,
                             bool locked, bool isQvga, uint32_t textHex, uint32_t bgHex,
                             bool customBg, bool interactive, std::function<void()> onClick,
                             bool* outFocus = nullptr);
    void Populate();
    void PopulateRightPane(lv_obj_t* rightPane, bool isQvga, bool isWide, bool isNarrow,
                           lv_obj_t* editTargetObj, const std::string& editInitVal);
    lv_obj_t* MakeExNavButton(lv_obj_t* exHdr, MediaIcon icon, bool visible, bool isPlus,
                              bool isNarrow, bool isWide, bool isQvga,
                              std::function<void()> onClick, bool recordPlus = false);
    void BuildExerciseHeader(lv_obj_t* leftPane, bool isNarrow, bool isWide, bool isQvga,
                             lv_obj_t*& outTitleLbl);
    void BuildSetTableHeader(lv_obj_t* leftPane, int32_t colNumW, int32_t colTypeW,
                             int32_t colRepsW, int32_t colChkW, bool isWide);
    void BuildSetRow(lv_obj_t* list, std::size_t setIdx, const std::string& shortPrev,
                     bool metric, bool isQvga, bool isWide, int32_t colNumW, int32_t colTypeW,
                     int32_t colRepsW, int32_t colChkW, lv_obj_t*& editTargetObj,
                     std::string& editInitVal);
    void BuildSetRowTrashButton(lv_obj_t* rowBtn, std::size_t setIdx, bool isQvga);
    void BuildAddSetFooter(lv_obj_t* list, bool isQvga);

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
    wb_workout::BodyPartPickerState picker_{};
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

}  // namespace player::presentation::wb_active
