#include "home/layouts/HomeLayoutCommon.hpp"

#include <memory>

#include "common/components/FocusList.hpp"

namespace player::presentation {

namespace {

// Classic iPod-style 2-pane split for 320x240 QVGA: compact menu left, live preview right.
class HomeQvgaLayout final : public IHomeLayout {
public:
    void Build(lv_obj_t* root, lv_group_t* group, Theme& theme, const HomeViewState& state,
               HomeSelectCallback onSelect, HomeFocusCallback onFocus) override {
        theme_ = &theme;
        onSelect_ = std::move(onSelect);
        onFocus_ = std::move(onFocus);

        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(root, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root, false);

        lv_obj_t* body = lv_obj_create(root);
        lv_obj_set_width(body, LV_PCT(100));
        lv_obj_set_flex_grow(body, 1);
        lv_obj_add_style(body, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(body, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_column(body, 10, LV_PART_MAIN);
        lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(body, false);

        BuildMenuPane(body, group, theme);
        BuildPreviewPane(body, theme);
        home_detail::BuildFooterBar(root, theme, footerLeft_, footerRight_);

        UpdatePreview(state.focusedIndex);
        Sync(state);
    }

    void Sync(const HomeViewState& state) override {
        home_detail::UpdateFooterLabels(footerLeft_, footerRight_, state);
    }

    std::size_t FocusedIndex() const override {
        return list_ != nullptr ? list_->FocusedIndex() : 0;
    }

    void FocusIndex(std::size_t index) override {
        if (list_ != nullptr) {
            list_->FocusIndex(index);
        }
        UpdatePreview(index);
    }

private:
    void BuildMenuPane(lv_obj_t* body, lv_group_t* group, Theme& theme) {
        lv_obj_t* left = lv_obj_create(body);
        lv_obj_set_size(left, 148, LV_PCT(100));
        lv_obj_add_style(left, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_scrollable(left, false);

        list_ = std::make_unique<FocusList>(left, theme, group);
        std::vector<FocusListItem> items;
        for (const auto& entry : HomeViewState::Entries()) {
            items.push_back(
                FocusListItem{home_detail::SymbolFor(entry.entry), entry.title, LV_SYMBOL_RIGHT});
        }
        list_->SetItems(items);
        list_->ApplyProfile(core::DisplayProfile::FromDimensions(320, 240));
        list_->SetActivateCallback([this](std::size_t idx) {
            if (onSelect_ && idx < HomeViewState::kEntryCount) {
                onSelect_(HomeViewState::Entries()[idx].entry);
            }
        });
        list_->SetFocusChangeCallback([this](std::size_t idx) {
            UpdatePreview(idx);
            if (onFocus_) {
                onFocus_(idx);
            }
        });
    }

    void BuildPreviewPane(lv_obj_t* body, Theme& theme) {
        lv_obj_t* card = lv_obj_create(body);
        lv_obj_set_flex_grow(card, 1);
        lv_obj_set_height(card, LV_PCT(100));
        lv_obj_add_style(card, theme.Card(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(card, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_row(card, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(card, false);

        previewIcon_ = lv_label_create(card);
        lv_obj_add_style(previewIcon_, theme.AccentText(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewIcon_, &lv_font_montserrat_28, LV_PART_MAIN);

        previewTitle_ = lv_label_create(card);
        lv_obj_add_style(previewTitle_, theme.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewTitle_, theme.FontFor(FontRole::Title), LV_PART_MAIN);

        previewSub_ = lv_label_create(card);
        lv_obj_add_style(previewSub_, theme.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(previewSub_, theme.FontFor(FontRole::Meta), LV_PART_MAIN);
        lv_label_set_long_mode(previewSub_, LV_LABEL_LONG_DOT);
        lv_obj_set_width(previewSub_, LV_PCT(100));
        lv_obj_set_style_text_align(previewSub_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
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

    Theme* theme_ = nullptr;
    std::unique_ptr<FocusList> list_;
    lv_obj_t* previewIcon_ = nullptr;
    lv_obj_t* previewTitle_ = nullptr;
    lv_obj_t* previewSub_ = nullptr;
    lv_obj_t* footerLeft_ = nullptr;
    lv_obj_t* footerRight_ = nullptr;
    HomeSelectCallback onSelect_;
    HomeFocusCallback onFocus_;
};

}  // namespace

std::unique_ptr<IHomeLayout> MakeHomeQvgaLayout() {
    return std::make_unique<HomeQvgaLayout>();
}

}  // namespace player::presentation
