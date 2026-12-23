#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "workout/WorkoutViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

// Mock JSON/CSV export preview screen (microSD I/O deferred to Phase 5).
class WorkoutExportScreen final : public IScreen {
public:
    WorkoutExportScreen(Theme& theme, const WorkoutViewState& state);
    ~WorkoutExportScreen() override;

    std::string Title() const override { return "Export / Import"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;

    void HandleAction(std::size_t actionIndex);

private:
    lv_obj_t* MakeButton(lv_obj_t* parent, const char* label, std::size_t actionIdx);
    void RefreshPreview();

    Theme& theme_;
    const WorkoutViewState& state_;
    bool showCsv_ = false;
    std::string statusNote_ = "Mock preview only (Phase 5)";

    lv_group_t* group_ = nullptr;
    lv_obj_t* previewLabel_ = nullptr;
    lv_obj_t* noteLabel_ = nullptr;
    std::array<lv_obj_t*, 2> buttons_{};
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation
