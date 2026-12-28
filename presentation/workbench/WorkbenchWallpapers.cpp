#include "workbench/WorkbenchWallpapers.hpp"

namespace player::presentation {
namespace {

#include "wallpapers/builtin_wallpapers.inc"

}  // namespace

bool GetBuiltinWallpaperJpeg(core::HomeWallpaper wallpaper, const uint8_t*& outData,
                             std::size_t& outSize) {
    switch (wallpaper) {
        case core::HomeWallpaper::Aurora:
            outData = kAuroraJpg;
            outSize = sizeof(kAuroraJpg);
            return true;
        case core::HomeWallpaper::Ember:
            outData = kEmberJpg;
            outSize = sizeof(kEmberJpg);
            return true;
        case core::HomeWallpaper::Midnight:
            outData = kMidnightJpg;
            outSize = sizeof(kMidnightJpg);
            return true;
        case core::HomeWallpaper::Alpine:
            outData = kWallpaperAlpine;
            outSize = sizeof(kWallpaperAlpine);
            return true;
        case core::HomeWallpaper::Prism:
            outData = kWallpaperPrism;
            outSize = sizeof(kWallpaperPrism);
            return true;
        case core::HomeWallpaper::None:
        case core::HomeWallpaper::CustomSd:
            break;
    }
    outData = nullptr;
    outSize = 0U;
    return false;
}

}  // namespace player::presentation
