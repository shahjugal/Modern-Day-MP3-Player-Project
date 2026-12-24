#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_np;

lv_obj_t* WorkbenchNowPlayingScreen::BuildCapsuleTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = true;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, compact ? 4 : 6);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* cap = lv_obj_create(wrap);
    lv_obj_set_size(cap, LV_PCT(100), compact ? 46 : 56);
    const bool isGlassCap = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    StyleGlassPill(cap, isGlassCap ? 46U : 170U, isGlassCap ? 105U : 56U,
                   isGlassCap ? 0xFFFFFFU : 0x161B2AU);
    lv_obj_set_style_radius(cap, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_flex_flow(cap, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cap, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(cap, 4, LV_PART_MAIN);
    lv_obj_set_scrollable(cap, false);

    auto makePlain = [this, cap, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(cap);
        lv_obj_set_size(b, compact ? 30 : 34, compact ? 30 : 34);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 16 : 19));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(cap);
    const int32_t ps = compact ? 36 : 44;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, theme_.AccentHex(), 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, kNpDarkGlyph, compact ? 17 : 20);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);

    lv_obj_t* tg = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 8);
    lv_obj_set_size(tg, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(tg, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(tg, 4, LV_PART_MAIN);
    lv_obj_set_flex_align(tg, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    BuildShuffleToggle(tg, compact ? 13 : 15);
    BuildRepeatToggle(tg, compact ? 13 : 15);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildDockTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = true;
    lv_obj_t* row = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(row, LV_PCT(100), compact ? 46 : 56);
    const bool isGlassDock = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    StyleGlassPill(row, isGlassDock ? 36U : 140U, isGlassDock ? 96U : 44U,
                   isGlassDock ? 0xFFFFFFU : 0x121622U);
    lv_obj_set_style_radius(row, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(row, compact ? 10 : 14, LV_PART_MAIN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildShuffleToggle(row, compact ? 14 : 16);

    lv_obj_t* mid = MakeTransparentBox(row, LV_FLEX_FLOW_ROW, compact ? 16 : 26);
    lv_obj_set_size(mid, LV_SIZE_CONTENT, LV_PCT(100));
    lv_obj_set_style_pad_hor(mid, 4, LV_PART_MAIN);
    lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    auto makePlain = [this, mid, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(mid);
        lv_obj_set_size(b, compact ? 30 : 36, compact ? 30 : 36);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 18 : 22));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(mid);
    const int32_t ps = compact ? 34 : 42;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, theme_.AccentHex(), 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, kNpDarkGlyph, compact ? 18 : 21);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);

    BuildRepeatToggle(row, compact ? 14 : 16);
    return row;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildWaveformTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = false;
    lv_obj_t* row = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(row, LV_PCT(100), compact ? 48 : 56);
    lv_obj_set_style_pad_hor(row, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(row, 2, LV_PART_MAIN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildShuffleToggle(row, compact ? 13 : 15);
    const bool isGlassWave = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    auto makeRing = [this, row, compact, isGlassWave](MediaIcon ico, int action) {
        lv_obj_t* c = lv_button_create(row);
        const int32_t sz = compact ? 30 : 38;
        lv_obj_set_size(c, sz, sz);
        StyleGlassPill(c, isGlassWave ? 42U : 155U, isGlassWave ? 92U : 52U,
                       isGlassWave ? 0xFFFFFFU : 0x05070CU);
        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_all(c, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(c, theme_.AccentHex(), 1);
        lv_obj_center(CreateMediaIcon(c, ico, kNpText, compact ? 14 : 16));
        AttachNpClick(c, this, action);
        lv_group_add_obj(group_, c);
        focusables_.push_back(c);
    };

    makeRing(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(row);
    const int32_t ps = compact ? 36 : 44;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, theme_.OnAccentTextHex(), 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, theme_.OnAccentTextHex(),
                                compact ? 17 : 20);
    useDarkPlayGlyph_ = (theme_.OnAccentTextHex() != 0xFFFFFFU);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makeRing(MediaIcon::Next, kActNext);

    BuildRepeatToggle(row, compact ? 13 : 15);
    return row;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildVinylTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = false;
    lv_obj_t* trans = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, compact ? 14 : 20);
    lv_obj_set_size(trans, LV_PCT(100), compact ? 46 : 54);
    lv_obj_set_style_pad_hor(trans, 4, LV_PART_MAIN);
    lv_obj_set_flex_align(trans, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    auto makePlain = [this, trans, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(trans);
        lv_obj_set_size(b, compact ? 28 : 34, compact ? 28 : 34);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 16 : 20));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(trans);
    const int32_t ps = compact ? 34 : 42;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    const bool isGlassVinyl = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(isGlassVinyl ? 0xFFFFFFU : 0x0B0E14U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, isGlassVinyl ? 46U : 170U, LV_PART_MAIN);
    lv_obj_set_style_border_width(playBtn_, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(playBtn_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, 0xFFFFFFU, 2);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, 0xFFFFFFU, compact ? 16 : 19);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);
    return trans;
}

void WorkbenchNowPlayingScreen::BuildMicroActionRow(lv_obj_t* parent) {
    lv_obj_t* micro = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(micro, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(micro, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(micro, 4, LV_PART_MAIN);
    lv_obj_set_flex_align(micro, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    auto makeMicro = [this, micro](MediaIcon ico, const char* txt, int action,
                                   lv_obj_t*& outBtn, lv_obj_t*& outIcon, lv_obj_t*& outLbl) {
        lv_obj_t* b = lv_button_create(micro);
        lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(b, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(b, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(b, 4, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        outIcon = CreateMediaIcon(b, ico, kNpMuted, 12);
        outLbl = lv_label_create(b);
        lv_label_set_text(outLbl, txt);
        lv_obj_set_style_text_color(outLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(outLbl, &lv_font_montserrat_10, LV_PART_MAIN);
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
        outBtn = b;
    };

    lv_obj_t* qBtn = nullptr;
    lv_obj_t* qIcon = nullptr;
    lv_obj_t* qLbl = nullptr;
    makeMicro(MediaIcon::Shuffle, "Shuffle", kActShuffle, shuffleBtn_, shuffleIcon_,
              shuffleTextLbl_);
    makeMicro(MediaIcon::Repeat, "Repeat", kActRepeat, repeatBtn_, repeatIcon_, repeatTextLbl_);
    makeMicro(MediaIcon::QueueList, "Queue", kActFlip, qBtn, qIcon, qLbl);
}

void WorkbenchNowPlayingScreen::BuildFloatingCapsuleBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 88 : (isCompact ? 174 : (isWide ? 204 : 176));
    BuildArtBox(body, artSz, 14);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 10);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(titleLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(artistLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(artistLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_10
                                                      : &lv_font_montserrat_12));

    BuildSlimScrubber(right, theme_.AccentHex(), /*showRemaining=*/true);
    BuildCapsuleTransport(right, isQvga);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildBottomDockBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, isQvga ? 8 : 12);
    lv_obj_set_width(wrap, LV_PCT(100));
    lv_obj_set_flex_grow(wrap, 1);
    lv_obj_set_height(wrap, 0);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    lv_obj_t* top = MakeTransparentBox(wrap, isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                       isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_grow(top, 1);
    lv_obj_set_height(top, 0);
    lv_obj_set_flex_align(top, isCompact ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 86 : (isCompact ? 176 : (isWide ? 184 : 138));
    BuildArtBox(top, artSz, 14);

    lv_obj_t* meta = MakeTransparentBox(top, LV_FLEX_FLOW_COLUMN, isQvga ? 2 : 4);
    lv_obj_set_size(meta, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (isCompact) {
        lv_obj_set_flex_align(meta, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
    } else {
        lv_obj_set_flex_grow(meta, 1);
    }
    if (!isQvga) {
        lv_obj_t* genrePill = lv_obj_create(meta);
        lv_obj_set_size(genrePill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(genrePill, lv_color_hex(0x0E1320U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(genrePill, 224U, LV_PART_MAIN);
        lv_obj_set_style_border_width(genrePill, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(genrePill, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(genrePill, 210U, LV_PART_MAIN);
        lv_obj_set_style_radius(genrePill, 4, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(genrePill, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(genrePill, 2, LV_PART_MAIN);
        lv_obj_set_scrollable(genrePill, false);
        genreLbl_ = lv_label_create(genrePill);
        lv_obj_set_style_text_color(genreLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
        lv_obj_set_style_text_font(genreLbl_, theme_.ScaleFont(&lv_font_montserrat_10),
                                   LV_PART_MAIN);
    }
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(titleLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(titleLbl_, isQvga ? &lv_font_montserrat_14
                                    : (isWide ? &lv_font_montserrat_24 : &lv_font_montserrat_20));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(artistLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(artistLbl_, isQvga ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
    albumLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(albumLbl_, lv_color_hex(kNpMuted), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(albumLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(albumLbl_, &lv_font_montserrat_12);

    if (isWide) {
        BuildUpNextCard(top);
    }

    lv_obj_t* dock = MakeTransparentBox(wrap, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 8);
    lv_obj_set_size(dock, LV_PCT(100), LV_SIZE_CONTENT);
    BuildSlimScrubber(dock, theme_.AccentHex(), /*showRemaining=*/true);
    BuildDockTransport(dock, isQvga);
}

void WorkbenchNowPlayingScreen::BuildWaveformBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 88 : (isCompact ? 166 : (isWide ? 196 : 158));
    BuildArtBox(body, artSz, 10);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 12);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    SetSingleLine(artistLbl_, &lv_font_montserrat_10);

    BuildWaveformScrubber(right, isQvga);
    BuildWaveformTransport(right, isQvga);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildVinylSplitBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 8 : (isWide ? 18 : 14));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 76 : (isCompact ? 152 : (isWide ? 184 : 150));
    BuildVinylArtGroup(body, artSz);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 3 : 8);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    SetSingleLine(artistLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_10
                                                      : &lv_font_montserrat_12));
    if (!isQvga) {
        albumLbl_ = lv_label_create(meta);
        lv_obj_set_style_text_color(albumLbl_, lv_color_hex(kNpMuted), LV_PART_MAIN);
        SetSingleLine(albumLbl_, theme_.ScaleFont(&lv_font_montserrat_10));
    }

    lv_obj_t* starRow = MakeTransparentBox(meta, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(starRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(starRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    BuildInlineStars(starRow, isQvga);
    codecLbl_ = lv_label_create(starRow);
    lv_label_set_text(codecLbl_, "AUDIO");
    lv_obj_set_style_text_color(codecLbl_, lv_color_hex(kNpMuted), LV_PART_MAIN);
    lv_obj_set_style_text_font(codecLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

    BuildSlimScrubber(right, theme_.AccentHex(), /*showRemaining=*/true);
    BuildVinylTransport(right, isQvga);
    BuildMicroActionRow(right);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildUpNextCard(lv_obj_t* parent) {
    lv_obj_t* card = lv_obj_create(parent);
    StyleGlassPill(card, 130U, 42U);
    lv_obj_set_style_radius(card, 14, LV_PART_MAIN);
    lv_obj_set_size(card, 196, LV_PCT(100));
    lv_obj_set_style_pad_all(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);
    EnableAutoFadeScrollbar(card);

    lv_obj_t* hdr = lv_label_create(card);
    lv_label_set_text(hdr, "UP NEXT");
    lv_obj_set_style_text_color(hdr, lv_color_hex(kNpMuted), LV_PART_MAIN);
    lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);

    int added = 0;
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    for (std::size_t q = state_.queueCursor + 1; q < qSize && added < 8; ++q) {
        TrackInfo nt{};
        bool ok = false;
        if (presenter_ != nullptr) {
            ok = presenter_->FetchQueueTrackAt(q, nt);
        } else if (q < state_.queue.size() && state_.queue[q] < state_.tracks.size()) {
            nt = state_.tracks[state_.queue[q]];
            ok = true;
        }
        if (!ok) {
            continue;
        }
        lv_obj_t* item = lv_button_create(card);
        lv_obj_set_size(item, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_radius(item, 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(item, lv_color_hex(0x000000U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(item, 56U, LV_PART_MAIN);
        lv_obj_set_style_border_color(item, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_opa(item, 22U, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(item, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(item, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_row(item, 1, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(item, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ApplyDarkStageFocusable(item, theme_.AccentHex(), 1);
        lv_obj_set_scroll_on_focus(item, true);

        lv_obj_t* t = lv_label_create(item);
        lv_label_set_text(t, nt.title.c_str());
        lv_obj_set_style_text_color(t, lv_color_hex(kNpText), LV_PART_MAIN);
        SetSingleLine(t, &lv_font_montserrat_12);

        lv_obj_t* a = lv_label_create(item);
        lv_label_set_text(a, nt.artist.c_str());
        lv_obj_set_style_text_color(a, lv_color_hex(kNpMuted), LV_PART_MAIN);
        SetSingleLine(a, &lv_font_montserrat_10);

        AttachNpClick(item, this, static_cast<int>(q), /*kind=*/2);
        lv_group_add_obj(group_, item);
        focusables_.push_back(item);
        ++added;
    }
    if (added == 0) {
        lv_obj_t* end = lv_label_create(card);
        lv_label_set_text(end, "End of queue");
        lv_obj_set_style_text_color(end, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(end, &lv_font_montserrat_12, LV_PART_MAIN);
    }
}


}  // namespace player::presentation
