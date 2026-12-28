#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {
using namespace wb_np;

void WorkbenchNowPlayingScreen::BuildSdRemovedCard(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

    lv_obj_t* title = lv_label_create(root);
    lv_label_set_text(title, "microSD Card Not Inserted");
    lv_obj_set_style_text_color(title, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, theme_.ScaleFont(&lv_font_montserrat_14), LV_PART_MAIN);

    lv_obj_t* body = lv_label_create(root);
    lv_label_set_text(body, "Insert a microSD card to play music.");
    lv_obj_add_style(body, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(body, &lv_font_montserrat_12, LV_PART_MAIN);

    if (!onBack_) {
        return;
    }
    lv_obj_t* btn = lv_button_create(root);
    lv_obj_add_style(btn, theme_.CardSm(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_style_pad_hor(btn, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 7, LV_PART_MAIN);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "Back");
    lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(btn, this, kActBack);
    lv_group_add_obj(group_, btn);
    focusables_.push_back(btn);
}

void WorkbenchNowPlayingScreen::BuildTopBar(lv_obj_t* parent, bool showQueueButton) {
    lv_obj_t* bar = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(bar, 4, LV_PART_MAIN);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* countPill = lv_obj_create(bar);
    lv_obj_set_size(countPill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    StyleGlassPill(countPill, 130U, 42U);
    lv_obj_set_style_radius(countPill, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(countPill, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(countPill, 2, LV_PART_MAIN);
    lv_obj_set_scrollable(countPill, false);
    queueCountLbl_ = lv_label_create(countPill);
    lv_obj_set_style_text_color(queueCountLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(queueCountLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

    if (!showQueueButton) {
        return;
    }
    lv_obj_t* flipBtn = lv_button_create(bar);
    StyleGlassPill(flipBtn, 128U, 48U);
    ApplyDarkStageFocusable(flipBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(flipBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(flipBtn, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(flipBtn, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_column(flipBtn, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(flipBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(flipBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    CreateMediaIcon(flipBtn, flipped_ ? MediaIcon::ChevronLeft : MediaIcon::QueueList, kNpText, 12);
    lv_obj_t* flipLbl = lv_label_create(flipBtn);
    lv_label_set_text(flipLbl, flipped_ ? "Cover" : "Queue");
    lv_obj_set_style_text_color(flipLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(flipLbl, &lv_font_montserrat_10, LV_PART_MAIN);
    AttachNpClick(flipBtn, this, kActFlip);
    lv_group_add_obj(group_, flipBtn);
    focusables_.push_back(flipBtn);
}

void WorkbenchNowPlayingScreen::BuildInlineStars(lv_obj_t* parent, bool compact) {
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, compact ? 3 : 5);
    lv_obj_set_size(wrap, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(wrap, 3, LV_PART_MAIN);
    for (uint8_t n = 1; n <= 5; ++n) {
        lv_obj_t* sb = lv_button_create(wrap);
        const int32_t sz = compact ? 20 : 24;
        lv_obj_set_size(sb, sz, sz);
        lv_obj_set_style_radius(sb, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_all(sb, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(sb, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(sb, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(sb, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(sb, theme_.AccentHex(), 0);
        lv_obj_set_style_outline_pad(sb, 0, LV_PART_MAIN | LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(sb, 0, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
        lv_obj_t* icon = CreateMediaIcon(sb, MediaIcon::StarOutline, kNpStarOff, compact ? 13 : 15);
        lv_obj_center(icon);
        AttachNpClick(sb, this, static_cast<int>(n), /*kind=*/1);
        lv_group_add_obj(group_, sb);
        focusables_.push_back(sb);
        starBtns_[n - 1] = sb;
        starIcons_[n - 1] = icon;
    }
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildArtBox(lv_obj_t* parent, uint16_t sizePx,
                                                 int32_t radius) {
    artSizePx_ = sizePx;
    artBox_ = lv_obj_create(parent);
    lv_obj_set_size(artBox_, sizePx, sizePx);
    lv_obj_set_style_radius(artBox_, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(artBox_, lv_color_hex(WorkbenchColors::kSurfaceAlt), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(artBox_, lv_color_hex(WorkbenchColors::kBg), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(artBox_, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(artBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(artBox_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(artBox_, 44U, LV_PART_MAIN);
    lv_obj_set_style_border_width(artBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(artBox_, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(artBox_, true, LV_PART_MAIN);
    lv_obj_set_scrollable(artBox_, false);
    lv_obj_set_clickable(artBox_, false);

    artPlaceholder_ = theme_.CreateVinylPlaceholder(artBox_, sizePx, /*forceDark=*/true);
    theme_.CreateCoverCornerBadge(artBox_, artBadge_, artBadgeLbl_);
    return artBox_;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildVinylArtGroup(lv_obj_t* parent, uint16_t artSizePx) {
    const int32_t peek = std::max<int32_t>(26, artSizePx / 3);
    lv_obj_t* holder = lv_obj_create(parent);
    lv_obj_set_size(holder, artSizePx + peek, artSizePx);
    lv_obj_set_style_bg_opa(holder, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(holder, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(holder, false);
    lv_obj_set_clickable(holder, false);

    const int32_t discSz = artSizePx - 4;
    lv_obj_t* disc = lv_obj_create(holder);
    lv_obj_set_size(disc, discSz, discSz);
    lv_obj_set_pos(disc, peek, 2);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(disc, lv_color_hex(0x0E1015U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(disc, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(disc, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(disc, 42U, LV_PART_MAIN);
    lv_obj_set_style_pad_all(disc, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(disc, false);
    lv_obj_set_clickable(disc, false);
    for (int32_t step = 18; step < discSz - 28; step += 16) {
        lv_obj_t* ring = lv_obj_create(disc);
        lv_obj_set_size(ring, discSz - step, discSz - step);
        lv_obj_center(ring);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(ring, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(ring, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_opa(ring, 20U, LV_PART_MAIN);
        lv_obj_set_scrollable(ring, false);
        lv_obj_set_clickable(ring, false);
    }

    lv_obj_t* cov = BuildArtBox(holder, artSizePx, 10);
    lv_obj_set_pos(cov, 0, 0);
    return holder;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildSlimScrubber(lv_obj_t* parent, uint32_t fillHex,
                                                     bool showRemaining) {
    showRemainingTime_ = showRemaining;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, 4);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    progressBar_ = lv_bar_create(wrap);
    lv_obj_set_size(progressBar_, LV_PCT(100), 4);
    lv_obj_set_style_bg_color(progressBar_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(progressBar_, 64U, LV_PART_MAIN);
    lv_obj_set_style_radius(progressBar_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar_, lv_color_hex(fillHex), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(progressBar_, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(progressBar_, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(progressBar_, 0, 1000);
    lv_obj_set_clickable(progressBar_, true);
    lv_obj_add_event_cb(progressBar_, &BarSeekCb, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(progressBar_, &BarSeekCb, LV_EVENT_PRESSING, this);

    lv_obj_t* times = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(times, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(times, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    elapsedLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(elapsedLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(elapsedLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    remainLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(remainLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(remainLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildWaveformScrubber(lv_obj_t* parent, bool compact) {
    showRemainingTime_ = false;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, 4);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* bars = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 2);
    lv_obj_set_size(bars, LV_PCT(100), compact ? 28 : 40);
    lv_obj_set_flex_align(bars, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_clickable(bars, true);
    lv_obj_add_event_cb(bars, &BarSeekCb, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(bars, &BarSeekCb, LV_EVENT_PRESSING, this);

    static constexpr uint8_t kWaveShape[kWaveBarCount] = {
        30, 48, 72, 42, 92, 56, 36, 78, 96, 62, 86, 100, 52, 74,
        44, 84, 68, 38, 58, 92, 46, 72, 98, 60, 86, 52,  36, 64,
    };
    const int32_t maxH = compact ? 26 : 38;
    for (std::size_t i = 0; i < kWaveBarCount; ++i) {
        lv_obj_t* b = lv_obj_create(bars);
        lv_obj_set_size(b, compact ? 3 : 4, std::max<int32_t>(5, (maxH * kWaveShape[i]) / 100));
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, 64U, LV_PART_MAIN);
        lv_obj_set_scrollable(b, false);
        lv_obj_set_clickable(b, false);
        waveBars_[i] = b;
    }

    lv_obj_t* times = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(times, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(times, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    elapsedLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(elapsedLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(elapsedLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    remainLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(remainLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(remainLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildShuffleToggle(lv_obj_t* parent, int32_t iconPx) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, 28, 28);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(b, 2, LV_PART_MAIN);
    ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
    shuffleIcon_ = CreateMediaIcon(b, MediaIcon::Shuffle, kNpSub, iconPx);
    shuffleDot_ = lv_obj_create(b);
    lv_obj_set_size(shuffleDot_, 4, 4);
    lv_obj_set_style_radius(shuffleDot_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(shuffleDot_, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(shuffleDot_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(shuffleDot_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollable(shuffleDot_, false);
    lv_obj_set_clickable(shuffleDot_, false);
    lv_obj_set_hidden(shuffleDot_, true);
    AttachNpClick(b, this, kActShuffle);
    lv_group_add_obj(group_, b);
    focusables_.push_back(b);
    shuffleBtn_ = b;
    return b;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildRepeatToggle(lv_obj_t* parent, int32_t iconPx) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, 28, 28);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
    repeatIcon_ = CreateMediaIcon(b, MediaIcon::Repeat, kNpSub, iconPx);
    lv_obj_center(repeatIcon_);
    AttachNpClick(b, this, kActRepeat);
    lv_group_add_obj(group_, b);
    focusables_.push_back(b);
    repeatBtn_ = b;
    return b;
}

}  // namespace player::presentation
