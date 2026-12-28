#include "workbench/WorkbenchHomeInternal.hpp"

#include <lvgl.h>

#include <algorithm>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchWallpapers.hpp"

namespace player::presentation {
using namespace wb_home;

void WorkbenchHomeScreen::ClearGaussianBlurPatches() {
    for (lv_obj_t* img : blurImgs_) {
        if (img != nullptr && lv_is_initialized()) {
            lv_obj_delete(img);
        }
    }
    blurImgs_.clear();
    blurPatches_.clear();
}

void WorkbenchHomeScreen::ApplyGaussianBlurPatches() {
    ClearGaussianBlurPatches();
    if (!wallpaper_ || !wallpaper_->valid || wallpaperImg_ == nullptr || root_ == nullptr) {
        return;
    }
    lv_obj_update_layout(root_);
    lv_area_t wpArea{};
    lv_obj_get_coords(wallpaperImg_, &wpArea);
    lv_area_t rootArea{};
    lv_obj_get_coords(root_, &rootArea);
    const int32_t rootPadL = lv_obj_get_style_pad_left(root_, LV_PART_MAIN);
    const int32_t rootPadT = lv_obj_get_style_pad_top(root_, LV_PART_MAIN);

    const uint32_t tintHex = theme_.IsLightMode() ? 0xFFFFFFU : 0x0E1422U;
    const uint8_t tintOpa = theme_.IsLightMode() ? 120U : 48U;

    for (lv_obj_t* target : gaussianTargets_) {
        if (target == nullptr) {
            continue;
        }
        lv_area_t ta{};
        lv_obj_get_coords(target, &ta);
        const int32_t rw = ta.x2 - ta.x1 + 1;
        const int32_t rh = ta.y2 - ta.y1 + 1;
        if (rw <= 2 || rh <= 2) {
            continue;
        }
        DecodedCover patch;
        if (!BlurRgb565RegionGaussian(wallpaper_->decoded.rgb565_pixels.data(),
                                      wallpaper_->decoded.width, wallpaper_->decoded.height,
                                      ta.x1 - wpArea.x1, ta.y1 - wpArea.y1,
                                      static_cast<uint16_t>(rw), static_cast<uint16_t>(rh),
                                      /*radius=*/9, tintHex, tintOpa, patch)) {
            continue;
        }
        auto storage = std::make_unique<CoverStorage>();
        storage->Assign(std::move(patch));

        // Mount each Gaussian blur patch as a sibling layer directly beneath the card (above
        // wallpaperImg_ at Z=0) so LVGL never clips or obscures the card's border/focus ring!
        lv_obj_t* img = lv_image_create(root_);
        lv_obj_set_ignore_layout(img, true);
        lv_obj_set_pos(img, (ta.x1 - rootArea.x1) - rootPadL, (ta.y1 - rootArea.y1) - rootPadT);
        lv_obj_set_size(img, storage->decoded.width, storage->decoded.height);
        lv_obj_set_style_radius(img, lv_obj_get_style_radius(target, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_clip_corner(img, true, LV_PART_MAIN);
        lv_obj_set_clickable(img, false);
        lv_image_set_src(img, &storage->dsc);
        lv_obj_move_to_index(img, 1);

        blurPatches_.push_back(std::move(storage));
        blurImgs_.push_back(img);
    }
}

void WorkbenchHomeScreen::ClearWallpaper() {
    ClearGaussianBlurPatches();
    if (wallpaperScrim_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(wallpaperScrim_);
    }
    wallpaperScrim_ = nullptr;
    if (wallpaperImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(wallpaperImg_);
    }
    wallpaperImg_ = nullptr;
    if (wallpaper_) {
        wallpaper_->Clear();
    }
}

void WorkbenchHomeScreen::UpdateWallpaper() {
    if (root_ == nullptr) {
        return;
    }
    const core::HomeWallpaper wp = settingsState_.homeWallpaper;
    const core::SurfaceStyle surf = settingsState_.surfaceStyle;
    const bool light = theme_.IsLightMode();
    const bool floatBar = (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
                           theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass);
    const uint16_t barH =
        floatBar ? 0U : ((profile_.layoutClass == core::LayoutClass::Qvga) ? 20U : 26U);
    const uint16_t targetW = profile_.width;
    const uint16_t targetH =
        (profile_.height > barH) ? static_cast<uint16_t>(profile_.height - barH) : profile_.height;
    if (wallpaperAttempted_ && wp == lastWallpaper_ && surf == lastSurfaceStyle_ &&
        light == lastLightMode_ && targetW == lastWallpaperW_ && targetH == lastWallpaperH_) {
        return;
    }
    ClearWallpaper();
    lastWallpaper_ = wp;
    lastSurfaceStyle_ = surf;
    lastLightMode_ = light;
    lastWallpaperW_ = targetW;
    lastWallpaperH_ = targetH;
    wallpaperAttempted_ = true;
    wallpaperLoaded_ = false;

    if (wp == core::HomeWallpaper::None || targetW == 0U || targetH == 0U) {
        return;
    }
    const uint8_t* rawPtr = nullptr;
    std::size_t rawSize = 0U;
    std::vector<uint8_t> customBytes;
    if (wp == core::HomeWallpaper::CustomSd) {
        if (!callbacks_.onLoadCustomWallpaper || !callbacks_.onLoadCustomWallpaper(customBytes) ||
            customBytes.empty()) {
            return;
        }
        rawPtr = customBytes.data();
        rawSize = customBytes.size();
    } else if (!GetBuiltinWallpaperJpeg(wp, rawPtr, rawSize)) {
        return;
    }

    // Standard Glass keeps the one-time pre-blurred SD backdrop; Experimental Gaussian keeps
    // the wallpaper crisp and runs true separable Gaussian blur ONLY behind each glass card!
    const uint8_t blurRadius =
        (wp == core::HomeWallpaper::CustomSd && surf == core::SurfaceStyle::Glass) ? 6U : 0U;
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(rawPtr, rawSize, targetW, targetH, decoded, blurRadius)) {
        return;
    }
    wallpaper_->Assign(std::move(decoded));
    wallpaperLoaded_ = true;

    const int32_t pad = lv_obj_get_style_pad_left(root_, LV_PART_MAIN);
    const int32_t padTop = lv_obj_get_style_pad_top(root_, LV_PART_MAIN);
    wallpaperImg_ = lv_image_create(root_);
    lv_obj_set_ignore_layout(wallpaperImg_, true);
    lv_obj_set_pos(wallpaperImg_, -pad, -padTop);
    lv_obj_set_size(wallpaperImg_, wallpaper_->decoded.width, wallpaper_->decoded.height);
    lv_obj_set_clickable(wallpaperImg_, false);
    lv_image_set_src(wallpaperImg_, &wallpaper_->dsc);
    lv_obj_move_background(wallpaperImg_);

    // Subtle top gradient scrim guarantees white header readability on bright custom SD photos.
    if (wp == core::HomeWallpaper::CustomSd) {
        wallpaperScrim_ = lv_obj_create(root_);
        lv_obj_t* topScrim = wallpaperScrim_;
        lv_obj_set_ignore_layout(topScrim, true);
        lv_obj_set_pos(topScrim, -pad, -padTop);
        lv_obj_set_size(topScrim, wallpaper_->decoded.width,
                        std::min<int32_t>(wallpaper_->decoded.height,
                                          profile_.layoutClass == core::LayoutClass::Qvga ? 76 : 112));
        lv_obj_set_style_border_width(topScrim, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(topScrim, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(topScrim, lv_color_hex(0x05070EU), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(topScrim, lv_color_hex(0x05070EU), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(topScrim, LV_GRAD_DIR_VER, LV_PART_MAIN);
        lv_obj_set_style_bg_main_opa(topScrim, 148U, LV_PART_MAIN);
        lv_obj_set_style_bg_grad_opa(topScrim, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_clickable(topScrim, false);
        lv_obj_set_scrollable(topScrim, false);
        lv_obj_move_to_index(topScrim, 1);
    }

    if (surf == core::SurfaceStyle::Gaussian) {
        ApplyGaussianBlurPatches();
    }
}

void WorkbenchHomeScreen::ClearCoverArtwork() {
    if (artImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(artImg_);
    }
    artImg_ = nullptr;
    if (artPlaceholder_ != nullptr && lv_is_initialized()) {
        lv_obj_set_hidden(artPlaceholder_, false);
    }
    if (cover_) {
        cover_->Clear();
    }
}

void WorkbenchHomeScreen::UpdateCoverArtwork() {
    if (artBox_ == nullptr || artSizePx_ == 0U) {
        return;
    }
    if (!musicState_.HasAnyTracks() || !musicState_.sdAvailable) {
        if (artAttempted_ || lastTrackId_ != 0U) {
            lastTrackId_ = 0U;
            artAttempted_ = false;
            ClearCoverArtwork();
        }
        return;
    }
    const TrackInfo& track = musicState_.CurrentTrack();
    if (track.id == lastTrackId_ && artAttempted_) {
        return;
    }
    ClearCoverArtwork();
    lastTrackId_ = track.id;
    artAttempted_ = true;

    if (musicPresenter_ == nullptr) {
        return;
    }
    std::vector<uint8_t> rawBytes;
    std::string sidecarPath;
    if (!musicPresenter_->LoadTrackCover(track, rawBytes, sidecarPath) || rawBytes.empty()) {
        return;
    }
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(rawBytes.data(), rawBytes.size(), artSizePx_, artSizePx_,
                                     decoded)) {
        return;
    }
    cover_->Assign(std::move(decoded));

    artImg_ = lv_image_create(artBox_);
    lv_obj_set_size(artImg_, cover_->decoded.width, cover_->decoded.height);
    lv_obj_center(artImg_);
    lv_image_set_src(artImg_, &cover_->dsc);
    if (artBadge_ != nullptr) {
        lv_obj_move_foreground(artBadge_);
    }
    if (artPlaceholder_ != nullptr) {
        lv_obj_set_hidden(artPlaceholder_, true);
    }
}

}  // namespace player::presentation
