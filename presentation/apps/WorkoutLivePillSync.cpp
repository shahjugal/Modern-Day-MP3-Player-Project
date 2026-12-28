#include "apps/WorkoutLivePillInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation::workout_slot {
namespace {

void BuildSetChip(lv_obj_t* host, const WorkbenchTheme& theme, const core::LoggedSet& loggedSet,
                  const bool useMetricUnits) {
    lv_obj_t* chip = lv_obj_create(host);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(chip, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(chip, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(chip, 3, LV_PART_MAIN);
    lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
    const uint32_t bgHex = loggedSet.completed
                               ? WorkbenchColors::kSuccess
                               : (theme.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt);
    lv_obj_set_style_bg_color(chip, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        chip,
        loggedSet.completed ? static_cast<lv_opa_t>(theme.IsLightMode() ? 26U : 46U)
                            : static_cast<lv_opa_t>(LV_OPA_COVER),
        LV_PART_MAIN);
    const uint32_t borderHex =
        loggedSet.completed
            ? (theme.IsLightMode() ? theme.SuccessTextHex() : WorkbenchColors::kSuccess)
            : theme.BorderHex();
    lv_obj_set_style_border_color(chip, lv_color_hex(borderHex), LV_PART_MAIN);
    lv_obj_set_scrollable(chip, false);

    lv_obj_t* label = lv_label_create(chip);
    const std::string text =
        (loggedSet.completed ? LV_SYMBOL_OK " " : "") +
        core::FormatDecimalClean(core::GramsToDisplay(loggedSet.weightG, useMetricUnits), 1) +
        "x" + std::to_string(loggedSet.reps);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_style_text_color(
        label, lv_color_hex(loggedSet.completed ? theme.SuccessTextHex() : theme.TextHex()),
        LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_10, LV_PART_MAIN);
}

void RebuildHeroSetChips(lv_obj_t* host, const WorkbenchTheme& theme,
                         const core::LoggedExercise& exercise, const bool useMetricUnits) {
    lv_obj_clean(host);
    const std::size_t visibleCount = std::min<std::size_t>(exercise.sets.size(), 6U);
    for (std::size_t setIndex = 0U; setIndex < visibleCount; ++setIndex) {
        BuildSetChip(host, theme, exercise.sets[setIndex], useMetricUnits);
    }
    if (exercise.sets.size() > 6U) {
        lv_obj_t* moreLabel = lv_label_create(host);
        lv_label_set_text(moreLabel, ("+" + std::to_string(exercise.sets.size() - 6U)).c_str());
        lv_obj_add_style(moreLabel, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(moreLabel, &lv_font_montserrat_10, LV_PART_MAIN);
    }
}

void BuildCalendarDayDot(lv_obj_t* row, const WorkbenchTheme& theme, const int dayNumber,
                         const unsigned daysInMonth, const uint32_t trainedMask) {
    lv_obj_t* dot = lv_obj_create(row);
    lv_obj_set_size(dot, 19, 19);
    lv_obj_set_style_pad_all(dot, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(dot, false);
    if (dayNumber < 1 || dayNumber > static_cast<int>(daysInMonth)) {
        lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, LV_PART_MAIN);
        return;
    }
    const bool trained = (trainedMask & (1U << static_cast<unsigned>(dayNumber - 1))) != 0U;
    lv_obj_set_style_bg_color(dot, lv_color_hex(0x0066CCU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dot, static_cast<lv_opa_t>(trained ? LV_OPA_COVER : LV_OPA_TRANSP),
                            LV_PART_MAIN);
    lv_obj_t* dayLabel = lv_label_create(dot);
    lv_label_set_text(dayLabel, std::to_string(dayNumber).c_str());
    lv_obj_set_style_text_color(dayLabel, lv_color_hex(trained ? 0xFFFFFFU : theme.MutedHex()),
                                LV_PART_MAIN);
    lv_obj_set_style_text_font(dayLabel, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(dayLabel);
}

void RebuildHeroCalendar(lv_obj_t* host, const WorkbenchTheme& theme, const int year,
                         const unsigned month, const uint32_t trainedMask) {
    lv_obj_clean(host);
    static constexpr std::array<const char*, 12> kMonths = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };
    lv_obj_t* monthHeader = lv_label_create(host);
    const std::string monthText =
        std::string((month >= 1U && month <= 12U) ? kMonths[month - 1U] : "Jan") + " " +
        std::to_string(year);
    lv_label_set_text(monthHeader, monthText.c_str());
    lv_obj_add_style(monthHeader, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(monthHeader, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(monthHeader, 2, LV_PART_MAIN);

    lv_obj_t* weekdayRow = lv_obj_create(host);
    lv_obj_set_size(weekdayRow, LV_PCT(100), 13);
    lv_obj_set_style_bg_opa(weekdayRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(weekdayRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(weekdayRow, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(weekdayRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(weekdayRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(weekdayRow, false);
    static constexpr std::array<const char*, 7> kWeekdays = {"M", "T", "W", "T", "F", "S", "S"};
    for (const char* dayLetter : kWeekdays) {
        lv_obj_t* letterLabel = lv_label_create(weekdayRow);
        lv_label_set_text(letterLabel, dayLetter);
        lv_obj_set_width(letterLabel, 19);
        lv_obj_set_style_text_align(letterLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_add_style(letterLabel, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(letterLabel, &lv_font_montserrat_10, LV_PART_MAIN);
    }

    const unsigned daysInMonth = core::DaysInMonth(year, month);
    const uint8_t firstWeekday = core::IsoWeekdayFromEpochDay(core::DaysFromCivil(year, month, 1U));
    const int rowCount = (static_cast<int>(firstWeekday) + static_cast<int>(daysInMonth) + 6) / 7;
    for (int rowIndex = 0; rowIndex < rowCount; ++rowIndex) {
        lv_obj_t* row = lv_obj_create(host);
        lv_obj_set_size(row, LV_PCT(100), 20);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        for (int colIndex = 0; colIndex < 7; ++colIndex) {
            const int dayNumber = rowIndex * 7 + colIndex - static_cast<int>(firstWeekday) + 1;
            BuildCalendarDayDot(row, theme, dayNumber, daysInMonth, trainedMask);
        }
    }
}

}  // namespace

WorkoutLivePillInstance::~WorkoutLivePillInstance() {
    for (PillActionBinding* binding : bindings_) {
        if (binding != nullptr) {
            binding->fn = nullptr;
        }
    }
}

void WorkoutLivePillInstance::Sync(const HomeTelemetrySnapshot*) {
    const Mode nextMode = ComputeMode();
    if (nextMode != mode_) {
        ApplyMode(nextMode, /*force=*/false);
    }
    const int16_t tzOffsetMin = EffectiveTzOffsetMin();
    const uint16_t step = CurrentRestStep();
    if (step != lastStep_) {
        lastStep_ = step;
        const bool isHero =
            (size_ == HomeSlotSize::WidgetMedium || size_ == HomeSlotSize::WidgetLarge);
        SetIfChanged(restMinusLbl_, "-" + std::to_string(step) + (isHero ? "s" : ""));
        SetIfChanged(restPlusLbl_, "+" + std::to_string(step) + (isHero ? "s" : ""));
    }
    if (svc_ == nullptr) {
        SetIfChanged(idleStreakLbl_, "0 wk streak");
        SetIfChanged(heroStreakLbl_, "0 wk streak");
        return;
    }

    if (mode_ == Mode::Rest) {
        std::string countdown = svc_->RestCountdownText();
        if (svc_->IsRestPaused()) {
            countdown += " (P)";
        }
        SetIfChanged(restTimeLbl_, countdown);
        lv_obj_set_style_text_color(
            restTimeLbl_,
            lv_color_hex(svc_->IsRestPaused() ? theme_.MutedHex() : theme_.AccentTextHex()),
            LV_PART_MAIN);
        SetIfChanged(restExLbl_, ActiveExerciseTag(*svc_));
        SetIfChanged(restHeroElapsed_, "Rest  |  " + svc_->ElapsedClockHhMmSs());
        const auto& checkpoint = svc_->Active();
        if (!checkpoint.session.exercises.empty() &&
            checkpoint.activeExerciseIdx < checkpoint.session.exercises.size()) {
            const auto& exercise = checkpoint.session.exercises[checkpoint.activeExerciseIdx];
            const std::size_t currentSet =
                std::min(checkpoint.activeSetIdx + 1U, exercise.sets.size());
            SetIfChanged(restSetBadgeLbl_, "Set " + std::to_string(currentSet) + "/" +
                                               std::to_string(exercise.sets.size()));
        }
        if (restArc_ != nullptr) {
            const uint32_t durationMs = std::max<uint32_t>(1U, svc_->RestDurationMs());
            const uint32_t remainingMs = std::min(svc_->RestRemainingMs(), durationMs);
            lv_arc_set_value(restArc_, static_cast<int32_t>(
                                           (static_cast<uint64_t>(remainingMs) * 1000ULL) /
                                           durationMs));
        }
        return;
    }

    if (mode_ == Mode::Active) {
        const bool paused = svc_->Active().paused;
        SetIfChanged(activeElapsedLbl_, (paused ? "Paused  |  " : "") + svc_->ElapsedClockHhMmSs());
        if (activeElapsedLbl_ != nullptr) {
            lv_obj_set_style_text_color(
                activeElapsedLbl_,
                lv_color_hex(paused ? theme_.MutedHex() : theme_.SuccessTextHex()), LV_PART_MAIN);
        }
        SetIfChanged(activeExLbl_, ActiveExerciseTag(*svc_));
        const MediaIcon pauseIcon = paused ? MediaIcon::Play : MediaIcon::Pause;
        if (pillPauseImg_ != nullptr && paused != lastPaused_) {
            SetMediaIcon(pillPauseImg_, pauseIcon, theme_.OnAccentTextHex());
        }
        if (heroPauseImg_ != nullptr && paused != lastPaused_) {
            SetMediaIcon(heroPauseImg_, pauseIcon, theme_.OnAccentTextHex());
        }
        lastPaused_ = paused;

        const auto& checkpoint = svc_->Active();
        const bool hasExercise = heroSetChipsHost_ != nullptr &&
                                 !checkpoint.session.exercises.empty() &&
                                 checkpoint.activeExerciseIdx < checkpoint.session.exercises.size();
        if (!hasExercise) {
            return;
        }
        const auto& exercise = checkpoint.session.exercises[checkpoint.activeExerciseIdx];
        const std::size_t doneCount = static_cast<std::size_t>(std::count_if(
            exercise.sets.begin(), exercise.sets.end(),
            [](const core::LoggedSet& loggedSet) { return loggedSet.completed; }));
        SetIfChanged(activeSubLbl_,
                     std::to_string(doneCount) + " of " + std::to_string(exercise.sets.size()) +
                         " sets logged  |  " + svc_->LastSessionHint(exercise.exerciseId));
        if (const auto* pr = svc_->FindPr(exercise.exerciseId)) {
            SetIfChanged(heroPrLbl_, "Best: " + core::FormatWeight(pr->bestWeightG,
                                                                   svc_->Prefs().useMetricUnits,
                                                                   exercise.type));
        } else {
            SetIfChanged(heroPrLbl_, "First logged session");
        }
        const std::size_t chipsSig =
            exercise.sets.size() * 1000U + doneCount * 10U + checkpoint.activeExerciseIdx +
            (theme_.IsLightMode() ? 500000U : 0U) + ((theme_.AccentHex() & 0xFFU) * 1000000U);
        if (chipsSig != lastChipsSig_) {
            lastChipsSig_ = chipsSig;
            RebuildHeroSetChips(heroSetChipsHost_, theme_, exercise, svc_->Prefs().useMetricUnits);
        }
        return;
    }

    const uint32_t streakWeeks = svc_->ComputeWeeklyStreak(tzOffsetMin);
    const std::string streakText = std::to_string(streakWeeks) + " wk streak";
    SetIfChanged(idleStreakLbl_, streakText);
    SetIfChanged(heroStreakLbl_, streakText);
    if (heroWeekLbl_ != nullptr) {
        const uint32_t weekCount = svc_->WorkoutsThisWeek(tzOffsetMin);
        SetIfChanged(heroWeekLbl_,
                     std::to_string(weekCount) + (weekCount == 1U ? " session" : " sessions"));
    }
    if (heroLastLbl_ != nullptr) {
        SetIfChanged(heroLastLbl_,
                     svc_->History().empty() ? "None yet" : svc_->History().front().title);
    }
    if (heroCalHost_ == nullptr) {
        return;
    }
    const auto now = svc_->CurrentWallClock();
    int year = 2026;
    unsigned month = 12U;
    unsigned day = 1U;
    if (now.hasWallClock && now.epochSecUtc > 0U) {
        core::CivilFromDays(core::LocalEpochDay(now.epochSecUtc, tzOffsetMin), year, month, day);
    }
    const uint32_t trainedMask = svc_->CompletedDaysInMonth(year, month, tzOffsetMin);
    const uint32_t calSig = (static_cast<uint32_t>(year) << 16U) ^
                            (static_cast<uint32_t>(month) << 8U) ^ trainedMask ^
                            (theme_.IsLightMode() ? 0x80000000U : 0U);
    if (calSig != lastCalSig_) {
        lastCalSig_ = calSig;
        RebuildHeroCalendar(heroCalHost_, theme_, year, month, trainedMask);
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

void WorkoutLivePillInstance::SetAllControlsClickable(const bool clickable) {
    controlsInteractive_ = clickable;
    auto setListClickable = [](const std::vector<lv_obj_t*>& controls, const bool enabled) {
        for (lv_obj_t* obj : controls) {
            if (obj != nullptr) lv_obj_set_clickable(obj, enabled);
        }
    };
    setListClickable(restControls_, false);
    setListClickable(activeControls_, false);
    setListClickable(idleControls_, false);
    if (!clickable || previewMode_) return;
    setListClickable(Controls(), true);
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

void WorkoutLivePillInstance::ApplyMode(const Mode nextMode, const bool force) {
    if (!force && nextMode == mode_) return;
    mode_ = nextMode;
    lv_obj_set_hidden(restRow_, mode_ != Mode::Rest);
    lv_obj_set_hidden(activeRow_, mode_ != Mode::Active);
    lv_obj_set_hidden(idleRow_, mode_ != Mode::Idle);
    if (!force) ++controlsVersion_;
    SetAllControlsClickable(controlsInteractive_);
}

}  // namespace player::presentation::workout_slot
