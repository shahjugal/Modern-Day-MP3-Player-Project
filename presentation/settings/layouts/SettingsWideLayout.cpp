#include "settings/layouts/ISettingsLayout.hpp"

#include <lvgl.h>

#include <memory>

namespace player::presentation {

namespace {

// 800x480 Wide landscape: spacious sidebar + generous detail pane.
class SettingsWideLayout final : public ISettingsLayout {
public:
    void Build(lv_obj_t* root, Theme& theme, SettingsPaneHosts& outHosts) override {
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_all(root, 24, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root, 20, LV_PART_MAIN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* sidebar = lv_obj_create(root);
        lv_obj_set_size(sidebar, 210, LV_PCT(100));
        lv_obj_add_style(sidebar, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(sidebar, 10, LV_PART_MAIN);
        lv_obj_set_flex_flow(sidebar, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(sidebar, false);

        lv_obj_t* detail = lv_obj_create(root);
        lv_obj_set_flex_grow(detail, 1);
        lv_obj_set_height(detail, LV_PCT(100));
        lv_obj_add_style(detail, theme.Card(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(detail, 24, LV_PART_MAIN);
        lv_obj_set_style_pad_row(detail, 14, LV_PART_MAIN);
        lv_obj_set_flex_flow(detail, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(detail, LV_DIR_VER);

        outHosts = SettingsPaneHosts{sidebar, detail, false, false};
    }
};

}  // namespace

std::unique_ptr<ISettingsLayout> MakeSettingsWideLayout() {
    return std::make_unique<SettingsWideLayout>();
}

}  // namespace player::presentation
