#include "workbench/WorkbenchSlotPickerOverlay.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <string>

#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchSlotPickerHelpers.hpp"

namespace player::presentation {

struct WorkbenchSlotPickerOverlay::ImageHolder : WorkbenchImageBuffer {};
using namespace slot_picker_helpers;

namespace {

uint16_t Read565(const uint8_t* px, std::size_t idx) {
    return static_cast<uint16_t>(px[idx * 2U]) |
           static_cast<uint16_t>(static_cast<uint16_t>(px[idx * 2U + 1U]) << 8U);
}

void Write565(uint8_t* px, std::size_t idx, uint32_t r, uint32_t g, uint32_t b) {
    const uint16_t p =
        static_cast<uint16_t>(((r & 0xF8U) << 8U) | ((g & 0xFCU) << 3U) | (b >> 3U));
    px[idx * 2U] = static_cast<uint8_t>(p & 0xFFU);
    px[idx * 2U + 1U] = static_cast<uint8_t>((p >> 8U) & 0xFFU);
}

// Area box-average downscale keeping even width (4-byte row align for future ESP32-S3 DMA/PPA).
void DownscaleRgb565(const uint8_t* src, uint16_t sw, uint16_t sh, uint16_t dw, uint16_t dh,
                     std::vector<uint8_t>& out) {
    out.assign(static_cast<std::size_t>(dw) * static_cast<std::size_t>(dh) * 2U, 0U);
    for (uint16_t dy = 0; dy < dh; ++dy) {
        const uint32_t sy0 = (static_cast<uint32_t>(dy) * sh) / dh;
        const uint32_t sy1 =
            std::max<uint32_t>(sy0 + 1U, ((static_cast<uint32_t>(dy) + 1U) * sh) / dh);
        for (uint16_t dx = 0; dx < dw; ++dx) {
            const uint32_t sx0 = (static_cast<uint32_t>(dx) * sw) / dw;
            const uint32_t sx1 =
                std::max<uint32_t>(sx0 + 1U, ((static_cast<uint32_t>(dx) + 1U) * sw) / dw);
            uint32_t r = 0U, g = 0U, b = 0U, n = 0U;
            for (uint32_t y = sy0; y < sy1 && y < sh; ++y) {
                for (uint32_t x = sx0; x < sx1 && x < sw; ++x) {
                    const uint16_t p = Read565(src, static_cast<std::size_t>(y) * sw + x);
                    r += ((p >> 11U) & 0x1FU) * 255U / 31U;
                    g += ((p >> 5U) & 0x3FU) * 255U / 63U;
                    b += (p & 0x1FU) * 255U / 31U;
                    ++n;
                }
            }
            if (n > 0U) {
                Write565(out.data(), static_cast<std::size_t>(dy) * dw + dx, r / n, g / n, b / n);
            }
        }
    }
}

}  // namespace

WorkbenchSlotPickerOverlay::WorkbenchSlotPickerOverlay(lv_obj_t* root, lv_group_t* group,
                                                       WorkbenchTheme& theme,
                                                       const AppRegistry& registry,
                                                       const core::DisplayProfile& profile,
                                                       SlotPickerOptions opts)
    : root_(root),
      group_(group),
      theme_(theme),
      profile_(profile),
      opts_(std::move(opts)),
      telemetry_(opts_.telemetry != nullptr ? *opts_.telemetry : HomeTelemetrySnapshot{}),
      p1Mode_(profile.layoutClass == core::LayoutClass::Qvga ||
              profile.layoutClass == core::LayoutClass::Compact) {
    opts_.telemetry = nullptr;
    candidates_.push_back(Candidate{core::UserSettings::kEmptyHomeSlotId, "None", "Hidden slot",
                                    0x64748BU, false, false, SlotWireframeKind::Empty, nullptr});
    for (IHomeSlotProvider* p : registry.ListProvidersForSize(opts_.slotSize)) {
        const HomeSlotDescriptor& d = p->Describe();
        candidates_.push_back(Candidate{d.id, d.title, d.ownerName, d.ownerColorHex,
                                        d.isInteractive, d.requiresRemovableStorage, d.wireframe,
                                        p});
    }
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (candidates_[i].id == opts_.currentProviderId) {
            selectedIndex_ = i;
            break;
        }
    }

    if (root_ == nullptr) {
        return;
    }
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool floatBar = (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
                           theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass);
    const uint16_t barH = isQvga ? 20U : 26U;
    const uint16_t ovH =
        floatBar ? profile_.height
                 : ((profile_.height > barH) ? (profile_.height - barH) : profile_.height);

    overlay_ = lv_obj_create(root_);
    lv_obj_set_ignore_layout(overlay_, true);
    lv_obj_set_pos(overlay_, -opts_.rootPadLeft, -opts_.rootPadTop);
    lv_obj_set_size(overlay_, profile_.width, ovH);
    lv_obj_set_style_radius(overlay_, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(overlay_, 0, LV_PART_MAIN);
    const int32_t ovPad = isQvga ? 6 : (p1Mode_ ? 12 : 16);
    lv_obj_set_style_pad_all(overlay_, ovPad, LV_PART_MAIN);
    if (floatBar) {
        lv_obj_set_style_pad_top(overlay_, ovPad + static_cast<int32_t>(barH), LV_PART_MAIN);
    }
    lv_obj_set_style_pad_row(overlay_, isQvga ? 4 : (p1Mode_ ? 8 : 10), LV_PART_MAIN);
    lv_obj_set_flex_flow(overlay_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(overlay_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(overlay_, false);
    lv_obj_set_style_bg_color(
        overlay_, lv_color_hex(theme_.IsLightMode() ? 0xEEF2F9U : 0x0B1020U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(overlay_, theme_.IsLightMode() ? 242U : 228U, LV_PART_MAIN);
    lv_obj_move_foreground(overlay_);

    BuildBackdrop();
    BuildHeader(overlay_, isQvga);

    if (group_ != nullptr) {
        lv_group_remove_all_objs(group_);
    }
    if (p1Mode_) {
        BuildP1Layout(isQvga);
    } else {
        BuildP3Layout();
    }
    ring_.FocusRow(selectedIndex_);
    motion::SlideInY(overlay_, static_cast<int32_t>(ovH), motion::kSheetInMs);
}

WorkbenchSlotPickerOverlay::~WorkbenchSlotPickerOverlay() {
    CancelDebounceTimer();
    CancelP1SwapTimer();
    CancelP3Transition();
    ring_.Detach(/*deleteWidgets=*/false);
    preview_.reset();
    p1Pool_.clear();
    if (overlay_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(overlay_);
        overlay_ = nullptr;
    }
    backdrop_.reset();
}

void WorkbenchSlotPickerOverlay::CancelP1SwapTimer() {
    if (p1SwapTimer_ != nullptr) {
        if (lv_is_initialized()) {
            lv_timer_delete(p1SwapTimer_);
        }
        p1SwapTimer_ = nullptr;
    }
    p1SwapDir_ = 0;
    if (previewHost_ != nullptr && lv_is_initialized()) {
        motion::CancelTranslate(previewHost_);
    }
}

void WorkbenchSlotPickerOverlay::P1SwapTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchSlotPickerOverlay*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        return;
    }
    self->p1SwapTimer_ = nullptr;
    const int dir = self->p1SwapDir_;
    self->p1SwapDir_ = 0;
    if (self->previewHost_ == nullptr) {
        return;
    }
    self->RebuildP1Preview(self->selectedIndex_);
    if (dir != 0) {
        motion::SlideInX(self->previewHost_, dir * 18, 165U);
    } else {
        motion::CancelTranslate(self->previewHost_);
    }
}

void WorkbenchSlotPickerOverlay::CancelDebounceTimer() {
    if (debounceTimer_ != nullptr) {
        if (lv_is_initialized()) {
            lv_timer_delete(debounceTimer_);
        }
        debounceTimer_ = nullptr;
    }
}

void WorkbenchSlotPickerOverlay::DebounceTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchSlotPickerOverlay*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        return;
    }
    // First line: LVGL auto-deletes repeat-count=1 timers immediately after this callback.
    self->debounceTimer_ = nullptr;
    if (self->preview_ != nullptr) {
        self->preview_->LoadDeferredArtwork();
    }
}

void WorkbenchSlotPickerOverlay::BuildBackdrop() {
    if (opts_.wallpaperPixels == nullptr || opts_.wallpaperW < 4U || opts_.wallpaperH < 4U) {
        return;
    }
    const double scale =
        std::min({1.0, 240.0 / opts_.wallpaperW, 160.0 / opts_.wallpaperH});
    const uint16_t dw =
        static_cast<uint16_t>(std::max<int>(2, static_cast<int>(opts_.wallpaperW * scale) & ~1));
    const uint16_t dh =
        static_cast<uint16_t>(std::max<int>(2, static_cast<int>(opts_.wallpaperH * scale)));

    std::vector<uint8_t> small;
    DownscaleRgb565(opts_.wallpaperPixels, opts_.wallpaperW, opts_.wallpaperH, dw, dh, small);

    const uint32_t tintHex = theme_.IsLightMode() ? 0xF1F5F9U : 0x0A0F1CU;
    const uint8_t tintOpa = theme_.IsLightMode() ? 212U : 138U;
    DecodedCover patch;
    if (!BlurRgb565RegionGaussian(small.data(), dw, dh, 0, 0, dw, dh, /*radius=*/10, tintHex,
                                  tintOpa, patch)) {
        return;
    }
    backdrop_ = std::make_unique<ImageHolder>();
    backdrop_->Assign(std::move(patch));
    hasBlur_ = true;

    // Solid scrim behind stretched image hides any 1px integer truncation seam on Wide.
    lv_obj_set_style_bg_opa(overlay_, LV_OPA_COVER, LV_PART_MAIN);
    const int32_t ovW = lv_obj_get_style_width(overlay_, LV_PART_MAIN);
    const int32_t ovH = lv_obj_get_style_height(overlay_, LV_PART_MAIN);
    lv_obj_t* bgImg = lv_image_create(overlay_);
    lv_obj_set_ignore_layout(bgImg, true);
    lv_obj_set_pos(bgImg, -lv_obj_get_style_pad_left(overlay_, LV_PART_MAIN),
                   -lv_obj_get_style_pad_top(overlay_, LV_PART_MAIN));
    lv_obj_set_size(bgImg, ovW, ovH);
    lv_image_set_inner_align(bgImg, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_clickable(bgImg, false);
    lv_image_set_src(bgImg, &backdrop_->dsc);
    lv_obj_move_background(bgImg);
}

void WorkbenchSlotPickerOverlay::BuildHeader(lv_obj_t* parent, bool isQvga) {
    lv_obj_t* hdr = lv_obj_create(parent);
    lv_obj_set_size(hdr, LV_PCT(100), isQvga ? 22 : 28);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(hdr, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(hdr, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(hdr, false);

    const std::string title =
        isQvga ? (std::string("Choose ") + HomeSlotSizeLabel(opts_.slotSize))
               : (std::string("Choose ") + HomeSlotSizeLabel(opts_.slotSize) + " - " +
                  HomeSlotKeyLabel(opts_.slotKey));
    lv_obj_t* titleLbl = lv_label_create(hdr);
    lv_label_set_text(titleLbl, title.c_str());
    lv_obj_set_style_text_color(
        titleLbl, lv_color_hex(theme_.IsLightMode() ? 0x0F172AU : 0xF8FAFCU), LV_PART_MAIN);
    lv_obj_set_style_text_font(
        titleLbl, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12 : &lv_font_montserrat_16),
        LV_PART_MAIN);

    if (isQvga) {
        hdrMetaLbl_ = lv_label_create(hdr);
        lv_label_set_text(hdrMetaLbl_, "");
        lv_obj_set_style_text_color(
            hdrMetaLbl_, lv_color_hex(theme_.IsLightMode() ? 0x334155U : 0xCBD5E1U), LV_PART_MAIN);
        lv_obj_set_style_text_font(hdrMetaLbl_, theme_.ScaleFont(&lv_font_montserrat_10),
                                   LV_PART_MAIN);
        lv_label_set_long_mode(hdrMetaLbl_, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(hdrMetaLbl_, 1);
        lv_obj_set_style_text_align(hdrMetaLbl_, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    }
}

void WorkbenchSlotPickerOverlay::BuildP1Layout(bool isQvga) {
    // Tight QVGA budget (320x220): outerPad 6x2 + header 22 + previewHost 56 + gaps 4x2 = 98px,
    // leaving ~122px for 3 rows (safe even with Large Text ON).
    previewHost_ = lv_obj_create(overlay_);
    lv_obj_set_size(previewHost_, LV_PCT(100), isQvga ? 56 : 108);
    lv_obj_set_style_bg_opa(previewHost_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(previewHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(previewHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(previewHost_, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(previewHost_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(previewHost_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(previewHost_, false);
    lv_obj_set_clickable(previewHost_, false);

    if (!isQvga) {
        previewMetaLbl_ = lv_label_create(overlay_);
        lv_label_set_text(previewMetaLbl_, "");
        lv_obj_set_style_text_color(
            previewMetaLbl_, lv_color_hex(theme_.IsLightMode() ? 0x334155U : 0xCBD5E1U),
            LV_PART_MAIN);
        SetOneLine(previewMetaLbl_, theme_.ScaleFont(&lv_font_montserrat_12),
                   LV_TEXT_ALIGN_CENTER);
    }

    lv_obj_t* listPanel = lv_obj_create(overlay_);
    lv_obj_set_width(listPanel, LV_PCT(100));
    lv_obj_set_flex_grow(listPanel, 1);
    lv_obj_set_height(listPanel, 0);
    lv_obj_set_style_radius(listPanel, 14, LV_PART_MAIN);
    lv_obj_set_style_bg_color(listPanel, lv_color_hex(theme_.IsLightMode() ? 0xF8FAFCU : 0x111827U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(listPanel, theme_.IsLightMode() ? 205U : 195U, LV_PART_MAIN);
    lv_obj_set_style_border_width(listPanel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(listPanel, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(listPanel, 48U, LV_PART_MAIN);
    lv_obj_set_style_pad_all(listPanel, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_right(listPanel, 13, LV_PART_MAIN);
    lv_obj_set_style_pad_row(listPanel, isQvga ? 3 : 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(listPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(listPanel, LV_DIR_NONE);

    SentinelRing::Callbacks cbs;
    cbs.itemCount = [this]() { return candidates_.size(); };
    cbs.onSelect = [this](std::size_t idx) { SelectIndex(idx); };
    cbs.onActivate = [this](std::size_t) { ConfirmSelected(); };
    ring_.Attach(listPanel, group_, SentinelBoundaryMode::Clamp, std::move(cbs));

    const std::size_t maxRows = isQvga ? 3U : 6U;
    const std::size_t poolCount = std::min(candidates_.size(), maxRows);
    const int32_t rowH = isQvga ? 30 : 36;
    p1Pool_.reserve(poolCount);
    for (std::size_t s = 0; s < poolCount; ++s) {
        P1Row r{};
        r.btn = lv_button_create(listPanel);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_style_radius(r.btn, 9, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(r.btn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, 7, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(r.btn, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.btn, 1, LV_PART_MAIN);
        theme_.ApplyZeroTransition(r.btn);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.dot = lv_obj_create(r.btn);
        lv_obj_set_size(r.dot, 8, 8);
        lv_obj_set_style_radius(r.dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_width(r.dot, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.dot, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_scrollable(r.dot, false);
        lv_obj_set_clickable(r.dot, false);

        const lv_font_t* rowTitleFont = theme_.ScaleFont(&lv_font_montserrat_12);
        r.titleLbl = lv_label_create(r.btn);
        lv_label_set_long_mode(r.titleLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.titleLbl, 1);
        lv_obj_set_height(r.titleLbl, lv_font_get_line_height(rowTitleFont) + 2);
        lv_obj_set_style_text_font(r.titleLbl, rowTitleFont, LV_PART_MAIN);

        r.tagLbl = lv_label_create(r.btn);
        lv_obj_set_style_text_font(r.tagLbl, theme_.ScaleFont(&lv_font_montserrat_10),
                                   LV_PART_MAIN);

        const std::size_t slot = s;
        WireClick(r.btn, [this, slot]() {
            const std::size_t idx =
                static_cast<std::size_t>(std::max<int32_t>(0, p1TopRow_)) + slot;
            if (idx < candidates_.size()) {
                selectedIndex_ = idx;
                ConfirmSelected();
            }
        });
        p1Pool_.push_back(r);
    }

    lv_obj_update_layout(overlay_);
    const int32_t trackH = std::max<int32_t>(24, lv_obj_get_content_height(listPanel) - 4);
    scrollTrack_ = lv_obj_create(listPanel);
    lv_obj_set_ignore_layout(scrollTrack_, true);
    lv_obj_set_size(scrollTrack_, 4, trackH);
    lv_obj_align(scrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 2);
    lv_obj_set_style_bg_color(scrollTrack_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollTrack_, 28U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollTrack_, false);
    lv_obj_set_clickable(scrollTrack_, false);

    scrollThumb_ = lv_obj_create(scrollTrack_);
    lv_obj_set_size(scrollThumb_, 4, 20);
    lv_obj_set_style_bg_color(scrollThumb_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrollThumb_, 190U, LV_PART_MAIN);
    lv_obj_set_style_radius(scrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(scrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(scrollThumb_, false);
    lv_obj_set_clickable(scrollThumb_, false);
}

void WorkbenchSlotPickerOverlay::BindP1List() {
    SentinelRing::UpdateScrollbarThumb(scrollTrack_, scrollThumb_,
                                       static_cast<uint32_t>(candidates_.size()),
                                       static_cast<uint32_t>(p1Pool_.size()),
                                       static_cast<uint32_t>(std::max<int32_t>(0, p1TopRow_)));
    const uint32_t fgHex = theme_.IsLightMode() ? 0x0F172AU : 0xF8FAFCU;
    const uint32_t mutedHex = theme_.MutedHex();

    for (std::size_t s = 0; s < p1Pool_.size(); ++s) {
        P1Row& r = p1Pool_[s];
        const std::size_t idx = static_cast<std::size_t>(std::max<int32_t>(0, p1TopRow_)) + s;
        if (idx >= candidates_.size()) {
            lv_obj_set_hidden(r.btn, true);
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        const Candidate& c = candidates_[idx];
        const bool focused = (idx == selectedIndex_);
        lv_obj_set_style_bg_color(
            r.btn, lv_color_hex(focused ? theme_.AccentSoftHex()
                                        : (theme_.IsLightMode() ? 0xFFFFFFU : 0x1E293BU)),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.btn, focused ? 230U : (theme_.IsLightMode() ? 215U : 120U),
                                LV_PART_MAIN);
        const uint32_t focusRingHex = theme_.IsLightMode() ? theme_.AccentTextHex()
                                                           : theme_.AccentHex();
        lv_obj_set_style_border_color(
            r.btn, lv_color_hex(focused ? focusRingHex : theme_.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(r.btn, focused ? LV_OPA_COVER : 44U, LV_PART_MAIN);
        lv_obj_set_style_outline_width(r.btn, focused ? 2 : 0, LV_PART_MAIN);
        lv_obj_set_style_outline_pad(r.btn, -2, LV_PART_MAIN);
        lv_obj_set_style_outline_color(r.btn, lv_color_hex(focusRingHex), LV_PART_MAIN);
        lv_obj_set_style_outline_opa(
            r.btn, static_cast<lv_opa_t>(focused ? LV_OPA_COVER : LV_OPA_TRANSP), LV_PART_MAIN);
        lv_obj_set_style_bg_color(r.dot, lv_color_hex(c.ownerColorHex), LV_PART_MAIN);
        lv_label_set_text(r.titleLbl, c.title.c_str());
        lv_obj_set_style_text_color(r.titleLbl, lv_color_hex(fgHex), LV_PART_MAIN);
        const char* tag =
            (c.provider == nullptr) ? "Empty" : (c.isInteractive ? "Interactive" : "Info");
        lv_label_set_text(r.tagLbl, tag);
        lv_obj_set_style_text_color(
            r.tagLbl, lv_color_hex(focused ? theme_.AccentTextHex() : mutedHex), LV_PART_MAIN);
    }
}

void WorkbenchSlotPickerOverlay::RebuildP1Preview(std::size_t index) {
    CancelDebounceTimer();
    preview_.reset();
    if (previewHost_ == nullptr || index >= candidates_.size()) {
        return;
    }
    lv_obj_clean(previewHost_);
    const Candidate& c = candidates_[index];
    const std::string meta =
        (c.provider == nullptr)
            ? "Empty slot"
            : (c.ownerName + " \xE2\x80\xA2 " + (c.isInteractive ? "Interactive" : "Info"));
    if (hdrMetaLbl_ != nullptr) {
        lv_label_set_text(hdrMetaLbl_, meta.c_str());
    }
    if (previewMetaLbl_ != nullptr) {
        lv_label_set_text(previewMetaLbl_, (meta + "  \xE2\x80\xA2  Enter to select").c_str());
    }

    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    int32_t pillH = isQvga ? 48 : 56;
    if (opts_.slotSize == HomeSlotSize::PillSmall) {
        pillH = 44;
    } else if (opts_.slotSize == HomeSlotSize::WidgetMedium ||
               opts_.slotSize == HomeSlotSize::WidgetLarge) {
        pillH = 92;
    }
    lv_obj_t* card = lv_obj_create(previewHost_);
    lv_obj_set_size(card, LV_PCT(100), pillH);
    lv_obj_set_style_radius(card, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(card, lv_color_hex(theme_.IsLightMode() ? 0xFFFFFFU : 0x1E293BU),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, (c.provider == nullptr) ? 90U : 195U, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(card, (c.provider == nullptr) ? 68U : 52U, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 6, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(card, true, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_clickable(card, false);

    if (c.provider == nullptr) {
        lv_obj_t* lbl = lv_label_create(card);
        lv_label_set_text(lbl, "Empty - Hide slot");
        lv_obj_set_style_text_color(lbl, lv_color_hex(theme_.MutedHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_center(lbl);
        return;
    }
    if (c.requiresSd && !opts_.sdAvailable) {
        lv_obj_t* lbl = lv_label_create(card);
        lv_label_set_text(lbl, "microSD Removed");
        lv_obj_set_style_text_color(lbl, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
        lv_obj_center(lbl);
        return;
    }

    HomeSlotRenderContext pCtx{};
    pCtx.profile = profile_;
    pCtx.sdAvailable = opts_.sdAvailable;
    pCtx.previewMode = true;
    pCtx.deferArtwork = true;
    pCtx.telemetry = &telemetry_;
    pCtx.gaussianTargets = nullptr;
    preview_ = c.provider->Build(card, opts_.slotSize, pCtx);
    assert(preview_ == nullptr || preview_->Controls().empty());

    if (preview_ != nullptr) {
        debounceTimer_ = lv_timer_create(&WorkbenchSlotPickerOverlay::DebounceTimerCb, 100U, this);
        if (debounceTimer_ != nullptr) {
            lv_timer_set_repeat_count(debounceTimer_, 1);
        }
    }
}

std::size_t WorkbenchSlotPickerOverlay::VisibleWireframeCardCount() const {
    if (p1Mode_) {
        return 0U;
    }
    std::size_t count = 0U;
    for (int i = 0; i < 4; ++i) {
        if (p3Cards_[i].card != nullptr && !lv_obj_is_hidden(p3Cards_[i].card)) {
            ++count;
        }
    }
    return count;
}

void WorkbenchSlotPickerOverlay::SelectIndex(std::size_t index) {
    if (candidates_.empty()) {
        return;
    }
    const std::size_t prevIdx = selectedIndex_;
    const std::size_t nextIdx = std::min(index, candidates_.size() - 1U);
    int dir = 0;
    if (nextIdx != prevIdx) {
        const bool wrapFwd = (prevIdx + 1U == candidates_.size() && nextIdx == 0U);
        const bool wrapBack = (prevIdx == 0U && nextIdx + 1U == candidates_.size());
        dir = (wrapFwd || (!wrapBack && nextIdx > prevIdx)) ? 1 : -1;
    }
    selectedIndex_ = nextIdx;
    if (p1Mode_) {
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, p1Pool_.size()));
        const int32_t maxTop =
            std::max<int32_t>(0, static_cast<int32_t>(candidates_.size()) - poolSz);
        if (static_cast<int32_t>(selectedIndex_) < p1TopRow_) {
            p1TopRow_ = static_cast<int32_t>(selectedIndex_);
        } else if (static_cast<int32_t>(selectedIndex_) >= p1TopRow_ + poolSz) {
            p1TopRow_ = static_cast<int32_t>(selectedIndex_) - poolSz + 1;
        }
        p1TopRow_ = std::clamp<int32_t>(p1TopRow_, 0, maxTop);
        BindP1List();
        if (dir == 0 || !motion::IsEnabled() || previewHost_ == nullptr) {
            CancelP1SwapTimer();
            RebuildP1Preview(selectedIndex_);
            return;
        }
        if (p1SwapTimer_ != nullptr) {
            // Rapid scroll mid-exit: skip straight to latest preview with zero stale card.
            CancelP1SwapTimer();
            RebuildP1Preview(selectedIndex_);
            return;
        }
        p1SwapDir_ = dir;
        motion::SlideOutX(previewHost_, -dir * 18, 75U);
        p1SwapTimer_ = lv_timer_create(&P1SwapTimerCb, 75U, this);
        if (p1SwapTimer_ != nullptr) {
            lv_timer_set_repeat_count(p1SwapTimer_, 1);
        }
        return;
    }
    if (dir != 0 && motion::IsEnabled() && candidates_.size() >= 3U) {
        StartP3Transition(prevIdx, nextIdx, dir);
    } else {
        CancelP3Transition();
        BindP3Carousel();
    }
}

void WorkbenchSlotPickerOverlay::ConfirmSelected() {
    if (selectedIndex_ >= candidates_.size()) {
        return;
    }
    if (opts_.onConfirm) {
        opts_.onConfirm(opts_.slotKey, candidates_[selectedIndex_].id);
    }
}

void WorkbenchSlotPickerOverlay::Sync(const HomeTelemetrySnapshot* telemetry) {
    if (telemetry != nullptr) {
        telemetry_ = *telemetry;
    }
    if (preview_ != nullptr) {
        preview_->Sync(&telemetry_);
    }
}

}  // namespace player::presentation
