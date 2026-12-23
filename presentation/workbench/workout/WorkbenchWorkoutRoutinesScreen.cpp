#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

static constexpr const char* kRoutineTagPresets[8] = {
    "Push", "Pull", "Legs", "Upper", "Lower", "Full Body", "Core", "Routine",
};

class WorkbenchWorkoutRoutinesScreen final : public IScreen {
public:
    WorkbenchWorkoutRoutinesScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                   WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme), service_(service), callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutRoutinesScreen() override { DestroyView(); }

    std::string Title() const override {
        switch (mode_) {
            case Mode::List:
                return "Routines";
            case Mode::NewTag:
                return "New Routine";
            case Mode::Edit:
                return "Edit Routine";
            case Mode::AddExercise:
                return "Add Exercise";
        }
        return "Routines";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        pendingNavActive_ = false;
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
        if (mode_ == Mode::AddExercise) {
            mode_ = Mode::Edit;
            pendingRebuild_ = true;
            return true;
        }
        if (mode_ == Mode::NewTag || mode_ == Mode::Edit) {
            confirmDelete_ = false;
            mode_ = Mode::List;
            savedFocus_ = 0U;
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
        if (pendingNavActive_) {
            pendingNavActive_ = false;
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(WorkoutRoute::Active);
            }
            return;
        }
        if (pendingRebuild_) {
            pendingRebuild_ = false;
            const std::size_t f = keepFocusOnRebuild_ ? FocusIndex() : 0U;
            keepFocusOnRebuild_ = false;
            Populate();
            SetFocusIndex(f);
        }
    }

