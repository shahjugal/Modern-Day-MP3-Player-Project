#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "common/components/FocusList.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "music/MusicViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

enum class MusicMenuAction {
    NowPlaying,
    Albums,
    Artists,
    Genres,
    AllSongs,
    RecentlyPlayed,
    Playlists,
    ShuffleAll,
    RescanLibrary,
};

// iOS 3/4 parity 8-item Music menu backed by the reusable FocusList component.
class MusicMenuScreen final : public IScreen {
public:
    using ActionCallback = std::function<void(MusicMenuAction)>;

    MusicMenuScreen(Theme& theme, MusicViewState& state, ActionCallback onAction,
                    bool showRescan = false);
    ~MusicMenuScreen() override;

    std::string Title() const override { return "Music"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;

private:
    Theme& theme_;
    MusicViewState& state_;
    ActionCallback onAction_;
    bool showRescan_ = false;

    lv_group_t* group_ = nullptr;
    std::unique_ptr<FocusList> list_;
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation
