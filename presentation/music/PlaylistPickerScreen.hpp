#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/components/FocusList.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

// On-the-go song picker pushed from Playlists -> "+ New Playlist".
// Uses the shared FocusList component so all 4 display presets stay uniform.
class PlaylistPickerScreen final : public IScreen {
public:
    using SavedCallback = std::function<void()>;

    PlaylistPickerScreen(Theme& theme, MusicViewState& state, MusicPresenter& presenter,
                         SavedCallback onSaved);
    ~PlaylistPickerScreen() override;

    std::string Title() const override { return "New Playlist"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    void OnResize(const core::DisplayProfile& profile) override;

private:
    void RebuildItems();
    void HandleActivated(std::size_t index);
    std::size_t SelectedCount() const;
    std::vector<uint32_t> SelectedTrackIds() const;

    Theme& theme_;
    MusicViewState& state_;
    MusicPresenter& presenter_;
    SavedCallback onSaved_;

    lv_group_t* group_ = nullptr;
    std::unique_ptr<FocusList> list_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    std::vector<bool> selected_;
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation
