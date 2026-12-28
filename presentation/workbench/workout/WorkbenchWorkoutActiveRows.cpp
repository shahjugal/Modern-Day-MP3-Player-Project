#include "workbench/workout/WorkbenchWorkoutActiveInternal.hpp"

namespace player::presentation::wb_active {
using namespace wb_workout;
namespace {

uint32_t SetTypeBgHex(const WorkbenchTheme& theme, core::SetType setType) {
    const bool light = theme.IsLightMode();
    switch (setType) {
        case core::SetType::Warmup:
            return light ? 0xFEF3C7U : 0x452A0AU;
        case core::SetType::Dropset:
            return light ? 0xEDE9FEU : 0x2E2249U;
        case core::SetType::Failure:
            return light ? 0xFEE2E2U : 0x471B1EU;
        case core::SetType::Normal:
            return theme.AccentSoftHex();
    }
    return theme.AccentSoftHex();
}

uint32_t SetTypeTextHex(const WorkbenchTheme& theme, core::SetType setType) {
    switch (setType) {
        case core::SetType::Warmup:
            return theme.WarningTextHex();
        case core::SetType::Dropset:
            return theme.IsLightMode() ? 0x6D28D9U : 0xC4B5FDU;
        case core::SetType::Failure:
            return theme.IsLightMode() ? theme.DangerTextHex() : 0xFCA5A5U;
        case core::SetType::Normal:
            return theme.AccentTextHex();
    }
    return theme.AccentTextHex();
}

void AddTableHeaderCell(lv_obj_t* tblHdr, const WorkbenchTheme& theme, const char* text,
                        int32_t widthPx, bool grow) {
    lv_obj_t* headerLbl = lv_label_create(tblHdr);
    lv_label_set_text(headerLbl, text);
    if (grow) {
        lv_obj_set_flex_grow(headerLbl, 1);
    } else {
        lv_obj_set_width(headerLbl, widthPx);
    }
    lv_obj_set_style_text_align(headerLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_add_style(headerLbl, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerLbl, &lv_font_montserrat_10, LV_PART_MAIN);
}

}  // namespace

lv_obj_t* WorkbenchWorkoutActiveScreen::MakeExNavButton(lv_obj_t* exHdr, MediaIcon icon,
                                                        bool visible, bool isPlus, bool isNarrow,
                                                        bool isWide, bool isQvga,
                                                        std::function<void()> onClick,
                                                        bool recordPlus) {
    lv_obj_t* btn = lv_button_create(exHdr);
    lv_obj_set_size(btn, isNarrow ? 21 : (isWide ? 30 : 24), isQvga ? 22 : (isWide ? 30 : 26));
    lv_obj_set_style_radius(btn, isPlus ? LV_RADIUS_CIRCLE : 5, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    if (!visible) {
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_clickable(btn, false);
        return btn;
    }
    if (isPlus) {
        lv_obj_add_style(btn, theme_.PrimaryBtn(), LV_PART_MAIN);
        theme_.ApplyPrimaryFocusable(btn);
    } else {
        lv_obj_add_style(btn, theme_.ContentCard(), LV_PART_MAIN);
        theme_.ApplyFocusable(btn);
    }
    lv_obj_t* iconObj =
        CreateMediaIcon(btn, icon, isPlus ? theme_.OnAccentTextHex() : theme_.TextHex(),
                        isQvga ? 11 : (isWide ? 15 : 13));
    lv_obj_center(iconObj);
    BindClick(btn, std::move(onClick));
    if (recordPlus && focusToken_ == FocusToken::PlusBtn) {
        rowFocusObj_ = btn;
    }
    focusables_.push_back(btn);
    return btn;
}

void WorkbenchWorkoutActiveScreen::BuildExerciseHeader(lv_obj_t* leftPane, bool isNarrow,
                                                       bool isWide, bool isQvga,
                                                       lv_obj_t*& outTitleLbl) {
    lv_obj_t* exHdr = MakeRow(leftPane, isNarrow ? 2 : 5, LV_FLEX_ALIGN_SPACE_BETWEEN);
    lv_obj_set_height(exHdr, isQvga ? 26 : (isWide ? 36 : 30));

    const bool hasPrev = (lastExCount_ > 0U && lastExIdx_ > 0U);
    const bool hasNext = (lastExCount_ > 0U && lastExIdx_ + 1U < lastExCount_);
    MakeExNavButton(exHdr, MediaIcon::ChevronLeft, hasPrev, false, isNarrow, isWide, isQvga,
                    [this]() {
                        trashRowIdx_ = -1;
                        cellMode_ = false;
                        exAnimDir_ = -1;
                        if (templateMode_) {
                            draftExIdx_ = (draftExIdx_ > 0U) ? (draftExIdx_ - 1U) : 0U;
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
    outTitleLbl = MakeLabel(exHdr, exTitle.c_str(), theme_.LabelPrimary(),
                            theme_.ScaleFont(isWide ? &lv_font_montserrat_16
                                                    : &lv_font_montserrat_12));
    lv_obj_set_flex_grow(outTitleLbl, 1);
    lv_obj_set_style_text_align(outTitleLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    MakeExNavButton(
        exHdr, MediaIcon::Plus, true, true, isNarrow, isWide, isQvga,
        [this]() {
            showPicker_ = true;
            picker_.showingList = false;
            picker_.sheetOpenAnim = true;
            RequestRebuild(FocusToken::Picker, 0, 0);
        },
        true);

    MakeExNavButton(exHdr, MediaIcon::ChevronRight, hasNext, false, isNarrow, isWide, isQvga,
                    [this]() {
                        trashRowIdx_ = -1;
                        cellMode_ = false;
                        exAnimDir_ = 1;
                        if (templateMode_) {
                            const std::size_t maxIdx =
                                draft_.exercises.empty() ? 0U : draft_.exercises.size() - 1U;
                            draftExIdx_ = std::min(draftExIdx_ + 1U, maxIdx);
                        } else {
                            service_.SelectSlot(service_.Active().activeExerciseIdx + 1U, 0U);
                        }
                        RequestRebuild(FocusToken::Row, 0, 0);
                    });
}

void WorkbenchWorkoutActiveScreen::BuildSetTableHeader(lv_obj_t* leftPane, int32_t colNumW,
                                                       int32_t colTypeW, int32_t colRepsW,
                                                       int32_t colChkW, bool isWide) {
    lv_obj_t* tblHdr = MakeRow(leftPane, 2, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_hor(tblHdr, 4, LV_PART_MAIN);
    AddTableHeaderCell(tblHdr, theme_, "#", colNumW, false);
    if (isWide && !templateMode_) {
        AddTableHeaderCell(tblHdr, theme_, "PREV", 64, false);
    }
    AddTableHeaderCell(tblHdr, theme_, "TYP", colTypeW, false);
    AddTableHeaderCell(tblHdr, theme_, templateMode_ ? "TGT WT" : "WT", 0, true);
    AddTableHeaderCell(tblHdr, theme_, "REP", colRepsW, false);
    if (!templateMode_) {
        AddTableHeaderCell(tblHdr, theme_, LV_SYMBOL_OK, colChkW, false);
    }
    if (isWide && templateMode_) {
        AddTableHeaderCell(tblHdr, theme_, "REST", 56, false);
    }
}

void WorkbenchWorkoutActiveScreen::BuildSetRowTrashButton(lv_obj_t* rowBtn, std::size_t setIdx,
                                                          bool isQvga) {
    lv_obj_t* trashBtn = lv_button_create(rowBtn);
    lv_obj_set_size(trashBtn, isQvga ? 20 : 26, isQvga ? 22 : 26);
    lv_obj_set_style_radius(trashBtn, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_all(trashBtn, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(trashBtn, lv_color_hex(theme_.DangerBtnBgHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(trashBtn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(trashBtn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(trashBtn, 0, LV_PART_MAIN);
    theme_.ApplyInsetFocusRing(trashBtn, 0x0B0F19U);
    CreateMediaIcon(trashBtn, MediaIcon::Trash, 0xFFFFFFU, isQvga ? 12 : 14);
    BindClick(trashBtn, [this, setIdx]() {
        trashRowIdx_ = -1;
        cellMode_ = false;
        if (templateMode_) {
            auto& sets = draft_.exercises[draftExIdx_].sets;
            if (setIdx < sets.size()) {
                sets.erase(sets.begin() + static_cast<std::ptrdiff_t>(setIdx));
            }
        } else {
            service_.RemoveSet(lastExIdx_, setIdx);
        }
        RequestRebuild(FocusToken::Row, std::max<int>(0, static_cast<int>(setIdx) - 1), 0);
    });
    if (focusToken_ == FocusToken::Trash) {
        rowFocusObj_ = trashBtn;
    }
    motion::SlideInX(trashBtn, 18, motion::kTrashSlideMs);
    focusables_.push_back(trashBtn);
}

void WorkbenchWorkoutActiveScreen::BuildSetRow(lv_obj_t* list, std::size_t setIdx,
                                               const std::string& shortPrev, bool metric,
                                               bool isQvga, bool isWide, int32_t colNumW,
                                               int32_t colTypeW, int32_t colRepsW, int32_t colChkW,
                                               lv_obj_t*& editTargetObj, std::string& editInitVal) {
    const bool isDone =
        !templateMode_ && service_.Active().session.exercises[lastExIdx_].sets[setIdx].completed;
    const core::SetType setType =
        templateMode_ ? draft_.exercises[draftExIdx_].sets[setIdx].type
                      : service_.Active().session.exercises[lastExIdx_].sets[setIdx].type;
    const int32_t weightG =
        templateMode_ ? draft_.exercises[draftExIdx_].sets[setIdx].targetWeightG
                      : service_.Active().session.exercises[lastExIdx_].sets[setIdx].weightG;
    const uint16_t reps =
        templateMode_ ? draft_.exercises[draftExIdx_].sets[setIdx].targetReps
                      : service_.Active().session.exercises[lastExIdx_].sets[setIdx].reps;
    const core::ExerciseType exType =
        templateMode_ ? core::ExerciseType::WeightReps
                      : service_.Active().session.exercises[lastExIdx_].type;

    const auto rowIdxInt = static_cast<int>(setIdx);
    const bool thisCellMode = (cellMode_ && cellRow_ == rowIdxInt);
    const bool thisTrash = (trashRowIdx_ == rowIdxInt);

    lv_obj_t* rowBtn = lv_button_create(list);
    lv_obj_set_size(rowBtn, LV_PCT(100), isQvga ? 28 : 34);
    lv_obj_set_style_radius(rowBtn, isQvga ? 7 : 10, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(rowBtn, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(rowBtn, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_column(rowBtn, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(rowBtn, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(rowBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rowBtn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_on_focus(rowBtn, true);

    if (isDone) {
        lv_obj_set_style_bg_color(rowBtn, lv_color_hex(WorkbenchColors::kSuccess), LV_PART_MAIN);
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
            rowBtn, theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex());
        lv_obj_set_clickable(rowBtn, true);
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
            rowBtn, lv_color_hex(theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_width(rowBtn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_opa(rowBtn, LV_OPA_COVER, LV_PART_MAIN);
        rowObjects_.push_back(nullptr);
    }

    lv_obj_t* numLbl = lv_label_create(rowBtn);
    lv_label_set_text(numLbl, std::to_string(setIdx + 1U).c_str());
    lv_obj_set_width(numLbl, colNumW);
    lv_obj_set_style_text_align(numLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_add_style(numLbl, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(numLbl, &lv_font_montserrat_10, LV_PART_MAIN);

    if (isWide && !templateMode_) {
        lv_obj_t* prevLbl = lv_label_create(rowBtn);
        lv_label_set_text(prevLbl, shortPrev.c_str());
        lv_obj_set_width(prevLbl, 64);
        lv_label_set_long_mode(prevLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(prevLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_add_style(prevLbl, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(prevLbl, &lv_font_montserrat_10, LV_PART_MAIN);
    }

    const uint32_t dimTxt = isDone ? theme_.MutedHex() : theme_.TextHex();
    const uint32_t typeBg = SetTypeBgHex(theme_, setType);
    const uint32_t typeTxt = isDone ? theme_.MutedHex() : SetTypeTextHex(theme_, setType);
    const char* typeStr = isWide ? SetTypeWideLabel(setType) : SetTypeShort(setType);
    const std::string wtStr = FormatWeightCompact(weightG, metric, exType, isWide);
    const std::string repStr = std::to_string(reps);

    lv_obj_t* typeBtn = MakeCellButton(
        rowBtn, typeStr, colTypeW, false, isDone, isQvga, typeTxt, typeBg, !isDone, thisCellMode,
        [this, setIdx]() {
            if (templateMode_) {
                auto& setItem = draft_.exercises[draftExIdx_].sets[setIdx];
                setItem.type =
                    static_cast<core::SetType>((static_cast<uint8_t>(setItem.type) + 1U) % 4U);
            } else {
                service_.CycleSetType(lastExIdx_, setIdx);
            }
            RequestRebuild(FocusToken::Cell, static_cast<int>(setIdx), 0);
        });
    if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 0 && !isDone) {
        rowFocusObj_ = typeBtn;
    }

    lv_obj_t* wtBtn =
        MakeCellButton(rowBtn, wtStr.c_str(), 0, true, isDone, isQvga, dimTxt, 0, false,
                       thisCellMode, [this, rowIdxInt]() {
                           cellRow_ = rowIdxInt;
                           cellCol_ = 1;
                           editTarget_ = EditTarget::Weight;
                           RequestRebuild(FocusToken::Cell, rowIdxInt, 1);
                       });
    if (thisCellMode && editTarget_ == EditTarget::Weight && cellRow_ == rowIdxInt) {
        editTargetObj = wtBtn;
        editInitVal = wtStr + (fineStep_ ? "*" : "");
    } else if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 1 && !isDone) {
        rowFocusObj_ = wtBtn;
    }

    lv_obj_t* repBtn =
        MakeCellButton(rowBtn, repStr.c_str(), colRepsW, false, isDone, isQvga, dimTxt, 0, false,
                       thisCellMode, [this, rowIdxInt]() {
                           cellRow_ = rowIdxInt;
                           cellCol_ = 2;
                           editTarget_ = EditTarget::Reps;
                           RequestRebuild(FocusToken::Cell, rowIdxInt, 2);
                       });
    if (thisCellMode && editTarget_ == EditTarget::Reps && cellRow_ == rowIdxInt) {
        editTargetObj = repBtn;
        editInitVal = repStr;
    } else if (thisCellMode && focusToken_ == FocusToken::Cell && focusCol_ == 2 && !isDone) {
        rowFocusObj_ = repBtn;
    }

    if (!templateMode_) {
        const uint32_t chkBg =
            isDone ? WorkbenchColors::kSuccess
                   : (theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt);
        lv_obj_t* chkBtn = MakeCellButton(
            rowBtn, isDone ? LV_SYMBOL_OK : "", colChkW, false, false, isQvga,
            isDone ? 0x052E16U : theme_.MutedHex(), chkBg, true, thisCellMode, [this, setIdx]() {
                service_.ToggleSetComplete(lastExIdx_, setIdx);
                flashDoneRow_ = static_cast<int>(setIdx);
                cellMode_ = false;
                cellRow_ = -1;
                trashRowIdx_ = -1;
                RequestRebuild(FocusToken::Row, static_cast<int>(setIdx), 0);
            });
        if (!isDone) {
            lv_obj_set_style_border_width(chkBtn, 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(chkBtn, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
            lv_obj_set_style_border_opa(chkBtn, LV_OPA_COVER, LV_PART_MAIN);
        }
        if (thisCellMode && ((focusToken_ == FocusToken::Cell && focusCol_ == 3) || isDone)) {
            rowFocusObj_ = chkBtn;
        }
    } else if (isWide) {
        const uint16_t restSec = draft_.exercises[draftExIdx_].restSeconds;
        lv_obj_t* restLbl = lv_label_create(rowBtn);
        lv_label_set_text(restLbl, restSec == 0U ? "Def" : (std::to_string(restSec) + "s").c_str());
        lv_obj_set_width(restLbl, 56);
        lv_obj_set_style_text_align(restLbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_add_style(restLbl, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(restLbl, &lv_font_montserrat_10, LV_PART_MAIN);
    }

    if (thisTrash) {
        BuildSetRowTrashButton(rowBtn, setIdx, isQvga);
    }
    if (rowIdxInt == flashDoneRow_) {
        motion::SlideInX(rowBtn, 6, motion::kMicroNudgeMs);
        flashDoneRow_ = -1;
    } else if (rowIdxInt == flashNewSetRow_) {
        motion::SlideInX(rowBtn, 16, motion::kTrashSlideMs);
        flashNewSetRow_ = -1;
    }
}

void WorkbenchWorkoutActiveScreen::BuildAddSetFooter(lv_obj_t* list, bool isQvga) {
    if (lastSetCount_ >= core::WorkoutLimits::kMaxSetsPerExercise) {
        return;
    }
    lv_obj_t* addSet = lv_button_create(list);
    lv_obj_set_size(addSet, LV_PCT(100), isQvga ? 24 : 30);
    lv_obj_set_style_radius(addSet, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(addSet, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(
        addSet, lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.BorderHex()),
        LV_PART_MAIN);
    lv_obj_set_style_border_width(addSet, 1, LV_PART_MAIN);
    lv_obj_set_style_border_opa(addSet, theme_.IsLightMode() ? 190U : 140U, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(addSet, 0, LV_PART_MAIN);
    lv_obj_set_scroll_on_focus(addSet, true);
    theme_.ApplyFocusable(addSet);
    lv_obj_set_flex_flow(addSet, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(addSet, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(addSet, 4, LV_PART_MAIN);
    CreateMediaIcon(addSet, MediaIcon::Plus, theme_.AccentTextHex(), isQvga ? 10 : 12);
    lv_obj_t* addLbl = lv_label_create(addSet);
    lv_label_set_text(addLbl, "Add New Set");
    lv_obj_set_style_text_color(addLbl, lv_color_hex(theme_.AccentTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(addLbl, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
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
            RequestRebuild(FocusToken::Row, flashNewSetRow_, 0);
            return;
        }
        if (service_.AddSet(lastExIdx_)) {
            flashNewSetRow_ = static_cast<int>(service_.Active().activeSetIdx);
            RequestRebuild(FocusToken::Row, flashNewSetRow_, 0);
        }
    });
    focusables_.push_back(addSet);
}

void WorkbenchWorkoutActiveScreen::Populate() {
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
    lastExCount_ =
        templateMode_ ? draft_.exercises.size() : service_.Active().session.exercises.size();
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

    lv_obj_t* titleLbl = nullptr;
    BuildExerciseHeader(leftPane, isNarrow, isWide, isQvga, titleLbl);

    const int32_t colNumW = isNarrow ? 16 : 24;
    const int32_t colTypeW = isNarrow ? 28 : (isWide ? 56 : 36);
    const int32_t colRepsW = isNarrow ? 32 : (isWide ? 58 : 42);
    const int32_t colChkW = isNarrow ? 24 : 34;
    BuildSetTableHeader(leftPane, colNumW, colTypeW, colRepsW, colChkW, isWide);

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
        for (std::size_t setIdx = 0; setIdx < lastSetCount_; ++setIdx) {
            BuildSetRow(list, setIdx, shortPrev, metric, isQvga, isWide, colNumW, colTypeW,
                        colRepsW, colChkW, editTargetObj, editInitVal);
        }
        BuildAddSetFooter(list, isQvga);
    } else {
        MakeBannerCard(list, theme_, "Tap + above to pick your first exercise.", theme_.MutedHex());
    }
    if (exAnimDir_ != 0) {
        motion::SlideInX(list, exAnimDir_ * 38, motion::kPageSlideMs);
        motion::SlideInX(titleLbl, exAnimDir_ * 24, motion::kPageSlideMs);
        exAnimDir_ = 0;
    }
    PopulateRightPane(rightPane, isQvga, isWide, isNarrow, editTargetObj, editInitVal);
}

}  // namespace player::presentation::wb_active