private:
    enum class Mode : uint8_t { List, NewTag, Edit, AddExercise };

    void RebuildLater(bool keepFocus = false) {
        keepFocusOnRebuild_ = keepFocus;
        pendingRebuild_ = true;
    }

    void Populate() {
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
        MakeScrollBody(root_, theme_, isQvga ? 8 : (isWide ? 14 : 12), isQvga ? 6 : 8);

        if (mode_ == Mode::List) {
            MakePillBtn(root_, theme_, "+ New Routine", true, false, [this]() {
                mode_ = Mode::NewTag;
                RebuildLater();
            }, focusables_, isQvga);

            const auto& list = service_.Routines();
            if (list.empty()) {
                MakeBannerCard(root_, theme_, "No routines yet. Create one above.", theme_.MutedHex());
            } else if (isWide) {
                for (std::size_t i = 0; i < list.size(); i += 2) {
                    lv_obj_t* pair = MakeRow(root_, 10, LV_FLEX_ALIGN_START);
                    for (std::size_t j = i; j < std::min(i + 2, list.size()); ++j) {
                        const std::string id = list[j].id;
                        const std::string sub = std::to_string(list[j].exercises.size()) + " ex  v" +
                                                std::to_string(list[j].version);
                        lv_obj_t* b = MakeActionRow(pair, theme_, list[j].title.c_str(), sub,
                                                    theme_.AccentTextHex(),
                                                    [this, id]() {
                                                        if (const core::Routine* found =
                                                                service_.FindRoutineById(id)) {
                                                            editing_ = *found;
                                                            confirmDelete_ = false;
                                                            mode_ = Mode::Edit;
                                                            RebuildLater();
                                                        }
                                                    },
                                                    focusables_, false);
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
                                      if (const core::Routine* found =
                                              service_.FindRoutineById(id)) {
                                          editing_ = *found;
                                          confirmDelete_ = false;
                                          mode_ = Mode::Edit;
                                          RebuildLater();
                                      }
                                  },
                                  focusables_, isQvga);
                }
            }
        } else if (mode_ == Mode::NewTag) {
            MakeLabel(root_, "Pick routine prefix tag:", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            const std::size_t step = isWide ? 2U : 1U;
            for (std::size_t i = 0; i < 8U; i += step) {
                lv_obj_t* host = isWide ? MakeRow(root_, 10, LV_FLEX_ALIGN_START) : root_;
                for (std::size_t j = i; j < std::min<std::size_t>(i + step, 8U); ++j) {
                    const std::string t = kRoutineTagPresets[j];
                    lv_obj_t* b = MakeActionRow(host, theme_, kRoutineTagPresets[j], "Create",
                                                theme_.SuccessTextHex(),
                                                [this, t]() {
                                                    const std::string newId =
                                                        service_.CreateRoutine(t);
                                                    if (const core::Routine* r =
                                                            service_.FindRoutineById(newId)) {
                                                        editing_ = *r;
                                                        confirmDelete_ = false;
                                                        mode_ = Mode::Edit;
                                                    } else {
                                                        mode_ = Mode::List;
                                                    }
                                                    RebuildLater();
                                                },
                                                focusables_, isQvga);
                    if (isWide) {
                        lv_obj_set_width(b, 0);
                        lv_obj_set_flex_grow(b, 1);
                    }
                }
            }
        } else if (mode_ == Mode::AddExercise) {
            MakeLabel(root_, "Select exercise to add:", theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            const auto& exs = service_.Exercises();
            const std::size_t step = isWide ? 2U : 1U;
            for (std::size_t i = 0; i < exs.size(); i += step) {
                lv_obj_t* host = isWide ? MakeRow(root_, 10, LV_FLEX_ALIGN_START) : root_;
                for (std::size_t j = i; j < std::min(i + step, exs.size()); ++j) {
                    const std::string exId = exs[j].id;
                    const std::string exTitle = exs[j].title;
                    lv_obj_t* b = MakeActionRow(
                        host, theme_, exs[j].title.c_str(),
                        FormatMuscleName(exs[j].primaryMuscle), theme_.MutedHex(),
                        [this, exId, exTitle]() {
                            core::RoutineExercise re{};
                            re.exerciseId = exId;
                            re.titleSnapshot = exTitle;
                            re.restSeconds = 0U;
                            re.sets.resize(3U);
                            editing_.exercises.push_back(std::move(re));
                            mode_ = Mode::Edit;
                            RebuildLater();
                        },
                        focusables_, isQvga);
                    if (isWide) {
                        lv_obj_set_width(b, 0);
                        lv_obj_set_flex_grow(b, 1);
                    }
                }
            }
        } else {
            // Mode::Edit
            lv_obj_t* hdr = MakeRow(root_, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
            lv_obj_t* ttl = MakeLabel(hdr, editing_.title.c_str(), theme_.LabelPrimary(),
                                      theme_.ScaleFont(&lv_font_montserrat_16));
            lv_obj_set_flex_grow(ttl, 1);
            MakeLabel(hdr, ("v" + std::to_string(editing_.version)).c_str(),
                      theme_.LabelMuted(), &lv_font_montserrat_10);

            lv_obj_t* actRow = MakeRow(root_, 6, LV_FLEX_ALIGN_START);
            lv_obj_set_flex_flow(actRow, LV_FLEX_FLOW_ROW_WRAP);
            MakePillBtn(actRow, theme_, "Start", true, false, [this]() {
                service_.SaveRoutine(editing_);
                if (service_.StartFromRoutine(editing_.id)) {
                    pendingNavActive_ = true;
                }
            }, focusables_, isQvga);
            MakePillBtn(actRow, theme_, "Save", false, false, [this]() {
                service_.SaveRoutine(editing_);
                if (const core::Routine* fresh = service_.FindRoutineById(editing_.id)) {
                    editing_ = *fresh;
                }
                RebuildLater(true);
            }, focusables_, isQvga);
            MakePillBtn(actRow, theme_, "Dup", false, false, [this]() {
                const std::string copyId = service_.DuplicateRoutine(editing_.id);
                if (const core::Routine* copy = service_.FindRoutineById(copyId)) {
                    editing_ = *copy;
                }
                RebuildLater();
            }, focusables_, isQvga);
            MakePillBtn(actRow, theme_, confirmDelete_ ? "Confirm Del?" : "Delete",
                        false, confirmDelete_, [this]() {
                            if (!confirmDelete_) {
                                confirmDelete_ = true;
                                RebuildLater(true);
                            } else {
                                confirmDelete_ = false;
                                service_.DeleteRoutine(editing_.id);
                                mode_ = Mode::List;
                                RebuildLater();
                            }
                        }, focusables_, isQvga);

            const std::size_t step = isWide ? 2U : 1U;
            for (std::size_t i = 0; i < editing_.exercises.size(); i += step) {
                lv_obj_t* host = isWide ? MakeRow(root_, 10, LV_FLEX_ALIGN_START) : root_;
                for (std::size_t j = i; j < std::min(i + step, editing_.exercises.size()); ++j) {
                    core::RoutineExercise& ex = editing_.exercises[j];
                    lv_obj_t* card = lv_obj_create(host);
                    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
                    if (isWide) {
                        lv_obj_set_size(card, 0, LV_SIZE_CONTENT);
                        lv_obj_set_flex_grow(card, 1);
                    } else {
                        lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
                    }
                    lv_obj_set_style_pad_all(card, isQvga ? 7 : 9, LV_PART_MAIN);
                    lv_obj_set_style_pad_row(card, 4, LV_PART_MAIN);
                    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
                    lv_obj_set_scrollable(card, false);

                    lv_obj_t* top = MakeRow(card, 4, LV_FLEX_ALIGN_SPACE_BETWEEN);
                    lv_obj_t* nameLbl =
                        MakeLabel(top, ex.titleSnapshot.c_str(), theme_.LabelPrimary(),
                                  theme_.ScaleFont(&lv_font_montserrat_12));
                    lv_obj_set_flex_grow(nameLbl, 1);
                    MakePillBtn(top, theme_, "X", false, true, [this, j]() {
                        if (j < editing_.exercises.size()) {
                            editing_.exercises.erase(editing_.exercises.begin() +
                                                     static_cast<std::ptrdiff_t>(j));
                            RebuildLater(false);
                        }
                    }, focusables_, true);

                    const uint16_t tgtReps = ex.sets.empty() ? 0U : ex.sets.front().targetReps;
                    const std::string meta = std::to_string(ex.sets.size()) + " sets  |  " +
                                             (tgtReps == 0U ? "auto reps"
                                                            : (std::to_string(tgtReps) + " reps")) +
                                             "  |  " +
                                             (ex.restSeconds == 0U
                                                  ? "def rest"
                                                  : (std::to_string(ex.restSeconds) + "s rest"));
                    MakeLabel(card, meta.c_str(), theme_.LabelMuted(),
                              theme_.ScaleFont(&lv_font_montserrat_10));

                    lv_obj_t* ctrls = MakeRow(card, 4, LV_FLEX_ALIGN_START);
                    lv_obj_set_flex_flow(ctrls, LV_FLEX_FLOW_ROW_WRAP);
                    MakePillBtn(ctrls, theme_, "Set-", false, false, [this, j]() {
                        if (j < editing_.exercises.size() &&
                            editing_.exercises[j].sets.size() > 1U) {
                            editing_.exercises[j].sets.pop_back();
                            RebuildLater(true);
                        }
                    }, focusables_, true);
                    MakePillBtn(ctrls, theme_, "Set+", false, false, [this, j]() {
                        if (j < editing_.exercises.size() &&
                            editing_.exercises[j].sets.size() < 20U) {
                            core::RoutineSetTemplate st{};
                            if (!editing_.exercises[j].sets.empty()) {
                                st.targetReps = editing_.exercises[j].sets.back().targetReps;
                            }
                            editing_.exercises[j].sets.push_back(st);
                            RebuildLater(true);
                        }
                    }, focusables_, true);
                    MakePillBtn(ctrls, theme_, "Rep-", false, false, [this, j]() {
                        if (j < editing_.exercises.size()) {
                            for (auto& s : editing_.exercises[j].sets) {
                                if (s.targetReps > 0U) {
                                    --s.targetReps;
                                }
                            }
                            RebuildLater(true);
                        }
                    }, focusables_, true);
                    MakePillBtn(ctrls, theme_, "Rep+", false, false, [this, j]() {
                        if (j < editing_.exercises.size()) {
                            for (auto& s : editing_.exercises[j].sets) {
                                if (s.targetReps < 100U) {
                                    ++s.targetReps;
                                }
                            }
                            RebuildLater(true);
                        }
                    }, focusables_, true);
                    MakePillBtn(ctrls, theme_, "Rest+15", false, false, [this, j]() {
                        if (j < editing_.exercises.size()) {
                            uint16_t& rs = editing_.exercises[j].restSeconds;
                            rs = static_cast<uint16_t>((rs >= 300U) ? 0U : (rs + 15U));
                            RebuildLater(true);
                        }
                    }, focusables_, true);
                }
            }

            MakePillBtn(root_, theme_, "+ Add Exercise", false, false, [this]() {
                mode_ = Mode::AddExercise;
                RebuildLater();
            }, focusables_, isQvga);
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
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    Mode mode_ = Mode::List;
    core::Routine editing_{};
    bool confirmDelete_ = false;
    bool pendingRebuild_ = false;
    bool keepFocusOnRebuild_ = false;
    bool pendingNavActive_ = false;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutRoutinesScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutRoutinesScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
