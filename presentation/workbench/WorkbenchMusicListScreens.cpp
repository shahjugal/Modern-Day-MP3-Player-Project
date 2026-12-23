#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
namespace {

bool ParsePagedGroupFilter(const std::string& filter, uint32_t& outIdx, std::string& outName) {
    if (filter.compare(0, 5, "#grp:") != 0) {
        return false;
    }
    const std::size_t sep = filter.find(':', 5);
    if (sep == std::string::npos || sep == 5) {
        return false;
    }
    uint64_t idx = 0;
    for (std::size_t i = 5; i < sep; ++i) {
        const char ch = filter[i];
        if (ch < '0' || ch > '9') {
            return false;
        }
        idx = idx * 10U + static_cast<uint64_t>(ch - '0');
    }
    outIdx = static_cast<uint32_t>(idx);
    outName = filter.substr(sep + 1);
    return true;
}

struct IndexBinding {
    void* screen = nullptr;
    std::size_t index = 0;
    void (*fn)(void*, std::size_t) = nullptr;
};

void BindingClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<IndexBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn != nullptr) {
        b->fn(b->screen, b->index);
    }
}

void BindingDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<IndexBinding*>(lv_event_get_user_data(e));
}

void AttachClick(lv_obj_t* obj, void* screen, std::size_t index,
                 void (*fn)(void*, std::size_t)) {
    auto* b = new IndexBinding{screen, index, fn};
    lv_obj_add_event_cb(obj, &BindingClickCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &BindingDeleteCb, LV_EVENT_DELETE, b);
}

void SetSingleLineLabel(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font));
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

lv_obj_t* MakeScrollColumn(lv_obj_t* parent, int32_t pad, int32_t gap, bool lightMode) {
    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_size(scroll, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, pad, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, pad + 6, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    EnableAutoFadeScrollbar(scroll, lightMode);
    return scroll;
}

lv_obj_t* MakeTextColumn(lv_obj_t* parent) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_right(col, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

void AddTierBadge(lv_obj_t* parent, const WorkbenchTheme& theme, const TrackInfo& track,
                  bool animEnabled) {
    lv_obj_t* badge = lv_obj_create(parent);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);

    lv_obj_t* lbl = lv_label_create(badge);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    if (track.hasGif && animEnabled) {
        lv_obj_add_style(badge, theme.BadgeGif(), LV_PART_MAIN);
        lv_label_set_text(lbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        lv_obj_add_style(badge, theme.BadgeArt(), LV_PART_MAIN);
        lv_label_set_text(lbl, "ART");
        return;
    }
    lv_obj_add_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    lv_label_set_text(lbl, "NO ART");
}

void BuildSdCardRemovedPane(lv_obj_t* root, const WorkbenchTheme& theme, lv_group_t* group,
                            std::vector<lv_obj_t*>& focusables, void* screen,
                            void (*backFn)(void*, std::size_t), bool hasBack) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

    lv_obj_t* title = lv_label_create(root);
    lv_label_set_text(title, "microSD Card Not Inserted");
    lv_obj_set_style_text_color(title, lv_color_hex(WorkbenchColors::kDanger), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, LV_PART_MAIN);

    lv_obj_t* body = lv_label_create(root);
    lv_label_set_text(
        body, "Insert a microSD card to browse and play music.\nWorkout and Settings remain "
              "available offline.");
    lv_obj_add_style(body, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(body, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_width(body, LV_PCT(90));

    if (!hasBack) {
        return;
    }
    lv_obj_t* btn = lv_button_create(root);
    lv_obj_add_style(btn, theme.CardSm(), LV_PART_MAIN);
    theme.ApplyFocusable(btn);
    lv_obj_set_style_pad_hor(btn, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 7, LV_PART_MAIN);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "Back");
    lv_obj_add_style(lbl, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachClick(btn, screen, 0, backFn);
    lv_group_add_obj(group, btn);
    focusables.push_back(btn);
}

std::size_t FindFocused(lv_group_t* group, const std::vector<lv_obj_t*>& focusables,
                        std::size_t fallback) {
    if (group == nullptr) {
        return fallback;
    }
    lv_obj_t* focused = lv_group_get_focused(group);
    for (std::size_t i = 0; i < focusables.size(); ++i) {
        if (focusables[i] == focused) {
            return i;
        }
    }
    return fallback;
}

void MenuRowDispatch(void* screen, std::size_t index) {
    static_cast<WorkbenchMusicMenuScreen*>(screen)->TriggerRow(index);
}

void MenuBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchMusicMenuScreen*>(screen)->TriggerBack();
}

void LibRowDispatch(void* screen, std::size_t index) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->TriggerRow(index);
}

void LibBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->TriggerBack();
}

void VirtualSlotDispatch(void* screen, std::size_t slotIndex) {
    static_cast<WorkbenchMusicLibraryScreen*>(screen)->ClickVirtualSlot(slotIndex);
}

struct SentinelBinding {
    WorkbenchMusicLibraryScreen* screen = nullptr;
    int direction = 0;
};

void SentinelFocusCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* b = static_cast<SentinelBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr && b->direction != 0) {
        b->screen->HandleSentinelFocus(b->direction);
    }
}

void SentinelClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<SentinelBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->ActivateVirtualSelected();
    }
}

void SentinelDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<SentinelBinding*>(lv_event_get_user_data(e));
}

lv_obj_t* MakeSentinel(lv_obj_t* parent, WorkbenchMusicLibraryScreen* screen, int direction) {
    lv_obj_t* s = lv_obj_create(parent);
    lv_obj_set_ignore_layout(s, true);
    lv_obj_set_size(s, 1, 1);
    lv_obj_set_pos(s, -10, -10);
    lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(s, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s, false);
    auto* b = new SentinelBinding{screen, direction};
    if (direction != 0) {
        lv_obj_add_event_cb(s, &SentinelFocusCb, LV_EVENT_FOCUSED, b);
    } else {
        lv_obj_add_event_cb(s, &SentinelClickCb, LV_EVENT_CLICKED, b);
    }
    lv_obj_add_event_cb(s, &SentinelDeleteCb, LV_EVENT_DELETE, b);
    return s;
}

