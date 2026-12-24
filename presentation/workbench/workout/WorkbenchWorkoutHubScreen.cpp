#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

const char* MonthShortName(unsigned month) {
    static constexpr std::array<const char*, 12> kMonths = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };
    return (month >= 1U && month <= 12U) ? kMonths[month - 1U] : "Jan";
}

class WorkbenchWorkoutHubScreen final : public IScreen {
public:
    WorkbenchWorkoutHubScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                              WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme),
          settings_(uiCtx.settingsState),
          getLocalTzOffset_(uiCtx.getLocalTzOffsetMin),
          service_(service),
          callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutHubScreen() override { DestroyView(); }

    std::string Title() const override { return "Workout"; }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        monthsBack_ = 0;
        pendingCalFocus_ = CalFocus::None;
        pendingRebuild_ = false;
        pendingNav_ = false;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        service_.RefreshStorageWarnings();
        Populate();
    }

    void DestroyView() override {
        focusables_.clear();
        resumeSubLbl_ = nullptr;
        calPrevBtn_ = nullptr;
        calNextBtn_ = nullptr;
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
        if (root_ == nullptr) {
            return;
        }
        if (pendingNav_) {
            pendingNav_ = false;
            const WorkoutRoute r = pendingRoute_;
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(r);
            }
            return;
        }
        const int64_t curDay = CurrentLocalDay();
        const bool curCorrupt = service_.CorruptCheckpointQuarantined();
        const bool curFlash = service_.IsFlashWarning();
        if (pendingRebuild_ || lastActive_ != service_.HasActiveSession() ||
            lastUnsaved_ != service_.SaveFailed() ||
            lastHistoryCount_ != service_.History().size() ||
            lastCorrupt_ != curCorrupt || lastFlash_ != curFlash || lastLocalDay_ != curDay) {
            if (lastLocalDay_ != curDay) {
                monthsBack_ = 0;
            }
            pendingRebuild_ = false;
            const std::size_t f = FocusIndex();
            Populate();
            if (pendingCalFocus_ == CalFocus::Prev) {
                if (calPrevBtn_ != nullptr && group_ != nullptr) {
                    lv_group_focus_obj(calPrevBtn_);
                } else if (calNextBtn_ != nullptr && group_ != nullptr) {
                    lv_group_focus_obj(calNextBtn_);
                }
            } else if (pendingCalFocus_ == CalFocus::Next) {
                if (calNextBtn_ != nullptr && group_ != nullptr) {
                    lv_group_focus_obj(calNextBtn_);
                } else if (calPrevBtn_ != nullptr && group_ != nullptr) {
                    lv_group_focus_obj(calPrevBtn_);
                }
            } else {
                SetFocusIndex(f);
            }
            pendingCalFocus_ = CalFocus::None;
            return;
        }
        if (resumeSubLbl_ != nullptr && service_.HasActiveSession()) {
            const std::string txt = service_.ElapsedClockHhMmSs();
            const char* cur = lv_label_get_text(resumeSubLbl_);
            if (cur == nullptr || txt != cur) {
                lv_label_set_text(resumeSubLbl_, txt.c_str());
            }
        }
    }

