#include "music/layouts/NowPlayingLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 480x320 Standard landscape: artwork left, track metadata and controls right.
class NowPlayingStandardLayout final : public INowPlayingLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, NowPlayingWidgets& w,
               NowPlayingActionCallback onAction) override {
        w.backdrop =
            np_detail::BuildBackdropPanel(root, theme, 14, 16, LV_FLEX_FLOW_ROW, 18);

        np_detail::BuildArtworkBlock(w.backdrop, theme, 142, &lv_font_montserrat_32, w.artBox,
                                     w.artIcon, w.bgBadgeLabel);

        lv_obj_t* right = lv_obj_create(w.backdrop);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(right, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(right, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(right, 10, LV_PART_MAIN);
        lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(right, false);

        np_detail::BuildTrackHeader(right, theme, &lv_font_montserrat_20, LV_TEXT_ALIGN_LEFT, w);
        np_detail::BuildProgressSection(right, theme, w);
        np_detail::BuildControlRows(right, theme, group, {66, 36, 70, 30, 8},
                                    &lv_font_montserrat_12, w, std::move(onAction));
    }
};

}  // namespace

std::unique_ptr<INowPlayingLayout> MakeNowPlayingStandardLayout() {
    return std::make_unique<NowPlayingStandardLayout>();
}

}  // namespace player::presentation
