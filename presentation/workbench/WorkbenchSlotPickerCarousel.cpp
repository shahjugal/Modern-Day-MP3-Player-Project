#include "workbench/WorkbenchSlotPickerOverlay.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cmath>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchSlotPickerHelpers.hpp"

namespace player::presentation {
using namespace slot_picker_helpers;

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
        MakeSkeletonBar(dots, 12, false, 12, colorHex,
                        focused ? static_cast<uint8_t>(LV_OPA_COVER) : static_cast<uint8_t>(140U));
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
    lv_obj_set_style_border_opa(
        pc.card, focused ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(44U),
        LV_PART_MAIN);

    lv_obj_set_style_bg_color(
        pc.wireBox, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : 0x0B1220U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pc.wireBox, focused ? 200U : 120U, LV_PART_MAIN);
    lv_obj_set_style_border_color(pc.wireBox, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pc.wireBox, focused ? 44U : 24U, LV_PART_MAIN);
    BuildWireframe(pc.wireBox, c.wireframe, c.ownerColorHex, focused);

    lv_label_set_text(pc.titleLbl, c.title.c_str());
    lv_obj_set_style_text_color(pc.titleLbl, lv_color_hex(focused ? fgFocus : fgDim), LV_PART_MAIN);
    lv_obj_set_style_bg_color(pc.ownerDot, lv_color_hex(c.ownerColorHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        pc.ownerDot, focused ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(135U),
        LV_PART_MAIN);
    lv_label_set_text(pc.ownerLbl, c.ownerName.c_str());
    lv_obj_set_style_text_color(pc.ownerLbl, lv_color_hex(fgDim), LV_PART_MAIN);
    const char* tag =
        (c.provider == nullptr) ? "Empty" : (c.isInteractive ? "Interactive" : "Info");
    lv_label_set_text(pc.tagLbl, tag);
    lv_obj_set_style_text_color(
        pc.tagLbl, lv_color_hex(focused ? theme_.AccentTextHex() : fgDim), LV_PART_MAIN);
}

void WorkbenchSlotPickerOverlay::UpdateP3Dots() {
    if (dotsRow_ == nullptr || pageCountLbl_ == nullptr) {
        return;
    }
    const std::size_t count = candidates_.size();
    if (count > 9U) {
        lv_obj_set_hidden(dotsRow_, true);
        lv_obj_set_hidden(pageCountLbl_, false);
        lv_label_set_text(
            pageCountLbl_,
            (std::to_string(selectedIndex_ + 1U) + " / " + std::to_string(count)).c_str());
        return;
    }
    lv_obj_set_hidden(dotsRow_, false);
    lv_obj_set_hidden(pageCountLbl_, true);
    lv_obj_clean(dotsRow_);
    for (std::size_t dotIdx = 0; dotIdx < count; ++dotIdx) {
        const bool active = (dotIdx == selectedIndex_);
        MakeSkeletonBar(dotsRow_, active ? 8 : 5, false, active ? 8 : 5,
                        active ? (theme_.IsLightMode() ? theme_.AccentTextHex()
                                                       : theme_.AccentHex())
                               : (theme_.IsLightMode() ? 0x475569U : 0x94A3B8U),
                        active ? static_cast<uint8_t>(LV_OPA_COVER)
                               : static_cast<uint8_t>(175U));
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
        const std::size_t prevSel = (dir > 0) ? (nextIdx + n - 1U) % n : (nextIdx + 1U) % n;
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

}  // namespace player::presentation
