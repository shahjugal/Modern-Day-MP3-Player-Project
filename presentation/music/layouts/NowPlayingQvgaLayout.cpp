#include "music/layouts/NowPlayingLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 320x240 QVGA: artwork left, track info + compact controls right.
class NowPlayingQvgaLayout final : public INowPlayingLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, NowPlayingWidgets& w,
               NowPlayingActionCallback onAction) override {
        w.backdrop =
            np_detail::BuildBackdropPanel(root, theme, 8, 10, LV_FLEX_FLOW_ROW, 10);

        np_detail::BuildArtworkBlock(w.backdrop, theme, 86, &lv_font_montserrat_28, w.artBox,
                                     w.artIcon, w.bgBadgeLabel);

        lv_obj_t* right = lv_obj_create(w.backdrop);
        lv_obj_set_flex_grow(right, 1);
        lv_obj_set_height(right, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(right, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(right, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(right, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(right, false);

        np_detail::BuildTrackHeader(right, theme, &lv_font_montserrat_14, LV_TEXT_ALIGN_LEFT, w);
        np_detail::BuildProgressSection(right, theme, w);
        np_detail::BuildControlRows(right, theme, group, {46, 28, 50, 26, 5},
                                    &lv_font_montserrat_12, w, std::move(onAction));
    }
};

}  // namespace

std::unique_ptr<INowPlayingLayout> MakeNowPlayingQvgaLayout() {
    return std::make_unique<NowPlayingQvgaLayout>();
}

}  // namespace player::presentation
