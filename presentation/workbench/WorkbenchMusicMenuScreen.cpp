#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMusicListHelpers.hpp"

namespace player::presentation {
using namespace music_list_helpers;
namespace {

void MenuRowDispatch(void* screen, std::size_t index) {
    static_cast<WorkbenchMusicMenuScreen*>(screen)->TriggerRow(index);
}

void MenuBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchMusicMenuScreen*>(screen)->TriggerBack();
}

}  // namespace

// ---------------------------------------------------------------------------
// WorkbenchMusicMenuScreen
// ---------------------------------------------------------------------------

WorkbenchMusicMenuScreen::WorkbenchMusicMenuScreen(WorkbenchTheme& theme, MusicViewState& state,
                                                   ActionCallback onAction,
                                                   std::function<void()> onBack,
                                                   MusicPresenter* presenter)
    : theme_(theme),
      state_(state),
      onAction_(std::move(onAction)),
      onBack_(std::move(onBack)),
      presenter_(presenter) {}

WorkbenchMusicMenuScreen::~WorkbenchMusicMenuScreen() {
    DestroyView();
}

void WorkbenchMusicMenuScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    builtSdAvailable_ = state_.sdAvailable;
    lastTrackCount_ = useDisk ? presenter_->TotalTrackCount() : state_.tracks.size();
    lastPlaylistCount_ = state_.playlists.size();
    lastRecentCount_ =
        !state_.recentTrackIds.empty() ? state_.recentTrackIds.size() : state_.recentlyPlayed.size();
    lastCurrentTrackId_ = state_.HasAnyTracks() ? state_.CurrentTrack().id : 0U;
    lastCurrentTrackTitle_ = state_.HasAnyTracks() ? state_.CurrentTrack().title : std::string();
    lastLightMode_ = theme_.IsLightMode();
    lastLargeText_ = theme_.IsLargeText();
    lastAccentHex_ = theme_.AccentHex();
    focusables_.clear();
    rowActions_.clear();

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        BuildSdRemovedCard(root);
        SetFocusIndex(0);
        return;
    }

    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    lv_obj_t* scroll = MakeScrollColumn(root, isQvga ? 6 : 10, isQvga ? 4 : 6, lastLightMode_);
    BuildMenuRows(scroll, isQvga);
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchMusicMenuScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    focusables_.clear();
    rowActions_.clear();
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchMusicMenuScreen::FocusIndex() const {
    return FindFocused(group_, focusables_, savedFocusIndex_);
}

void WorkbenchMusicMenuScreen::SetFocusIndex(std::size_t index) {
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (group_ != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
}

void WorkbenchMusicMenuScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

void WorkbenchMusicMenuScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    const std::size_t trackCount = useDisk ? presenter_->TotalTrackCount() : state_.tracks.size();
    const std::size_t recentCount =
        !state_.recentTrackIds.empty() ? state_.recentTrackIds.size() : state_.recentlyPlayed.size();
    const uint32_t curId = state_.HasAnyTracks() ? state_.CurrentTrack().id : 0U;
    const std::string curTitle =
        state_.HasAnyTracks() ? state_.CurrentTrack().title : std::string();
    const bool changed = (state_.sdAvailable != builtSdAvailable_) ||
                         (trackCount != lastTrackCount_) ||
                         (state_.playlists.size() != lastPlaylistCount_) ||
                         (recentCount != lastRecentCount_) ||
                         (curId != lastCurrentTrackId_) ||
                         (curTitle != lastCurrentTrackTitle_) ||
                         (theme_.IsLightMode() != lastLightMode_) ||
                         (theme_.IsLargeText() != lastLargeText_) ||
                         (theme_.AccentHex() != lastAccentHex_);
    if (!changed) {
        return;
    }
    const std::size_t focus = FocusIndex();
    lv_obj_t* host = root_;
    DestroyView();
    lv_obj_clean(host);
    BuildView(host, profile_);
    SetFocusIndex(focus);
}

void WorkbenchMusicMenuScreen::TriggerRow(std::size_t index) {
    if (index < rowActions_.size() && onAction_) {
        onAction_(rowActions_[index]);
    }
}

void WorkbenchMusicMenuScreen::TriggerBack() {
    if (onBack_) {
        onBack_();
    }
}

void WorkbenchMusicMenuScreen::BuildSdRemovedCard(lv_obj_t* root) {
    BuildSdCardRemovedPane(root, theme_, group_, focusables_, this, &MenuBackDispatch,
                           static_cast<bool>(onBack_));
}

