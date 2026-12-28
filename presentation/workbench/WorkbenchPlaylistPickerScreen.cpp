#include "workbench/WorkbenchMusicListScreens.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMusicListHelpers.hpp"

namespace player::presentation {
using namespace music_list_helpers;
namespace {

void PickerSaveDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->TriggerSave();
}

void PickerBackDispatch(void* screen, std::size_t) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->TriggerBack();
}

}  // namespace

// ---------------------------------------------------------------------------
// WorkbenchPlaylistPickerScreen
// ---------------------------------------------------------------------------

WorkbenchPlaylistPickerScreen::WorkbenchPlaylistPickerScreen(WorkbenchTheme& theme,
                                                             MusicViewState& state,
                                                             MusicPresenter& presenter,
                                                             WorkbenchToast* toast,
                                                             SavedCallback onSaved)
    : theme_(theme),
      state_(state),
      presenter_(presenter),
      toast_(toast),
      onSaved_(std::move(onSaved)) {}

WorkbenchPlaylistPickerScreen::~WorkbenchPlaylistPickerScreen() {
    DestroyView();
}

namespace {

void PickerPoolClickDispatch(void* screen, std::size_t slotIndex) {
    static_cast<WorkbenchPlaylistPickerScreen*>(screen)->ClickPoolSlot(slotIndex);
}


}  // namespace

void WorkbenchPlaylistPickerScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    builtSdAvailable_ = state_.sdAvailable;
    lastLightMode_ = theme_.IsLightMode();
    lastLargeText_ = theme_.IsLargeText();
    selectedIds_.clear();
    metaWindow_.clear();
    pickerPool_.clear();
    totalRows_ = TotalTrackCount();
    draftName_ = presenter_.NextAutoPlaylistName();
    saveBtn_ = nullptr;
    saveBtnLabel_ = nullptr;
    pickerRing_.Detach(/*deleteWidgets=*/false);

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        std::vector<lv_obj_t*> sdBtns;
        BuildSdCardRemovedPane(root, theme_, group_, sdBtns, this, &PickerBackDispatch,
                               static_cast<bool>(onSaved_));
        if (!sdBtns.empty()) {
            lv_group_focus_obj(sdBtns[0]);
        }
        return;
    }

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 6, LV_PART_MAIN);

    lv_obj_t* header = lv_obj_create(root);
    lv_obj_set_size(header, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(header, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(header, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(header, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(header, false);

    lv_obj_t* nameBox = lv_obj_create(header);
    lv_obj_add_style(nameBox, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_height(nameBox, 30);
    lv_obj_set_flex_grow(nameBox, 1);
    lv_obj_set_style_pad_hor(nameBox, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(nameBox, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(nameBox, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(nameBox, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(nameBox, false);

    lv_obj_t* nameLbl = lv_label_create(nameBox);
    lv_label_set_text(nameLbl, draftName_.c_str());
    lv_obj_add_style(nameLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(nameLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    saveBtn_ = lv_button_create(header);
    theme_.ApplyPrimaryFocusable(saveBtn_);
    lv_obj_set_height(saveBtn_, 30);
    lv_obj_set_style_pad_hor(saveBtn_, 12, LV_PART_MAIN);
    saveBtnLabel_ = lv_label_create(saveBtn_);
    lv_label_set_text(saveBtnLabel_, "Save (0)");
    lv_obj_set_style_text_font(saveBtnLabel_, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_center(saveBtnLabel_);
    AttachClick(saveBtn_, this, 0, &PickerSaveDispatch);

    scroll_ = lv_obj_create(root);
    lv_obj_set_width(scroll_, LV_PCT(100));
    lv_obj_set_flex_grow(scroll_, 1);
    lv_obj_set_height(scroll_, 0);
    lv_obj_set_style_bg_opa(scroll_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll_, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll_, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll_, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_NONE);
    scrollTrack_ = nullptr;
    scrollThumb_ = nullptr;
    RebuildTrackList();
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchPlaylistPickerScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    pickerPool_.clear();
    metaWindow_.clear();
    pickerRing_.Detach(/*deleteWidgets=*/false);
    scrollTrack_ = nullptr;
    scrollThumb_ = nullptr;
    saveBtn_ = nullptr;
    saveBtnLabel_ = nullptr;
    scroll_ = nullptr;
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

void WorkbenchPlaylistPickerScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    if (state_.sdAvailable != builtSdAvailable_ || theme_.IsLightMode() != lastLightMode_ ||
        theme_.IsLargeText() != lastLargeText_) {
        lv_obj_t* host = root_;
        DestroyView();
        lv_obj_clean(host);
        BuildView(host, profile_);
    }
}

void WorkbenchPlaylistPickerScreen::TriggerBack() {
    if (onSaved_) {
        onSaved_();
    }
}

std::size_t WorkbenchPlaylistPickerScreen::FocusIndex() const {
    if (pickerRing_.OwnsFocus()) {
        return 1U + pickerRing_.SelectedRow();
    }
    return 0U;
}

void WorkbenchPlaylistPickerScreen::SetFocusIndex(std::size_t index) {
    const std::size_t maxIdx = static_cast<std::size_t>(totalRows_);
    selectedRow_ = static_cast<int32_t>(std::min(index, maxIdx));
    savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
    if (selectedRow_ > 0 && !pickerPool_.empty()) {
        const std::size_t trackIdx = static_cast<std::size_t>(selectedRow_ - 1);
        const int32_t trackRow = static_cast<int32_t>(trackIdx);
        const int32_t poolSz = static_cast<int32_t>(pickerPool_.size());
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalRows_) - poolSz);
        if (trackRow < topRow_) {
            topRow_ = trackRow;
        } else if (trackRow >= topRow_ + poolSz) {
            topRow_ = trackRow - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        if (pickerRing_.IsAttached()) {
            pickerRing_.FocusRow(trackIdx);
            return;
        }
    }
    pickerRing_.SetFocusedFlag(false);
    if (group_ != nullptr && saveBtn_ != nullptr) {
        lv_group_focus_obj(saveBtn_);
    }
    BindPickerWindow();
}

void WorkbenchPlaylistPickerScreen::ClickPoolSlot(std::size_t slotIndex) {
    if (slotIndex >= pickerPool_.size()) {
        return;
    }
    const uint32_t trackIdx = static_cast<uint32_t>(std::max<int32_t>(0, topRow_)) +
                              static_cast<uint32_t>(slotIndex);
    if (trackIdx >= totalRows_) {
        return;
    }
    selectedRow_ = static_cast<int32_t>(trackIdx + 1U);
    savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
    if (pickerRing_.IsAttached()) {
        pickerRing_.FocusRow(trackIdx);
    }
    ToggleTrack(trackIdx);
}

void WorkbenchPlaylistPickerScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

uint32_t WorkbenchPlaylistPickerScreen::TotalTrackCount() const {
    if (presenter_.UseDiskIndex()) {
        return presenter_.TotalTrackCount();
    }
    return static_cast<uint32_t>(state_.tracks.size());
}

bool WorkbenchPlaylistPickerScreen::FetchTrackAt(uint32_t idx, TrackInfo& out) const {
    const auto it = metaWindow_.find(idx);
    if (it != metaWindow_.end()) {
        out = it->second;
        return true;
    }
    if (presenter_.UseDiskIndex()) {
        return presenter_.FetchPagedTrackAt(idx, out);
    }
    if (idx < state_.tracks.size()) {
        out = state_.tracks[idx];
        return true;
    }
    return false;
}

void WorkbenchPlaylistPickerScreen::RefreshMetaWindow() const {
    if (totalRows_ == 0U) {
        metaWindow_.clear();
        return;
    }
    const int32_t radius = ListWindowMetrics::ForLayout(profile_.layoutClass).prefetchRadius;
    const int32_t focusTrack = std::max<int32_t>(0, selectedRow_ - 1);
    const uint32_t lo = static_cast<uint32_t>(std::max<int32_t>(0, focusTrack - radius));
    const uint32_t hi =
        std::min<uint32_t>(totalRows_ - 1U, static_cast<uint32_t>(focusTrack + radius));
    for (auto it = metaWindow_.begin(); it != metaWindow_.end();) {
        if (it->first < lo || it->first > hi) {
            it = metaWindow_.erase(it);
        } else {
            ++it;
        }
    }
    for (uint32_t pos = lo; pos <= hi; ++pos) {
        if (metaWindow_.find(pos) != metaWindow_.end()) {
            continue;
        }
        TrackInfo tr{};
        const bool ok = presenter_.UseDiskIndex()
                            ? presenter_.FetchPagedTrackAt(pos, tr)
                            : (pos < state_.tracks.size() && ((tr = state_.tracks[pos]), true));
        if (ok) {
            metaWindow_.emplace(pos, std::move(tr));
        }
    }
}

void WorkbenchPlaylistPickerScreen::RebuildTrackList() {
    if (scroll_ == nullptr) {
        return;
    }
    pickerRing_.Detach(/*deleteWidgets=*/false);
    lv_obj_clean(scroll_);
    lv_group_remove_all_objs(group_);
    pickerPool_.clear();
    metaWindow_.clear();
    totalRows_ = TotalTrackCount();

    if (saveBtn_ != nullptr) {
        lv_group_add_obj(group_, saveBtn_);
    }
    if (saveBtnLabel_ != nullptr) {
        lv_label_set_text(saveBtnLabel_,
                          ("Save (" + std::to_string(SelectedCount()) + ")").c_str());
    }
    if (totalRows_ == 0U) {
        lv_obj_t* empty = lv_label_create(scroll_);
        lv_label_set_text(empty, "No audio files to add.");
        lv_obj_add_style(empty, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 8, LV_PART_MAIN);
        return;
    }

    SentinelRing::Callbacks pCbs;
    pCbs.itemCount = [this]() { return static_cast<std::size_t>(totalRows_); };
    pCbs.onSelect = [this](std::size_t trackIdx) {
        selectedRow_ = static_cast<int32_t>(trackIdx + 1U);
        savedFocusIndex_ = static_cast<std::size_t>(selectedRow_);
        const int32_t trackRow = static_cast<int32_t>(trackIdx);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pickerPool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalRows_) - poolSz);
        if (trackRow < topRow_) {
            topRow_ = trackRow;
        } else if (trackRow >= topRow_ + poolSz) {
            topRow_ = trackRow - poolSz + 1;
        }
        topRow_ = std::clamp<int32_t>(topRow_, 0, maxTop);
        BindPickerWindow();
    };
    pCbs.onActivate = [this](std::size_t trackIdx) {
        ToggleTrack(trackIdx);
    };
    pCbs.onExit = [this](int direction) {
        if (direction < 0 && saveBtn_ != nullptr && group_ != nullptr) {
            selectedRow_ = 0;
            savedFocusIndex_ = 0;
            lv_group_focus_obj(saveBtn_);
            BindPickerWindow();
            return true;
        }
        return false;
    };
    pickerRing_.Attach(scroll_, group_, SentinelBoundaryMode::ExitTopThenClamp, std::move(pCbs));

    const int32_t rowH = 34;
    const int32_t rowGap = 4;
    const int32_t barH = (profile_.layoutClass == core::LayoutClass::Qvga) ? 20 : 26;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - 58);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        static_cast<std::size_t>(totalRows_),
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));
    pickerPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        PickerRow r{};
        r.btn = lv_button_create(scroll_);
        theme_.ApplyContentRowButton(r.btn, /*compact=*/true);
        lv_obj_set_size(r.btn, LV_PCT(100), 34);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.label = lv_label_create(r.btn);
        lv_obj_add_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_label_set_long_mode(r.label, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.label, 1);
        lv_obj_set_height(r.label, lv_font_get_line_height(&lv_font_montserrat_12));
        lv_obj_set_style_text_font(r.label, &lv_font_montserrat_12, LV_PART_MAIN);

        r.badge = lv_obj_create(r.btn);
        lv_obj_set_size(r.badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_scrollable(r.badge, false);
        lv_obj_set_clickable(r.badge, false);
        r.badgeLbl = lv_label_create(r.badge);
        lv_obj_set_style_text_font(r.badgeLbl, &lv_font_montserrat_10, LV_PART_MAIN);

        AttachClick(r.btn, this, s, &PickerPoolClickDispatch);
        pickerPool_.push_back(r);
    }
    const int32_t trackH = std::max<int32_t>(24, availH);
    scrollTrack_ = lv_obj_create(scroll_);
    lv_obj_set_ignore_layout(scrollTrack_, true);
    lv_obj_set_size(scrollTrack_, 4, trackH);
    lv_obj_align(scrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(scrollTrack_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollTrack_, theme_.IsLightMode() ? 22U : 26U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollTrack_, false);
    lv_obj_set_clickable(scrollTrack_, false);
    scrollThumb_ = lv_obj_create(scrollTrack_);
    lv_obj_set_size(scrollThumb_, 4, 20);
    lv_obj_set_style_bg_color(scrollThumb_,
                              lv_color_hex(theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollThumb_, 170U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollThumb_, false);
    lv_obj_set_clickable(scrollThumb_, false);
    lv_obj_set_hidden(scrollTrack_, totalRows_ <= pickerPool_.size());
    BindPickerWindow();
}

void WorkbenchPlaylistPickerScreen::BindPickerWindow() {
    RefreshMetaWindow();
    SentinelRing::UpdateScrollbarThumb(scrollTrack_, scrollThumb_, totalRows_,
                                       static_cast<uint32_t>(pickerPool_.size()),
                                       static_cast<uint32_t>(std::max<int32_t>(0, topRow_)));
    const bool listFocused = pickerRing_.IsAnchorFocused() && selectedRow_ > 0;
    const int32_t focusTrack = selectedRow_ - 1;
    for (std::size_t s = 0; s < pickerPool_.size(); ++s) {
        PickerRow& r = pickerPool_[s];
        const int32_t logical = topRow_ + static_cast<int32_t>(s);
        if (logical < 0 || static_cast<uint32_t>(logical) >= totalRows_) {
            lv_obj_set_hidden(r.btn, true);
            r.boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        TrackInfo t{};
        if (!FetchTrackAt(static_cast<uint32_t>(logical), t)) {
            continue;
        }
        const bool on = (selectedIds_.find(t.id) != selectedIds_.end());
        if (on) {
            lv_obj_add_style(r.btn, theme_.AccentTintRow(), LV_PART_MAIN);
            lv_obj_remove_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
            lv_obj_add_style(r.label, theme_.LabelAccent(), LV_PART_MAIN);
        } else {
            lv_obj_remove_style(r.btn, theme_.AccentTintRow(), LV_PART_MAIN);
            lv_obj_remove_style(r.label, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_add_style(r.label, theme_.LabelPrimary(), LV_PART_MAIN);
        }
        if (listFocused && logical == focusTrack) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
        }
        const std::string text = (on ? std::string(LV_SYMBOL_OK " ") : std::string()) + t.title;
        lv_label_set_text(r.label, text.c_str());
        if (r.boundLogicalRow != logical) {
            ApplyTierBadge(r.badge, r.badgeLbl, theme_, t, state_.animatedArtworkEnabled);
            r.boundLogicalRow = logical;
        }
    }
}

void WorkbenchPlaylistPickerScreen::ToggleTrack(std::size_t trackIndex) {
    TrackInfo t{};
    if (!FetchTrackAt(static_cast<uint32_t>(trackIndex), t) || t.id == 0U) {
        return;
    }
    const auto it = selectedIds_.find(t.id);
    if (it != selectedIds_.end()) {
        selectedIds_.erase(it);
    } else {
        selectedIds_.insert(t.id);
    }
    BindPickerWindow();
    if (saveBtnLabel_ != nullptr) {
        lv_label_set_text(saveBtnLabel_,
                          ("Save (" + std::to_string(SelectedCount()) + ")").c_str());
    }
}

void WorkbenchPlaylistPickerScreen::TriggerSave() {
    if (!state_.sdAvailable) {
        if (toast_ != nullptr) {
            toast_->Show("Insert microSD card first", ToastKind::Error);
        }
        return;
    }
    const std::vector<uint32_t> ids = SelectedTrackIds();
    if (ids.empty()) {
        if (toast_ != nullptr) {
            toast_->Show("Select at least 1 song", ToastKind::Error);
        }
        return;
    }
    const bool ok = presenter_.CreatePlaylistWithTracks(draftName_, ids);
    if (toast_ != nullptr) {
        toast_->Show(ok ? ("Saved \"" + draftName_ + "\"") : "Save failed",
                     ok ? ToastKind::Success : ToastKind::Error);
    }
    if (ok && onSaved_) {
        onSaved_();
    }
}

std::size_t WorkbenchPlaylistPickerScreen::SelectedCount() const {
    return selectedIds_.size();
}

std::vector<uint32_t> WorkbenchPlaylistPickerScreen::SelectedTrackIds() const {
    return std::vector<uint32_t>(selectedIds_.begin(), selectedIds_.end());
}

}  // namespace player::presentation
