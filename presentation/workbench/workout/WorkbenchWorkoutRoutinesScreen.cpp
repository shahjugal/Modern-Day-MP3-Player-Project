#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

class WorkbenchWorkoutRoutinesScreen final : public IScreen {
public:
    WorkbenchWorkoutRoutinesScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                   WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme), service_(service), callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutRoutinesScreen() override { DestroyView(); }

    std::string Title() const override {
        return selectedId_.empty() ? "Routines" : "Routine";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        pendingNav_ = false;
        pendingEdit_ = false;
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

    bool HandleBack() override {
        if (!selectedId_.empty()) {
            confirmDelete_ = false;
            selectedId_.clear();
            slideDir_ = -1;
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
        if (pendingEdit_) {
            pendingEdit_ = false;
            if (callbacks_.onEditRoutine) {
                callbacks_.onEditRoutine(pendingDraft_);
            }
            return;
        }
        if (pendingNav_) {
            pendingNav_ = false;
            const WorkoutRoute r = pendingRoute_;
            const bool doReplace = pendingReplace_;
            pendingReplace_ = false;
            if (doReplace && callbacks_.onReplaceWith) {
                callbacks_.onReplaceWith(r);
            } else if (callbacks_.onNavigate) {
                callbacks_.onNavigate(r);
            }
            return;
        }
        if (pendingRebuild_) {
            pendingRebuild_ = false;
            const std::size_t f = FocusIndex();
            Populate();
            SetFocusIndex(f);
        }
    }

private:
    void Populate() {
        motion::CancelTranslate(root_);
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
        const bool hasActive = service_.HasActiveSession();
        MakeScrollBody(root_, theme_, isQvga ? 8 : (isWide ? 14 : 12), isQvga ? 6 : 8);

        if (!selectedId_.empty()) {
            const core::Routine* r = service_.FindRoutineById(selectedId_);
            if (r == nullptr) {
                selectedId_.clear();
                Populate();
                return;
            }
            MakeLabel(root_, r->title.c_str(), theme_.LabelPrimary(),
                      theme_.ScaleFont(&lv_font_montserrat_16), true);
            std::size_t totalSets = 0U;
            for (const auto& ex : r->exercises) {
                totalSets += ex.sets.size();
            }
            const std::string sub =
                std::to_string(r->exercises.size()) + " exercises  |  " +
                std::to_string(totalSets) + " sets  |  v" + std::to_string(r->version);
            MakeLabel(root_, sub.c_str(), theme_.LabelMuted(), &lv_font_montserrat_10);

            lv_obj_t* btnRow = MakeRow(root_, 6, LV_FLEX_ALIGN_START);
            lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW_WRAP);
            const std::string rId = r->id;
            const core::Routine rCopy = *r;

            // Grey out Start when another workout is already running.
            lv_obj_t* startBtn = MakePillBtn(
                btnRow, theme_, hasActive ? "Workout Active" : "Start", !hasActive, false,
                [this, rId]() {
                    if (service_.StartFromRoutine(rId)) {
                        pendingRoute_ = WorkoutRoute::Active;
                        pendingReplace_ = true;
                        pendingNav_ = true;
                    }
                },
                focusables_, isQvga);
            if (hasActive) {
                lv_obj_set_clickable(startBtn, false);
                lv_obj_set_style_opa(startBtn, 120U, LV_PART_MAIN);
                focusables_.pop_back();
            }

            MakePillBtn(btnRow, theme_, "Edit", false, false, [this, rCopy]() {
                pendingDraft_ = rCopy;
                pendingEdit_ = true;
            }, focusables_, isQvga);
            MakePillBtn(btnRow, theme_, "Duplicate", false, false, [this, rId]() {
                const std::string newId = service_.DuplicateRoutine(rId);
                if (!newId.empty()) {
                    selectedId_ = newId;
                    confirmDelete_ = false;
                }
                pendingRebuild_ = true;
            }, focusables_, isQvga);
            MakePillBtn(btnRow, theme_, confirmDelete_ ? "Confirm Delete?" : "Delete",
                        false, true, [this, rId]() {
                            if (!confirmDelete_) {
                                confirmDelete_ = true;
                            } else {
                                confirmDelete_ = false;
                                if (service_.DeleteRoutine(rId)) {
                                    selectedId_.clear();
                                }
                            }
                            pendingRebuild_ = true;
                        }, focusables_, isQvga);

            for (const auto& ex : r->exercises) {
                const std::string right =
                    std::to_string(ex.sets.size()) +
                    (ex.sets.size() == 1U ? " set" : " sets") +
                    (ex.restSeconds > 0U ? ("  " + std::to_string(ex.restSeconds) + "s") : "");
                lv_obj_t* card = lv_obj_create(root_);
                lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
                theme_.ApplyFocusable(card);
                lv_obj_set_click_focusable(card, true);
                lv_obj_set_scroll_on_focus(card, true);
                lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
                lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
                lv_obj_set_style_pad_ver(card, 6, LV_PART_MAIN);
                lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
                lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                      LV_FLEX_ALIGN_CENTER);
                lv_obj_set_scrollable(card, false);
                lv_obj_t* n = MakeLabel(card, ex.titleSnapshot.c_str(), theme_.LabelPrimary(),
                                        theme_.ScaleFont(&lv_font_montserrat_12));
                lv_obj_set_flex_grow(n, 1);
                MakeLabel(card, right.c_str(), theme_.LabelMuted(), &lv_font_montserrat_10);
                focusables_.push_back(card);
            }

            ReplaceGroup(group_, focusables_);
            if (slideDir_ != 0) {
                motion::SlideInX(
                    root_, slideDir_ * std::max<int32_t>(48, static_cast<int32_t>(profile_.width) / 2),
                    motion::kPageSlideMs);
                slideDir_ = 0;
            }
            return;
        }

        MakeIconPillBtn(root_, theme_, MediaIcon::Plus, "New Routine", true, false, [this]() {
            pendingRoute_ = WorkoutRoute::CreateRoutine;
            pendingNav_ = true;
        }, focusables_, isQvga);

        const auto& list = service_.Routines();
        if (list.empty()) {
            MakeBannerCard(root_, theme_, "No routines yet. Tap + New Routine above.",
                           theme_.MutedHex());
        } else if (isWide) {
            for (std::size_t i = 0; i < list.size(); i += 2) {
                lv_obj_t* pair = MakeRow(root_, 10, LV_FLEX_ALIGN_START);
                for (std::size_t j = i; j < std::min(i + 2, list.size()); ++j) {
                    const std::string id = list[j].id;
                    const std::string sub =
                        std::to_string(list[j].exercises.size()) + " ex  v" +
                        std::to_string(list[j].version);
                    lv_obj_t* b = MakeActionRow(pair, theme_, list[j].title.c_str(), sub,
                                                theme_.AccentTextHex(),
                                                [this, id]() {
                                                    selectedId_ = id;
                                                    confirmDelete_ = false;
                                                    slideDir_ = 1;
                                                    pendingRebuild_ = true;
                                                },
                                                focusables_, false, MediaIcon::Count, true);
                    lv_obj_set_width(b, 0);
                    lv_obj_set_flex_grow(b, 1);
                }
            }
        } else {
            for (const core::Routine& r : list) {
                const std::string id = r.id;
                const std::string sub =
                    std::to_string(r.exercises.size()) + " ex  v" + std::to_string(r.version);
                MakeActionRow(root_, theme_, r.title.c_str(), sub, theme_.AccentTextHex(),
                              [this, id]() {
                                  selectedId_ = id;
                                  confirmDelete_ = false;
                                  slideDir_ = 1;
                                  pendingRebuild_ = true;
                              },
                              focusables_, isQvga, MediaIcon::Count, true);
            }
        }

        ReplaceGroup(group_, focusables_);
        if (slideDir_ != 0) {
            motion::SlideInX(
                root_, slideDir_ * std::max<int32_t>(48, static_cast<int32_t>(profile_.width) / 2),
                motion::kPageSlideMs);
            slideDir_ = 0;
        }
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    std::string selectedId_;
    bool confirmDelete_ = false;
    bool pendingRebuild_ = false;
    int8_t slideDir_ = 0;
    bool pendingNav_ = false;
    bool pendingReplace_ = false;
    WorkoutRoute pendingRoute_ = WorkoutRoute::Active;
    bool pendingEdit_ = false;
    core::Routine pendingDraft_{};
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutRoutinesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutRoutinesScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
