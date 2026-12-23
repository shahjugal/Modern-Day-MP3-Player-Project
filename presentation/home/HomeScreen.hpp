#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "home/HomeViewState.hpp"
#include "home/layouts/IHomeLayout.hpp"
#include "music/MusicViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class HomeScreen final : public IScreen {
public:
    using EntrySelectedCallback = std::function<void(core::ShellEntry)>;

    HomeScreen(core::App& app, Theme& theme, const MusicViewState& musicState);
    ~HomeScreen() override;

    HomeScreen(const HomeScreen&) = delete;
    HomeScreen& operator=(const HomeScreen&) = delete;

    void SetEntrySelectedCallback(EntrySelectedCallback cb) { entrySelectedCb_ = std::move(cb); }

    std::string Title() const override { return "Home"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

private:
    void RefreshViewState();

    core::App& app_;
    Theme& theme_;
    const MusicViewState& musicState_;
    HomeViewState viewState_;
    EntrySelectedCallback entrySelectedCb_;

    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::unique_ptr<IHomeLayout> layout_;
};

}  // namespace player::presentation