void ApplyTierBadge(lv_obj_t* badge, lv_obj_t* lbl, const WorkbenchTheme& theme,
                    const TrackInfo& track, bool animEnabled) {
    lv_obj_remove_style(badge, theme.BadgeGif(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeArt(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    if (track.hasGif && animEnabled) {
        lv_obj_add_style(badge, theme.BadgeGif(), LV_PART_MAIN);
        lv_label_set_text(lbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        lv_obj_add_style(badge, theme.BadgeArt(), LV_PART_MAIN);
        lv_label_set_text(lbl, "ART");
        return;
    }
    lv_obj_add_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    lv_label_set_text(lbl, "NO ART");
}

void PickerSaveDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->TriggerSave();
}

void PickerBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->TriggerBack();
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
                         (theme_.IsLargeText() != lastLargeText_);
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
    const std::vector<EntryDef> entries = {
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
    };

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
        const uint32_t iconFg = e.accent ? theme_.OnAccentTextHex() : 0xFFFFFFU;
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

// ---------------------------------------------------------------------------
// WorkbenchMusicLibraryScreen
// ---------------------------------------------------------------------------

WorkbenchMusicLibraryScreen::WorkbenchMusicLibraryScreen(
    WorkbenchTheme& theme, MusicViewState& state, MusicCategory category, std::string filter,
    MusicLibraryScreen::OpenTrackCallback onOpenNowPlaying,
    MusicLibraryScreen::OpenSubListCallback onOpenSubList, MusicPresenter* presenter,
    MusicLibraryScreen::OpenNewPlaylistCallback onNewPlaylist, std::function<void()> onBack)
    : theme_(theme),
      state_(state),
      category_(category),
      filter_(std::move(filter)),
      onOpenNowPlaying_(std::move(onOpenNowPlaying)),
      onOpenSubList_(std::move(onOpenSubList)),
      presenter_(presenter),
      onNewPlaylist_(std::move(onNewPlaylist)),
      onBack_(std::move(onBack)) {}

WorkbenchMusicLibraryScreen::~WorkbenchMusicLibraryScreen() {
    DestroyView();
}

std::string WorkbenchMusicLibraryScreen::Title() const {
    uint32_t grpIdx = 0;
    std::string grpName;
    if (ParsePagedGroupFilter(filter_, grpIdx, grpName)) {
        return grpName;
    }
    if (!filter_.empty()) {
        return filter_;
    }
    return MusicViewState::CategoryTitle(category_);
}

void WorkbenchMusicLibraryScreen::SetVirtualTrackSource(VirtualTrackSource source) {
    virtualSource_ = std::move(source);
    hasVirtualSource_ = static_cast<bool>(virtualSource_.fetchAt);
}

void WorkbenchMusicLibraryScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    isQvga_ = (profile.layoutClass == core::LayoutClass::Qvga);
    thumbSizePx_ = isQvga_ ? 30 : 36;
    builtSdAvailable_ = state_.sdAvailable;
    lastLibraryVersion_ = presenter_ != nullptr ? presenter_->LibraryVersion() : 0U;
    lastCurrentTrackId_ =
        (state_.tracks.empty() && !state_.hasActiveTrack) ? 0U : state_.CurrentTrack().id;
    lastAnimEnabled_ = state_.animatedArtworkEnabled;
    lastListThumbsEnabled_ = state_.experimentalListThumbnails;
    lastIsPlaying_ = state_.isPlaying;
    lastLightMode_ = theme_.IsLightMode();
    lastLargeText_ = theme_.IsLargeText();
    isTrackListMode_ = false;
    hasShuffleRow_ = false;
    totalVirtualRows_ = 0;
    pool_.clear();
    metaWindow_.clear();
    prevSentinel_ = nullptr;
    anchorSentinel_ = nullptr;
    nextSentinel_ = nullptr;
    vScrollTrack_ = nullptr;
    vScrollThumb_ = nullptr;
    pendingThumbDecode_ = false;
    eqBars_.fill(nullptr);
    focusables_.clear();
    // Clear stale group cache on teardown.
    actions_.clear();
    groupRows_.clear();
    subsetIndices_.clear();

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        BuildSdRemovedCard(root);
        SetFocusIndex(0);
        return;
    }

    const bool showGroups =
        !hasVirtualSource_ && filter_.empty() &&
        (category_ == MusicCategory::Albums || category_ == MusicCategory::Artists ||
         category_ == MusicCategory::Genres);
    const bool showPlaylists =
        !hasVirtualSource_ && filter_.empty() && (category_ == MusicCategory::Playlists);
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    if (showGroups && useDisk) {
        VirtualTrackSource src{};
        src.isGroupRows = true;
        src.totalCount = presenter_->GroupCount(category_);
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            PagedGroupInfo g{};
            if (!presenter_->FetchPagedGroupAt(category_, i, g)) {
                return false;
            }
            out.id = (category_ == MusicCategory::Albums) ? g.coverTrackId : 0U;
            out.title = g.name;
            out.artist = PluralizeCount(g.trackCount, "song", "songs");
            out.durationSec = g.trackCount;
            out.coverPath = (category_ == MusicCategory::Albums) ? g.coverPath : std::string{};
            out.hasEmbeddedArt = (category_ == MusicCategory::Albums) && g.hasEmbeddedArt;
            out.hasGif = g.hasGif;
            out.hasCoverColor = g.hasCover || g.hasEmbeddedArt;
            return true;
        };
        src.onPlayAt = [this](uint32_t i) {
            PagedGroupInfo g{};
            if (onOpenSubList_ && presenter_->FetchPagedGroupAt(category_, i, g)) {
                onOpenSubList_("#grp:" + std::to_string(i) + ":" + g.name);
            }
        };
        SetVirtualTrackSource(std::move(src));
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showGroups) {
        std::vector<std::string> names;
        if (category_ == MusicCategory::Albums) {
            names = state_.UniqueAlbums();
        } else if (category_ == MusicCategory::Artists) {
            names = state_.UniqueArtists();
        } else {
            names = state_.UniqueGenres();
        }
        groupRows_.clear();
        groupRows_.reserve(names.size());
        for (const std::string& name : names) {
            const auto matchIdx = state_.TracksMatching(category_, name);
            GroupRowCache entry{};
            entry.name = name;
            entry.trackCount = static_cast<uint32_t>(matchIdx.size());
            if (category_ == MusicCategory::Albums) {
                for (std::size_t idx : matchIdx) {
                    if (idx < state_.tracks.size() &&
                        (!state_.tracks[idx].coverPath.empty() ||
                         state_.tracks[idx].hasEmbeddedArt)) {
                        entry.coverTrack = state_.tracks[idx];
                        break;
                    }
                }
            }
            groupRows_.push_back(std::move(entry));
        }
        VirtualTrackSource src{};
        src.isGroupRows = true;
        src.totalCount = static_cast<uint32_t>(groupRows_.size());
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            if (i >= groupRows_.size()) {
                return false;
            }
            const GroupRowCache& g = groupRows_[i];
            out = g.coverTrack;
            out.title = g.name;
            out.artist = PluralizeCount(g.trackCount, "track", "tracks");
            out.durationSec = g.trackCount;
            return true;
        };
        src.onPlayAt = [this](uint32_t i) {
            if (onOpenSubList_ && i < groupRows_.size()) {
                onOpenSubList_(groupRows_[i].name);
            }
        };
        SetVirtualTrackSource(std::move(src));
        BuildTrackRows(root, isQvga_);
        return;
    }
    if (showPlaylists) {
        const std::size_t visCap = ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows;
        if (state_.playlists.size() > visCap) {
            VirtualTrackSource src{};
            src.isGroupRows = true;
            src.totalCount = static_cast<uint32_t>(state_.playlists.size() + 1U);
            src.fetchAt = [this](uint32_t i, TrackInfo& out) {
                if (i == 0U) {
                    out.title = LV_SYMBOL_PLUS " Create New Playlist";
                    out.artist = "On-The-Go";
                    return true;
                }
                const std::size_t pIdx = static_cast<std::size_t>(i - 1U);
                if (pIdx >= state_.playlists.size()) {
                    return false;
                }
                const PlaylistInfo& pl = state_.playlists[pIdx];
                out.title = pl.name;
                out.artist = PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "song", "songs");
                return true;
            };
            src.onPlayAt = [this](uint32_t i) {
                if (i == 0U) {
                    if (onNewPlaylist_) {
                        onNewPlaylist_();
                    }
                    return;
                }
                const std::size_t pIdx = static_cast<std::size_t>(i - 1U);
                if (onOpenSubList_ && pIdx < state_.playlists.size()) {
                    onOpenSubList_(state_.playlists[pIdx].name);
                }
            };
            SetVirtualTrackSource(std::move(src));
            BuildTrackRows(root, isQvga_);
            return;
        }
        lv_obj_t* scroll =
            MakeScrollColumn(root, isQvga_ ? 6 : 8, isQvga_ ? 4 : 5, lastLightMode_);
        BuildPlaylistRows(scroll, isQvga_);
        SetFocusIndex(savedFocusIndex_);
        return;
    }
    BuildTrackRows(root, isQvga_);
}

void WorkbenchMusicLibraryScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    StopEqTimer();
    eqBars_.fill(nullptr);
    pool_.clear();
    metaWindow_.clear();
    thumbCache_.Clear();
    prevSentinel_ = nullptr;
    anchorSentinel_ = nullptr;
    nextSentinel_ = nullptr;
    vScrollTrack_ = nullptr;
    vScrollThumb_ = nullptr;
    isTrackListMode_ = false;
    focusables_.clear();
    // Clear stale group cache on teardown.
    actions_.clear();
    groupRows_.clear();
    subsetIndices_.clear();
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchMusicLibraryScreen::FocusIndex() const {
    if (isTrackListMode_) {
        return static_cast<std::size_t>(std::max<int32_t>(0, selectedRow_));
    }
    return FindFocused(group_, focusables_, savedFocusIndex_);
}

void WorkbenchMusicLibraryScreen::SetFocusIndex(std::size_t index) {
    if (isTrackListMode_) {
        if (totalVirtualRows_ == 0U) {
            selectedRow_ = 0;
            topRow_ = 0;
            savedFocusIndex_ = 0;
            return;
        }
        selectedRow_ = static_cast<int32_t>(
            std::min<std::size_t>(index, static_cast<std::size_t>(totalVirtualRows_ - 1U)));
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalVirtualRows_) - poolSz);
        if (selectedRow_ < topRow_) {
            topRow_ = selectedRow_;
        } else if (selectedRow_ >= topRow_ + poolSz) {
            topRow_ = selectedRow_ - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
        BindVirtualWindow(/*decodeBudget=*/4);
        return;
    }
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (group_ != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
}

void WorkbenchMusicLibraryScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

void WorkbenchMusicLibraryScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    const uint32_t ver = presenter_ != nullptr ? presenter_->LibraryVersion() : 0U;
    const uint32_t curId =
        (state_.tracks.empty() && !state_.hasActiveTrack) ? 0U : state_.CurrentTrack().id;
    const bool playOnlyChanged =
        (state_.isPlaying != lastIsPlaying_) && (state_.sdAvailable == builtSdAvailable_) &&
        (ver == lastLibraryVersion_) && (curId == lastCurrentTrackId_) &&
        (state_.animatedArtworkEnabled == lastAnimEnabled_) &&
        (state_.experimentalListThumbnails == lastListThumbsEnabled_) &&
        (theme_.IsLightMode() == lastLightMode_) && (theme_.IsLargeText() == lastLargeText_);
    if (playOnlyChanged) {
        lastIsPlaying_ = state_.isPlaying;
        if (isTrackListMode_) {
            BindVirtualWindow(/*decodeBudget=*/2);
        }
        state_.isPlaying ? StartEqTimer() : StopEqTimer();
        return;
    }
    const bool changed = (state_.sdAvailable != builtSdAvailable_) || (ver != lastLibraryVersion_) ||
                         (curId != lastCurrentTrackId_) ||
                         (state_.animatedArtworkEnabled != lastAnimEnabled_) ||
                         (state_.experimentalListThumbnails != lastListThumbsEnabled_) ||
                         (theme_.IsLightMode() != lastLightMode_) ||
                         (theme_.IsLargeText() != lastLargeText_);
    if (!changed) {
        if (isTrackListMode_ && pendingThumbDecode_) {
            BindVirtualWindow(/*decodeBudget=*/2);
        }
        return;
    }
    const std::size_t focus = FocusIndex();
    lv_obj_t* host = root_;
    DestroyView();
    lv_obj_clean(host);
    BuildView(host, profile_);
    SetFocusIndex(focus);
}

void WorkbenchMusicLibraryScreen::StartEqTimer() {
    if (eqTimer_ == nullptr && (isTrackListMode_ || eqBars_[0] != nullptr)) {
        eqTimer_ = lv_timer_create(&WorkbenchMusicLibraryScreen::EqTimerCb, 160U, this);
    }
}

void WorkbenchMusicLibraryScreen::StopEqTimer() {
    if (eqTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(eqTimer_);
    }
    eqTimer_ = nullptr;
}

void WorkbenchMusicLibraryScreen::EqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchMusicLibraryScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.isPlaying || !self->state_.displayAwake) {
        return;
    }
    if (self->isTrackListMode_) {
        self->eqPhase_ = static_cast<uint8_t>((self->eqPhase_ + 1U) % 4U);
        for (PooledRow& r : self->pool_) {
            if (!r.isCurrent || r.eqBars[0] == nullptr) {
                continue;
            }
            for (int i = 0; i < 3; ++i) {
                lv_obj_set_height(r.eqBars[i], MiniEqHeights::kPhases[self->eqPhase_][i]);
            }
        }
        return;
    }
    StepMiniEqBars(self->eqBars_, self->eqPhase_);
}

void WorkbenchMusicLibraryScreen::BuildSdRemovedCard(lv_obj_t* root) {
    BuildSdCardRemovedPane(root, theme_, group_, focusables_, this, &LibBackDispatch,
                           static_cast<bool>(onBack_));
}

void WorkbenchMusicLibraryScreen::TriggerBack() {
    if (onBack_) {
        onBack_();
    }
}

void WorkbenchMusicLibraryScreen::TriggerRow(std::size_t index) {
    if (index >= actions_.size()) {
        return;
    }
    const RowAction& a = actions_[index];
    if (a.kind == RowKind::NewPlaylist) {
        if (onNewPlaylist_) {
            onNewPlaylist_();
        }
        return;
    }
    if (a.kind == RowKind::SubGroup) {
        if (onOpenSubList_) {
            onOpenSubList_(a.filter);
        }
        return;
    }
    if (a.kind == RowKind::Shuffle && !subsetIndices_.empty()) {
        if (presenter_ != nullptr) {
            presenter_->PlaySubset(subsetIndices_, 0, /*shuffleNow=*/true);
        } else {
            state_.ShuffleAll();
        }
        if (onOpenNowPlaying_) {
            onOpenNowPlaying_();
        }
        return;
    }
    if (a.kind == RowKind::Track) {
        if (presenter_ != nullptr) {
            presenter_->PlaySubset(subsetIndices_, a.subsetPos, /*shuffleNow=*/false);
        } else {
            state_.SelectTrack(a.trackIndex);
        }
        if (onOpenNowPlaying_) {
            onOpenNowPlaying_();
        }
    }
}

