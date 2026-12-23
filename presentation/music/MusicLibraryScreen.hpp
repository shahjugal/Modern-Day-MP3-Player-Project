#pragma once

#include <cstddef>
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

// Drill-down library list supporting Albums/Artists/Genres/Playlists/All Songs/Recently Played.
// Includes top Shuffle action and mock "+ New Playlist" entry for Playlists.
class MusicLibraryScreen final : public IScreen {
public:
    using OpenTrackCallback = std::function<void()>;
    using OpenSubListCallback = std::function<void(const std::string& filter)>;
    using OpenNewPlaylistCallback = std::function<void()>;

    MusicLibraryScreen(Theme& theme, MusicViewState& state, MusicCategory category,
                       std::string filter = {}, OpenTrackCallback onOpenNowPlaying = {},
                       OpenSubListCallback onOpenSubList = {}, MusicPresenter* presenter = nullptr,
                       OpenNewPlaylistCallback onNewPlaylist = {});
    ~MusicLibraryScreen() override;

    std::string Title() const override;
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

private:
    enum class RowKind {
        Info,
        Shuffle,
        NewPlaylist,
        SubGroup,
        Track,
    };

    struct RowAction {
        RowKind kind;
        std::string filter;
        std::size_t trackIndex = 0;
        std::size_t subsetPos = 0;
    };

    void PopulateItems();
    void AppendTrackRows(std::vector<FocusListItem>& items,
                         const std::vector<std::size_t>& indices);
    void AppendGroupRows(std::vector<FocusListItem>& items);
    void HandleRowActivated(std::size_t index);

    Theme& theme_;
    MusicViewState& state_;
    MusicCategory category_;
    std::string filter_;
    OpenTrackCallback onOpenNowPlaying_;
    OpenSubListCallback onOpenSubList_;
    MusicPresenter* presenter_ = nullptr;
    OpenNewPlaylistCallback onNewPlaylist_;

    lv_group_t* group_ = nullptr;
    std::unique_ptr<FocusList> list_;
    std::vector<RowAction> actions_;
    std::vector<std::size_t> subsetIndices_;
    uint32_t lastLibraryVersion_ = 0;
    bool lastSdAvailable_ = true;
    std::string lastStatusMessage_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    std::size_t savedFocusIndex_ = 0;
};

}  // namespace player::presentation
