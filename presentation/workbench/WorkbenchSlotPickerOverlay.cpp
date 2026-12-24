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

namespace player::presentation {

struct WorkbenchSlotPickerOverlay::ImageHolder : WorkbenchImageBuffer {};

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

void SetOneLine(lv_obj_t* lbl, const lv_font_t* font, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

lv_obj_t* MakeSkeletonBar(lv_obj_t* parent, int32_t wPctOrPx, bool isPct, int32_t h,
                          uint32_t colorHex, uint8_t opa) {
    lv_obj_t* b = lv_obj_create(parent);
    lv_obj_set_size(b, isPct ? LV_PCT(wPctOrPx) : wPctOrPx, h);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, opa, LV_PART_MAIN);
    lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(b, false);
    lv_obj_set_clickable(b, false);
    return b;
}

struct ClickFnBinding {
    std::function<void()> fn;
};

void ClickFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn) {
        b->fn();
    }
}

void DeleteFnCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ClickFnBinding*>(lv_event_get_user_data(e));
}

void WireClick(lv_obj_t* obj, std::function<void()> fn) {
    auto* b = new ClickFnBinding{std::move(fn)};
    lv_obj_add_event_cb(obj, &ClickFnCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &DeleteFnCb, LV_EVENT_DELETE, b);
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

void WorkbenchSlotPickerOverlay::BuildP3Layout() {
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
    lv_obj_t* row = lv_obj_create(overlay_);
    p3Row_ = row;
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_grow(row, 1);
    lv_obj_set_height(row, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(row, true, LV_PART_MAIN);
    lv_obj_set_scrollable(row, false);

    SentinelRing::Callbacks cbs;
    cbs.itemCount = [this]() { return candidates_.size(); };
    cbs.onSelect = [this](std::size_t idx) { SelectIndex(idx); };
    cbs.onActivate = [this](std::size_t) { ConfirmSelected(); };
    ring_.Attach(row, group_, SentinelBoundaryMode::Wrap, std::move(cbs));

    for (int i = 0; i < 4; ++i) {
        p3AnimOrder_[i] = i;
        P3Card& pc = p3Cards_[i];
        pc.role = i;
        pc.card = lv_button_create(row);
        lv_obj_set_ignore_layout(pc.card, true);
        lv_obj_set_style_radius(pc.card, 16, LV_PART_MAIN);
        lv_obj_set_style_pad_all(pc.card, isWide ? 14 : 9, LV_PART_MAIN);
        lv_obj_set_style_pad_row(pc.card, isWide ? 8 : 5, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(pc.card, 0, LV_PART_MAIN);
        theme_.ApplyZeroTransition(pc.card);
        lv_obj_set_flex_flow(pc.card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(pc.card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_scrollable(pc.card, false);

        pc.wireBox = lv_obj_create(pc.card);
        lv_obj_set_size(pc.wireBox, LV_PCT(100), isWide ? 132 : 76);
        lv_obj_set_style_radius(pc.wireBox, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_all(pc.wireBox, isWide ? 12 : 8, LV_PART_MAIN);
        lv_obj_set_style_border_width(pc.wireBox, 1, LV_PART_MAIN);
        lv_obj_set_scrollable(pc.wireBox, false);
        lv_obj_set_clickable(pc.wireBox, false);

        lv_obj_t* meta = lv_obj_create(pc.card);
        lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(meta, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(meta, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(meta, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(meta, 3, LV_PART_MAIN);
        lv_obj_set_flex_flow(meta, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(meta, false);
        lv_obj_set_clickable(meta, false);

        pc.titleLbl = lv_label_create(meta);
        SetOneLine(pc.titleLbl,
                   theme_.ScaleFont(isWide ? &lv_font_montserrat_16 : &lv_font_montserrat_12));

        lv_obj_t* ownerRow = lv_obj_create(meta);
        lv_obj_set_size(ownerRow, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(ownerRow, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(ownerRow, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(ownerRow, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(ownerRow, 5, LV_PART_MAIN);
        lv_obj_set_flex_flow(ownerRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(ownerRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(ownerRow, false);
        lv_obj_set_clickable(ownerRow, false);

        pc.ownerDot = lv_obj_create(ownerRow);
        lv_obj_set_size(pc.ownerDot, 7, 7);
        lv_obj_set_style_radius(pc.ownerDot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_width(pc.ownerDot, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(pc.ownerDot, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_scrollable(pc.ownerDot, false);
        lv_obj_set_clickable(pc.ownerDot, false);

        const lv_font_t* metaFont = theme_.ScaleFont(&lv_font_montserrat_10);
        pc.ownerLbl = lv_label_create(ownerRow);
        lv_label_set_long_mode(pc.ownerLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(pc.ownerLbl, 1);
        lv_obj_set_height(pc.ownerLbl, lv_font_get_line_height(metaFont) + 2);
        lv_obj_set_style_text_font(pc.ownerLbl, metaFont, LV_PART_MAIN);

        pc.tagLbl = lv_label_create(meta);
        SetOneLine(pc.tagLbl, metaFont);

        lv_obj_set_hidden(pc.card, true);
        WireClick(pc.card, [this, i]() {
            const int role = p3Cards_[i].role;
            if (role == 1) {
                ConfirmSelected();
            } else if ((role == 0 || role == 2) && !candidates_.empty()) {
                const int delta = (role == 0) ? -1 : +1;
                const std::size_t n = candidates_.size();
                ring_.FocusRow((selectedIndex_ + n + static_cast<std::size_t>(delta)) % n);
            }
        });
    }

    lv_obj_t* footer = lv_obj_create(overlay_);
    lv_obj_set_size(footer, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(footer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(footer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(footer, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(footer, false);

    dotsRow_ = lv_obj_create(footer);
    lv_obj_set_size(dotsRow_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(dotsRow_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(dotsRow_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(dotsRow_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(dotsRow_, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(dotsRow_, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(dotsRow_, false);

    pageCountLbl_ = lv_label_create(footer);
    lv_obj_set_style_text_color(
        pageCountLbl_, lv_color_hex(theme_.IsLightMode() ? 0x334155U : 0xCBD5E1U), LV_PART_MAIN);
    lv_obj_set_style_text_font(pageCountLbl_, theme_.ScaleFont(&lv_font_montserrat_10),
                               LV_PART_MAIN);
    lv_obj_set_hidden(pageCountLbl_, true);

    lv_obj_t* hint = lv_label_create(footer);
    lv_label_set_text(hint, "Rotate to browse  \xE2\x80\xA2  Enter to choose  \xE2\x80\xA2  Esc to cancel");
    lv_obj_set_style_text_color(
        hint, lv_color_hex(theme_.IsLightMode() ? 0x475569U : 0x94A3B8U), LV_PART_MAIN);
    lv_obj_set_style_text_font(hint, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
}

void WorkbenchSlotPickerOverlay::BuildWireframe(lv_obj_t* box, SlotWireframeKind kind,
                                                uint32_t colorHex, bool focused) {
    lv_obj_clean(box);
    const uint8_t skelOpa = focused ? 185U : 95U;
    const uint32_t skelHex = theme_.IsLightMode() ? 0x64748BU : 0xCBD5E1U;
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(box, 6, LV_PART_MAIN);

    if (kind == SlotWireframeKind::Empty) {
        // LVGL v9.6.1 has no native rounded dashed borders: render faint solid outline frame.
        lv_obj_t* frame = lv_obj_create(box);
        lv_obj_set_size(frame, LV_PCT(82), LV_PCT(58));
        lv_obj_set_style_radius(frame, 8, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(frame, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(frame, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(frame, lv_color_hex(skelHex), LV_PART_MAIN);
        lv_obj_set_style_border_opa(frame, focused ? 120U : 68U, LV_PART_MAIN);
        lv_obj_set_scrollable(frame, false);
        lv_obj_set_clickable(frame, false);
        return;
    }

    if (kind == SlotWireframeKind::MediaControls) {
        lv_obj_t* r = lv_obj_create(box);
        lv_obj_set_size(r, LV_PCT(96), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(r, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(r, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(r, false);
        lv_obj_set_clickable(r, false);
        CreateMediaIcon(r, MediaIcon::MusicNote, colorHex, 18);
        lv_obj_t* lines = lv_obj_create(r);
        lv_obj_set_height(lines, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(lines, 1);
        lv_obj_set_style_bg_opa(lines, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(lines, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(lines, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(lines, 4, LV_PART_MAIN);
        lv_obj_set_flex_flow(lines, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(lines, false);
        lv_obj_set_clickable(lines, false);
        MakeSkeletonBar(lines, 90, true, 5, skelHex, skelOpa);
        MakeSkeletonBar(lines, 60, true, 4, skelHex, static_cast<uint8_t>(skelOpa / 2U));

        lv_obj_t* dots = lv_obj_create(box);
        lv_obj_set_size(dots, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(dots, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(dots, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(dots, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(dots, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(dots, false);
        lv_obj_set_clickable(dots, false);
        MakeSkeletonBar(dots, 9, false, 9, skelHex, skelOpa);
        MakeSkeletonBar(dots, 12, false, 12, colorHex, focused ? LV_OPA_COVER : 140U);
        MakeSkeletonBar(dots, 9, false, 9, skelHex, skelOpa);
        return;
    }

    if (kind == SlotWireframeKind::ClockReadout) {
        MakeSkeletonBar(box, 64, true, 12, skelHex, skelOpa);
        MakeSkeletonBar(box, 40, true, 5, colorHex, focused ? 180U : 100U);
        return;
    }

    const MediaIcon mi = (kind == SlotWireframeKind::PulseSummary)
                             ? MediaIcon::Heartbeat
                             : (kind == SlotWireframeKind::ActionPill ? MediaIcon::Shuffle
                                                                      : MediaIcon::InfoCircle);
    CreateMediaIcon(box, mi, colorHex, 20);
    MakeSkeletonBar(box, 80, true, 5, skelHex, skelOpa);
    if (kind == SlotWireframeKind::MetricBar) {
        MakeSkeletonBar(box, 72, true, 6, colorHex, focused ? 200U : 105U);
    } else {
        MakeSkeletonBar(box, 58, true, 4, skelHex, static_cast<uint8_t>(skelOpa / 2U));
    }
}

void WorkbenchSlotPickerOverlay::GetP3SlotRect(int pos, int32_t& outX, int32_t& outY,
                                                 int32_t& outW, int32_t& outH,
                                                 int32_t& outWireH) const {
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
    const int32_t heroW = isWide ? 248 : 148;
    const int32_t sideW = isWide ? 210 : 132;
    const int32_t heroH = isWide ? 300 : 190;
    const int32_t sideH = isWide ? 262 : 168;
    const int32_t heroWireH = isWide ? 156 : 92;
    const int32_t sideWireH = isWide ? 132 : 76;
    const int32_t gap = isWide ? 18 : 10;

    int32_t rowW = (p3Row_ != nullptr) ? lv_obj_get_content_width(p3Row_) : 0;
    int32_t rowH = (p3Row_ != nullptr) ? lv_obj_get_content_height(p3Row_) : 0;
    if (rowW <= 0) {
        rowW = static_cast<int32_t>(profile_.width) - (isWide ? 48 : 28);
    }
    if (rowH <= 0) {
        rowH = isWide ? 330 : 206;
    }

    const int32_t centerX = (rowW - heroW) / 2;
    const int32_t centerY = (rowH - heroH) / 2;
    const int32_t sideY = (rowH - sideH) / 2;

    if (pos == 0) {
        outX = centerX;
        outY = centerY;
        outW = heroW;
        outH = heroH;
        outWireH = heroWireH;
    } else if (pos == -1) {
        outX = centerX - gap - sideW;
        outY = sideY;
        outW = sideW;
        outH = sideH;
        outWireH = sideWireH;
    } else if (pos == 1) {
        outX = centerX + heroW + gap;
        outY = sideY;
        outW = sideW;
        outH = sideH;
        outWireH = sideWireH;
    } else if (pos <= -2) {
        outX = centerX - gap - sideW - gap - sideW;
        outY = sideY;
        outW = sideW;
        outH = sideH;
        outWireH = sideWireH;
    } else {
        outX = centerX + heroW + gap + sideW + gap;
        outY = sideY;
        outW = sideW;
        outH = sideH;
        outWireH = sideWireH;
    }
}

void WorkbenchSlotPickerOverlay::PlaceP3CardAtRect(P3Card& pc, int32_t x, int32_t y, int32_t w,
                                                   int32_t h, int32_t wireH) {
    lv_obj_set_pos(pc.card, x, y);
    lv_obj_set_size(pc.card, w, h);
    if (pc.wireBox != nullptr) {
        lv_obj_set_height(pc.wireBox, wireH);
    }
}

void WorkbenchSlotPickerOverlay::BindP3CardContent(P3Card& pc, std::size_t idx, bool focused) {
    if (candidates_.empty()) {
        return;
    }
    const uint32_t fgFocus = theme_.IsLightMode() ? 0x0F172AU : 0xF8FAFCU;
    const uint32_t fgDim = theme_.MutedHex();
    const Candidate& c = candidates_[idx % candidates_.size()];
    const uint32_t focusHex = theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex();

    lv_obj_set_style_bg_color(
        pc.card, lv_color_hex(theme_.IsLightMode() ? 0xFFFFFFU : 0x111827U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pc.card, focused ? 240U : (theme_.IsLightMode() ? 205U : 150U),
                            LV_PART_MAIN);
    lv_obj_set_style_border_width(pc.card, focused ? 2 : 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(pc.card, lv_color_hex(focused ? focusHex : theme_.BorderHex()),
                                  LV_PART_MAIN);
    lv_obj_set_style_border_opa(pc.card, focused ? LV_OPA_COVER : 44U, LV_PART_MAIN);

    lv_obj_set_style_bg_color(
        pc.wireBox, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : 0x0B1220U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pc.wireBox, focused ? 200U : 120U, LV_PART_MAIN);
    lv_obj_set_style_border_color(pc.wireBox, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pc.wireBox, focused ? 44U : 24U, LV_PART_MAIN);
    BuildWireframe(pc.wireBox, c.wireframe, c.ownerColorHex, focused);

    lv_label_set_text(pc.titleLbl, c.title.c_str());
    lv_obj_set_style_text_color(pc.titleLbl, lv_color_hex(focused ? fgFocus : fgDim), LV_PART_MAIN);
    lv_obj_set_style_bg_color(pc.ownerDot, lv_color_hex(c.ownerColorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pc.ownerDot, focused ? LV_OPA_COVER : 135U, LV_PART_MAIN);
    lv_label_set_text(pc.ownerLbl, c.ownerName.c_str());
    lv_obj_set_style_text_color(pc.ownerLbl, lv_color_hex(fgDim), LV_PART_MAIN);
    const char* tag =
        (c.provider == nullptr) ? "Empty" : (c.isInteractive ? "Interactive" : "Info");
    lv_label_set_text(pc.tagLbl, tag);
    lv_obj_set_style_text_color(
        pc.tagLbl, lv_color_hex(focused ? theme_.AccentTextHex() : fgDim), LV_PART_MAIN);
}

void WorkbenchSlotPickerOverlay::UpdateP3Dots() {
    const std::size_t n = candidates_.size();
    if (dotsRow_ != nullptr && pageCountLbl_ != nullptr) {
        if (n <= 9U) {
            lv_obj_set_hidden(dotsRow_, false);
            lv_obj_set_hidden(pageCountLbl_, true);
            lv_obj_clean(dotsRow_);
            for (std::size_t i = 0; i < n; ++i) {
                const bool active = (i == selectedIndex_);
                MakeSkeletonBar(dotsRow_, active ? 8 : 5, false, active ? 8 : 5,
                                active ? (theme_.IsLightMode() ? theme_.AccentTextHex()
                                                               : theme_.AccentHex())
                                       : (theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                                active ? LV_OPA_COVER : 175U);
            }
        } else {
            lv_obj_set_hidden(dotsRow_, true);
            lv_obj_set_hidden(pageCountLbl_, false);
            lv_label_set_text(
                pageCountLbl_,
                (std::to_string(selectedIndex_ + 1U) + " / " + std::to_string(n)).c_str());
        }
    }
}

void WorkbenchSlotPickerOverlay::CancelP3Transition() {
    if (lv_is_initialized() && p3Row_ != nullptr) {
        lv_anim_delete(p3Row_, &P3AnimExecCb);
    }
    if (!p3AnimActive_) {
        return;
    }
    p3AnimActive_ = false;
    const int dir = p3AnimDir_;
    p3AnimDir_ = 0;
    const int oldLeft = p3AnimOrder_[0];
    const int oldCenter = p3AnimOrder_[1];
    const int oldRight = p3AnimOrder_[2];
    const int oldSpare = p3AnimOrder_[3];
    if (dir > 0) {
        // Shifted left: center->left, right->center, spare->right, left->spare.
        p3AnimOrder_[0] = oldCenter;
        p3AnimOrder_[1] = oldRight;
        p3AnimOrder_[2] = oldSpare;
        p3AnimOrder_[3] = oldLeft;
    } else if (dir < 0) {
        // Shifted right: spare->left, left->center, center->right, right->spare.
        p3AnimOrder_[0] = oldSpare;
        p3AnimOrder_[1] = oldLeft;
        p3AnimOrder_[2] = oldCenter;
        p3AnimOrder_[3] = oldRight;
    }
    for (int role = 0; role < 4; ++role) {
        P3Card& pc = p3Cards_[p3AnimOrder_[role]];
        pc.role = role;
        if (role == 3) {
            lv_obj_set_hidden(pc.card, true);
        } else {
            int32_t x = 0, y = 0, w = 0, h = 0, wh = 0;
            GetP3SlotRect(role - 1, x, y, w, h, wh);
            PlaceP3CardAtRect(pc, x, y, w, h, wh);
        }
    }
}

void WorkbenchSlotPickerOverlay::P3AnimExecCb(void* var, int32_t p) {
    auto* self = static_cast<WorkbenchSlotPickerOverlay*>(lv_obj_get_user_data(static_cast<lv_obj_t*>(var)));
    if (self == nullptr) {
        return;
    }
    auto lerp = [p](int32_t a, int32_t b) {
        return a + static_cast<int32_t>((static_cast<int64_t>(b - a) * p) / 1024LL);
    };
    for (int role = 0; role < 4; ++role) {
        const P3Rect& f = self->p3From_[role];
        const P3Rect& t = self->p3To_[role];
        self->PlaceP3CardAtRect(self->p3Cards_[self->p3AnimOrder_[role]], lerp(f.x, t.x),
                                lerp(f.y, t.y), lerp(f.w, t.w), lerp(f.h, t.h),
                                lerp(f.wireH, t.wireH));
    }
}

void WorkbenchSlotPickerOverlay::P3AnimDoneCb(lv_anim_t* anim) {
    auto* self = static_cast<WorkbenchSlotPickerOverlay*>(lv_anim_get_user_data(anim));
    if (self != nullptr) {
        self->CancelP3Transition();
    }
}

void WorkbenchSlotPickerOverlay::BindP3Carousel() {
    if (p3Row_ != nullptr && overlay_ != nullptr) {
        lv_obj_update_layout(overlay_);
    }
    const std::size_t n = candidates_.size();
    const bool showLeft = (n >= 3U);
    const bool showRight = (n >= 2U);

    for (int role = 0; role < 4; ++role) {
        P3Card& pc = p3Cards_[p3AnimOrder_[role]];
        pc.role = role;
        const bool visible = (role == 1) || (role == 0 && showLeft) || (role == 2 && showRight);
        lv_obj_set_hidden(pc.card, !visible);
        if (!visible || n == 0U) {
            continue;
        }
        const int delta = role - 1;
        const std::size_t idx = (selectedIndex_ + n + static_cast<std::size_t>(delta)) % n;
        BindP3CardContent(pc, idx, role == 1);
        int32_t x = 0, y = 0, w = 0, h = 0, wh = 0;
        GetP3SlotRect(delta, x, y, w, h, wh);
        PlaceP3CardAtRect(pc, x, y, w, h, wh);
    }
    if (!lv_obj_is_hidden(p3Cards_[p3AnimOrder_[1]].card)) {
        lv_obj_move_foreground(p3Cards_[p3AnimOrder_[1]].card);
    }
    UpdateP3Dots();
}

void WorkbenchSlotPickerOverlay::StartP3Transition(std::size_t, std::size_t nextIdx, int dir) {
    const std::size_t n = candidates_.size();
    if (p3Row_ == nullptr || n < 3U || !motion::IsEnabled() || dir == 0) {
        CancelP3Transition();
        BindP3Carousel();
        return;
    }
    if (overlay_ != nullptr) {
        lv_obj_update_layout(overlay_);
    }
    // Snap any prior transition cleanly before queuing the next 1-card CoverFlow step.
    if (p3AnimActive_) {
        CancelP3Transition();
        // Ensure card contents match the latest pre-step selection when spinning very quickly.
        const std::size_t prevSel = (nextIdx + n - static_cast<std::size_t>((dir > 0) ? 1 : -1) + n) % n;
        for (int role = 0; role < 3; ++role) {
            const std::size_t idx = (prevSel + n + static_cast<std::size_t>(role - 1)) % n;
            BindP3CardContent(p3Cards_[p3AnimOrder_[role]], idx, role == 1);
        }
    }

    auto fillRect = [this](int pos, P3Rect& r) {
        GetP3SlotRect(pos, r.x, r.y, r.w, r.h, r.wireH);
    };

    P3Card& cLeft = p3Cards_[p3AnimOrder_[0]];
    P3Card& cCenter = p3Cards_[p3AnimOrder_[1]];
    P3Card& cRight = p3Cards_[p3AnimOrder_[2]];
    P3Card& cSpare = p3Cards_[p3AnimOrder_[3]];
    lv_obj_set_hidden(cSpare.card, false);

    if (dir > 0) {
        // Browse right: existing cards glide smoothly left; new right card glides in from +2.
        const std::size_t newRightIdx = (nextIdx + 1U) % n;
        BindP3CardContent(cSpare, newRightIdx, false);
        BindP3CardContent(cCenter, (nextIdx + n - 1U) % n, false);
        BindP3CardContent(cRight, nextIdx, true);
        fillRect(-1, p3From_[0]); fillRect(-2, p3To_[0]);
        fillRect(0,  p3From_[1]); fillRect(-1, p3To_[1]);
        fillRect(1,  p3From_[2]); fillRect(0,  p3To_[2]);
        fillRect(2,  p3From_[3]); fillRect(1,  p3To_[3]);
        lv_obj_move_foreground(cRight.card);
    } else {
        // Browse left: existing cards glide smoothly right; new left card glides in from -2.
        const std::size_t newLeftIdx = (nextIdx + n - 1U) % n;
        BindP3CardContent(cSpare, newLeftIdx, false);
        BindP3CardContent(cCenter, (nextIdx + 1U) % n, false);
        BindP3CardContent(cLeft, nextIdx, true);
        fillRect(-1, p3From_[0]); fillRect(0,  p3To_[0]);
        fillRect(0,  p3From_[1]); fillRect(1,  p3To_[1]);
        fillRect(1,  p3From_[2]); fillRect(2,  p3To_[2]);
        fillRect(-2, p3From_[3]); fillRect(-1, p3To_[3]);
        lv_obj_move_foreground(cLeft.card);
    }

    p3AnimDir_ = dir;
    p3AnimActive_ = true;
    lv_obj_set_user_data(p3Row_, this);
    P3AnimExecCb(p3Row_, 0);
    UpdateP3Dots();

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, p3Row_);
    lv_anim_set_exec_cb(&a, &P3AnimExecCb);
    lv_anim_set_values(&a, 0, 1024);
    lv_anim_set_duration(&a, 220U);
    lv_anim_set_path_cb(&a, &motion::EaseOutCubic);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_completed_cb(&a, &P3AnimDoneCb);
    lv_anim_start(&a);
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
        lv_timer_set_repeat_count(p1SwapTimer_, 1);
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
