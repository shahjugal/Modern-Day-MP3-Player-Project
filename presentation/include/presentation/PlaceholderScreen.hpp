#pragma once

#include <cstddef>
#include <functional>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

// Temporary Task 2.2 child screen used to verify Navigator push/pop/PopToRoot flows.
class PlaceholderScreen final : public IScreen {
public:
    using DrillCallback = std::function<void()>;

    PlaceholderScreen(std::string title, Theme& theme, DrillCallback onDrill = {});
    ~PlaceholderScreen() override;

    PlaceholderScreen(const PlaceholderScreen&) = delete;
    PlaceholderScreen& operator=(const PlaceholderScreen&) = delete;

    std::string Title() const override { return title_; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override { return 0; }
    void SetFocusIndex(std::size_t index) override { (void)index; }

    void OnResize(const core::DisplayProfile& profile) override;

    void HandleDrillClicked();

private:
    void ApplyProfileLayout(const core::DisplayProfile& profile);

    std::string title_;
    Theme& theme_;
    DrillCallback onDrill_;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* card_ = nullptr;
    lv_obj_t* nameLabel_ = nullptr;
    lv_obj_t* layoutLabel_ = nullptr;
    lv_obj_t* hintLabel_ = nullptr;
    lv_obj_t* actionBtn_ = nullptr;
    lv_obj_t* actionLabel_ = nullptr;
    lv_group_t* group_ = nullptr;
};

}  // namespace player::presentation
