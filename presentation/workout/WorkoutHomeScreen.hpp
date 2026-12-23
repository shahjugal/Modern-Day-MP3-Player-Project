#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "common/components/FocusList.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "workout/WorkoutViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

enum class WorkoutMenuAction {
    StartOrResume,
    History,
    ExportImport,
};

class WorkoutHomeScreen final : public IScreen {
public:
    using ActionCallback = std::function<void(WorkoutMenuAction)>;

    WorkoutHomeScreen(Theme& theme, WorkoutViewState& state, ActionCallback onAction);
    ~WorkoutHomeScreen() override;

    std::string Title() const override { return "Workout"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

private:
    void RefreshToast();

    Theme& theme_;
    WorkoutViewState& state_;
    ActionCallback onAction_;

    lv_group_t* group_ = nullptr;
    lv_obj_t* toastBanner_ = nullptr;
    lv_obj_t* toastLabel_ = nullptr;
    std::unique_ptr<FocusList> list_;
    std::size_t savedFocusIndex_ = 0;
    std::string lastToast_;
};

}  // namespace player::presentation
