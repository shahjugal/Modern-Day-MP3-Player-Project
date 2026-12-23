#include "home/layouts/HomeLayoutCommon.hpp"

#include <memory>

namespace player::presentation {

namespace {

// Polished split-pane composition for 800x480 Wide: menu cards left, live preview card right.
class HomeWideLayout final : public IHomeLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, const HomeViewState& state,
               HomeSelectCallback onSelect, HomeFocusCallback onFocus) override {
        group_ = group;
        onFocus_ = std::move(onFocus);

        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* body = lv_obj_create(root);
        lv_obj_set_width(body, LV_PCT(100));
        lv_obj_set_flex_grow(body, 1);
        lv_obj_add_style(body, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(body, 28, LV_PART_MAIN);
        lv_obj_set_style_pad_column(body, 28, LV_PART_MAIN);
        lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(body, false);

        BuildMenuColumn(body, theme, std::move(onSelect));
        BuildPreviewCard(body, theme);
        home_detail::BuildFooterBar(root, theme, footerLeft_, footerRight_);

        UpdatePreview(state.focusedIndex);
        Sync(state);
    }

    void Sync(const HomeViewState& state) override {
        home_detail::UpdateFooterLabels(footerLeft_, footerRight_, state);
        if (nowPlayingTitle_ != nullptr) {
            const std::string line =
                (state.isPlaying ? std::string(LV_SYMBOL_PLAY " ") : std::string("Paused | ")) +
                state.nowPlayingTitle;
            lv_label_set_text(nowPlayingTitle_, line.c_str());
        }
        if (nowPlayingArtist_ != nullptr) {
            lv_label_set_text(nowPlayingArtist_, state.nowPlayingArtist.c_str());
        }
    }

    std::size_t FocusedIndex() const override {
        return home_detail::FindFocusedCard(group_, cards_, 0);
    }

    void FocusIndex(std::size_t index) override {
        if (index < cards_.size() && cards_[index] != nullptr) {
            lv_group_focus_obj(cards_[index]);
        }
        UpdatePreview(index);
    }

private:
    void BuildMenuColumn(lv_obj_t* body, Theme& theme, HomeSelectCallback onSelect) {
        lv_obj_t* col = lv_obj_create(body);
        lv_obj_set_size(col, 420, LV_PCT(100));
        lv_obj_add_style(col, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_row(col, 16, LV_PART_MAIN);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_scrollable(col, false);

        const auto& entries = HomeViewState::Entries();
        for (std::size_t i = 0; i < entries.size(); ++i) {
            auto focusCb = [this](std::size_t idx) {
                UpdatePreview(idx);
                if (onFocus_) {
                    onFocus_(idx);
                }
            };
            cards_[i] = BuildWideRow(col, theme, entries[i], i, onSelect, focusCb);
            lv_group_add_obj(group_, cards_[i]);
        }
    }

    lv_obj_t* BuildWideRow(lv_obj_t* parent, Theme& theme, const HomeItemInfo& info,
                           std::size_t idx, HomeSelectCallback onSelect,
                           HomeFocusCallback onFocus) {
        lv_obj_t* btn = lv_button_create(parent);
        theme.ApplyFocusableCard(btn);
        lv_obj_set_size(btn, LV_PCT(100), 92);
        lv_obj_set_style_pad_hor(btn, 24, LV_PART_MAIN);
        lv_obj_set_style_pad_column(btn, 20, LV_PART_MAIN);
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
        lv_obj_set_style_pad_row(textCol, 4, LV_PART_MAIN);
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

        home_detail::AttachCardCallbacks(btn, info.entry, idx, std::move(onSelect),
                                         std::move(onFocus));
        return btn;
    }

    void BuildPreviewCard(lv_obj_t* body, Theme& theme) {
        lv_obj_t* card = lv_obj_create(body);
        lv_obj_set_flex_grow(card, 1);
        lv_obj_set_height(card, LV_PCT(100));
        lv_obj_add_style(card, theme.Card(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(card, 24, LV_PART_MAIN);
        lv_obj_set_style_pad_row(card, 12, LV_PART_MAIN);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(card, false);

        previewIcon_ = lv_label_create(card);
        lv_obj_add_style(previewIcon_, theme.AccentText(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewIcon_, &lv_font_montserrat_32, LV_PART_MAIN);

        previewTitle_ = lv_label_create(card);
        lv_obj_add_style(previewTitle_, theme.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewTitle_, theme.FontFor(FontRole::Body), LV_PART_MAIN);

        previewSub_ = lv_label_create(card);
        lv_obj_add_style(previewSub_, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewSub_, theme.FontFor(FontRole::Meta), LV_PART_MAIN);

        lv_obj_t* div = lv_obj_create(card);
        lv_obj_set_width(div, LV_PCT(80));
        lv_obj_add_style(div, theme.Divider(), LV_PART_MAIN);

        nowPlayingTitle_ = lv_label_create(card);
        lv_obj_add_style(nowPlayingTitle_, theme.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(nowPlayingTitle_, theme.FontFor(FontRole::Meta), LV_PART_MAIN);

        nowPlayingArtist_ = lv_label_create(card);
        lv_obj_add_style(nowPlayingArtist_, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(nowPlayingArtist_, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
    }

    void UpdatePreview(std::size_t index) {
        if (previewIcon_ == nullptr || index >= HomeViewState::kEntryCount) {
            return;
        }
        const auto& info = HomeViewState::Entries()[index];
        lv_label_set_text(previewIcon_, home_detail::SymbolFor(info.entry));
        lv_label_set_text(previewTitle_, info.title);
        lv_label_set_text(previewSub_, info.subtitle);
    }

    lv_group_t* group_ = nullptr;
    std::array<lv_obj_t*, HomeViewState::kEntryCount> cards_{};
    lv_obj_t* previewIcon_ = nullptr;
    lv_obj_t* previewTitle_ = nullptr;
    lv_obj_t* previewSub_ = nullptr;
    lv_obj_t* nowPlayingTitle_ = nullptr;
    lv_obj_t* nowPlayingArtist_ = nullptr;
    lv_obj_t* footerLeft_ = nullptr;
    lv_obj_t* footerRight_ = nullptr;
    HomeFocusCallback onFocus_;
};

}  // namespace

std::unique_ptr<IHomeLayout> MakeHomeWideLayout() {
    return std::make_unique<HomeWideLayout>();
}

}  // namespace player::presentation
