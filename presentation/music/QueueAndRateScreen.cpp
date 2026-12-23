#include "music/QueueAndRateScreen.hpp"

#include <lvgl.h>

#include <cstdio>
#include <vector>

namespace player::presentation {

namespace {

struct StarBinding {
    QueueAndRateScreen* screen;
    uint8_t stars;
};

void StarEventCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* binding = static_cast<StarBinding*>(lv_event_get_user_data(e));
    if (binding != nullptr && binding->screen != nullptr) {
        binding->screen->HandleRatingSelected(binding->stars);
    }
}

void StarDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<StarBinding*>(lv_event_get_user_data(e));
}

void AddPlEventCb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        static_cast<QueueAndRateScreen*>(lv_event_get_user_data(e))->HandleAddToPlaylist();
    }
}

void RemoveCurEventCb(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        static_cast<QueueAndRateScreen*>(lv_event_get_user_data(e))->HandleRemoveCurrent();
    }
}

}  // namespace

QueueAndRateScreen::QueueAndRateScreen(Theme& theme, MusicViewState& state,
                                       MusicPresenter* presenter)
    : theme_(theme), state_(state), presenter_(presenter) {}

QueueAndRateScreen::~QueueAndRateScreen() {
    DestroyView();
}

void QueueAndRateScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    const SpacingMetrics& s = theme_.Tokens().spacing;
    lastQueueCursor_ = static_cast<std::size_t>(-1);
    lastRating_ = 255;

    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(root, s.padOuter, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, s.gap, LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    BuildRatingStrip(root, profile);
    if (presenter_ != nullptr) {
        BuildLiveActionRow(root, profile);
    }

    lv_obj_t* listHost = lv_obj_create(root);
    lv_obj_set_width(listHost, LV_PCT(100));
    lv_obj_set_flex_grow(listHost, 1);
    lv_obj_add_style(listHost, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(listHost, false);

    queueList_ = std::make_unique<FocusList>(listHost, theme_, group_);
    RebuildQueueItems(profile);
    queueList_->SetActivateCallback([this](std::size_t qPos) {
        if (state_.queue.empty()) {
            return;
        }
        if (presenter_ != nullptr) {
            presenter_->JumpToQueuePosition(qPos);
        } else {
            state_.JumpToQueuePosition(qPos);
        }
        RefreshQueueHighlight();
        RefreshRatingButtons();
    });

    SyncFromState();
    SetFocusIndex(savedFocusIndex_);
}

void QueueAndRateScreen::RebuildQueueItems(const core::DisplayProfile& profile) {
    if (queueList_ == nullptr) {
        return;
    }
    std::vector<FocusListItem> items;
    for (std::size_t q = 0; q < state_.queue.size(); ++q) {
        const std::size_t tIdx = state_.queue[q];
        if (tIdx >= state_.tracks.size()) {
            continue;
        }
        const TrackInfo& t = state_.tracks[tIdx];
        items.push_back({LV_SYMBOL_AUDIO, t.title, MusicViewState::FormatDuration(t.durationSec)});
    }
    if (items.empty()) {
        items.push_back({LV_SYMBOL_FILE, "Queue is empty", ""});
    }
    queueList_->SetItems(items);
    queueList_->ApplyProfile(profile);
}

void QueueAndRateScreen::BuildLiveActionRow(lv_obj_t* parent, const core::DisplayProfile& profile) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, isQvga ? 6 : 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);

    lv_obj_t* addBtn = lv_button_create(row);
    theme_.ApplyFocusableCard(addBtn);
    lv_obj_set_size(addBtn, LV_SIZE_CONTENT, isQvga ? 26 : 30);
    lv_obj_set_style_pad_hor(addBtn, isQvga ? 8 : 12, LV_PART_MAIN);
    lv_obj_t* addLbl = lv_label_create(addBtn);
    lv_label_set_text(addLbl, LV_SYMBOL_PLUS " Playlist");
    lv_obj_set_style_text_font(addLbl, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
    lv_obj_add_event_cb(addBtn, &AddPlEventCb, LV_EVENT_CLICKED, this);
    lv_group_add_obj(group_, addBtn);

    lv_obj_t* rmBtn = lv_button_create(row);
    theme_.ApplyFocusableCard(rmBtn);
    lv_obj_set_size(rmBtn, LV_SIZE_CONTENT, isQvga ? 26 : 30);
    lv_obj_set_style_pad_hor(rmBtn, isQvga ? 8 : 12, LV_PART_MAIN);
    lv_obj_t* rmLbl = lv_label_create(rmBtn);
    lv_label_set_text(rmLbl, LV_SYMBOL_TRASH " Remove");
    lv_obj_set_style_text_font(rmLbl, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
    lv_obj_add_event_cb(rmBtn, &RemoveCurEventCb, LV_EVENT_CLICKED, this);
    lv_group_add_obj(group_, rmBtn);

    playlistStatusLabel_ = lv_label_create(row);
    lv_label_set_text(playlistStatusLabel_, "");
    lv_obj_add_style(playlistStatusLabel_, theme_.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(playlistStatusLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
}

void QueueAndRateScreen::BuildRatingStrip(lv_obj_t* parent, const core::DisplayProfile& profile) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_add_style(card, theme_.Card(), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, isQvga ? 8 : 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, isQvga ? 6 : 10, LV_PART_MAIN);
    lv_obj_set_style_pad_column(card, isQvga ? 4 : 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(card, false);

    ratingLabel_ = lv_label_create(card);
    lv_obj_add_style(ratingLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(ratingLabel_, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    lv_obj_t* btnRow = lv_obj_create(card);
    lv_obj_set_size(btnRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(btnRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(btnRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btnRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(btnRow, isQvga ? 4 : 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(btnRow, false);

    for (uint8_t s = 1; s <= 5; ++s) {
        lv_obj_t* btn = lv_button_create(btnRow);
        theme_.ApplyFocusableCard(btn);
        lv_obj_set_size(btn, isQvga ? 30 : 36, isQvga ? 26 : 30);
        lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* lbl = lv_label_create(btn);
        char txt[8]{};
        std::snprintf(txt, sizeof(txt), "%u", static_cast<unsigned>(s));
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_font(lbl, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

        auto* binding = new StarBinding{this, s};
        lv_obj_add_event_cb(btn, &StarEventCb, LV_EVENT_CLICKED, binding);
        lv_obj_add_event_cb(btn, &StarDeleteCb, LV_EVENT_DELETE, binding);

        lv_group_add_obj(group_, btn);
        starBtns_[s - 1] = btn;
    }
}

void QueueAndRateScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    queueList_.reset();
    starBtns_.fill(nullptr);
    ratingLabel_ = nullptr;
    playlistStatusLabel_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t QueueAndRateScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < starBtns_.size(); ++i) {
        if (starBtns_[i] == focused) {
            return i;
        }
    }
    return queueList_ != nullptr ? 5 + queueList_->FocusedIndex() : savedFocusIndex_;
}

void QueueAndRateScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = index;
    if (group_ == nullptr) {
        return;
    }
    if (index < starBtns_.size() && starBtns_[index] != nullptr) {
        lv_group_focus_obj(starBtns_[index]);
        return;
    }
    if (queueList_ != nullptr) {
        queueList_->FocusIndex(index - starBtns_.size());
    }
}

void QueueAndRateScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void QueueAndRateScreen::SyncFromState() {
    RefreshQueueHighlight();
    RefreshRatingButtons();
}

void QueueAndRateScreen::HandleRatingSelected(uint8_t stars) {
    if (presenter_ != nullptr) {
        presenter_->SetCurrentRating(stars);
    } else {
        state_.SetCurrentRating(stars);
    }
    RefreshRatingButtons();
}

void QueueAndRateScreen::HandleAddToPlaylist() {
    if (presenter_ == nullptr || playlistStatusLabel_ == nullptr) {
        return;
    }
    const std::string msg = presenter_->AddCurrentTrackToPlaylist();
    lv_label_set_text(playlistStatusLabel_, msg.c_str());
}

void QueueAndRateScreen::HandleRemoveCurrent() {
    if (presenter_ == nullptr || state_.queue.empty()) {
        return;
    }
    presenter_->RemoveFromQueue(state_.queueCursor);
    lastQueueCursor_ = static_cast<std::size_t>(-1);
    RebuildQueueItems(profile_);
    RefreshQueueHighlight();
    RefreshRatingButtons();
    if (playlistStatusLabel_ != nullptr) {
        lv_label_set_text(playlistStatusLabel_, "Removed");
    }
}

void QueueAndRateScreen::RefreshQueueHighlight() {
    if (queueList_ == nullptr || lastQueueCursor_ == state_.queueCursor) {
        return;
    }
    lastQueueCursor_ = state_.queueCursor;
    queueList_->SetActiveIndex(state_.queueCursor, true);
}

void QueueAndRateScreen::RefreshRatingButtons() {
    if (ratingLabel_ == nullptr || state_.tracks.empty()) {
        return;
    }
    const uint8_t rating = state_.CurrentTrack().rating;
    if (rating == lastRating_) {
        return;
    }
    lastRating_ = rating;

    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "Rate: %u/5", static_cast<unsigned>(rating));
    lv_label_set_text(ratingLabel_, buf);

    const uint32_t accent = theme_.Tokens().colors.accent.primary;
    const uint32_t muted = theme_.Tokens().colors.textMuted;
    for (std::size_t i = 0; i < starBtns_.size(); ++i) {
        if (starBtns_[i] == nullptr) {
            continue;
        }
        lv_obj_t* lbl = lv_obj_get_child(starBtns_[i], 0);
        const bool filled = (i < rating);
        lv_obj_set_style_text_color(lbl, lv_color_hex(filled ? accent : muted), LV_PART_MAIN);
    }
}

}  // namespace player::presentation
