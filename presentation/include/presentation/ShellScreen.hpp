#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class ShellScreen final : public IScreen {
public:
    using EntrySelectedCallback = std::function<void(core::ShellEntry)>;

    ShellScreen(core::App& app, Theme& theme);
    ~ShellScreen() override;

    ShellScreen(const ShellScreen&) = delete;
    ShellScreen& operator=(const ShellScreen&) = delete;

    void SetEntrySelectedCallback(EntrySelectedCallback cb) { entrySelectedCb_ = std::move(cb); }

    std::string Title() const override { return "Home"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    // Invoked by LVGL button click handler.
    void HandleEntryClicked(core::ShellEntry entry);

private:
    void BuildMenu();
    void BuildFooter();
    void ApplyProfileLayout(const core::DisplayProfile& profile);
    lv_obj_t* CreateMenuCard(lv_obj_t* parent, const char* symbol, const char* title,
                             core::ShellEntry entry);

    core::App& app_;
    Theme& theme_;
    EntrySelectedCallback entrySelectedCb_;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* menuRow_ = nullptr;
    std::array<lv_obj_t*, 3> cards_{};
    lv_obj_t* footer_ = nullptr;
    lv_obj_t* statusLabel_ = nullptr;
    lv_obj_t* volumeLabel_ = nullptr;
    lv_group_t* group_ = nullptr;

    std::size_t lastFocusIndex_ = 0;
    std::string lastStatusText_;
    uint8_t lastVolume_ = 255;
};

}  // namespace player::presentation
