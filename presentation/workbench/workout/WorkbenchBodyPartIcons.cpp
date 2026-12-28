#include "workbench/workout/WorkbenchBodyPartIcons.hpp"

#include <array>
#include <cstdint>

namespace player::presentation {
namespace {

constexpr uint16_t kBpIconSize = 48;
constexpr std::size_t kBpIconBytes = 2304;

#include "icons/body_part_icons.inc"

lv_image_dsc_t MakeA8Dsc(const uint8_t* data) {
    lv_image_dsc_t dsc{};
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_A8;
    dsc.header.w = kBpIconSize;
    dsc.header.h = kBpIconSize;
    dsc.header.stride = kBpIconSize;
    dsc.data_size = kBpIconBytes;
    dsc.data = data;
    return dsc;
}

const std::array<lv_image_dsc_t, 9>& GetAllDscs() {
    static const std::array<lv_image_dsc_t, 9> kDscs = {{
        MakeA8Dsc(kChestData),
        MakeA8Dsc(kBackData),
        MakeA8Dsc(kLegsData),
        MakeA8Dsc(kShouldersData),
        MakeA8Dsc(kBicepsData),
        MakeA8Dsc(kTricepsData),
        MakeA8Dsc(kCoreData),
        MakeA8Dsc(kOtherData),
        MakeA8Dsc(kAllData),
    }};
    return kDscs;
}

}  // namespace

const lv_image_dsc_t* GetBodyPartIconDsc(core::BodyPart bp) {
    const std::size_t idx = static_cast<std::size_t>(bp);
    const auto& dscs = GetAllDscs();
    return (idx < static_cast<std::size_t>(core::BodyPart::Count)) ? &dscs[idx] : &dscs[7];
}

const lv_image_dsc_t* GetAllBodyPartsIconDsc() {
    return &GetAllDscs()[8];
}

lv_obj_t* CreateBodyPartIcon(lv_obj_t* parent, const lv_image_dsc_t* dsc, uint32_t colorHex,
                             int32_t sizePx) {
    lv_obj_t* img = lv_image_create(parent);
    lv_image_set_src(img, dsc);
    if (sizePx > 0) {
        lv_obj_set_size(img, sizePx, sizePx);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
        const uint32_t zoom = (static_cast<uint32_t>(sizePx) * 256U) / kBpIconSize;
        lv_image_set_scale(img, static_cast<uint32_t>(zoom));
    }
    lv_obj_set_style_image_recolor(img, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_clickable(img, false);
    return img;
}

}  // namespace player::presentation