private:
    int16_t EffectiveTzOffsetMin() const {
        if (settings_.clockTimezone == core::ClockTimezone::Local && getLocalTzOffset_) {
            return static_cast<int16_t>(getLocalTzOffset_() + settings_.clockManualOffsetMin);
        }
        return static_cast<int16_t>(core::ClockTimezoneOffsetMinutes(settings_.clockTimezone) +
                                    settings_.clockManualOffsetMin);
    }

    int64_t CurrentLocalDay() const {
        const auto now = service_.CurrentWallClock();
        if (!now.hasWallClock || now.epochSecUtc == 0U) {
            return -1;
        }
        return core::LocalEpochDay(now.epochSecUtc, EffectiveTzOffsetMin());
    }

    void QueueNav(WorkoutRoute r) {
        pendingRoute_ = r;
        pendingNav_ = true;
    }

    lv_obj_t* MakeHubBtn(lv_obj_t* parent, MediaIcon icon, const char* label, bool disabled,
                         bool isQvga, bool isWide, std::function<void()> onClick) {
        lv_obj_t* btn = lv_button_create(parent);
        lv_obj_set_size(btn, LV_PCT(100), 0);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_style_min_height(btn, isQvga ? 28 : 34, LV_PART_MAIN);
        lv_obj_set_style_radius(btn, isWide ? 10 : 7, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(btn, isQvga ? 6 : (isWide ? 12 : 8), LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(btn, isQvga ? 5 : 8, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scroll_on_focus(btn, true);

        lv_obj_add_style(btn, theme_.ContentCard(), LV_PART_MAIN);
        if (disabled) {
            // LVGL v9.6.1 lacks rounded dashed borders; use faint solid border + muted ink.
            lv_obj_set_style_bg_opa(btn, theme_.IsLightMode() ? 140U : 90U, LV_PART_MAIN);
            lv_obj_set_style_border_opa(btn, 55U, LV_PART_MAIN);
            lv_obj_set_clickable(btn, false);
            lv_obj_add_state(btn, LV_STATE_DISABLED);
        } else {
            theme_.ApplyFocusable(btn);
        }

        const uint32_t icHex = disabled ? theme_.MutedHex() : theme_.AccentTextHex();
        CreateMediaIcon(btn, icon, icHex, isQvga ? 12 : (isWide ? 16 : 14));

        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, label);
        lv_obj_set_flex_grow(lbl, 1);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_color(
            lbl, lv_color_hex(disabled ? theme_.MutedHex() : theme_.TextHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(
            lbl, theme_.ScaleFont(isWide ? &lv_font_montserrat_14 : &lv_font_montserrat_10),
            LV_PART_MAIN);

        if (!disabled) {
            BindClick(btn, std::move(onClick));
            focusables_.push_back(btn);
        }
        return btn;
    }

    void Populate() {
        focusables_.clear();
        resumeSubLbl_ = nullptr;
        calPrevBtn_ = nullptr;
        calNextBtn_ = nullptr;
        lv_obj_clean(root_);

        const bool hasActive = service_.HasActiveSession();
        const int16_t tzOff = EffectiveTzOffsetMin();
        const auto now = service_.CurrentWallClock();
        lastActive_ = hasActive;
        lastUnsaved_ = service_.SaveFailed();
        lastHistoryCount_ = service_.History().size();
        lastCorrupt_ = service_.CorruptCheckpointQuarantined();
        lastFlash_ = service_.IsFlashWarning();
        lastLocalDay_ = CurrentLocalDay();

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, isQvga ? 6 : (isWide ? 14 : 8), LV_PART_MAIN);
        lv_obj_set_style_pad_row(root_, isQvga ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root_, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_scrollable(root_, false);

        // Collapse warnings to at most 1 compact prioritized strip so QVGA 40/60 never crushes.
        if (lastUnsaved_) {
            MakeBannerCard(root_, theme_,
                           "UNSAVED: Internal flash write failed. Live workout kept in RAM.",
                           theme_.DangerTextHex());
        } else if (lastCorrupt_) {
            lv_obj_t* row = MakeRow(root_, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
            lv_obj_t* card = MakeBannerCard(row, theme_, "Corrupt checkpoint quarantined.",
                                            theme_.WarningTextHex());
            lv_obj_set_width(card, 0);
            lv_obj_set_flex_grow(card, 1);
            MakePillBtn(row, theme_, "Dismiss", false, false, [this]() {
                service_.DismissCorruptNotice();
                pendingRebuild_ = true;
            }, focusables_, true);
        } else if (lastFlash_) {
            MakeBannerCard(root_, theme_, "Flash >85% full. Export backups in Settings.",
                           theme_.WarningTextHex());
        } else if (service_.IsSessionCountWarning()) {
            MakeBannerCard(root_, theme_, "Approaching 500 workouts. Export backup in Settings.",
                           theme_.WarningTextHex());
        }

        // Main 40% / 60% Hub Split
        lv_obj_t* body = MakeRow(root_, isQvga ? 6 : (isWide ? 14 : 8), LV_FLEX_ALIGN_START);
        lv_obj_set_width(body, LV_PCT(100));
        lv_obj_set_flex_grow(body, 1);
        lv_obj_set_height(body, 0);
        lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

        // Left 40% (scrollable safeguard for QVGA active + Large Text)
        lv_obj_t* leftCol = MakeCol(body, isQvga ? 4 : (isWide ? 8 : 5));
        lv_obj_set_size(leftCol, LV_PCT(40), LV_PCT(100));
        lv_obj_set_scroll_dir(leftCol, LV_DIR_VER);
        EnableAutoFadeScrollbar(leftCol, theme_.IsLightMode());

        if (hasActive) {
            lv_obj_t* resBtn = lv_button_create(leftCol);
            lv_obj_set_size(resBtn, LV_PCT(100), 0);
            lv_obj_set_flex_grow(resBtn, 1);
            lv_obj_set_style_min_height(resBtn, isQvga ? 34 : 42, LV_PART_MAIN);
            lv_obj_set_style_radius(resBtn, isWide ? 10 : 7, LV_PART_MAIN);
            lv_obj_set_style_bg_color(resBtn, lv_color_hex(WorkbenchColors::kSuccess),
                                      LV_PART_MAIN);
            lv_obj_set_style_bg_opa(resBtn, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(resBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(resBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(resBtn, isQvga ? 6 : 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(resBtn, 2, LV_PART_MAIN);
            lv_obj_set_style_pad_row(resBtn, 1, LV_PART_MAIN);
            lv_obj_set_flex_flow(resBtn, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(resBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_scroll_on_focus(resBtn, true);
            theme_.ApplyInsetFocusRing(resBtn, 0x052E16U);

            lv_obj_t* rTop = MakeRow(resBtn, 4, LV_FLEX_ALIGN_START);
            CreateMediaIcon(rTop, MediaIcon::Play, 0x052E16U, isQvga ? 10 : 12);
            lv_obj_t* rLbl = lv_label_create(rTop);
            lv_label_set_text(rLbl, "Resume Active");
            lv_label_set_long_mode(rLbl, LV_LABEL_LONG_DOT);
            lv_obj_set_flex_grow(rLbl, 1);
            lv_obj_set_style_text_color(rLbl, lv_color_hex(0x052E16U), LV_PART_MAIN);
            lv_obj_set_style_text_font(
                rLbl, theme_.ScaleFont(isWide ? &lv_font_montserrat_12 : &lv_font_montserrat_10),
                LV_PART_MAIN);

            resumeSubLbl_ = lv_label_create(resBtn);
            lv_label_set_text(resumeSubLbl_, service_.ElapsedClockHhMmSs().c_str());
            lv_obj_set_style_text_color(resumeSubLbl_, lv_color_hex(0x052E16U), LV_PART_MAIN);
            lv_obj_set_style_text_font(resumeSubLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

            BindClick(resBtn, [this]() { QueueNav(WorkoutRoute::Active); });
            focusables_.push_back(resBtn);
        }

        MakeHubBtn(leftCol, MediaIcon::QueueList, "Start Routine", hasActive, isQvga, isWide,
                   [this]() { QueueNav(WorkoutRoute::Routines); });
        MakeHubBtn(leftCol, MediaIcon::Plus, "Create Routine", false, isQvga, isWide,
                   [this]() { QueueNav(WorkoutRoute::CreateRoutine); });
        MakeHubBtn(leftCol, MediaIcon::Dumbbell, "Start Empty", hasActive, isQvga, isWide,
                   [this]() {
                       if (service_.StartEmptyWorkout()) {
                           QueueNav(WorkoutRoute::Active);
                       }
                   });
        MakeHubBtn(leftCol, MediaIcon::Book, "Exercise Library", false, isQvga, isWide,
                   [this]() { QueueNav(WorkoutRoute::Exercises); });

        // Right 60%: Calendar + Flame Weekly Streak + Workout History
        lv_obj_t* rightCol = MakeCol(body, isQvga ? 4 : (isWide ? 10 : 6));
        lv_obj_set_size(rightCol, 0, LV_PCT(100));
        lv_obj_set_flex_grow(rightCol, 1);

        // Calendar Card (top ~65%) — browse current month back up to 11 prior months (12 total).
        static constexpr int kMaxMonthsBack = 11;
        monthsBack_ = std::clamp(monthsBack_, 0, kMaxMonthsBack);
        int curYear = 2026;
        unsigned curMonth = 12U;
        unsigned todayDay = 0U;
        if (now.hasWallClock && now.epochSecUtc > 0U) {
            unsigned d = 1U;
            core::CivilFromDays(core::LocalEpochDay(now.epochSecUtc, tzOff), curYear, curMonth, d);
            todayDay = d;
        }
        int calYear = curYear;
        unsigned calMonth = curMonth;
        ShiftMonthBack(curYear, curMonth, monthsBack_, calYear, calMonth);
        const bool canPrev = (monthsBack_ < kMaxMonthsBack);
        const bool canNext = (monthsBack_ > 0);
        const unsigned visibleToday = (monthsBack_ == 0) ? todayDay : 0U;

        const unsigned daysInMo = core::DaysInMonth(calYear, calMonth);
        const uint8_t firstWd =
            core::IsoWeekdayFromEpochDay(core::DaysFromCivil(calYear, calMonth, 1U));
        const uint32_t gymMask = service_.CompletedDaysInMonth(calYear, calMonth, tzOff);
        unsigned gymCount = 0U;
        for (unsigned d = 1U; d <= daysInMo; ++d) {
            if ((gymMask & (1U << (d - 1U))) != 0U) ++gymCount;
        }

        lv_obj_t* calCard = lv_obj_create(rightCol);
        lv_obj_add_style(calCard, theme_.ContentCard(), LV_PART_MAIN);
        lv_obj_set_size(calCard, LV_PCT(100), 0);
        lv_obj_set_flex_grow(calCard, 1);
        lv_obj_set_style_pad_hor(calCard, isQvga ? 5 : (isWide ? 14 : 8), LV_PART_MAIN);
        lv_obj_set_style_pad_ver(calCard, isQvga ? 4 : (isWide ? 10 : 6), LV_PART_MAIN);
        lv_obj_set_style_pad_row(calCard, isQvga ? 1 : 3, LV_PART_MAIN);
        lv_obj_set_flex_flow(calCard, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(calCard, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(calCard, false);

        lv_obj_t* calHdr = MakeRow(calCard, 4, LV_FLEX_ALIGN_SPACE_BETWEEN);
        lv_obj_t* navCluster = MakeRow(calHdr, isQvga ? 3 : 5, LV_FLEX_ALIGN_START);
        lv_obj_set_width(navCluster, LV_SIZE_CONTENT);

        auto makeCalNavBtn = [&](MediaIcon icon, bool enabled, bool isPrev) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(navCluster);
            const int32_t sz = isQvga ? 18 : (isWide ? 24 : 20);
            lv_obj_set_size(btn, sz, isQvga ? 16 : (isWide ? 22 : 18));
            lv_obj_set_style_radius(btn, 4, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_add_style(btn, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_t* ic = CreateMediaIcon(
                btn, icon, enabled ? theme_.TextHex() : theme_.MutedHex(),
                isQvga ? 9 : (isWide ? 12 : 10));
            lv_obj_center(ic);
            if (enabled) {
                theme_.ApplyFocusable(btn);
                BindClick(btn, [this, isPrev]() {
                    monthsBack_ = std::clamp(monthsBack_ + (isPrev ? 1 : -1), 0, kMaxMonthsBack);
                    pendingCalFocus_ = isPrev ? CalFocus::Prev : CalFocus::Next;
                    calAnimDir_ = isPrev ? -1 : 1;
                    pendingRebuild_ = true;
                });
                focusables_.push_back(btn);
                return btn;
            }
            lv_obj_set_clickable(btn, false);
            lv_obj_set_style_opa(btn, 90U, LV_PART_MAIN);
            return nullptr;
        };

        calPrevBtn_ = makeCalNavBtn(MediaIcon::ChevronLeft, canPrev, true);
        const std::string moTitle =
            std::string(MonthShortName(calMonth)) + " " + std::to_string(calYear);
        MakeLabel(navCluster, moTitle.c_str(), theme_.LabelPrimary(),
                  isWide ? &lv_font_montserrat_12 : &lv_font_montserrat_10);
        calNextBtn_ = makeCalNavBtn(MediaIcon::ChevronRight, canNext, false);

        const std::string gymTxt = std::to_string(gymCount) + (gymCount == 1U ? " day" : " days");
        MakeLabel(calHdr, gymTxt.c_str(), theme_.LabelMuted(), &lv_font_montserrat_10);

        // Date grid host slides subtly horizontally on < / > month switch while header stays pinned.
        lv_obj_t* calGridHost = MakeCol(calCard, isQvga ? 1 : 3, LV_FLEX_ALIGN_SPACE_BETWEEN,
                                        LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(calGridHost, LV_PCT(100), 0);
        lv_obj_set_flex_grow(calGridHost, 1);

        // Weekday labels M..S (exact same width as day circles so columns align pixel-perfect)
        const int32_t dotSz = isQvga ? 15 : (isWide ? 26 : 19);
        static constexpr const char* kWd[7] = {"M", "T", "W", "T", "F", "S", "S"};
        lv_obj_t* wdRow = MakeRow(calGridHost, 0, LV_FLEX_ALIGN_SPACE_BETWEEN);
        for (int i = 0; i < 7; ++i) {
            lv_obj_t* w = lv_label_create(wdRow);
            lv_label_set_text(w, kWd[i]);
            lv_obj_set_width(w, dotSz);
            lv_obj_set_style_text_align(w, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_obj_add_style(w, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(w, &lv_font_montserrat_10, LV_PART_MAIN);
        }

        // Up to 6 rows (covers 31-day months starting on Sunday without clipping).
        const int totalCells = static_cast<int>(firstWd) + static_cast<int>(daysInMo);
        const int numRows = (totalCells + 6) / 7;
        for (int r = 0; r < numRows; ++r) {
            lv_obj_t* wkRow = MakeRow(calGridHost, 0, LV_FLEX_ALIGN_SPACE_BETWEEN);
            for (int c = 0; c < 7; ++c) {
                const int dayNum = r * 7 + c - static_cast<int>(firstWd) + 1;
                lv_obj_t* cell = lv_obj_create(wkRow);
                lv_obj_set_size(cell, dotSz, dotSz);
                lv_obj_set_style_pad_all(cell, 0, LV_PART_MAIN);
                lv_obj_set_style_radius(cell, LV_RADIUS_CIRCLE, LV_PART_MAIN);
                lv_obj_set_scrollable(cell, false);
                lv_obj_set_clickable(cell, false);

                if (dayNum < 1 || dayNum > static_cast<int>(daysInMo)) {
                    lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, LV_PART_MAIN);
                    lv_obj_set_style_border_width(cell, 0, LV_PART_MAIN);
                    continue;
                }
                const bool isGym =
                    (gymMask & (1U << static_cast<unsigned>(dayNum - 1))) != 0U;
                const bool isToday =
                    (visibleToday > 0U && dayNum == static_cast<int>(visibleToday));
                lv_obj_set_style_bg_color(cell, lv_color_hex(0x0066CCU), LV_PART_MAIN);
                lv_obj_set_style_bg_opa(
                    cell, static_cast<lv_opa_t>(isGym ? LV_OPA_COVER : LV_OPA_TRANSP),
                    LV_PART_MAIN);
                if (isToday) {
                    const uint32_t todayRingHex =
                        isGym ? (theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU)
                              : (theme_.IsLightMode() ? theme_.AccentTextHex()
                                                      : theme_.AccentHex());
                    lv_obj_set_style_border_width(cell, isGym ? 2 : 1, LV_PART_MAIN);
                    lv_obj_set_style_border_color(cell, lv_color_hex(todayRingHex), LV_PART_MAIN);
                    lv_obj_set_style_border_opa(cell, LV_OPA_COVER, LV_PART_MAIN);
                } else {
                    lv_obj_set_style_border_width(cell, 0, LV_PART_MAIN);
                }

                lv_obj_t* dl = lv_label_create(cell);
                lv_label_set_text(dl, std::to_string(dayNum).c_str());
                lv_obj_set_style_text_color(
                    dl, lv_color_hex(isGym ? 0xFFFFFFU : (isToday ? theme_.TextHex()
                                                                  : theme_.MutedHex())),
                    LV_PART_MAIN);
                lv_obj_set_style_text_font(dl, &lv_font_montserrat_10, LV_PART_MAIN);
                lv_obj_center(dl);
            }
        }
        if (calAnimDir_ != 0) {
            motion::SlideInX(calGridHost, calAnimDir_ * 26, motion::kCalendarSlideMs);
            calAnimDir_ = 0;
        }

        // Streak Row (middle ~10%)
        const uint32_t streakWks = service_.ComputeWeeklyStreak(tzOff);
        lv_obj_t* streakCard = lv_obj_create(rightCol);
        lv_obj_add_style(streakCard, theme_.ContentCard(), LV_PART_MAIN);
        lv_obj_set_size(streakCard, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(streakCard, isQvga ? 7 : 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(streakCard, isQvga ? 4 : 7, LV_PART_MAIN);
        lv_obj_set_style_pad_column(streakCard, 5, LV_PART_MAIN);
        lv_obj_set_flex_flow(streakCard, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(streakCard, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(streakCard, false);

        lv_obj_t* sLeft = MakeRow(streakCard, 5, LV_FLEX_ALIGN_START);
        lv_obj_set_width(sLeft, LV_SIZE_CONTENT);
        CreateMediaIcon(sLeft, MediaIcon::Flame,
                        theme_.IsLightMode() ? 0xEA580CU : 0xFF7A1AU, isQvga ? 12 : 16);
        const std::string streakTxt = std::to_string(streakWks) + " wk streak";
        MakeLabel(sLeft, streakTxt.c_str(), theme_.LabelPrimary(),
                  isWide ? &lv_font_montserrat_12 : &lv_font_montserrat_10);
        MakeLabel(streakCard, "Mon-Sun", theme_.LabelMuted(), &lv_font_montserrat_10);

        // Workout History Button (bottom ~20%)
        lv_obj_t* histBtn = lv_button_create(rightCol);
        lv_obj_add_style(histBtn, theme_.ContentCard(), LV_PART_MAIN);
        theme_.ApplyFocusable(histBtn);
        lv_obj_set_size(histBtn, LV_PCT(100), isQvga ? 28 : (isWide ? 42 : 34));
        lv_obj_set_style_radius(histBtn, isWide ? 10 : 7, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(histBtn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_column(histBtn, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(histBtn, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(histBtn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(histBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        CreateMediaIcon(histBtn, MediaIcon::History, theme_.AccentTextHex(), isQvga ? 12 : 15);
        lv_obj_t* hLbl = lv_label_create(histBtn);
        lv_label_set_text(hLbl, "Workout History");
        lv_obj_add_style(hLbl, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(
            hLbl, theme_.ScaleFont(isWide ? &lv_font_montserrat_14 : &lv_font_montserrat_10),
            LV_PART_MAIN);
        BindClick(histBtn, [this]() { QueueNav(WorkoutRoute::History); });
        focusables_.push_back(histBtn);

        ReplaceGroup(group_, focusables_);
        SetFocusIndex(savedFocus_);
    }

    enum class CalFocus : uint8_t { None, Prev, Next };

    static void ShiftMonthBack(int curYear, unsigned curMonth, int back,
                               int& outYear, unsigned& outMonth) {
        const int total = curYear * 12 + static_cast<int>(curMonth - 1U) - back;
        outYear = (total >= 0) ? (total / 12) : ((total - 11) / 12);
        outMonth = static_cast<unsigned>(total - outYear * 12) + 1U;
    }

    WorkbenchTheme& theme_;
    const SettingsViewState& settings_;
    std::function<int16_t()> getLocalTzOffset_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    lv_obj_t* resumeSubLbl_ = nullptr;
    lv_obj_t* calPrevBtn_ = nullptr;
    lv_obj_t* calNextBtn_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    int monthsBack_ = 0;
    int8_t calAnimDir_ = 0;
    CalFocus pendingCalFocus_ = CalFocus::None;
    bool pendingRebuild_ = false;
    bool pendingNav_ = false;
    WorkoutRoute pendingRoute_ = WorkoutRoute::Hub;
    bool lastActive_ = false;
    bool lastUnsaved_ = false;
    bool lastCorrupt_ = false;
    bool lastFlash_ = false;
    std::size_t lastHistoryCount_ = 0U;
    int64_t lastLocalDay_ = -1;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHubScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutHubScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
