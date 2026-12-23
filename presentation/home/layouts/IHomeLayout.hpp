#pragma once

#include <cstddef>
#include <functional>
#include <memory>

#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "core/DisplayProfile.hpp"
#include "home/HomeViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

using HomeSelectCallback = std::function<void(core::ShellEntry)>;
using HomeFocusCallback = std::function<void(std::size_t)>;

// Strategy interface isolating each preset's Home geometry in its own file.
class IHomeLayout {
public:
    virtual ~IHomeLayout() = default;

    virtual void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, const HomeViewState& state,
                       HomeSelectCallback onSelect, HomeFocusCallback onFocus) = 0;
    virtual void Sync(const HomeViewState& state) = 0;
    virtual std::size_t FocusedIndex() const = 0;
    virtual void FocusIndex(std::size_t index) = 0;
};

std::unique_ptr<IHomeLayout> CreateHomeLayout(core::LayoutClass layout);

}  // namespace player::presentation
