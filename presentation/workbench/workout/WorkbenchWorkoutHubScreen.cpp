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
            lastUnsaved_ != service_.HasUnsavedChanges() ||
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
        lastUnsaved_ = service_.HasUnsavedChanges();
        lastHistoryCount_ = service_.History().size();

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        MakeScrollBody(root_, theme_, isQvga ? 8 : 12, isQvga ? 6 : 8);

        if (service_.CorruptCheckpointQuarantined()) {
            lv_obj_t* card = MakeBannerCard(
                root_, theme_, "Corrupt session checkpoint was quarantined.",
                WorkbenchColors::kWarning);
            MakePillBtn(card, theme_, "Dismiss", false, false, [this]() {
                service_.DismissCorruptNotice();
                pendingRebuild_ = true;
            }, focusables_, true);
        }
        if (service_.HasUnsavedChanges()) {
            MakeBannerCard(root_, theme_, "UNSAVED: Internal flash write failed. Live workout kept in RAM.",
                           WorkbenchColors::kDanger);
        }
        if (service_.IsFlashWarning()) {
            MakeBannerCard(root_, theme_, "Warning: Internal flash nearly full (>85%). Export backups to microSD.",
                           WorkbenchColors::kWarning);
        } else if (service_.IsSessionCountWarning()) {
            MakeBannerCard(root_, theme_, "Note: Approaching 500 stored workouts. Export backup to microSD.",
                           WorkbenchColors::kWarning);
        }

        // Prominent Resume / Discard card whenever an active or recovered session exists.
        if (service_.HasActiveSession()) {
            lv_obj_t* card = lv_obj_create(root_);
            lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_style_border_color(card, lv_color_hex(AppBadgeColors::kWorkout),
                                          LV_PART_MAIN);
            lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_pad_all(card, isQvga ? 8 : 10, LV_PART_MAIN);
            lv_obj_set_style_pad_row(card, 6, LV_PART_MAIN);
            lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(card, false);

            lv_obj_t* top = MakeRow(card, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
            CreateMediaIcon(top, MediaIcon::Dumbbell, AppBadgeColors::kWorkout, 16);
            lv_obj_t* ttl = MakeLabel(
                top,
                service_.IsRecoveredSession() ? "Recovered Workout" : "Active Workout",
                theme_.LabelPrimary(), theme_.ScaleFont(&lv_font_montserrat_12));
            lv_obj_set_flex_grow(ttl, 1);
            activeClockLbl_ = MakeLabel(
                top, service_.ElapsedClockText().c_str(), theme_.LabelAccent(),
                theme_.ScaleFont(&lv_font_montserrat_10));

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
        }

        // Core Workout actions
        if (!service_.HasActiveSession()) {
            MakeActionRow(root_, theme_, "Quick Empty Workout", "Start",
                          AppBadgeColors::kWorkout, [this]() {
                              if (service_.StartEmptyWorkout()) {
                                  QueueNav(WorkoutRoute::Active);
                              }
                          }, focusables_, isQvga);
        }
        MakeActionRow(root_, theme_, "Routines",
                      std::to_string(service_.Routines().size()), theme_.AccentTextHex(),
                      [this]() { QueueNav(WorkoutRoute::Routines); }, focusables_, isQvga);
        MakeActionRow(root_, theme_, "Exercises & PRs",
                      std::to_string(service_.Exercises().size()), theme_.MutedHex(),
                      [this]() { QueueNav(WorkoutRoute::Exercises); }, focusables_, isQvga);
        MakeActionRow(root_, theme_, "History",
                      std::to_string(service_.History().size()), theme_.MutedHex(),
                      [this]() { QueueNav(WorkoutRoute::History); }, focusables_, isQvga);
        MakeActionRow(root_, theme_, "Import / Export (SD)", "", theme_.MutedHex(),
                      [this]() { QueueNav(WorkoutRoute::Transfer); }, focusables_, isQvga);
        MakeActionRow(root_, theme_, "Workout Settings",
                      service_.Prefs().useMetricUnits ? "kg" : "lb", theme_.MutedHex(),
                      [this]() { QueueNav(WorkoutRoute::Settings); }, focusables_, isQvga);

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
