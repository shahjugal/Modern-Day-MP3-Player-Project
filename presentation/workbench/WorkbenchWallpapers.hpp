#pragma once

#include <cstddef>
#include <cstdint>

#include "domain/settings/UserSettings.hpp"

namespace player::presentation {

// Built-in pre-blurred dark OLED abstract wallpaper JPEGs (~5.5 KB each, zero SD dependency).
bool GetBuiltinWallpaperJpeg(core::HomeWallpaper wallpaper, const uint8_t*& outData,
                             std::size_t& outSize);

}  // namespace player::presentation
