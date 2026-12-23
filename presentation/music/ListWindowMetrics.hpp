#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"

namespace player::presentation {

// Per-display-preset windowing & metadata prefetch bounds.
// Keeps LVGL widget pools strictly bounded to visible rows while prefetching a proportional
// metadata neighborhood around the focused row for zero-stutter scrolling without preloading
// off-screen rows or images.
struct ListWindowMetrics {
    std::size_t maxVisibleRows;
    int32_t prefetchRadius;

    static constexpr ListWindowMetrics ForLayout(core::LayoutClass layout) {
        switch (layout) {
            case core::LayoutClass::Qvga:
                return {5U, 5};
            case core::LayoutClass::Standard:
                return {6U, 6};
            case core::LayoutClass::Compact:
                return {9U, 9};
            case core::LayoutClass::Wide:
                return {10U, 10};
        }
        return {6U, 6};
    }
};

inline std::string PluralizeCount(std::size_t count, const char* singular, const char* plural) {
    return std::to_string(count) + " " + (count == 1U ? singular : plural);
}

}  // namespace player::presentation
