#pragma once

#include <lvgl.h>

#include <cstdint>

namespace player::presentation {

enum class MediaIcon {
    Play,
    Pause,
    Prev,
    Next,
    Shuffle,
    Repeat,
    RepeatOne,
    StarFilled,
    StarOutline,
    QueueList,
    ChevronLeft,
    Plus,
    // Semantic app & settings icons (zero-asset 4x4 supersampled A8 vector atlas).
    Artist,
    AlbumDisc,
    MusicNote,
    Tag,
    Clock,
    Sun,
    InfoCircle,
    Terminal,
    Heartbeat,
    Palette,
    Dumbbell,
    Flame,
    Trash,
    Book,
    History,
    ChevronRight,
    // Overlay, HUD & toast icons (zero-asset 4x4 supersampled A8 vector atlas).
    Headphones,
    Speaker,
    SpeakerMute,
    Bolt,
    SdCard,
    Check,
    Warning,
    Close,
    Count,
};

// Zero-asset 4x4 supersampled anti-aliased A8 icon atlas (~16.7 KB total RAM).
// Renders crisp rounded vector shapes at any recolor tint on both desktop and ESP32-S3.
const lv_image_dsc_t* GetMediaIconDsc(MediaIcon icon);

lv_obj_t* CreateMediaIcon(lv_obj_t* parent, MediaIcon icon, uint32_t colorHex,
                          int32_t sizePx = 0);
void SetMediaIcon(lv_obj_t* img, MediaIcon icon, uint32_t colorHex);

}  // namespace player::presentation
