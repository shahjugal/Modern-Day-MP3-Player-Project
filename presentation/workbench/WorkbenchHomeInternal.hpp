#pragma once

#include <lvgl.h>

#include <cstdint>

#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {

struct WorkbenchHomeScreen::CoverStorage : WorkbenchImageBuffer {};

namespace wb_home {

enum HomeActionId {
    kActionMusic = 1,
    kActionWorkout = 2,
    kActionSettings = 3,
    kActionNowPlaying = 4,
    kActionShuffleSongs = 5,
    kActionAppTileBase = 100,
    kActionSlotOuterBase = 200,
};

inline constexpr uint32_t kMusicBadgeHex = AppBadgeColors::kMusic;
inline constexpr uint32_t kWorkoutBadgeHex = AppBadgeColors::kWorkout;
inline constexpr uint32_t kSettingsBadgeHex = AppBadgeColors::kSettings;

inline lv_obj_t* MakeFlexColumn(lv_obj_t* parent, int32_t gap, lv_flex_align_t mainAlign) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(col, false);
    return col;
}

inline lv_obj_t* MakeIconBadge(lv_obj_t* parent, const char* symbol, uint32_t bgHex, int32_t sizePx,
                               int32_t radius, int vectorIcon = -1) {
    lv_obj_t* badge = lv_obj_create(parent);
    lv_obj_set_size(badge, sizePx, sizePx);
    lv_obj_set_style_radius(badge, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(badge, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(badge, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);
    const uint32_t iconFg = WorkbenchTheme::HighContrastOnColor(bgHex);
    if (vectorIcon >= 0 && vectorIcon < static_cast<int>(MediaIcon::Count)) {
        lv_obj_t* ic = CreateMediaIcon(badge, static_cast<MediaIcon>(vectorIcon), iconFg,
                                       sizePx >= 36 ? 22 : 16);
        lv_obj_center(ic);
    } else {
        lv_obj_t* ic = lv_label_create(badge);
        lv_label_set_text(ic, symbol != nullptr ? symbol : "");
        lv_obj_set_style_text_color(ic, lv_color_hex(iconFg), LV_PART_MAIN);
        lv_obj_set_style_text_font(
            ic, sizePx >= 36 ? &lv_font_montserrat_16 : &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_center(ic);
    }
    return badge;
}

inline void SetSingleLineTruncated(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

inline void UpdateArtBadgeWidget(lv_obj_t* badge, lv_obj_t* badgeLbl, const WorkbenchTheme& theme,
                                 const TrackInfo& track, bool animEnabled) {
    if (track.hasGif && animEnabled) {
        theme.UpdateCoverCornerBadge(badge, badgeLbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        theme.UpdateCoverCornerBadge(badge, badgeLbl, "ART");
        return;
    }
    theme.UpdateCoverCornerBadge(badge, badgeLbl, "");
}

}  // namespace wb_home
}  // namespace player::presentation
