#include "home/HomeScreen.hpp"

#include <lvgl.h>

namespace player::presentation {

std::unique_ptr<IHomeLayout> MakeHomeQvgaLayout();
std::unique_ptr<IHomeLayout> MakeHomeCompactLayout();
std::unique_ptr<IHomeLayout> MakeHomeStandardLayout();
std::unique_ptr<IHomeLayout> MakeHomeWideLayout();

std::unique_ptr<IHomeLayout> CreateHomeLayout(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return MakeHomeQvgaLayout();
        case core::LayoutClass::Compact:
            return MakeHomeCompactLayout();
        case core::LayoutClass::Standard:
            return MakeHomeStandardLayout();
        case core::LayoutClass::Wide:
            return MakeHomeWideLayout();
    }
    return MakeHomeStandardLayout();
}

HomeScreen::HomeScreen(core::App& app, Theme& theme, const MusicViewState& musicState)
    : app_(app), theme_(theme), musicState_(musicState) {}

HomeScreen::~HomeScreen() {
    DestroyView();
}

void HomeScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    RefreshViewState();
    layout_ = CreateHomeLayout(profile.layoutClass);
    layout_->Build(
        root_, group_, theme_, viewState_,
        [this](core::ShellEntry entry) {
            viewState_.focusedIndex = static_cast<std::size_t>(entry);
            app_.SelectEntry(entry);
            if (entrySelectedCb_) {
                entrySelectedCb_(entry);
            }
        },
        [this](std::size_t idx) { viewState_.focusedIndex = idx; });
    layout_->FocusIndex(viewState_.focusedIndex);
}

void HomeScreen::DestroyView() {
    if (layout_ != nullptr) {
        viewState_.focusedIndex = layout_->FocusedIndex();
        layout_.reset();
    }
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
    root_ = nullptr;
}

std::size_t HomeScreen::FocusIndex() const {
    return layout_ != nullptr ? layout_->FocusedIndex() : viewState_.focusedIndex;
}

void HomeScreen::SetFocusIndex(std::size_t index) {
    viewState_.focusedIndex = index;
    if (layout_ != nullptr) {
        layout_->FocusIndex(index);
    }
}

void HomeScreen::OnResize(const core::DisplayProfile& profile) {
    // Navigator rebuilds the active view cleanly on resize to swap isolated layout strategies.
    (void)profile;
}

void HomeScreen::SyncFromState() {
    RefreshViewState();
    if (layout_ != nullptr) {
        layout_->Sync(viewState_);
    }
}

void HomeScreen::RefreshViewState() {
    const TrackInfo& track = musicState_.CurrentTrack();
    viewState_.nowPlayingTitle = track.title;
    viewState_.nowPlayingArtist = track.artist;
    viewState_.isPlaying = musicState_.isPlaying;
    viewState_.volumePercent = app_.State().volumePercent;
}

}  // namespace player::presentation
