#include "workbench/WorkbenchHomeInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "music/ListWindowMetrics.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {
using namespace wb_home;

lv_obj_t* WorkbenchHomeScreen::AddGlassAppTile(lv_obj_t* parent, const char* symbol,
                                               uint32_t badgeHex, const char* title,
                                               const std::string& sub, int actionId,
                                               lv_obj_t*& outSubLabel, bool compact,
                                               int vectorIcon) {
    lv_obj_t* card = lv_button_create(parent);
    lv_obj_add_style(card, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(card);
    lv_obj_set_height(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_radius(card, compact ? 14 : 18, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, compact ? 9 : 14, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, compact ? 4 : 6, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(card, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    MakeIconBadge(card, symbol, badgeHex, compact ? 28 : 42, compact ? 8 : 12, vectorIcon);

    lv_obj_t* textCol = MakeFlexColumn(card, 1, LV_FLEX_ALIGN_END);
    lv_obj_set_size(textCol, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* titleLbl = lv_label_create(textCol);
    lv_label_set_text(titleLbl, title);
    lv_obj_add_style(titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(titleLbl, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_16);

    outSubLabel = lv_label_create(textCol);
    lv_label_set_text(outSubLabel, sub.c_str());
    lv_obj_add_style(outSubLabel, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(outSubLabel, compact ? &lv_font_montserrat_10 : &lv_font_montserrat_12);

    RegisterFocusable(card, actionId);
    gaussianTargets_.push_back(card);
    return card;
}

lv_obj_t* WorkbenchHomeScreen::AddGlassMenuRow(lv_obj_t* parent, const char* symbol,
                                               uint32_t badgeHex, const char* title,
                                               const std::string& sub, int actionId,
                                               lv_obj_t*& outSubLabel, int vectorIcon) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_add_style(btn, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(btn, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(btn, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    MakeIconBadge(btn, symbol, badgeHex, 36, 10, vectorIcon);

    lv_obj_t* textCol = MakeFlexColumn(btn, 2, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(textCol, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(textCol, 1);

    lv_obj_t* titleLbl = lv_label_create(textCol);
    lv_label_set_text(titleLbl, title);
    lv_obj_add_style(titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(titleLbl, &lv_font_montserrat_16);

    outSubLabel = lv_label_create(textCol);
    lv_label_set_text(outSubLabel, sub.c_str());
    lv_obj_add_style(outSubLabel, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(outSubLabel, &lv_font_montserrat_12);

    lv_obj_t* chev = lv_label_create(btn);
    lv_label_set_text(chev, LV_SYMBOL_RIGHT);
    lv_obj_add_style(chev, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(chev, &lv_font_montserrat_12, LV_PART_MAIN);

    RegisterFocusable(btn, actionId);
    gaussianTargets_.push_back(btn);
    return btn;
}

lv_obj_t* WorkbenchHomeScreen::BuildArtTile(lv_obj_t* parent, uint16_t sizePx, bool showBadge) {
    artSizePx_ = sizePx;
    artBox_ = lv_obj_create(parent);
    lv_obj_set_size(artBox_, sizePx, sizePx);
    lv_obj_set_style_radius(artBox_, sizePx <= 40 ? LV_RADIUS_CIRCLE : 12, LV_PART_MAIN);
    lv_obj_set_style_bg_color(
        artBox_, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
        LV_PART_MAIN);
    lv_obj_set_style_bg_opa(artBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(artBox_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(artBox_, theme_.IsLightMode() ? 42U : 48U, LV_PART_MAIN);
    lv_obj_set_style_border_width(artBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(artBox_, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(artBox_, true, LV_PART_MAIN);
    lv_obj_set_scrollable(artBox_, false);
    lv_obj_set_clickable(artBox_, false);

    artPlaceholder_ = theme_.CreateVinylPlaceholder(artBox_, sizePx);
    artImg_ = nullptr;
    if (showBadge) {
        theme_.CreateCoverCornerBadge(artBox_, artBadge_, artBadgeLabel_);
    }
    return artBox_;
}

lv_obj_t* WorkbenchHomeScreen::BuildWideNowPlayingHero(lv_obj_t* parent) {
    lv_obj_t* hero = lv_button_create(parent);
    lv_obj_add_style(hero, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(hero);
    lv_obj_set_size(hero, 300, LV_PCT(100));
    lv_obj_set_style_radius(hero, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(hero, 18, LV_PART_MAIN);
    lv_obj_set_style_pad_row(hero, 12, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(hero, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* topRow = lv_obj_create(hero);
    lv_obj_set_size(topRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(topRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(topRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(topRow, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(topRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(topRow, false);
    lv_obj_set_clickable(topRow, false);

    npStatusLabel_ = lv_label_create(topRow);
    lv_obj_add_style(npStatusLabel_, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npStatusLabel_, theme_.ScaleFont(&lv_font_montserrat_10),
                               LV_PART_MAIN);

    npPlayIcon_ = CreateMediaIcon(topRow, MediaIcon::Play, theme_.TextHex(), 16);

    BuildArtTile(hero, 168, /*showBadge=*/true);

    lv_obj_t* meta = MakeFlexColumn(hero, 2, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    npTitleLabel_ = lv_label_create(meta);
    lv_obj_add_style(npTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_align(npTitleLabel_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    SetSingleLineTruncated(npTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_16));
    npArtistLabel_ = lv_label_create(meta);
    lv_obj_add_style(npArtistLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_align(npArtistLabel_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    SetSingleLineTruncated(npArtistLabel_, theme_.ScaleFont(&lv_font_montserrat_12));

    lv_obj_t* progRow = lv_obj_create(hero);
    lv_obj_set_size(progRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(progRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(progRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(progRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(progRow, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(progRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(progRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(progRow, false);
    lv_obj_set_clickable(progRow, false);

    npBar_ = lv_bar_create(progRow);
    lv_obj_set_height(npBar_, 5);
    lv_obj_set_flex_grow(npBar_, 1);
    lv_obj_add_style(npBar_, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(npBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(npBar_, 0, 1000);

    npTimeLabel_ = lv_label_create(progRow);
    lv_obj_add_style(npTimeLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npTimeLabel_, theme_.ScaleFont(&lv_font_montserrat_10),
                               LV_PART_MAIN);

    RegisterFocusable(hero, kActionNowPlaying);
    gaussianTargets_.push_back(hero);
    return hero;
}

lv_obj_t* WorkbenchHomeScreen::BuildGlassMiniDock(lv_obj_t* parent, uint16_t artSize,
                                                  bool compact) {
    lv_obj_t* dock = lv_button_create(parent);
    lv_obj_add_style(dock, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(dock);
    lv_obj_set_size(dock, LV_PCT(100), compact ? 48 : 56);
    lv_obj_set_style_radius(dock, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(dock, compact ? 8 : 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(dock, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_column(dock, compact ? 8 : 10, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(dock, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildArtTile(dock, artSize, /*showBadge=*/false);

    lv_obj_t* info = MakeFlexColumn(dock, 1, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(info, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(info, 1);

    npTitleLabel_ = lv_label_create(info);
    lv_obj_add_style(npTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(npTitleLabel_, &lv_font_montserrat_12);

    npArtistLabel_ = lv_label_create(info);
    lv_obj_add_style(npArtistLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(npArtistLabel_, &lv_font_montserrat_10);

    if (!compact) {
        npBar_ = lv_bar_create(dock);
        lv_obj_set_size(npBar_, profile_.layoutClass == core::LayoutClass::Wide ? 180 : 96, 4);
        lv_obj_add_style(npBar_, theme_.ProgressTrack(), LV_PART_MAIN);
        lv_obj_add_style(npBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
        lv_bar_set_range(npBar_, 0, 1000);
    }

    npTimeLabel_ = lv_label_create(dock);
    lv_obj_add_style(npTimeLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npTimeLabel_, &lv_font_montserrat_10, LV_PART_MAIN);

    npPlayIcon_ = CreateMediaIcon(dock, MediaIcon::Play, theme_.TextHex(), 15);
    lv_obj_set_style_pad_right(dock, 12, LV_PART_MAIN);

    RegisterFocusable(dock, kActionNowPlaying);
    gaussianTargets_.push_back(dock);
    return dock;
}

std::string WorkbenchHomeScreen::MusicSubtitle() const {
    if (!musicState_.sdAvailable) {
        return "No SD";
    }
    return PluralizeCount(musicState_.TotalTrackCount(), "track", "tracks");
}

std::string WorkbenchHomeScreen::WorkoutSubtitle() const {
    if (workoutState_.session.active) {
        return WorkoutViewState::FormatClock(workoutState_.session.elapsedSec);
    }
    return workoutState_.history.empty()
               ? "Ready"
               : PluralizeCount(workoutState_.history.size(), "log", "logs");
}

std::string WorkbenchHomeScreen::SettingsSubtitle() const {
    if (profile_.layoutClass == core::LayoutClass::Qvga) {
        return "System";
    }
    return ThemeTokens::ResolveAccent(settingsState_.accent).name;
}

std::string WorkbenchHomeScreen::PlayingTimeText() const {
    return !musicState_.HasAnyTracks() ? "0:00"
                                      : MusicViewState::FormatDuration(musicState_.elapsedSec);
}

std::string WorkbenchHomeScreen::WideWorkoutCardText() const {
    if (workoutState_.session.active) {
        return "Active (" + WorkoutViewState::FormatClock(workoutState_.session.elapsedSec) + ")";
    }
    return std::to_string(workoutState_.history.size()) + " Saved Sessions";
}

std::string WorkbenchHomeScreen::WideStorageCardText() const {
    return musicState_.sdAvailable ? "Internal + microSD" : "Internal Flash Only";
}

void WorkbenchHomeScreen::ApplyTextUpdates() {
    const std::string hdrSub =
        musicState_.sdAvailable
            ? (std::to_string(musicState_.TotalTrackCount()) + " songs ready  \xE2\x80\xA2  Offline")
            : "Offline mode  \xE2\x80\xA2  microSD removed";
    const std::string mSub = MusicSubtitle();
    const std::string wSub = WorkoutSubtitle();
    const std::string sSub = SettingsSubtitle();
    const std::string timeStr = PlayingTimeText();
    const std::string wwText = WideWorkoutCardText();
    const std::string wsText = WideStorageCardText();

    const bool hasTracks = musicState_.HasAnyTracks();
    const TrackInfo empty{};
    const TrackInfo& tr = hasTracks ? musicState_.CurrentTrack() : empty;
    const std::string npTitle = hasTracks ? tr.title : "No Music Found";
    const std::string npArtist = hasTracks ? tr.artist : "Add music to sdcard/Music";
    const uint32_t dur = std::max<uint32_t>(1U, tr.durationSec);
    const int32_t permille =
        hasTracks ? static_cast<int32_t>((std::min(musicState_.elapsedSec, tr.durationSec) * 1000ULL) / dur)
                  : 0;

    const std::string key = hdrSub + "|" + mSub + "|" + wSub + "|" + sSub + "|" + timeStr + "|" +
                            npTitle + "|" + npArtist + "|" + wwText + "|" + wsText + "|" +
                            (musicState_.isPlaying ? "1" : "0") + "|" + std::to_string(permille) +
                            "|" + std::to_string(theme_.AccentHex()) + "|" +
                            (theme_.IsLightMode() ? "L" : "D") + "|" +
                            (wallpaperLoaded_ ? "W" : "N");
    if (key == lastTextKey_) {
        return;
    }
    lastTextKey_ = key;

    // Built-in wallpapers are dark OLED imagery; keep header ink crisp white over loaded art
    // and fall back cleanly to theme colors when no wallpaper loaded (e.g. missing CustomSd).
    if (headerTitleLabel_ != nullptr) {
        lv_obj_set_style_text_color(
            headerTitleLabel_, lv_color_hex(wallpaperLoaded_ ? 0xF8FAFCU : theme_.TextHex()),
            LV_PART_MAIN);
    }
    if (headerSubLabel_ != nullptr) {
        lv_label_set_text(headerSubLabel_, hdrSub.c_str());
        lv_obj_set_style_text_color(
            headerSubLabel_, lv_color_hex(wallpaperLoaded_ ? 0xE2E8F0U : theme_.MutedHex()),
            LV_PART_MAIN);
    }
    if (npStatusLabel_ != nullptr) {
        lv_label_set_text(npStatusLabel_,
                          hasTracks ? (musicState_.isPlaying ? "NOW PLAYING" : "PAUSED") : "IDLE");
    }
    if (musicSubLabel_ != nullptr) {
        lv_label_set_text(musicSubLabel_, mSub.c_str());
    }
    if (workoutSubLabel_ != nullptr) {
        lv_label_set_text(workoutSubLabel_, wSub.c_str());
    }
    if (settingsSubLabel_ != nullptr) {
        lv_label_set_text(settingsSubLabel_, sSub.c_str());
    }
    if (npTitleLabel_ != nullptr) {
        lv_label_set_text(npTitleLabel_, npTitle.c_str());
    }
    if (npArtistLabel_ != nullptr) {
        lv_label_set_text(npArtistLabel_, npArtist.c_str());
    }
    if (npTimeLabel_ != nullptr) {
        lv_label_set_text(npTimeLabel_, timeStr.c_str());
    }
    if (npBar_ != nullptr) {
        lv_bar_set_value(npBar_, permille, LV_ANIM_OFF);
    }
    if (npPlayIcon_ != nullptr) {
        SetMediaIcon(npPlayIcon_, musicState_.isPlaying ? MediaIcon::Pause : MediaIcon::Play,
                     theme_.TextHex());
    }
    if (wideWorkoutLabel_ != nullptr) {
        lv_label_set_text(wideWorkoutLabel_, wwText.c_str());
    }
    if (wideStorageLabel_ != nullptr) {
        lv_label_set_text(wideStorageLabel_, wsText.c_str());
    }
    for (const TileRef& tile : tileRefs_) {
        if (tile.module == nullptr || tile.subLabel == nullptr) {
            continue;
        }
        const std::string next = tile.module->SubtitleForLayout(profile_.layoutClass);
        const char* cur = lv_label_get_text(tile.subLabel);
        if (cur == nullptr || next != cur) {
            lv_label_set_text(tile.subLabel, next.c_str());
        }
    }
    if (hasTracks && artBadge_ != nullptr) {
        UpdateArtBadgeWidget(artBadge_, artBadgeLabel_, theme_, tr,
                             musicState_.animatedArtworkEnabled);
    }
}

}  // namespace player::presentation
