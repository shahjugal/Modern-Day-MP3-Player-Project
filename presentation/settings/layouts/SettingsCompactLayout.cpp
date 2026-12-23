#include "settings/layouts/ISettingsLayout.hpp"

#include <lvgl.h>

#include <memory>

namespace player::presentation {

namespace {

// 320x480 Compact portrait: stacked category list above scrollable detail section.
class SettingsCompactLayout final : public ISettingsLayout {
public:
    void Build(lv_obj_t* root, Theme& theme, SettingsPaneHosts& outHosts) override {
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(root, 14, LV_PART_MAIN);
        lv_obj_set_style_pad_row(root, 12, LV_PART_MAIN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* categories = lv_obj_create(root);
        lv_obj_set_size(categories, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_add_style(categories, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(categories, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(categories, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(categories, false);

        lv_obj_t* detail = lv_obj_create(root);
        lv_obj_set_width(detail, LV_PCT(100));
        lv_obj_set_flex_grow(detail, 1);
        lv_obj_add_style(detail, theme.Card(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(detail, 14, LV_PART_MAIN);
        lv_obj_set_style_pad_row(detail, 10, LV_PART_MAIN);
        lv_obj_set_flex_flow(detail, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(detail, LV_DIR_VER);

        outHosts = SettingsPaneHosts{categories, detail, false, false};
    }
};

}  // namespace

std::unique_ptr<ISettingsLayout> MakeSettingsCompactLayout() {
    return std::make_unique<SettingsCompactLayout>();
}

}  // namespace player::presentation
