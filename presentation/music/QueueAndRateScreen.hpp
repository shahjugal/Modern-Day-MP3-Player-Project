#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "common/components/FocusList.hpp"
#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

// Now Playing sub-screen providing 1-5 star rating selector and clickable queue list.
class QueueAndRateScreen final : public IScreen {
public:
    QueueAndRateScreen(Theme& theme, MusicViewState& state, MusicPresenter* presenter = nullptr);
    ~QueueAndRateScreen() override;

    std::string Title() const override { return "Queue & Rate"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void HandleRatingSelected(uint8_t stars);
    void HandleAddToPlaylist();
    void HandleRemoveCurrent();

private:
    void BuildRatingStrip(lv_obj_t* parent, const core::DisplayProfile& profile);
    void BuildLiveActionRow(lv_obj_t* parent, const core::DisplayProfile& profile);
    void RebuildQueueItems(const core::DisplayProfile& profile);
    void RefreshQueueHighlight();
    void RefreshRatingButtons();

    Theme& theme_;
    MusicViewState& state_;
    MusicPresenter* presenter_ = nullptr;

    lv_group_t* group_ = nullptr;
    std::array<lv_obj_t*, 5> starBtns_{};
    lv_obj_t* ratingLabel_ = nullptr;
    lv_obj_t* playlistStatusLabel_ = nullptr;
    std::unique_ptr<FocusList> queueList_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);

    std::size_t savedFocusIndex_ = 0;
    std::size_t lastQueueCursor_ = static_cast<std::size_t>(-1);
    uint8_t lastRating_ = 255;
};

}  // namespace player::presentation
