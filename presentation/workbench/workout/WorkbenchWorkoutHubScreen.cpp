#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

class WorkbenchWorkoutHubScreen final : public IScreen {
public:
    WorkbenchWorkoutHubScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                              WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme), service_(service), callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutHubScreen() override { DestroyView(); }

    std::string Title() const override { return "Workout"; }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        confirmDiscard_ = false;
        pendingRebuild_ = false;
        pendingNav_ = false;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        service_.RefreshStorageWarnings();
        Populate();
    }

    void DestroyView() override {
        focusables_.clear();
        activeClockLbl_ = nullptr;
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
        if (confirmDiscard_) {
            confirmDiscard_ = false;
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
        if (pendingNav_) {
            pendingNav_ = false;
            const WorkoutRoute r = pendingRoute_;
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(r);
            }
            return;
        }
        if (pendingRebuild_ || lastActive_ != service_.HasActiveSession() ||
            lastUnsaved_ != service_.SaveFailed() ||
            lastHistoryCount_ != service_.History().size()) {
            pendingRebuild_ = false;
            const std::size_t f = FocusIndex();
            Populate();
            SetFocusIndex(f);
            return;
        }
        if (activeClockLbl_ != nullptr && service_.HasActiveSession()) {
            std::string txt = service_.ElapsedClockText();
            if (service_.IsRestActive()) {
                txt += "  |  Rest " + service_.RestCountdownText();
            }
            const char* cur = lv_label_get_text(activeClockLbl_);
            if (cur == nullptr || txt != cur) {
                lv_label_set_text(activeClockLbl_, txt.c_str());
            }
        }
    }

