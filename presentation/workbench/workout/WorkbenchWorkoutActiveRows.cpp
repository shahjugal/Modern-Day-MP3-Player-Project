#include "workbench/workout/WorkbenchWorkoutActiveInternal.hpp"

namespace player::presentation::wb_active {
using namespace wb_workout;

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

    PopulateRightPane(rightPane, isQvga, isWide, isNarrow, editTargetObj, editInitVal);
}

}  // namespace player::presentation::wb_active
