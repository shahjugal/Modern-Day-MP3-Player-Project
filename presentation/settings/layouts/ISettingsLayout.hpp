#pragma once

#include <memory>

#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;

namespace player::presentation {

struct SettingsPaneHosts {
    lv_obj_t* categoriesHost = nullptr;
    lv_obj_t* detailHost = nullptr;
    bool useShortLabels = false;
    bool horizontalCategories = false;
};

// Strategy interface isolating Settings pane geometry per LayoutClass.
class ISettingsLayout {
public:
    virtual ~ISettingsLayout() = default;

    virtual void Build(lv_obj_t* root, Theme& theme, SettingsPaneHosts& outHosts) = 0;
};

std::unique_ptr<ISettingsLayout> CreateSettingsLayout(core::LayoutClass layout);

}  // namespace player::presentation
