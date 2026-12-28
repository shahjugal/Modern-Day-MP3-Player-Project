#include "music/ListWindowMetrics.hpp"
#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"

namespace player::presentation {
using namespace wb_np;

void WorkbenchNowPlayingScreen::BuildFlipOverlay(lv_obj_t* parent) {
    lv_obj_t* rateRow = lv_obj_create(parent);
    lv_obj_set_size(rateRow, LV_PCT(100), LV_SIZE_CONTENT);
    StyleGlassPill(rateRow, 145U, 42U);
    lv_obj_set_style_radius(rateRow, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(rateRow, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(rateRow, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(rateRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rateRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(rateRow, false);

    BuildInlineStars(rateRow, /*compact=*/false);

    lv_obj_t* addBtn = lv_button_create(rateRow);
    StyleGlassPill(addBtn, 120U, 48U);
    ApplyDarkStageFocusable(addBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(addBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(addBtn, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(addBtn, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_column(addBtn, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(addBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(addBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    CreateMediaIcon(addBtn, MediaIcon::Plus, kNpText, 12);
    lv_obj_t* addLbl = lv_label_create(addBtn);
    lv_label_set_text(addLbl, "Playlist");
    lv_obj_set_style_text_color(addLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(addLbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(addBtn, this, kActAddPlaylist);
    lv_group_add_obj(group_, addBtn);
    focusables_.push_back(addBtn);

    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_width(scroll, LV_PCT(100));
    lv_obj_set_flex_grow(scroll, 1);
    lv_obj_set_height(scroll, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_left(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_NONE);

    const std::size_t qSize = MusicViewState::QueueSize(state_);
    if (qSize == 0U) {
        lv_obj_t* empty = lv_label_create(scroll);
        lv_label_set_text(empty, "Queue is empty");
        lv_obj_set_style_text_color(empty, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 12, LV_PART_MAIN);
        return;
    }

    SentinelRing::Callbacks fCbs;
    fCbs.itemCount = [this]() { return MusicViewState::QueueSize(state_); };
    fCbs.onSelect = [this](std::size_t idx) {
        const std::size_t totalQ = MusicViewState::QueueSize(state_);
        flipSelectedRow_ = static_cast<int32_t>(idx);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, flipPool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalQ) - poolSz);
        if (flipSelectedRow_ < flipTopRow_) {
            flipTopRow_ = flipSelectedRow_;
        } else if (flipSelectedRow_ >= flipTopRow_ + poolSz) {
            flipTopRow_ = flipSelectedRow_ - poolSz + 1;
        }
        flipTopRow_ = std::clamp<int32_t>(flipTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + idx;
        BindFlipQueueWindow();
    };
    fCbs.onActivate = [this](std::size_t idx) { HandleQueueJump(idx); };
    fCbs.onExit = [this](int direction) {
        if (focusables_.empty()) {
            return false;
        }
        const std::size_t target = (direction < 0) ? (focusables_.size() - 1U) : 0U;
        flipRing_.SetFocusedFlag(false);
        SetFocusIndex(target);
        return true;
    };
    flipRing_.Attach(scroll, group_, SentinelBoundaryMode::ExitBothThenClamp, std::move(fCbs));

    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const int32_t rowH = isQvga ? 28 : 32;
    const int32_t rowGap = 4;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t fgPad = isQvga ? 16 : 28;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - fgPad - 88);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        qSize,
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));
    flipPool_.clear();
    flipPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        FlipQueueRow r{};
        r.btn = lv_button_create(scroll);
        lv_obj_set_style_radius(r.btn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(r.btn, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, isQvga ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(r.btn, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(r.btn, theme_.AccentHex(), 1);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.titleLbl = lv_label_create(r.btn);
        lv_label_set_long_mode(r.titleLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.titleLbl, 1);
        lv_obj_set_height(r.titleLbl, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(r.titleLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        r.eqWrap = CreateMiniEqBars(r.btn, r.eqBars, theme_.AccentHex(), /*wrapHeight=*/10);
        lv_obj_set_hidden(r.eqWrap, true);

        r.durLbl = lv_label_create(r.btn);
        lv_obj_set_style_text_color(r.durLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.durLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        struct SlotBinding {
            WorkbenchNowPlayingScreen* screen;
            std::size_t slot;
        };
        auto* sb = new SlotBinding{this, s};
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
                    auto* d = static_cast<SlotBinding*>(lv_event_get_user_data(e));
                    if (d != nullptr && d->screen != nullptr) {
                        d->screen->ClickFlipSlot(d->slot);
                    }
                }
            },
            LV_EVENT_CLICKED, sb);
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_DELETE) {
                    delete static_cast<SlotBinding*>(lv_event_get_user_data(e));
                }
            },
            LV_EVENT_DELETE, sb);

        flipPool_.push_back(r);
    }

    flipSelectedRow_ = static_cast<int32_t>(std::min(state_.queueCursor, qSize - 1U));
    const int32_t poolSz = static_cast<int32_t>(flipPool_.size());
    const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(qSize) - poolSz);
    flipTopRow_ = std::clamp<int32_t>(flipSelectedRow_ - poolSz / 2, 0, maxTop);
    BindFlipQueueWindow();
    if (state_.isPlaying) {
        StartQueueEqTimer();
    }
}

void WorkbenchNowPlayingScreen::BindFlipQueueWindow() {
    queueEqBars_.fill(nullptr);
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    const bool queueHasFocus = flipRing_.OwnsFocus() && flipRing_.IsAnchorFocused();
    for (std::size_t s = 0; s < flipPool_.size(); ++s) {
        FlipQueueRow& r = flipPool_[s];
        const int32_t qPos = flipTopRow_ + static_cast<int32_t>(s);
        if (qPos < 0 || static_cast<std::size_t>(qPos) >= qSize) {
            lv_obj_set_hidden(r.btn, true);
            r.boundQueuePos = -1;
            continue;
        }
        TrackInfo qt{};
        bool ok = false;
        if (presenter_ != nullptr) {
            ok = presenter_->FetchQueueTrackAt(static_cast<std::size_t>(qPos), qt);
        } else if (static_cast<std::size_t>(qPos) < state_.queue.size()) {
            const std::size_t tIdx = state_.queue[static_cast<std::size_t>(qPos)];
            if (tIdx < state_.tracks.size()) {
                qt = state_.tracks[tIdx];
                ok = true;
            }
        }
        if (!ok) {
            lv_obj_set_hidden(r.btn, true);
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        const bool isCur = (static_cast<std::size_t>(qPos) == state_.queueCursor);
        const bool isFocused = queueHasFocus && (qPos == flipSelectedRow_);

        lv_obj_set_style_bg_color(
            r.btn, lv_color_hex(isCur ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.btn, isCur ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(r.btn, lv_color_hex(isCur ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(r.btn, isCur ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        lv_obj_set_style_text_color(r.titleLbl,
                                    lv_color_hex(isCur ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        if (r.boundQueuePos != qPos) {
            lv_label_set_text(r.titleLbl, (std::to_string(qPos + 1) + ". " + qt.title).c_str());
            lv_label_set_text(r.durLbl, MusicViewState::FormatDuration(qt.durationSec).c_str());
            r.boundQueuePos = qPos;
        }
        lv_obj_set_hidden(r.eqWrap, !isCur);
        if (isCur) {
            queueEqBars_ = r.eqBars;
        }
        if (isFocused) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
        }
    }
}

void WorkbenchNowPlayingScreen::ClickFlipSlot(std::size_t slotIndex) {
    if (slotIndex >= flipPool_.size()) {
        return;
    }
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    const std::size_t qPos = static_cast<std::size_t>(std::max<int32_t>(0, flipTopRow_)) + slotIndex;
    if (qPos < qSize) {
        HandleQueueJump(qPos);
    }
}

void WorkbenchNowPlayingScreen::ClickPickerPoolSlot(std::size_t slotIndex) {
    if (slotIndex >= pickerPool_.size()) {
        return;
    }
    const std::size_t total = state_.playlists.size() + 1U;
    const std::size_t idx =
        static_cast<std::size_t>(std::max<int32_t>(0, pickerTopRow_)) + slotIndex;
    if (idx >= total) {
        return;
    }
    pickerSelectedRow_ = static_cast<int32_t>(idx);
    pickerRing_.SetSelectedRowSilent(idx);
    // Rows 0..N-1 = state_.playlists[i] (pl.id), row N = + New Playlist (0U).
    const uint32_t playlistId =
        (idx < state_.playlists.size()) ? state_.playlists[idx].id : 0U;
    HandlePickPlaylist(playlistId);
}

void WorkbenchNowPlayingScreen::BindPlaylistPickerWindow() {
    const std::size_t total = state_.playlists.size() + 1U;
    SentinelRing::UpdateScrollbarThumb(pickerScrollTrack_, pickerScrollThumb_,
                                       static_cast<uint32_t>(total),
                                       static_cast<uint32_t>(pickerPool_.size()),
                                       static_cast<uint32_t>(std::max<int32_t>(0, pickerTopRow_)));
    const bool listFocused = pickerRing_.OwnsFocus() && pickerRing_.IsAnchorFocused();
    for (std::size_t s = 0; s < pickerPool_.size(); ++s) {
        PickerPoolRow& r = pickerPool_[s];
        const int32_t logical = pickerTopRow_ + static_cast<int32_t>(s);
        if (logical < 0 || static_cast<std::size_t>(logical) >= total) {
            lv_obj_set_hidden(r.btn, true);
            r.boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        const bool isNewRow = (static_cast<std::size_t>(logical) == state_.playlists.size());
        // Always reset accent styling when recycling rows so "+ New Playlist" tint never leaks.
        lv_obj_set_style_bg_color(
            r.btn, lv_color_hex(isNewRow ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.btn, isNewRow ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(r.btn, lv_color_hex(isNewRow ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(r.btn, isNewRow ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        lv_obj_set_style_text_color(r.titleLbl,
                                    lv_color_hex(isNewRow ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        if (r.boundLogicalRow != logical || r.boundAccent != isNewRow) {
            if (isNewRow) {
                lv_label_set_text(r.titleLbl, "+ New Playlist");
                lv_obj_set_hidden(r.rightLbl, true);
            } else {
                const PlaylistInfo& pl = state_.playlists[static_cast<std::size_t>(logical)];
                lv_label_set_text(r.titleLbl, pl.name.c_str());
                lv_label_set_text(
                    r.rightLbl,
                    PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "track", "tracks")
                        .c_str());
                lv_obj_set_hidden(r.rightLbl, false);
            }
            r.boundLogicalRow = logical;
            r.boundAccent = isNewRow;
        }
        if (listFocused && logical == pickerSelectedRow_) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
        }
    }
}

void WorkbenchNowPlayingScreen::BuildPlaylistPickerOverlay(lv_obj_t* parent) {
    lv_obj_t* hdrRow = lv_obj_create(parent);
    lv_obj_set_size(hdrRow, LV_PCT(100), LV_SIZE_CONTENT);
    StyleGlassPill(hdrRow, 145U, 42U);
    lv_obj_set_style_radius(hdrRow, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(hdrRow, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(hdrRow, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(hdrRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdrRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(hdrRow, false);

    lv_obj_t* hdrLbl = lv_label_create(hdrRow);
    lv_label_set_text(hdrLbl, "Add to Playlist");
    lv_obj_set_style_text_color(hdrLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(hdrLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* cancelBtn = lv_button_create(hdrRow);
    StyleGlassPill(cancelBtn, 110U, 42U);
    ApplyDarkStageFocusable(cancelBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(cancelBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(cancelBtn, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(cancelBtn, 3, LV_PART_MAIN);
    lv_obj_t* cancelLbl = lv_label_create(cancelBtn);
    lv_label_set_text(cancelLbl, "Cancel");
    lv_obj_set_style_text_color(cancelLbl, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(cancelLbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(cancelBtn, this, kActCancelPick);
    lv_group_add_obj(group_, cancelBtn);
    focusables_.push_back(cancelBtn);

    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_width(scroll, LV_PCT(100));
    lv_obj_set_flex_grow(scroll, 1);
    lv_obj_set_height(scroll, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_left(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_NONE);

    const std::size_t total = state_.playlists.size() + 1U;
    SentinelRing::Callbacks pCbs;
    pCbs.itemCount = [this]() { return state_.playlists.size() + 1U; };
    pCbs.onSelect = [this](std::size_t idx) {
        const std::size_t count = state_.playlists.size() + 1U;
        pickerSelectedRow_ = static_cast<int32_t>(idx);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pickerPool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(count) - poolSz);
        if (pickerSelectedRow_ < pickerTopRow_) {
            pickerTopRow_ = pickerSelectedRow_;
        } else if (pickerSelectedRow_ >= pickerTopRow_ + poolSz) {
            pickerTopRow_ = pickerSelectedRow_ - poolSz + 1;
        }
        pickerTopRow_ = std::clamp<int32_t>(pickerTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + idx;
        BindPlaylistPickerWindow();
    };
    pCbs.onActivate = [this](std::size_t idx) {
        const uint32_t playlistId =
            (idx < state_.playlists.size()) ? state_.playlists[idx].id : 0U;
        HandlePickPlaylist(playlistId);
    };
    pCbs.onExit = [this](int direction) {
        if (direction >= 0 || focusables_.empty()) {
            return false;
        }
        pickerRing_.SetFocusedFlag(false);
        SetFocusIndex(0U);
        return true;
    };
    pickerRing_.Attach(scroll, group_, SentinelBoundaryMode::ExitTopThenClamp, std::move(pCbs));

    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const int32_t rowH = isQvga ? 28 : 32;
    const int32_t rowGap = 4;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t fgPad = isQvga ? 16 : 28;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - fgPad - 68);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        total,
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));

    pickerPool_.clear();
    pickerPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        PickerPoolRow r{};
        r.btn = lv_button_create(scroll);
        lv_obj_set_style_radius(r.btn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(r.btn, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, isQvga ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(r.btn, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(r.btn, theme_.AccentHex(), 1);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.titleLbl = lv_label_create(r.btn);
        lv_label_set_long_mode(r.titleLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.titleLbl, 1);
        lv_obj_set_height(r.titleLbl, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(r.titleLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        r.rightLbl = lv_label_create(r.btn);
        lv_obj_set_style_text_color(r.rightLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.rightLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        struct PickerSlotBinding {
            WorkbenchNowPlayingScreen* screen;
            std::size_t slot;
        };
        auto* sb = new PickerSlotBinding{this, s};
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
                    auto* d = static_cast<PickerSlotBinding*>(lv_event_get_user_data(e));
                    if (d != nullptr && d->screen != nullptr) {
                        d->screen->ClickPickerPoolSlot(d->slot);
                    }
                }
            },
            LV_EVENT_CLICKED, sb);
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_DELETE) {
                    delete static_cast<PickerSlotBinding*>(lv_event_get_user_data(e));
                }
            },
            LV_EVENT_DELETE, sb);
        pickerPool_.push_back(r);
    }

    pickerScrollTrack_ = lv_obj_create(scroll);
    lv_obj_set_ignore_layout(pickerScrollTrack_, true);
    lv_obj_set_size(pickerScrollTrack_, 4, std::max<int32_t>(24, availH));
    lv_obj_align(pickerScrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(pickerScrollTrack_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pickerScrollTrack_, 28U, LV_PART_MAIN);
    lv_obj_set_style_radius(pickerScrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pickerScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(pickerScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(pickerScrollTrack_, false);
    lv_obj_set_clickable(pickerScrollTrack_, false);

    pickerScrollThumb_ = lv_obj_create(pickerScrollTrack_);
    lv_obj_set_size(pickerScrollThumb_, 4, 20);
    lv_obj_set_style_bg_color(pickerScrollThumb_, lv_color_hex(0xCBD5E1U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pickerScrollThumb_, 175U, LV_PART_MAIN);
    lv_obj_set_style_radius(pickerScrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pickerScrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(pickerScrollThumb_, false);
    lv_obj_set_clickable(pickerScrollThumb_, false);

    pickerSelectedRow_ = 0;
    pickerTopRow_ = 0;
    BindPlaylistPickerWindow();
}

}  // namespace player::presentation
