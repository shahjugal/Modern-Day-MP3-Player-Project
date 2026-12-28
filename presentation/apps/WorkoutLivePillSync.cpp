#include "apps/WorkoutLivePillInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation::workout_slot {

WorkoutLivePillInstance::~WorkoutLivePillInstance() {
        for (PillActionBinding* b : bindings_) {
            if (b != nullptr) b->fn = nullptr;
        }
    }

void WorkoutLivePillInstance::Sync(const HomeTelemetrySnapshot*) {
        const Mode next = ComputeMode();
        if (next != mode_) {
            ApplyMode(next, /*force=*/false);
        }
        const int16_t tzOff = EffectiveTzOffsetMin();
        const uint16_t step = CurrentRestStep();
        if (step != lastStep_) {
            lastStep_ = step;
            const bool isHero = (size_ == HomeSlotSize::WidgetMedium ||
                                 size_ == HomeSlotSize::WidgetLarge);
            SetIfChanged(restMinusLbl_, "-" + std::to_string(step) + (isHero ? "s" : ""));
            SetIfChanged(restPlusLbl_, "+" + std::to_string(step) + (isHero ? "s" : ""));
        }

        if (svc_ == nullptr) {
            SetIfChanged(idleStreakLbl_, "0 wk streak");
            SetIfChanged(heroStreakLbl_, "0 wk streak");
            return;
        }

        if (mode_ == Mode::Rest) {
            std::string t = svc_->RestCountdownText();
            if (svc_->IsRestPaused()) t += " (P)";
            SetIfChanged(restTimeLbl_, t);
            lv_obj_set_style_text_color(
                restTimeLbl_,
                lv_color_hex(svc_->IsRestPaused() ? theme_.MutedHex() : theme_.AccentTextHex()),
                LV_PART_MAIN);
            SetIfChanged(restExLbl_, ActiveExerciseTag(*svc_));
            SetIfChanged(restHeroElapsed_, "Rest  |  " + svc_->ElapsedClockHhMmSs());
            const auto& cp = svc_->Active();
            if (!cp.session.exercises.empty() && cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                SetIfChanged(restSetBadgeLbl_,
                             "Set " + std::to_string(std::min(cp.activeSetIdx + 1U, ex.sets.size())) +
                                 "/" + std::to_string(ex.sets.size()));
            }
            if (restArc_ != nullptr) {
                const uint32_t dur = std::max<uint32_t>(1U, svc_->RestDurationMs());
                const uint32_t rem = std::min(svc_->RestRemainingMs(), dur);
                const int32_t val =
                    static_cast<int32_t>((static_cast<uint64_t>(rem) * 1000ULL) / dur);
                lv_arc_set_value(restArc_, val);
            }
        } else if (mode_ == Mode::Active) {
            const bool paused = svc_->Active().paused;
            const std::string el = (paused ? "Paused  |  " : "") + svc_->ElapsedClockHhMmSs();
            SetIfChanged(activeElapsedLbl_, el);
            if (activeElapsedLbl_ != nullptr) {
                lv_obj_set_style_text_color(
                    activeElapsedLbl_,
                    lv_color_hex(paused ? theme_.MutedHex() : theme_.SuccessTextHex()),
                    LV_PART_MAIN);
            }
            SetIfChanged(activeExLbl_, ActiveExerciseTag(*svc_));
            const MediaIcon pIcon = paused ? MediaIcon::Play : MediaIcon::Pause;
            if (pillPauseImg_ != nullptr && paused != lastPaused_) {
                SetMediaIcon(pillPauseImg_, pIcon, theme_.OnAccentTextHex());
            }
            if (heroPauseImg_ != nullptr && paused != lastPaused_) {
                SetMediaIcon(heroPauseImg_, pIcon, theme_.OnAccentTextHex());
            }
            lastPaused_ = paused;

            const auto& cp = svc_->Active();
            if (heroSetChipsHost_ != nullptr && !cp.session.exercises.empty() &&
                cp.activeExerciseIdx < cp.session.exercises.size()) {
                const auto& ex = cp.session.exercises[cp.activeExerciseIdx];
                std::size_t done = 0U;
                for (const auto& s : ex.sets) {
                    if (s.completed) ++done;
                }
                SetIfChanged(activeSubLbl_,
                             std::to_string(done) + " of " + std::to_string(ex.sets.size()) +
                                 " sets logged  |  " + svc_->LastSessionHint(ex.exerciseId));
                if (const auto* pr = svc_->FindPr(ex.exerciseId)) {
                    SetIfChanged(
                        heroPrLbl_,
                        "Best: " + core::FormatWeight(pr->bestWeightG, svc_->Prefs().useMetricUnits,
                                                      ex.type));
                } else {
                    SetIfChanged(heroPrLbl_, "First logged session");
                }
                const std::size_t sig =
                    ex.sets.size() * 1000U + done * 10U + cp.activeExerciseIdx +
                    (theme_.IsLightMode() ? 500000U : 0U) +
                    ((theme_.AccentHex() & 0xFFU) * 1000000U);
                if (sig != lastChipsSig_) {
                    lastChipsSig_ = sig;
                    lv_obj_clean(heroSetChipsHost_);
                    const std::size_t showN = std::min<std::size_t>(ex.sets.size(), 6U);
                    for (std::size_t i = 0; i < showN; ++i) {
                        const auto& s = ex.sets[i];
                        lv_obj_t* chip = lv_obj_create(heroSetChipsHost_);
                        lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                        lv_obj_set_style_radius(chip, 6, LV_PART_MAIN);
                        lv_obj_set_style_pad_hor(chip, 6, LV_PART_MAIN);
                        lv_obj_set_style_pad_ver(chip, 3, LV_PART_MAIN);
                        lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
                        lv_obj_set_style_bg_color(
                            chip,
                            lv_color_hex(s.completed
                                             ? WorkbenchColors::kSuccess
                                             : (theme_.IsLightMode() ? 0xE2E8F0U
                                                                     : WorkbenchColors::kSurfaceAlt)),
                            LV_PART_MAIN);
                        lv_obj_set_style_bg_opa(
                            chip,
                            s.completed ? static_cast<lv_opa_t>(theme_.IsLightMode() ? 26U : 46U)
                                        : static_cast<lv_opa_t>(LV_OPA_COVER),
                            LV_PART_MAIN);
                        lv_obj_set_style_border_color(
                            chip,
                            lv_color_hex(s.completed
                                             ? (theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                                     : WorkbenchColors::kSuccess)
                                             : theme_.BorderHex()),
                            LV_PART_MAIN);
                        lv_obj_set_scrollable(chip, false);
                        lv_obj_t* cl = lv_label_create(chip);
                        const std::string t =
                            (s.completed ? LV_SYMBOL_OK " " : "") +
                            core::FormatDecimalClean(
                                core::GramsToDisplay(s.weightG, svc_->Prefs().useMetricUnits), 1) +
                            "x" + std::to_string(s.reps);
                        lv_label_set_text(cl, t.c_str());
                        lv_obj_set_style_text_color(
                            cl,
                            lv_color_hex(s.completed ? theme_.SuccessTextHex() : theme_.TextHex()),
                            LV_PART_MAIN);
                        lv_obj_set_style_text_font(cl, &lv_font_montserrat_10, LV_PART_MAIN);
                    }
                    if (ex.sets.size() > 6U) {
                        lv_obj_t* more = lv_label_create(heroSetChipsHost_);
                        lv_label_set_text(more, ("+" + std::to_string(ex.sets.size() - 6U)).c_str());
                        lv_obj_add_style(more, theme_.LabelMuted(), LV_PART_MAIN);
                        lv_obj_set_style_text_font(more, &lv_font_montserrat_10, LV_PART_MAIN);
                    }
                }
            }
        } else {
            const uint32_t streak = svc_->ComputeWeeklyStreak(tzOff);
            const std::string stTxt = std::to_string(streak) + " wk streak";
            SetIfChanged(idleStreakLbl_, stTxt);
            SetIfChanged(heroStreakLbl_, stTxt);
            if (heroWeekLbl_ != nullptr) {
                const uint32_t wk = svc_->WorkoutsThisWeek(tzOff);
                SetIfChanged(heroWeekLbl_,
                             std::to_string(wk) + (wk == 1U ? " session" : " sessions"));
            }
            if (heroLastLbl_ != nullptr) {
                SetIfChanged(heroLastLbl_,
                             svc_->History().empty() ? "None yet" : svc_->History().front().title);
            }
            if (heroCalHost_ != nullptr) {
                const auto now = svc_->CurrentWallClock();
                int y = 2026;
                unsigned m = 12U, d = 1U;
                if (now.hasWallClock && now.epochSecUtc > 0U) {
                    core::CivilFromDays(core::LocalEpochDay(now.epochSecUtc, tzOff), y, m, d);
                }
                const uint32_t mask = svc_->CompletedDaysInMonth(y, m, tzOff);
                const uint32_t sig = (static_cast<uint32_t>(y) << 16U) ^
                                     (static_cast<uint32_t>(m) << 8U) ^ mask ^
                                     (theme_.IsLightMode() ? 0x80000000U : 0U);
                if (sig != lastCalSig_) {
                    lastCalSig_ = sig;
                    lv_obj_clean(heroCalHost_);
                    static constexpr const char* kMonths[12] = {
                        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
                    };
                    lv_obj_t* moHdr = lv_label_create(heroCalHost_);
                    const std::string moTxt =
                        std::string((m >= 1U && m <= 12U) ? kMonths[m - 1U] : "Jan") + " " +
                        std::to_string(y);
                    lv_label_set_text(moHdr, moTxt.c_str());
                    lv_obj_add_style(moHdr, theme_.LabelPrimary(), LV_PART_MAIN);
                    lv_obj_set_style_text_font(moHdr, &lv_font_montserrat_10, LV_PART_MAIN);
                    lv_obj_set_style_pad_bottom(moHdr, 2, LV_PART_MAIN);

                    lv_obj_t* wdRow = lv_obj_create(heroCalHost_);
                    lv_obj_set_size(wdRow, LV_PCT(100), 13);
                    lv_obj_set_style_bg_opa(wdRow, LV_OPA_TRANSP, LV_PART_MAIN);
                    lv_obj_set_style_border_width(wdRow, 0, LV_PART_MAIN);
                    lv_obj_set_style_pad_all(wdRow, 0, LV_PART_MAIN);
                    lv_obj_set_flex_flow(wdRow, LV_FLEX_FLOW_ROW);
                    lv_obj_set_flex_align(wdRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                          LV_FLEX_ALIGN_CENTER);
                    lv_obj_set_scrollable(wdRow, false);
                    static constexpr const char* kWd[7] = {"M", "T", "W", "T", "F", "S", "S"};
                    for (int i = 0; i < 7; ++i) {
                        lv_obj_t* wl = lv_label_create(wdRow);
                        lv_label_set_text(wl, kWd[i]);
                        lv_obj_set_width(wl, 19);
                        lv_obj_set_style_text_align(wl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
                        lv_obj_add_style(wl, theme_.LabelMuted(), LV_PART_MAIN);
                        lv_obj_set_style_text_font(wl, &lv_font_montserrat_10, LV_PART_MAIN);
                    }

                    const unsigned dim = core::DaysInMonth(y, m);
                    const uint8_t firstWd =
                        core::IsoWeekdayFromEpochDay(core::DaysFromCivil(y, m, 1U));
                    const int rows = (static_cast<int>(firstWd) + static_cast<int>(dim) + 6) / 7;
                    for (int r = 0; r < rows; ++r) {
                        lv_obj_t* row = lv_obj_create(heroCalHost_);
                        lv_obj_set_size(row, LV_PCT(100), 20);
                        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
                        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
                        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
                        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
                        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN,
                                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
                        lv_obj_set_scrollable(row, false);
                        for (int c = 0; c < 7; ++c) {
                            const int day = r * 7 + c - static_cast<int>(firstWd) + 1;
                            lv_obj_t* dot = lv_obj_create(row);
                            lv_obj_set_size(dot, 19, 19);
                            lv_obj_set_style_pad_all(dot, 0, LV_PART_MAIN);
                            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
                            lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
                            lv_obj_set_scrollable(dot, false);
                            if (day < 1 || day > static_cast<int>(dim)) {
                                lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, LV_PART_MAIN);
                                continue;
                            }
                            const bool gym = (mask & (1U << static_cast<unsigned>(day - 1))) != 0U;
                            lv_obj_set_style_bg_color(dot, lv_color_hex(0x0066CCU), LV_PART_MAIN);
                            lv_obj_set_style_bg_opa(
                                dot, static_cast<lv_opa_t>(gym ? LV_OPA_COVER : LV_OPA_TRANSP),
                                LV_PART_MAIN);
                            lv_obj_t* dl = lv_label_create(dot);
                            lv_label_set_text(dl, std::to_string(day).c_str());
                            lv_obj_set_style_text_color(
                                dl, lv_color_hex(gym ? 0xFFFFFFU : theme_.MutedHex()),
                                LV_PART_MAIN);
                            lv_obj_set_style_text_font(dl, &lv_font_montserrat_10, LV_PART_MAIN);
                            lv_obj_center(dl);
                        }
                    }
                }
            }
        }
    }


