#include "workout/WorkoutExportScreen.hpp"

#include <lvgl.h>

namespace player::presentation {

namespace {

struct ExportBtnBinding {
    WorkoutExportScreen* screen;
    std::size_t idx;
};

void ExportBtnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ExportBtnBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->HandleAction(b->idx);
    }
}

void ExportBtnDelCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ExportBtnBinding*>(lv_event_get_user_data(e));
}

}  // namespace

WorkoutExportScreen::WorkoutExportScreen(Theme& theme, const WorkoutViewState& state)
    : theme_(theme),
      state_(state),
      showCsv_(state.preferCsvExport),
      statusNote_(state.preferCsvExport ? "Showing CSV mock export" : "Showing JSON mock export") {}

WorkoutExportScreen::~WorkoutExportScreen() {
    DestroyView();
}

void WorkoutExportScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    const SpacingMetrics& s = theme_.Tokens().spacing;
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, s.gap, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    lv_obj_t* btnRow = lv_obj_create(root);
    lv_obj_set_size(btnRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(btnRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(btnRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btnRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(btnRow, s.gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(btnRow, false);

    buttons_[0] = MakeButton(btnRow, "Toggle JSON / CSV", 0);
    buttons_[1] = MakeButton(btnRow, "Check microSD", 1);

    lv_obj_t* card = lv_obj_create(root);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_add_style(card, theme_.Card(), LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, isQvga ? 8 : 14, LV_PART_MAIN);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);

    previewLabel_ = lv_label_create(card);
    lv_obj_set_width(previewLabel_, LV_PCT(100));
    lv_obj_add_style(previewLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(previewLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    noteLabel_ = lv_label_create(root);
    lv_obj_add_style(noteLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(noteLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    RefreshPreview();
    SetFocusIndex(savedFocusIndex_);
}

lv_obj_t* WorkoutExportScreen::MakeButton(lv_obj_t* parent, const char* label,
                                          std::size_t actionIdx) {
    lv_obj_t* btn = lv_button_create(parent);
    theme_.ApplyFocusableCard(btn);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_style_pad_ver(btn, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, 8, LV_PART_MAIN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label);
    lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    auto* binding = new ExportBtnBinding{this, actionIdx};
    lv_obj_add_event_cb(btn, &ExportBtnCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &ExportBtnDelCb, LV_EVENT_DELETE, binding);
    lv_group_add_obj(group_, btn);
    return btn;
}

void WorkoutExportScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    buttons_.fill(nullptr);
    previewLabel_ = nullptr;
    noteLabel_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkoutExportScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        if (buttons_[i] == focused) {
            return i;
        }
    }
    return savedFocusIndex_;
}

void WorkoutExportScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index < buttons_.size() ? index : 0;
    if (group_ != nullptr && buttons_[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(buttons_[savedFocusIndex_]);
    }
}

void WorkoutExportScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void WorkoutExportScreen::HandleAction(std::size_t actionIndex) {
    if (actionIndex == 0) {
        showCsv_ = !showCsv_;
        statusNote_ = showCsv_ ? "Showing CSV mock export" : "Showing JSON mock export";
    } else {
        statusNote_ = "microSD mounted (mock) - write lands in Phase 5";
    }
    RefreshPreview();
}

void WorkoutExportScreen::RefreshPreview() {
    if (previewLabel_ == nullptr || noteLabel_ == nullptr) {
        return;
    }
    const std::string text =
        showCsv_ ? state_.FormatMockCsvExport() : state_.FormatMockJsonExport();
    lv_label_set_text(previewLabel_, text.c_str());
    lv_label_set_text(noteLabel_, statusNote_.c_str());
}

}  // namespace player::presentation
