#include "home/layouts/HomeLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// Vertical stack of 3 generous horizontal cards for 320x480 Compact portrait.
class HomeCompactLayout final : public IHomeLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, const HomeViewState& state,
               HomeSelectCallback onSelect, HomeFocusCallback onFocus) override {
        group_ = group;
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* list = lv_obj_create(root);
        lv_obj_set_width(list, LV_PCT(100));
        lv_obj_set_flex_grow(list, 1);
        lv_obj_add_style(list, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(list, 20, LV_PART_MAIN);
        lv_obj_set_style_pad_row(list, 16, LV_PART_MAIN);
        lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(list, false);

        const auto& entries = HomeViewState::Entries();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            cards_[i] = BuildCard(list, theme, entries[i], i, onSelect, onFocus);
            lv_group_add_obj(group_, cards_[i]);
        }

        home_detail::BuildFooterBar(root, theme, footerLeft_, footerRight_);
        Sync(state);
    }

    void Sync(const HomeViewState& state) override {
        home_detail::UpdateFooterLabels(footerLeft_, footerRight_, state);
    }

    std::size_t FocusedIndex() const override {
        return home_detail::FindFocusedCard(group_, cards_, 0);
    }

    void FocusIndex(std::size_t index) override {
        if (index < cards_.size() && cards_[index] != nullptr) {
            lv_group_focus_obj(cards_[index]);
        }
    }

private:
    lv_obj_t* BuildCard(lv_obj_t* parent, Theme& theme, const HomeItemInfo& info, std::size_t idx,
                        HomeSelectCallback onSelect, HomeFocusCallback onFocus) {
        lv_obj_t* btn = lv_button_create(parent);
        theme.ApplyFocusableCard(btn);
        lv_obj_set_size(btn, LV_PCT(100), 92);
        lv_obj_set_style_pad_hor(btn, 20, LV_PART_MAIN);
        lv_obj_set_style_pad_column(btn, 16, LV_PART_MAIN);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* icon = lv_label_create(btn);
        lv_label_set_text(icon, home_detail::SymbolFor(info.entry));
        lv_obj_add_style(icon, theme.AccentText(), LV_PART_MAIN);
        lv_obj_set_style_text_font(icon, theme.FontFor(FontRole::Icon), LV_PART_MAIN);

        lv_obj_t* textCol = lv_obj_create(btn);
        lv_obj_set_flex_grow(textCol, 1);
        lv_obj_set_height(textCol, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(textCol, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(textCol, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(textCol, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(textCol, 2, LV_PART_MAIN);
        lv_obj_set_flex_flow(textCol, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(textCol, false);

        lv_obj_t* title = lv_label_create(textCol);
        lv_label_set_text(title, info.title);
        lv_obj_add_style(title, theme.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(title, theme.FontFor(FontRole::Body), LV_PART_MAIN);

        lv_obj_t* sub = lv_label_create(textCol);
        lv_label_set_text(sub, info.subtitle);
        lv_obj_add_style(sub, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(sub, theme.FontFor(FontRole::Meta), LV_PART_MAIN);

        lv_obj_t* chevron = lv_label_create(btn);
        lv_label_set_text(chevron, LV_SYMBOL_RIGHT);
        lv_obj_add_style(chevron, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(chevron, theme.FontFor(FontRole::Meta), LV_PART_MAIN);

        home_detail::AttachCardCallbacks(btn, info.entry, idx, std::move(onSelect),
                                         std::move(onFocus));
        return btn;
    }

    lv_group_t* group_ = nullptr;
    std::array<lv_obj_t*, HomeViewState::kEntryCount> cards_{};
    lv_obj_t* footerLeft_ = nullptr;
    lv_obj_t* footerRight_ = nullptr;
};

}  // namespace

std::unique_ptr<IHomeLayout> MakeHomeCompactLayout() {
    return std::make_unique<HomeCompactLayout>();
}

}  // namespace player::presentation