const std::vector<lv_obj_t*>& WorkoutLivePillInstance::Controls() const {
    static const std::vector<lv_obj_t*> kEmpty;
    if (previewMode_) return kEmpty;
    switch (mode_) {
        case Mode::Rest: return restControls_;
        case Mode::Active: return activeControls_;
        case Mode::Idle: return idleControls_;
    }
    return kEmpty;
}

void WorkoutLivePillInstance::SetAllControlsClickable(bool clickable) {
    controlsInteractive_ = clickable;
    auto setAll = [](const std::vector<lv_obj_t*>& list, bool en) {
        for (lv_obj_t* o : list) {
            if (o != nullptr) lv_obj_set_clickable(o, en);
        }
    };
    setAll(restControls_, false);
    setAll(activeControls_, false);
    setAll(idleControls_, false);
    if (!clickable || previewMode_) return;
    setAll(Controls(), true);
}

int16_t WorkoutLivePillInstance::EffectiveTzOffsetMin() const {
    if (settings_.clockTimezone == core::ClockTimezone::Local && getLocalTzOffset_) {
        return static_cast<int16_t>(getLocalTzOffset_() + settings_.clockManualOffsetMin);
    }
    return static_cast<int16_t>(core::ClockTimezoneOffsetMinutes(settings_.clockTimezone) +
                                settings_.clockManualOffsetMin);
}

uint16_t WorkoutLivePillInstance::CurrentRestStep() const {
    return (svc_ != nullptr) ? std::max<uint16_t>(1U, svc_->Prefs().restAdjustStepSec) : 5U;
}

WorkoutLivePillInstance::Mode WorkoutLivePillInstance::ComputeMode() const {
    if (svc_ == nullptr || !svc_->HasActiveSession()) return Mode::Idle;
    if (svc_->IsRestActive()) return Mode::Rest;
    return Mode::Active;
}

void WorkoutLivePillInstance::ApplyMode(Mode next, bool force) {
    if (!force && next == mode_) return;
    mode_ = next;
    lv_obj_set_hidden(restRow_, mode_ != Mode::Rest);
    lv_obj_set_hidden(activeRow_, mode_ != Mode::Active);
    lv_obj_set_hidden(idleRow_, mode_ != Mode::Idle);
    if (!force) ++controlsVersion_;
    SetAllControlsClickable(controlsInteractive_);
}

}  // namespace player::presentation::workout_slot
