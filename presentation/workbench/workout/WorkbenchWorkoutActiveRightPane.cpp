#include "workbench/workout/WorkbenchWorkoutActiveInternal.hpp"

namespace player::presentation::wb_active {
using namespace wb_workout;

void WorkbenchWorkoutActiveScreen::PopulateRightPane(lv_obj_t* rightPane, bool isQvga, bool isWide,
                                                     bool isNarrow, lv_obj_t* editTargetObj,
                                                     const std::string& editInitVal) {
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

}  // namespace player::presentation::wb_active