private:
    void QueueNav(WorkoutRoute r) {
        pendingRoute_ = r;
        pendingNav_ = true;
    }

    void Populate() {
        focusables_.clear();
        activeClockLbl_ = nullptr;
        lv_obj_clean(root_);

        lastActive_ = service_.HasActiveSession();
        lastUnsaved_ = service_.SaveFailed();
        lastHistoryCount_ = service_.History().size();

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isStd = (profile_.layoutClass == core::LayoutClass::Standard);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        lv_obj_t* bannerHost = root_;
        lv_obj_t* heroHost = root_;
        lv_obj_t* actionsHost = root_;

        if (isWide) {
            lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
            lv_obj_set_style_pad_all(root_, 16, LV_PART_MAIN);
            lv_obj_set_style_pad_column(root_, 16, LV_PART_MAIN);
            lv_obj_set_style_pad_row(root_, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_scrollable(root_, false);

            lv_obj_t* leftCol = MakeCol(root_, 10);
            lv_obj_set_size(leftCol, LV_PCT(44), LV_PCT(100));
            lv_obj_set_scroll_dir(leftCol, LV_DIR_VER);
            EnableAutoFadeScrollbar(leftCol, theme_.IsLightMode());

            lv_obj_t* rightCol = MakeCol(root_, 8);
            lv_obj_set_height(rightCol, LV_PCT(100));
            lv_obj_set_flex_grow(rightCol, 1);
            lv_obj_set_scroll_dir(rightCol, LV_DIR_VER);
            EnableAutoFadeScrollbar(rightCol, theme_.IsLightMode());

            bannerHost = leftCol;
            heroHost = leftCol;
            actionsHost = rightCol;
        } else {
            MakeScrollBody(root_, theme_, isQvga ? 6 : (isStd ? 8 : 12),
                           isQvga ? 5 : (isStd ? 6 : 8));
        }

        if (service_.CorruptCheckpointQuarantined()) {
            lv_obj_t* card = MakeBannerCard(
                bannerHost, theme_, "Corrupt session checkpoint was quarantined.",
                theme_.WarningTextHex());
            MakePillBtn(card, theme_, "Dismiss", false, false, [this]() {
                service_.DismissCorruptNotice();
                pendingRebuild_ = true;
            }, focusables_, true);
        }
        if (service_.SaveFailed()) {
            MakeBannerCard(
                bannerHost, theme_,
                "UNSAVED: Internal flash write failed. Live workout kept in RAM.",
                theme_.DangerTextHex());
        }
        if (service_.IsFlashWarning()) {
            MakeBannerCard(
                bannerHost, theme_,
                "Warning: Internal flash nearly full (>85%). Export backups to microSD.",
                theme_.WarningTextHex());
        } else if (service_.IsSessionCountWarning()) {
            MakeBannerCard(
                bannerHost, theme_,
                "Note: Approaching 500 stored workouts. Export backup to microSD.",
                theme_.WarningTextHex());
        }

        // Prominent Resume / Discard card whenever an active or recovered session exists.
        if (service_.HasActiveSession()) {
            lv_obj_t* card = lv_obj_create(heroHost);
            lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_style_border_color(card, lv_color_hex(AppBadgeColors::kWorkout),
                                          LV_PART_MAIN);
            lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(card, isQvga ? 7 : (isStd ? 8 : 12), LV_PART_MAIN);
            lv_obj_set_style_pad_row(card, isWide ? 10 : 6, LV_PART_MAIN);
            lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(card, false);

            lv_obj_t* top = MakeRow(card, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
            CreateMediaIcon(top, MediaIcon::Dumbbell, AppBadgeColors::kWorkout,
                            isWide ? 22 : 16);
            lv_obj_t* ttl = MakeLabel(
                top,
                service_.IsRecoveredSession() ? "Recovered Workout" : "Active Workout",
                theme_.LabelPrimary(),
                theme_.ScaleFont(isWide ? &lv_font_montserrat_16 : &lv_font_montserrat_12));
            lv_obj_set_flex_grow(ttl, 1);
            activeClockLbl_ = MakeLabel(
                top, service_.ElapsedClockText().c_str(), theme_.LabelAccent(),
                theme_.ScaleFont(isWide ? &lv_font_montserrat_12 : &lv_font_montserrat_10));

            lv_obj_t* btnRow = MakeRow(card, 6, LV_FLEX_ALIGN_START);
            MakePillBtn(btnRow, theme_, "Resume", true, false, [this]() {
                QueueNav(WorkoutRoute::Active);
            }, focusables_, isQvga);
            MakePillBtn(btnRow, theme_, confirmDiscard_ ? "Confirm Discard?" : "Discard",
                        false, confirmDiscard_, [this]() {
                            if (!confirmDiscard_) {
                                confirmDiscard_ = true;
                                pendingRebuild_ = true;
                            } else {
                                confirmDiscard_ = false;
                                service_.DiscardSession();
                                pendingRebuild_ = true;
                            }
                        }, focusables_, isQvga);
        } else {
            MakeActionRow(heroHost, theme_, "Quick Empty Workout", "Start",
                          theme_.SuccessTextHex(), [this]() {
                              if (service_.StartEmptyWorkout()) {
                                  QueueNav(WorkoutRoute::Active);
                              }
                          }, focusables_, isQvga || isStd);
        }

        if (isWide) {
            lv_obj_t* stats = lv_obj_create(heroHost);
            lv_obj_add_style(stats, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(stats, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(stats, 12, LV_PART_MAIN);
            lv_obj_set_style_pad_row(stats, 6, LV_PART_MAIN);
            lv_obj_set_flex_flow(stats, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(stats, false);
            MakeLabel(stats, "LIBRARY OVERVIEW", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            const std::string line1 =
                std::to_string(service_.Routines().size()) + " routines  |  " +
                std::to_string(service_.Exercises().size()) + " exercises";
            const std::string line2 =
                std::to_string(service_.History().size()) + " logged sessions  |  Unit: " +
                (service_.Prefs().useMetricUnits ? "kg" : "lb");
            MakeLabel(stats, line1.c_str(), theme_.LabelPrimary(),
                      theme_.ScaleFont(&lv_font_montserrat_12));
            MakeLabel(stats, line2.c_str(), theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_12));
        }

        struct HubItem {
            const char* label;
            std::string right;
            uint32_t rightHex;
            WorkoutRoute route;
        };
        // Workout settings live strictly in main Settings -> Workout (matching Music).
        const HubItem items[4] = {
            {"Routines", std::to_string(service_.Routines().size()), theme_.AccentTextHex(),
             WorkoutRoute::Routines},
            {"Exercises & PRs", std::to_string(service_.Exercises().size()), theme_.MutedHex(),
             WorkoutRoute::Exercises},
            {"History", std::to_string(service_.History().size()), theme_.MutedHex(),
             WorkoutRoute::History},
            {"Import / Export (SD)", "", theme_.MutedHex(), WorkoutRoute::Transfer},
        };

        if (isStd) {
            // Symmetric 2x2 action grid keeps all items cleanly above the fold on 480x320.
            for (std::size_t i = 0; i < 4; i += 2) {
                lv_obj_t* pair = MakeRow(actionsHost, 6, LV_FLEX_ALIGN_START);
                for (std::size_t j = i; j < i + 2; ++j) {
                    const WorkoutRoute r = items[j].route;
                    lv_obj_t* b = MakeActionRow(pair, theme_, items[j].label, items[j].right,
                                                items[j].rightHex,
                                                [this, r]() { QueueNav(r); }, focusables_, true);
                    lv_obj_set_width(b, 0);
                    lv_obj_set_flex_grow(b, 1);
                }
            }
        } else {
            for (const HubItem& it : items) {
                const WorkoutRoute r = it.route;
                MakeActionRow(actionsHost, theme_, it.label, it.right, it.rightHex,
                              [this, r]() { QueueNav(r); }, focusables_, isQvga);
            }
        }

        ReplaceGroup(group_, focusables_);
        SetFocusIndex(savedFocus_);
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    lv_obj_t* activeClockLbl_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    bool confirmDiscard_ = false;
    bool pendingRebuild_ = false;
    bool pendingNav_ = false;
    WorkoutRoute pendingRoute_ = WorkoutRoute::Hub;
    bool lastActive_ = false;
    bool lastUnsaved_ = false;
    std::size_t lastHistoryCount_ = 0U;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHubScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutHubScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
