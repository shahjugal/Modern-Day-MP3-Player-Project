#include "core/DisplayProfile.hpp"

namespace player::core {

DisplayProfile DisplayProfile::FromDimensions(uint16_t w, uint16_t h) {
    if (w >= 700) {
        return DisplayProfile{w, h, LayoutClass::Wide};
    }
    if (w <= 360 && w >= h) {
        return DisplayProfile{w, h, LayoutClass::Qvga};
    }
    if (w <= 360 && w < h) {
        return DisplayProfile{w, h, LayoutClass::Compact};
    }
    if (w > h) {
        return DisplayProfile{w, h, LayoutClass::Standard};
    }
    return DisplayProfile{w, h, LayoutClass::Compact};
}

const char* DisplayProfile::LayoutClassName(LayoutClass layout) {
    switch (layout) {
        case LayoutClass::Qvga:
            return "QVGA";
        case LayoutClass::Compact:
            return "Compact";
        case LayoutClass::Standard:
            return "Standard";
        case LayoutClass::Wide:
            return "Wide";
    }
    return "Unknown";
}

}  // namespace player::core