void WorkbenchMusicLibraryScreen::AddAccentActionRow(lv_obj_t* scroll, const std::string& label,
                                                     const std::string& right,
                                                     const RowAction& action, bool isQvga) {
    lv_obj_t* btn = lv_button_create(scroll);
    lv_obj_add_style(btn, theme_.AccentTintRow(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(btn, isQvga ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, isQvga ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label.c_str());
    lv_obj_add_style(lbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(lbl, 1);

    lv_obj_t* r = lv_label_create(btn);
    lv_label_set_text(r, right.c_str());
    lv_obj_add_style(r, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(r, &lv_font_montserrat_12, LV_PART_MAIN);

    AttachClick(btn, this, actions_.size(), &LibRowDispatch);
    lv_group_add_obj(group_, btn);
    focusables_.push_back(btn);
    actions_.push_back(action);
}

void WorkbenchMusicLibraryScreen::BuildPlaylistRows(lv_obj_t* scroll, bool isQvga) {
    AddAccentActionRow(scroll, LV_SYMBOL_PLUS " Create New Playlist", "On-The-Go",
                       RowAction{RowKind::NewPlaylist, {}, 0, 0}, isQvga);

    for (const PlaylistInfo& pl : state_.playlists) {
        lv_obj_t* btn = lv_button_create(scroll);
        theme_.ApplyContentRowButton(btn, isQvga);
        lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* col = MakeTextColumn(btn);
        lv_obj_t* t = lv_label_create(col);
        lv_label_set_text(t, pl.name.c_str());
        lv_obj_add_style(t, theme_.LabelPrimary(), LV_PART_MAIN);
        SetSingleLineLabel(t, &lv_font_montserrat_12);

        lv_obj_t* s = lv_label_create(col);
        lv_label_set_text(
            s, PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "song", "songs").c_str());
        lv_obj_add_style(s, theme_.LabelMuted(), LV_PART_MAIN);
        SetSingleLineLabel(s, &lv_font_montserrat_12);

        lv_obj_t* chev = lv_label_create(btn);
        lv_label_set_text(chev, LV_SYMBOL_RIGHT);
        lv_obj_add_style(chev, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(chev, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachClick(btn, this, actions_.size(), &LibRowDispatch);
        lv_group_add_obj(group_, btn);
        focusables_.push_back(btn);
        actions_.push_back(RowAction{RowKind::SubGroup, pl.name, 0, 0});
    }
}

bool WorkbenchMusicLibraryScreen::FetchTrackForLogicalRow(uint32_t logicalRow,
                                                          TrackInfo& out) const {
    const uint32_t trackPos = hasShuffleRow_ ? (logicalRow - 1U) : logicalRow;
    const auto cached = metaWindow_.find(trackPos);
    if (cached != metaWindow_.end()) {
        out = cached->second;
        return true;
    }
    if (hasVirtualSource_) {
        return virtualSource_.fetchAt && virtualSource_.fetchAt(trackPos, out);
    }
    if (trackPos >= subsetIndices_.size()) {
        return false;
    }
    const std::size_t idx = subsetIndices_[trackPos];
    if (idx >= state_.tracks.size()) {
        return false;
    }
    out = state_.tracks[idx];
    return true;
}

void WorkbenchMusicLibraryScreen::RefreshMetaWindow() const {
    const uint32_t trackCount =
        hasShuffleRow_ ? (totalVirtualRows_ > 0U ? totalVirtualRows_ - 1U : 0U) : totalVirtualRows_;
    if (trackCount == 0U) {
        metaWindow_.clear();
        return;
    }
    const int32_t radius = ListWindowMetrics::ForLayout(profile_.layoutClass).prefetchRadius;
    const int32_t focusTrack = hasShuffleRow_ ? std::max<int32_t>(0, selectedRow_ - 1)
                                              : std::max<int32_t>(0, selectedRow_);
    const uint32_t lo = static_cast<uint32_t>(std::max<int32_t>(0, focusTrack - radius));
    const uint32_t hi =
        std::min<uint32_t>(trackCount - 1U, static_cast<uint32_t>(focusTrack + radius));

    for (auto it = metaWindow_.begin(); it != metaWindow_.end();) {
        if (it->first < lo || it->first > hi) {
            it = metaWindow_.erase(it);
        } else {
            ++it;
        }
    }
    for (uint32_t pos = lo; pos <= hi; ++pos) {
        if (metaWindow_.find(pos) != metaWindow_.end()) {
            continue;
        }
        TrackInfo tr{};
        bool ok = false;
        if (hasVirtualSource_) {
            ok = virtualSource_.fetchAt && virtualSource_.fetchAt(pos, tr);
        } else if (pos < subsetIndices_.size() && subsetIndices_[pos] < state_.tracks.size()) {
            tr = state_.tracks[subsetIndices_[pos]];
            ok = true;
        }
        if (ok) {
            metaWindow_.emplace(pos, std::move(tr));
        }
    }
}

void WorkbenchMusicLibraryScreen::BuildTrackRows(lv_obj_t* root, bool isQvga) {
    uint32_t grpIdx = 0;
    std::string grpName;
    const bool useDisk = (presenter_ != nullptr && presenter_->UseDiskIndex());
    if (!hasVirtualSource_ && useDisk && ParsePagedGroupFilter(filter_, grpIdx, grpName)) {
        PagedGroupInfo g{};
        const uint32_t grpCount =
            presenter_->FetchPagedGroupAt(category_, grpIdx, g) ? g.trackCount : 0U;
        VirtualTrackSource src{};
        src.totalCount = grpCount;
        src.allowShuffle = (grpCount > 1U);
        src.shuffleLabel = "Shuffle " + (g.name.empty() ? grpName : g.name);
        src.fetchAt = [this, grpIdx](uint32_t i, TrackInfo& out) {
            return presenter_->FetchPagedGroupTrackAt(category_, grpIdx, i, out);
        };
        src.onPlayAt = [this, grpIdx](uint32_t i) {
            presenter_->PlayPagedGroupTrackAt(category_, grpIdx, i);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this, grpIdx]() {
            presenter_->PlayPagedGroupTrackAt(category_, grpIdx, 0U, /*shuffleNow=*/true);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && useDisk && category_ == MusicCategory::AllSongs &&
               filter_.empty()) {
        VirtualTrackSource src{};
        src.totalCount = presenter_->TotalTrackCount();
        src.allowShuffle = (src.totalCount > 1U);
        src.shuffleLabel = "Shuffle All";
        src.fetchAt = [this](uint32_t i, TrackInfo& out) {
            return presenter_->FetchPagedTrackAt(i, out);
        };
        src.onPlayAt = [this](uint32_t i) {
            presenter_->PlayPagedTrackAt(i);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this]() {
            presenter_->ShuffleAll();
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && presenter_ != nullptr &&
               category_ == MusicCategory::RecentlyPlayed && !state_.recentTrackIds.empty()) {
        const std::vector<uint32_t> ids = state_.recentTrackIds;
        VirtualTrackSource src{};
        src.totalCount = static_cast<uint32_t>(ids.size());
        src.allowShuffle = (src.totalCount > 1U);
        src.shuffleLabel = "Shuffle Recent";
        src.fetchAt = [this, ids](uint32_t i, TrackInfo& out) {
            return i < ids.size() && presenter_->FetchTrackById(ids[i], out);
        };
        src.onPlayAt = [this, ids](uint32_t i) {
            presenter_->PlayTrackIds(ids, i, false);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        src.onShuffle = [this, ids]() {
            presenter_->PlayTrackIds(ids, 0U, true);
            if (onOpenNowPlaying_) {
                onOpenNowPlaying_();
            }
        };
        SetVirtualTrackSource(std::move(src));
    } else if (!hasVirtualSource_ && presenter_ != nullptr &&
               category_ == MusicCategory::Playlists && !filter_.empty()) {
        for (const PlaylistInfo& pl : state_.playlists) {
            if (pl.name != filter_ || pl.trackIds.empty()) {
                continue;
            }
            const std::vector<uint32_t> ids = pl.trackIds;
            VirtualTrackSource src{};
            src.totalCount = static_cast<uint32_t>(ids.size());
            src.allowShuffle = (src.totalCount > 1U);
            src.shuffleLabel = "Shuffle " + pl.name;
            src.fetchAt = [this, ids](uint32_t i, TrackInfo& out) {
                return i < ids.size() && presenter_->FetchTrackById(ids[i], out);
            };
            src.onPlayAt = [this, ids](uint32_t i) {
                presenter_->PlayTrackIds(ids, i, false);
                if (onOpenNowPlaying_) {
                    onOpenNowPlaying_();
                }
            };
            src.onShuffle = [this, ids]() {
                presenter_->PlayTrackIds(ids, 0U, true);
                if (onOpenNowPlaying_) {
                    onOpenNowPlaying_();
                }
            };
            SetVirtualTrackSource(std::move(src));
            break;
        }
    }
    isTrackListMode_ = true;
    uint32_t trackCount = 0;
    if (hasVirtualSource_) {
        trackCount = virtualSource_.totalCount;
        hasShuffleRow_ = virtualSource_.allowShuffle && (trackCount > 1U);
    } else {
        subsetIndices_ = state_.TracksMatching(category_, filter_);
        trackCount = static_cast<uint32_t>(subsetIndices_.size());
        hasShuffleRow_ = (trackCount > 1U);
    }
    totalVirtualRows_ = trackCount + (hasShuffleRow_ ? 1U : 0U);
    if (totalVirtualRows_ == 0U) {
        isTrackListMode_ = false;
        lv_obj_t* empty = lv_label_create(root);
        lv_label_set_text(empty, "No tracks in this view.");
        lv_obj_add_style(empty, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 12, LV_PART_MAIN);
        return;
    }

    const int32_t pad = isQvga ? 6 : 8;
    const int32_t gap = isQvga ? 3 : 4;
    const int32_t rowH = isQvga ? 42 : 48;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - pad * 2);
    const std::size_t poolCount = std::min<std::size_t>(
        static_cast<std::size_t>(totalVirtualRows_),
        std::clamp<std::size_t>(static_cast<std::size_t>(availH / (rowH + gap)), 4U, 12U));

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, pad, LV_PART_MAIN);
    lv_obj_set_style_pad_right(root, pad + 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, gap, LV_PART_MAIN);

    prevSentinel_ = MakeSentinel(root, this, -1);
    anchorSentinel_ = MakeSentinel(root, this, 0);
    nextSentinel_ = MakeSentinel(root, this, +1);
    lv_group_add_obj(group_, prevSentinel_);
    lv_group_add_obj(group_, anchorSentinel_);
    lv_group_add_obj(group_, nextSentinel_);

    pool_.reserve(poolCount);
    for (std::size_t s = 0; s < poolCount; ++s) {
        PooledRow r{};
        r.btn = lv_button_create(root);
        theme_.ApplyContentRowButton(r.btn, isQvga);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_style_pad_hor(r.btn, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, 3, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(r.btn, false);

        r.thumbBox = lv_obj_create(r.btn);
        lv_obj_set_size(r.thumbBox, thumbSizePx_, thumbSizePx_);
        lv_obj_set_style_radius(r.thumbBox, isQvga ? 6 : 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            r.thumbBox, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : 0x1F2533U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.thumbBox, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.thumbBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(r.thumbBox, 0, LV_PART_MAIN);
        lv_obj_set_style_clip_corner(r.thumbBox, true, LV_PART_MAIN);
        lv_obj_set_scrollable(r.thumbBox, false);
        lv_obj_set_clickable(r.thumbBox, false);

        r.thumbFallbackIcon =
            CreateMediaIcon(r.thumbBox, MediaIcon::MusicNote, theme_.MutedHex(), isQvga ? 16 : 18);
        lv_obj_center(r.thumbFallbackIcon);

        r.thumbImg = lv_image_create(r.thumbBox);
        lv_obj_set_size(r.thumbImg, thumbSizePx_, thumbSizePx_);
        lv_obj_center(r.thumbImg);
        lv_obj_set_hidden(r.thumbImg, true);

        lv_obj_t* col = MakeTextColumn(r.btn);
        r.titleLbl = lv_label_create(col);
        lv_obj_add_style(r.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
        SetSingleLineLabel(r.titleLbl, theme_.ScaleFont(&lv_font_montserrat_12));

        r.artistLbl = lv_label_create(col);
        lv_obj_add_style(r.artistLbl, theme_.LabelMuted(), LV_PART_MAIN);
        SetSingleLineLabel(r.artistLbl, theme_.ScaleFont(&lv_font_montserrat_10));

        r.rightBox = lv_obj_create(r.btn);
        lv_obj_set_size(r.rightBox, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(r.rightBox, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.rightBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(r.rightBox, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.rightBox, 5, LV_PART_MAIN);
        lv_obj_set_flex_flow(r.rightBox, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.rightBox, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(r.rightBox, false);
        lv_obj_set_clickable(r.rightBox, false);

        r.eqWrap = CreateMiniEqBars(r.rightBox, r.eqBars, theme_.AccentHex(), /*wrapHeight=*/10);
        lv_obj_set_hidden(r.eqWrap, true);

        r.badge = lv_obj_create(r.rightBox);
        lv_obj_set_size(r.badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(r.badge, false);
        lv_obj_set_clickable(r.badge, false);
        r.badgeLbl = lv_label_create(r.badge);
        lv_obj_set_style_text_font(r.badgeLbl, &lv_font_montserrat_10, LV_PART_MAIN);

        r.durLbl = lv_label_create(r.rightBox);
        lv_obj_add_style(r.durLbl, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.durLbl, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);

        AttachClick(r.btn, this, s, &VirtualSlotDispatch);
        pool_.push_back(r);
    }

    // Proportional right-edge scrollbar track + thumb for 100,000-track navigation feedback.
    vScrollTrack_ = lv_obj_create(root);
    lv_obj_set_ignore_layout(vScrollTrack_, true);
    lv_obj_set_size(vScrollTrack_, 4, std::max<int32_t>(24, availH));
    lv_obj_align(vScrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(vScrollTrack_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vScrollTrack_, theme_.IsLightMode() ? 22U : 26U, LV_PART_MAIN);
    lv_obj_set_style_radius(vScrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(vScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(vScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(vScrollTrack_, false);
    lv_obj_set_clickable(vScrollTrack_, false);

    vScrollThumb_ = lv_obj_create(vScrollTrack_);
    lv_obj_set_size(vScrollThumb_, 4, 24);
    lv_obj_set_style_bg_color(vScrollThumb_,
                              lv_color_hex(theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vScrollThumb_, 170U, LV_PART_MAIN);
    lv_obj_set_style_radius(vScrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(vScrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(vScrollThumb_, false);
    lv_obj_set_clickable(vScrollThumb_, false);
    lv_obj_set_hidden(vScrollTrack_, totalVirtualRows_ <= poolCount);

    suppressSentinel_ = true;
    lv_group_focus_obj(anchorSentinel_);
    suppressSentinel_ = false;
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchMusicLibraryScreen::UpdateVirtualRowVisual(PooledRow& row, uint32_t logicalRow,
                                                         bool isSelected, int& decodeBudget) {
    const bool isShuffle = hasShuffleRow_ && (logicalRow == 0U);
    row.isShuffle = isShuffle;
    row.isCurrent = false;
    row.hasTrack = false;

    lv_obj_remove_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
    lv_obj_remove_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
    lv_obj_remove_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_remove_style(row.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_hidden(row.eqWrap, true);

    if (isShuffle) {
        row.boundTrackId = 0;
        row.boundCoverKey.clear();
        row.thumbLoaded = false;
        lv_obj_add_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
        if (isSelected) {
            lv_obj_add_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
        }
        SetMediaIcon(row.thumbFallbackIcon, MediaIcon::Shuffle, theme_.AccentTextHex());
        lv_obj_set_hidden(row.thumbFallbackIcon, false);
        lv_obj_set_hidden(row.thumbImg, true);
        const std::string shLabel =
            (hasVirtualSource_ && !virtualSource_.shuffleLabel.empty())
                ? virtualSource_.shuffleLabel
                : (std::string("Shuffle ") + (filter_.empty() ? "All" : filter_));
        const uint32_t shCount =
            hasVirtualSource_ ? virtualSource_.totalCount
                              : static_cast<uint32_t>(subsetIndices_.size());
        lv_label_set_text(row.titleLbl, shLabel.c_str());
        lv_obj_add_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
        lv_label_set_text(row.artistLbl, PluralizeCount(shCount, "track", "tracks").c_str());
        lv_obj_set_hidden(row.badge, true);
        lv_label_set_text(row.durLbl, "");
        return;
    }

    TrackInfo tr{};
    if (!FetchTrackForLogicalRow(logicalRow, tr)) {
        return;
    }
    row.hasTrack = true;
    const bool isGroupMode = hasVirtualSource_ && virtualSource_.isGroupRows;
    const uint32_t curId =
        (isGroupMode || !state_.HasAnyTracks()) ? 0U : state_.CurrentTrack().id;
    const bool isCur = (!isGroupMode && tr.id != 0U && tr.id == curId);
    row.isCurrent = isCur;
    if (isCur) {
        lv_obj_add_style(row.btn, theme_.AccentTintRow(), LV_PART_MAIN);
        lv_obj_add_style(row.titleLbl, theme_.LabelAccent(), LV_PART_MAIN);
        lv_obj_set_hidden(row.eqWrap, false);
        for (int b = 0; b < 3; ++b) {
            lv_obj_set_size(row.eqBars[b], 2, state_.isPlaying ? (3 + b * 3) : 2);
            lv_obj_set_style_bg_color(row.eqBars[b], lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
        }
    } else {
        lv_obj_add_style(row.titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    }
    if (isSelected) {
        lv_obj_add_style(row.btn, theme_.FocusState(), LV_PART_MAIN);
    }

    if (row.boundLogicalRow != static_cast<int32_t>(logicalRow)) {
        lv_label_set_text(row.titleLbl, tr.title.c_str());
        lv_label_set_text(row.artistLbl, tr.artist.c_str());
    }
    if (hasVirtualSource_ && virtualSource_.isGroupRows) {
        lv_obj_set_hidden(row.badge, true);
        lv_label_set_text(row.durLbl, LV_SYMBOL_RIGHT);
    } else {
        lv_obj_set_hidden(row.badge, false);
        ApplyTierBadge(row.badge, row.badgeLbl, theme_, tr, state_.animatedArtworkEnabled);
        lv_label_set_text(row.durLbl, MusicViewState::FormatDuration(tr.durationSec).c_str());
    }

    // Bounded 16-slot 36x36 RGB565 LRU thumbnail decode strictly for visible rows (exp. toggle).
    const std::string cKey = ThumbnailCache::CacheKeyFor(tr);
    const lv_image_dsc_t* dsc = nullptr;
    const bool canHaveArt = state_.experimentalListThumbnails &&
                            (!tr.coverPath.empty() || tr.hasEmbeddedArt) && presenter_ != nullptr;
    if (canHaveArt && thumbCache_.LookupOrDecode(tr, presenter_, decodeBudget, dsc) &&
        dsc != nullptr) {
        if (row.boundCoverKey != cKey || !row.thumbLoaded) {
            lv_image_set_src(row.thumbImg, dsc);
            row.boundCoverKey = cKey;
            row.thumbLoaded = true;
        }
        lv_obj_set_hidden(row.thumbImg, false);
        lv_obj_set_hidden(row.thumbFallbackIcon, true);
    } else {
        if (canHaveArt && decodeBudget <= 0) {
            pendingThumbDecode_ = true;
        }
        row.boundCoverKey.clear();
        row.thumbLoaded = false;
        MediaIcon fallback = MediaIcon::MusicNote;
        if (hasVirtualSource_ && virtualSource_.isGroupRows) {
            if (category_ == MusicCategory::Albums) {
                fallback = MediaIcon::AlbumDisc;
            } else if (category_ == MusicCategory::Artists) {
                fallback = MediaIcon::Artist;
            } else if (category_ == MusicCategory::Genres) {
                fallback = MediaIcon::Tag;
            }
        }
        SetMediaIcon(row.thumbFallbackIcon, fallback, theme_.MutedHex());
        lv_obj_set_hidden(row.thumbImg, true);
        lv_obj_set_hidden(row.thumbFallbackIcon, false);
    }
    row.boundTrackId = tr.id;
}

void WorkbenchMusicLibraryScreen::UpdateVirtualScrollbar() {
    if (vScrollTrack_ == nullptr || vScrollThumb_ == nullptr) {
        return;
    }
    const uint32_t poolSz = static_cast<uint32_t>(pool_.size());
    if (totalVirtualRows_ <= poolSz || poolSz == 0U) {
        lv_obj_set_hidden(vScrollTrack_, true);
        return;
    }
    lv_obj_set_hidden(vScrollTrack_, false);
    const int32_t trackH = std::max<int32_t>(24, lv_obj_get_style_height(vScrollTrack_, LV_PART_MAIN));
    const int32_t thumbH = std::max<int32_t>(
        16, static_cast<int32_t>((static_cast<uint64_t>(trackH) * poolSz) / totalVirtualRows_));
    const int32_t maxTop = static_cast<int32_t>(totalVirtualRows_ - poolSz);
    const int32_t y = (maxTop > 0) ? static_cast<int32_t>(
                                         (static_cast<uint64_t>(topRow_) * (trackH - thumbH)) /
                                         static_cast<uint64_t>(maxTop))
                                   : 0;
    lv_obj_set_height(vScrollThumb_, thumbH);
    lv_obj_set_y(vScrollThumb_, y);
}

void WorkbenchMusicLibraryScreen::BindVirtualWindow(int decodeBudget) {
    if (!isTrackListMode_) {
        return;
    }
    RefreshMetaWindow();
    pendingThumbDecode_ = false;
    bool anyCurrent = false;
    for (std::size_t s = 0; s < pool_.size(); ++s) {
        const uint32_t logicalRow = static_cast<uint32_t>(topRow_) + static_cast<uint32_t>(s);
        if (logicalRow >= totalVirtualRows_) {
            lv_obj_set_hidden(pool_[s].btn, true);
            pool_[s].boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(pool_[s].btn, false);
        UpdateVirtualRowVisual(pool_[s], logicalRow,
                               static_cast<int32_t>(logicalRow) == selectedRow_, decodeBudget);
        pool_[s].boundLogicalRow = static_cast<int32_t>(logicalRow);
        anyCurrent = anyCurrent || pool_[s].isCurrent;
    }
    UpdateVirtualScrollbar();
    if (anyCurrent && state_.isPlaying) {
        StartEqTimer();
    } else {
        StopEqTimer();
    }
}

void WorkbenchMusicLibraryScreen::StepVirtualSelection(int32_t delta) {
    if (!isTrackListMode_ || totalVirtualRows_ == 0U || delta == 0) {
        return;
    }
    const int32_t maxRow = static_cast<int32_t>(totalVirtualRows_) - 1;
    const int32_t next = std::clamp<int32_t>(selectedRow_ + delta, 0, maxRow);
    if (next == selectedRow_) {
        return;
    }
    SetFocusIndex(static_cast<std::size_t>(next));
}

void WorkbenchMusicLibraryScreen::HandleSentinelFocus(int direction) {
    if (suppressSentinel_ || !isTrackListMode_) {
        return;
    }
    StepVirtualSelection(direction);
    suppressSentinel_ = true;
    if (group_ != nullptr && anchorSentinel_ != nullptr) {
        lv_group_focus_obj(anchorSentinel_);
    }
    suppressSentinel_ = false;
}

void WorkbenchMusicLibraryScreen::ActivateVirtualSelected() {
    if (!isTrackListMode_ || totalVirtualRows_ == 0U) {
        return;
    }
    const uint32_t row = static_cast<uint32_t>(selectedRow_);
    if (hasShuffleRow_ && row == 0U) {
        if (hasVirtualSource_ && virtualSource_.onShuffle) {
            virtualSource_.onShuffle();
            return;
        }
        if (presenter_ != nullptr) {
            presenter_->PlaySubset(subsetIndices_, 0, /*shuffleNow=*/true);
        } else {
            state_.ShuffleAll();
        }
        if (onOpenNowPlaying_) {
            onOpenNowPlaying_();
        }
        return;
    }
    const uint32_t trackPos = hasShuffleRow_ ? (row - 1U) : row;
    if (hasVirtualSource_) {
        if (virtualSource_.onPlayAt) {
            virtualSource_.onPlayAt(trackPos);
        }
        return;
    }
    if (trackPos >= subsetIndices_.size()) {
        return;
    }
    if (presenter_ != nullptr) {
        presenter_->PlaySubset(subsetIndices_, trackPos, /*shuffleNow=*/false);
    } else {
        state_.SelectTrack(subsetIndices_[trackPos]);
    }
    if (onOpenNowPlaying_) {
        onOpenNowPlaying_();
    }
}

void WorkbenchMusicLibraryScreen::ClickVirtualSlot(std::size_t slotIndex) {
    if (!isTrackListMode_ || slotIndex >= pool_.size()) {
        return;
    }
    const uint32_t logicalRow = static_cast<uint32_t>(topRow_) + static_cast<uint32_t>(slotIndex);
    if (logicalRow >= totalVirtualRows_) {
        return;
    }
    selectedRow_ = static_cast<int32_t>(logicalRow);
    savedFocusIndex_ = logicalRow;
    ActivateVirtualSelected();
}

// ---------------------------------------------------------------------------
// WorkbenchPlaylistPickerScreen
// ---------------------------------------------------------------------------

WorkbenchPlaylistPickerScreen::WorkbenchPlaylistPickerScreen(WorkbenchTheme& theme,
                                                             MusicViewState& state,
                                                             MusicPresenter& presenter,
                                                             WorkbenchToast* toast,
                                                             SavedCallback onSaved)
    : theme_(theme),
      state_(state),
      presenter_(presenter),
      toast_(toast),
      onSaved_(std::move(onSaved)) {}

WorkbenchPlaylistPickerScreen::~WorkbenchPlaylistPickerScreen() {
    DestroyView();
}

namespace {

struct PickerSentinelBinding {
    WorkbenchPlaylistPickerScreen* screen = nullptr;
    int direction = 0;
};

void PickerSentinelFocusCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* b = static_cast<PickerSentinelBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->HandleSentinelFocus(b->direction);
    }
}

void PickerSentinelClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<PickerSentinelBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        const std::size_t idx = b->screen->FocusIndex();
        if (idx > 0U) {
            b->screen->ToggleTrack(idx - 1U);
        }
    }
}

void PickerSentinelDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<PickerSentinelBinding*>(lv_event_get_user_data(e));
}

void PickerPoolClickDispatch(void* screen, std::size_t slotIndex) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->ClickPoolSlot(slotIndex);
}

lv_obj_t* MakePickerSentinel(lv_obj_t* parent, WorkbenchPlaylistPickerScreen* screen,
                             int direction) {
    lv_obj_t* s = lv_obj_create(parent);
    lv_obj_set_size(s, 1, 1);
    lv_obj_set_ignore_layout(s, true);
    lv_obj_set_pos(s, -10, -10);
    lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s, false);
    auto* b = new PickerSentinelBinding{screen, direction};
    if (direction != 0) {
        lv_obj_add_event_cb(s, &PickerSentinelFocusCb, LV_EVENT_FOCUSED, b);
    } else {
        lv_obj_add_event_cb(s, &PickerSentinelClickCb, LV_EVENT_CLICKED, b);
    }
    lv_obj_add_event_cb(s, &PickerSentinelDeleteCb, LV_EVENT_DELETE, b);
    return s;
}

void UpdatePickerBadge(lv_obj_t* badge, lv_obj_t* lbl, const WorkbenchTheme& theme,
                       const TrackInfo& track, bool animEnabled) {
    lv_obj_remove_style(badge, theme.BadgeGif(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeArt(), LV_PART_MAIN);
    lv_obj_remove_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    if (track.hasGif && animEnabled) {
        lv_obj_add_style(badge, theme.BadgeGif(), LV_PART_MAIN);
        lv_label_set_text(lbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        lv_obj_add_style(badge, theme.BadgeArt(), LV_PART_MAIN);
        lv_label_set_text(lbl, "ART");
        return;
    }
    lv_obj_add_style(badge, theme.BadgeNone(), LV_PART_MAIN);
    lv_label_set_text(lbl, "NO ART");
}

}  // namespace

void WorkbenchPlaylistPickerScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    builtSdAvailable_ = state_.sdAvailable;
    lastLightMode_ = theme_.IsLightMode();
    selectedIds_.clear();
    metaWindow_.clear();
    pickerPool_.clear();
    totalRows_ = TotalTrackCount();
    draftName_ = presenter_.NextAutoPlaylistName();
    saveBtn_ = nullptr;
    saveBtnLabel_ = nullptr;
    prevSentinel_ = nullptr;
    anchorSentinel_ = nullptr;
    nextSentinel_ = nullptr;

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        std::vector<lv_obj_t*> sdBtns;
        BuildSdCardRemovedPane(root, theme_, group_, sdBtns, this, &PickerBackDispatch,
                               static_cast<bool>(onSaved_));
        if (!sdBtns.empty()) {
            lv_group_focus_obj(sdBtns[0]);
        }
        return;
    }

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 6, LV_PART_MAIN);

    lv_obj_t* header = lv_obj_create(root);
    lv_obj_set_size(header, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(header, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(header, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(header, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(header, false);

    lv_obj_t* nameBox = lv_obj_create(header);
    lv_obj_add_style(nameBox, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_height(nameBox, 30);
    lv_obj_set_flex_grow(nameBox, 1);
    lv_obj_set_style_pad_hor(nameBox, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(nameBox, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(nameBox, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(nameBox, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(nameBox, false);

    lv_obj_t* nameLbl = lv_label_create(nameBox);
    lv_label_set_text(nameLbl, draftName_.c_str());
    lv_obj_add_style(nameLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(nameLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    saveBtn_ = lv_button_create(header);
    theme_.ApplyPrimaryFocusable(saveBtn_);
    lv_obj_set_height(saveBtn_, 30);
    lv_obj_set_style_pad_hor(saveBtn_, 12, LV_PART_MAIN);
    saveBtnLabel_ = lv_label_create(saveBtn_);
    lv_label_set_text(saveBtnLabel_, "Save (0)");
    lv_obj_set_style_text_font(saveBtnLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_center(saveBtnLabel_);
    AttachClick(saveBtn_, this, 0, &PickerSaveDispatch);

    scroll_ = lv_obj_create(root);
    lv_obj_set_width(scroll_, LV_PCT(100));
    lv_obj_set_flex_grow(scroll_, 1);
    lv_obj_set_height(scroll_, 0);
    lv_obj_set_style_bg_opa(scroll_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll_, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll_, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll_, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_NONE);
    scrollTrack_ = nullptr;
    scrollThumb_ = nullptr;
    RebuildTrackList();
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchPlaylistPickerScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    pickerPool_.clear();
    metaWindow_.clear();
    prevSentinel_ = nullptr;
    anchorSentinel_ = nullptr;
    nextSentinel_ = nullptr;
    scrollTrack_ = nullptr;
    scrollThumb_ = nullptr;
    saveBtn_ = nullptr;
    saveBtnLabel_ = nullptr;
    scroll_ = nullptr;
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

void WorkbenchPlaylistPickerScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    if (state_.sdAvailable != builtSdAvailable_ || theme_.IsLightMode() != lastLightMode_) {
        lv_obj_t* host = root_;
        DestroyView();
        lv_obj_clean(host);
        BuildView(host, profile_);
    }
}

void WorkbenchPlaylistPickerScreen::TriggerBack() {
    if (onSaved_) {
        onSaved_();
    }
}

std::size_t WorkbenchPlaylistPickerScreen::FocusIndex() const {
    return static_cast<std::size_t>(std::max<int32_t>(0, selectedRow_));
}

void WorkbenchPlaylistPickerScreen::SetFocusIndex(std::size_t index) {
    const std::size_t maxIdx = static_cast<std::size_t>(totalRows_);
    selectedRow_ = static_cast<int32_t>(std::min(index, maxIdx));
    savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
    if (selectedRow_ > 0 && !pickerPool_.empty()) {
        const int32_t trackRow = selectedRow_ - 1;
        const int32_t poolSz = static_cast<int32_t>(pickerPool_.size());
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalRows_) - poolSz);
        if (trackRow < topRow_) {
            topRow_ = trackRow;
        } else if (trackRow >= topRow_ + poolSz) {
            topRow_ = trackRow - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
    }
    BindPickerWindow();
    if (group_ == nullptr) {
        return;
    }
    suppressSentinel_ = true;
    if (selectedRow_ == 0 && saveBtn_ != nullptr) {
        lv_group_focus_obj(saveBtn_);
    } else if (anchorSentinel_ != nullptr) {
        lv_group_focus_obj(anchorSentinel_);
    }
    suppressSentinel_ = false;
}

void WorkbenchPlaylistPickerScreen::HandleSentinelFocus(int direction) {
    if (suppressSentinel_) {
        return;
    }
    const int32_t next = std::clamp<int32_t>(selectedRow_ + direction, 0,
                                             static_cast<int32_t>(totalRows_));
    SetFocusIndex(static_cast<std::size_t>(next));
}

void WorkbenchPlaylistPickerScreen::ClickPoolSlot(std::size_t slotIndex) {
    if (slotIndex >= pickerPool_.size()) {
        return;
    }
    const uint32_t trackIdx = static_cast<uint32_t>(std::max<int32_t>(0, topRow_)) +
                              static_cast<uint32_t>(slotIndex);
    if (trackIdx >= totalRows_) {
        return;
    }
    selectedRow_ = static_cast<int32_t>(trackIdx + 1U);
    savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
    ToggleTrack(trackIdx);
}

void WorkbenchPlaylistPickerScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

uint32_t WorkbenchPlaylistPickerScreen::TotalTrackCount() const {
    if (presenter_.UseDiskIndex()) {
        return presenter_.TotalTrackCount();
    }
    return static_cast<uint32_t>(state_.tracks.size());
}

bool WorkbenchPlaylistPickerScreen::FetchTrackAt(uint32_t idx, TrackInfo& out) const {
    const auto it = metaWindow_.find(idx);
    if (it != metaWindow_.end()) {
        out = it->second;
        return true;
    }
    if (presenter_.UseDiskIndex()) {
        return presenter_.FetchPagedTrackAt(idx, out);
    }
    if (idx < state_.tracks.size()) {
        out = state_.tracks[idx];
        return true;
    }
    return false;
}

void WorkbenchPlaylistPickerScreen::RefreshMetaWindow() const {
    if (totalRows_ == 0U) {
        metaWindow_.clear();
        return;
    }
    const int32_t radius = ListWindowMetrics::ForLayout(profile_.layoutClass).prefetchRadius;
    const int32_t focusTrack = std::max<int32_t>(0, selectedRow_ - 1);
    const uint32_t lo = static_cast<uint32_t>(std::max<int32_t>(0, focusTrack - radius));
    const uint32_t hi =
        std::min<uint32_t>(totalRows_ - 1U, static_cast<uint32_t>(focusTrack + radius));
    for (auto it = metaWindow_.begin(); it != metaWindow_.end();) {
        if (it->first < lo || it->first > hi) {
            it = metaWindow_.erase(it);
        } else {
            ++it;
        }
    }
    for (uint32_t pos = lo; pos <= hi; ++pos) {
        if (metaWindow_.find(pos) != metaWindow_.end()) {
            continue;
        }
        TrackInfo tr{};
        const bool ok = presenter_.UseDiskIndex()
                            ? presenter_.FetchPagedTrackAt(pos, tr)
                            : (pos < state_.tracks.size() && ((tr = state_.tracks[pos]), true));
        if (ok) {
            metaWindow_.emplace(pos, std::move(tr));
        }
    }
}

void WorkbenchPlaylistPickerScreen::RebuildTrackList() {
    if (scroll_ == nullptr) {
        return;
    }
    lv_obj_clean(scroll_);
    lv_group_remove_all_objs(group_);
    pickerPool_.clear();
    metaWindow_.clear();
    totalRows_ = TotalTrackCount();

    if (saveBtn_ != nullptr) {
        lv_group_add_obj(group_, saveBtn_);
    }
    if (saveBtnLabel_ != nullptr) {
        lv_label_set_text(saveBtnLabel_,
                          ("Save (" + std::to_string(SelectedCount()) + ")").c_str());
    }
    if (totalRows_ == 0U) {
        lv_obj_t* empty = lv_label_create(scroll_);
        lv_label_set_text(empty, "No audio files to add.");
        lv_obj_add_style(empty, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 8, LV_PART_MAIN);
        return;
    }

    prevSentinel_ = MakePickerSentinel(scroll_, this, -1);
    anchorSentinel_ = MakePickerSentinel(scroll_, this, 0);
    nextSentinel_ = MakePickerSentinel(scroll_, this, +1);
    lv_group_add_obj(group_, prevSentinel_);
    lv_group_add_obj(group_, anchorSentinel_);
    lv_group_add_obj(group_, nextSentinel_);

    const int32_t rowH = 34;
    const int32_t rowGap = 4;
    const int32_t barH = (profile_.layoutClass == core::LayoutClass::Qvga) ? 20 : 26;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - 58);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        static_cast<std::size_t>(totalRows_),
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));
    pickerPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        PickerRow r{};
        r.btn = lv_button_create(scroll_);
        theme_.ApplyContentRowButton(r.btn, /*compact=*/true);
        lv_obj_set_size(r.btn, LV_PCT(100), 34);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.label = lv_label_create(r.btn);
        lv_obj_add_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_label_set_long_mode(r.label, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.label, 1);
        lv_obj_set_height(r.label, lv_font_get_line_height(&lv_font_montserrat_12));
        lv_obj_set_style_text_font(r.label, &lv_font_montserrat_12, LV_PART_MAIN);

        r.badge = lv_obj_create(r.btn);
        lv_obj_set_size(r.badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(r.badge, false);
        lv_obj_set_clickable(r.badge, false);
        r.badgeLbl = lv_label_create(r.badge);
        lv_obj_set_style_text_font(r.badgeLbl, &lv_font_montserrat_10, LV_PART_MAIN);

        AttachClick(r.btn, this, s, &PickerPoolClickDispatch);
        pickerPool_.push_back(r);
    }
    const int32_t trackH = std::max<int32_t>(24, availH);
    scrollTrack_ = lv_obj_create(scroll_);
    lv_obj_set_ignore_layout(scrollTrack_, true);
    lv_obj_set_size(scrollTrack_, 4, trackH);
    lv_obj_align(scrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(scrollTrack_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollTrack_, theme_.IsLightMode() ? 22U : 26U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollTrack_, false);
    lv_obj_set_clickable(scrollTrack_, false);
    scrollThumb_ = lv_obj_create(scrollTrack_);
    lv_obj_set_size(scrollThumb_, 4, 20);
    lv_obj_set_style_bg_color(scrollThumb_,
                              lv_color_hex(theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollThumb_, 170U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollThumb_, false);
    lv_obj_set_clickable(scrollThumb_, false);
    lv_obj_set_hidden(scrollTrack_, totalRows_ <= pickerPool_.size());
    BindPickerWindow();
}

void WorkbenchPlaylistPickerScreen::BindPickerWindow() {
    RefreshMetaWindow();
    if (scrollTrack_ != nullptr && scrollThumb_ != nullptr && !pickerPool_.empty()) {
        const uint32_t poolSz = static_cast<uint32_t>(pickerPool_.size());
        if (totalRows_ <= poolSz) {
            lv_obj_set_hidden(scrollTrack_, true);
        } else {
            lv_obj_set_hidden(scrollTrack_, false);
            const int32_t trackH =
                std::max<int32_t>(24, lv_obj_get_style_height(scrollTrack_, LV_PART_MAIN));
            const int32_t thumbH = std::max<int32_t>(
                16, static_cast<int32_t>((static_cast<uint64_t>(trackH) * poolSz) / totalRows_));
            const int32_t maxTop = static_cast<int32_t>(totalRows_ - poolSz);
            const int32_t y = (maxTop > 0)
                                  ? static_cast<int32_t>(
                                        (static_cast<uint64_t>(topRow_) * (trackH - thumbH)) /
                                        static_cast<uint64_t>(maxTop))
                                  : 0;
            lv_obj_set_height(scrollThumb_, thumbH);
            lv_obj_set_y(scrollThumb_, y);
        }
    }
    const int32_t focusTrack = selectedRow_ - 1;
    for (std::size_t s = 0; s < pickerPool_.size(); ++s) {
        PickerRow& r = pickerPool_[s];
        const int32_t logical = topRow_ + static_cast<int32_t>(s);
        if (logical < 0 || static_cast<uint32_t>(logical) >= totalRows_) {
            lv_obj_set_hidden(r.btn, true);
            r.boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        TrackInfo t{};
        if (!FetchTrackAt(static_cast<uint32_t>(logical), t)) {
            continue;
        }
        const bool on = (selectedIds_.find(t.id) != selectedIds_.end());
        if (on) {
            lv_obj_add_style(r.btn, theme_.AccentTintRow(), LV_PART_MAIN);
            lv_obj_remove_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_add_style(r.label, theme_.LabelAccent(), LV_PART_MAIN);
        } else {
            lv_obj_remove_style(r.btn, theme_.AccentTintRow(), LV_PART_MAIN);
            lv_obj_remove_style(r.label, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_add_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
        }
        if (logical == focusTrack) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
        }
        const std::string text = (on ? std::string(LV_SYMBOL_OK " ") : std::string()) + t.title;
        lv_label_set_text(r.label, text.c_str());
        if (r.boundLogicalRow != logical) {
            UpdatePickerBadge(r.badge, r.badgeLbl, theme_, t, state_.animatedArtworkEnabled);
            r.boundLogicalRow = logical;
        }
    }
}

void WorkbenchPlaylistPickerScreen::ToggleTrack(std::size_t trackIndex) {
    TrackInfo t{};
    if (!FetchTrackAt(static_cast<uint32_t>(trackIndex), t) || t.id == 0U) {
        return;
    }
    const auto it = selectedIds_.find(t.id);
    if (it != selectedIds_.end()) {
        selectedIds_.erase(it);
    } else {
        selectedIds_.insert(t.id);
    }
    BindPickerWindow();
    if (saveBtnLabel_ != nullptr) {
        lv_label_set_text(saveBtnLabel_,
                          ("Save (" + std::to_string(SelectedCount()) + ")").c_str());
    }
}

void WorkbenchPlaylistPickerScreen::TriggerSave() {
    if (!state_.sdAvailable) {
        if (toast_ != nullptr) {
            toast_->Show("Insert microSD card first", ToastKind::Error);
        }
        return;
    }
    const std::vector<uint32_t> ids = SelectedTrackIds();
    if (ids.empty()) {
        if (toast_ != nullptr) {
            toast_->Show("Select at least 1 song", ToastKind::Error);
        }
        return;
    }
    const bool ok = presenter_.CreatePlaylistWithTracks(draftName_, ids);
    if (toast_ != nullptr) {
        toast_->Show(ok ? ("Saved \"" + draftName_ + "\"") : "Save failed",
                     ok ? ToastKind::Success : ToastKind::Error);
    }
    if (ok && onSaved_) {
        onSaved_();
    }
}

std::size_t WorkbenchPlaylistPickerScreen::SelectedCount() const {
    return selectedIds_.size();
}

std::vector<uint32_t> WorkbenchPlaylistPickerScreen::SelectedTrackIds() const {
    return std::vector<uint32_t>(selectedIds_.begin(), selectedIds_.end());
}

}  // namespace player::presentation