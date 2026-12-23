#pragma once

#include <cstdint>

namespace player::core {

enum class LayoutClass {
    Qvga,
    Compact,
    Standard,
    Wide,
};

struct DisplayProfile {
    uint16_t width;
    uint16_t height;
    LayoutClass layoutClass;

    static DisplayProfile FromDimensions(uint16_t w, uint16_t h);
    static const char* LayoutClassName(LayoutClass layout);
};

}  // namespace player::core
