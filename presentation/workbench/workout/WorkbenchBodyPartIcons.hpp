#pragma once

#include <lvgl.h>

#include <cstdint>

#include "domain/workout/WorkoutUnits.hpp"

namespace player::presentation {

// Zero-RAM-overhead 48x48 LV_COLOR_FORMAT_A8 anatomical body-part line-art masks
// stored strictly in rodata/flash (~20.7 KB total for all 9 glyphs, 0 B SRAM).
const lv_image_dsc_t* GetBodyPartIconDsc(core::BodyPart bp);
const lv_image_dsc_t* GetAllBodyPartsIconDsc();

lv_obj_t* CreateBodyPartIcon(lv_obj_t* parent, const lv_image_dsc_t* dsc, uint32_t colorHex,
                             int32_t sizePx = 0);

}  // namespace player::presentation