void WorkbenchMusicMenuScreen::BuildMenuRows(lv_obj_t* scroll, bool isQvga) {
    struct EntryDef {
        const char* label;
        const char* symbol;   // Used only if useVector == false.
        MediaIcon vectorIcon;
        bool useVector;
        uint32_t badgeHex;
        std::string sub;
        MusicMenuAction action;
        bool accent;
    };
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    const std::size_t artistCount =
        useDisk ? presenter_->GroupCount(MusicCategory::Artists) : state_.UniqueArtists().size();
    const std::size_t albumCount =
        useDisk ? presenter_->GroupCount(MusicCategory::Albums) : state_.UniqueAlbums().size();
    const std::size_t songCount = useDisk ? presenter_->TotalTrackCount() : state_.tracks.size();
    const std::size_t genreCount =
        useDisk ? presenter_->GroupCount(MusicCategory::Genres) : state_.UniqueGenres().size();
    const std::size_t recentCount =
        !state_.recentTrackIds.empty() ? state_.recentTrackIds.size() : state_.recentlyPlayed.size();
    const std::string curTitle =
        state_.HasAnyTracks() ? state_.CurrentTrack().title : "No track loaded";
    const std::array<EntryDef, 9> entries = {{
        {"Now Playing", nullptr, MediaIcon::Play, true, theme_.AccentHex(), curTitle,
         MusicMenuAction::NowPlaying, true},
        {"Playlists", LV_SYMBOL_LIST, MediaIcon::MusicNote, false, 0xBF5AF2U,
         PluralizeCount(state_.playlists.size(), "Playlist", "Playlists"),
         MusicMenuAction::Playlists, false},
        {"Artists", nullptr, MediaIcon::Artist, true, 0xFF375FU,
         PluralizeCount(artistCount, "Artist", "Artists"), MusicMenuAction::Artists, false},
        {"Albums", nullptr, MediaIcon::AlbumDisc, true, 0x0A84FFU,
         PluralizeCount(albumCount, "Album", "Albums"), MusicMenuAction::Albums, false},
        {"Songs", nullptr, MediaIcon::MusicNote, true, 0xFF453AU,
         PluralizeCount(songCount, "Song", "Songs"), MusicMenuAction::AllSongs, false},
        {"Genres", nullptr, MediaIcon::Tag, true, 0xFF9F0AU,
         PluralizeCount(genreCount, "Genre", "Genres"), MusicMenuAction::Genres, false},
        {"Recently Played", nullptr, MediaIcon::Clock, true, 0x30D158U,
         PluralizeCount(recentCount, "Track", "Tracks"), MusicMenuAction::RecentlyPlayed, false},
        {"Shuffle All", nullptr, MediaIcon::Shuffle, true, 0x06B6D4U, "Play library shuffled",
         MusicMenuAction::ShuffleAll, false},
        {"Rescan Library", LV_SYMBOL_REFRESH, MediaIcon::MusicNote, false, 0x8E8E93U,
         "Rebuild cache from microSD", MusicMenuAction::RescanLibrary, false},
    }};

    for (std::size_t i = 0; i < entries.size(); ++i) {
        const EntryDef& e = entries[i];
        lv_obj_t* btn = lv_button_create(scroll);
        theme_.ApplyContentRowButton(btn, isQvga);
        lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_column(btn, isQvga ? 7 : 10, LV_PART_MAIN);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        const int32_t badgeSz = isQvga ? 18 : 24;
        lv_obj_t* badge = lv_obj_create(btn);
        lv_obj_set_size(badge, badgeSz, badgeSz);
        lv_obj_set_style_radius(badge, isQvga ? 5 : 6, LV_PART_MAIN);
        lv_obj_set_style_bg_color(badge, lv_color_hex(e.badgeHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(badge, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(badge, false);
        lv_obj_set_clickable(badge, false);
        const uint32_t iconFg = WorkbenchTheme::HighContrastOnColor(e.badgeHex);
        if (e.useVector) {
            lv_obj_t* ic = CreateMediaIcon(badge, e.vectorIcon, iconFg, isQvga ? 12 : 16);
            lv_obj_center(ic);
        } else {
            lv_obj_t* ic = lv_label_create(badge);
            lv_label_set_text(ic, e.symbol);
            lv_obj_set_style_text_color(ic, lv_color_hex(iconFg), LV_PART_MAIN);
            lv_obj_set_style_text_font(ic, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(ic);
        }

        lv_obj_t* col = MakeTextColumn(btn);
        lv_obj_t* title = lv_label_create(col);
        lv_label_set_text(title, e.label);
        lv_obj_add_style(title, e.accent ? theme_.LabelAccent() : theme_.LabelPrimary(),
                         LV_PART_MAIN);
        SetSingleLineLabel(title, theme_.ScaleFont(&lv_font_montserrat_12));

        if (!isQvga) {
            lv_obj_t* sub = lv_label_create(col);
            lv_label_set_text(sub, e.sub.c_str());
            lv_obj_add_style(sub, theme_.LabelMuted(), LV_PART_MAIN);
            SetSingleLineLabel(sub, theme_.ScaleFont(&lv_font_montserrat_12));
        }

        lv_obj_t* chev = lv_label_create(btn);
        lv_label_set_text(chev, LV_SYMBOL_RIGHT);
        lv_obj_add_style(chev, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(chev, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachClick(btn, this, i, &MenuRowDispatch);
        lv_group_add_obj(group_, btn);
        focusables_.push_back(btn);
        rowActions_.push_back(e.action);
    }
}


}  // namespace player::presentation
