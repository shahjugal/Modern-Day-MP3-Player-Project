#include "music/layouts/NowPlayingLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// 320x480 Compact portrait: artwork stacked above track info, progress bar, and controls.
class NowPlayingCompactLayout final : public INowPlayingLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, NowPlayingWidgets& w,
               NowPlayingActionCallback onAction) override {
        w.backdrop =
            np_detail::BuildBackdropPanel(root, theme, 16, 18, LV_FLEX_FLOW_COLUMN, 14);

        np_detail::BuildArtworkBlock(w.backdrop, theme, 148, &lv_font_montserrat_32, w.artBox,
                                     w.artIcon, w.bgBadgeLabel);
        np_detail::BuildTrackHeader(w.backdrop, theme, &lv_font_montserrat_18,
                                    LV_TEXT_ALIGN_CENTER, w);
        np_detail::BuildProgressSection(w.backdrop, theme, w);
        np_detail::BuildControlRows(w.backdrop, theme, group, {64, 38, 72, 32, 8},
                                    &lv_font_montserrat_12, w, std::move(onAction));
    }
};

}  // namespace

std::unique_ptr<INowPlayingLayout> MakeNowPlayingCompactLayout() {
    return std::make_unique<NowPlayingCompactLayout>();
}

}  // namespace player::presentation
