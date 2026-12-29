#include "apps/WorkoutLivePillInternal.hpp"
#include "apps/WorkoutLivePillSlot.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

namespace player::presentation::workout_slot {

WorkoutLivePillInstance::WorkoutLivePillInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                            std::function<int16_t()> getEffectiveTzOffsetMin,
                            core::WorkoutService* svc,
                            WorkoutModuleCallbacks& callbacks, HomeSlotSize size,
                            const HomeSlotRenderContext& ctx)
        : theme_(theme),
          getEffectiveTzOffsetMin_(std::move(getEffectiveTzOffsetMin)),
          svc_(svc),
          callbacks_(callbacks),
          size_(size),
          profile_(ctx.profile),
          previewMode_(ctx.previewMode) {
        root_ = MakeTransparentContainer(parent);
        const bool isHero = (size_ == HomeSlotSize::WidgetMedium ||
                             size_ == HomeSlotSize::WidgetLarge);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool showSkipText = isHero || (profile_.width >= 400U);
        const uint32_t ringHex = theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU;

        auto makeChipBtn = [this, ringHex](lv_obj_t* host, const char* text, MediaIcon icon,
                                           bool useIcon, bool primary, int32_t hPx, int32_t padH,
                                           lv_obj_t** outLbl, lv_obj_t** outIcon,
                                           std::function<void()> fn) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(host);
            lv_obj_set_size(btn, LV_SIZE_CONTENT, hPx);
            lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(btn, padH, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(btn, 4, LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, primary ? 0 : 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(btn, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
            lv_obj_set_style_border_opa(btn, theme_.BorderOpa(), LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            if (primary) {
                lv_obj_add_style(btn, theme_.PrimaryBtn(), LV_PART_MAIN);
                theme_.ApplyPrimaryFocusable(btn);
            } else {
                lv_obj_set_style_bg_color(
                    btn,
                    lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
                    LV_PART_MAIN);
                lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
                theme_.ApplyInsetFocusRing(btn, ringHex);
            }
            const uint32_t fg = primary ? theme_.OnAccentTextHex() : theme_.TextHex();
            if (useIcon) {
                lv_obj_t* ic = CreateMediaIcon(btn, icon, fg, 12);
                if (outIcon != nullptr) *outIcon = ic;
            }
            if (text != nullptr && text[0] != '\0') {
                lv_obj_t* lbl = lv_label_create(btn);
                lv_label_set_text(lbl, text);
                lv_obj_set_style_text_color(lbl, lv_color_hex(fg), LV_PART_MAIN);
                lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, LV_PART_MAIN);
                if (outLbl != nullptr) *outLbl = lbl;
            }
            lv_obj_set_clickable(btn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{std::move(fn)};
                bindings_.push_back(b);
                lv_obj_add_event_cb(btn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(btn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            return btn;
        };

        auto makeRoundIconBtn = [this, ringHex](lv_obj_t* host, int32_t sz, MediaIcon icon,
                                                lv_obj_t** outImg,
                                                std::function<void()> fn) -> lv_obj_t* {
            lv_obj_t* btn = lv_button_create(host);
            lv_obj_set_size(btn, sz, sz);
            lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_add_style(btn, theme_.PrimaryBtn(), LV_PART_MAIN);
            theme_.ApplyPrimaryFocusable(btn);
            lv_obj_t* ic = CreateMediaIcon(btn, icon, theme_.OnAccentTextHex(),
                                           sz <= 28 ? 12 : 14);
            lv_obj_center(ic);
            if (outImg != nullptr) *outImg = ic;
            lv_obj_set_clickable(btn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{std::move(fn)};
                bindings_.push_back(b);
                lv_obj_add_event_cb(btn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(btn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            return btn;
        };

        auto navTo = [this](WorkoutRoute route) {
            if (callbacks_.onNavigate) {
                callbacks_.onNavigate(route);
            } else if (callbacks_.onOpenWorkout) {
                callbacks_.onOpenWorkout();
            }
        };

        // ---- REST container ----
        restRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(restRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(restRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(restRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            restHeroElapsed_ = lv_label_create(top);
            lv_obj_add_style(restHeroElapsed_, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restHeroElapsed_, &lv_font_montserrat_10, LV_PART_MAIN);
            restSetBadgeLbl_ = lv_label_create(top);
            lv_obj_add_style(restSetBadgeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restSetBadgeLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* ringWrap = lv_obj_create(restRow_);
            lv_obj_set_size(ringWrap, 138, 138);
            lv_obj_set_style_bg_opa(ringWrap, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ringWrap, 0, LV_PART_MAIN);
            lv_obj_set_scrollable(ringWrap, false);
            lv_obj_set_clickable(ringWrap, false);

            restArc_ = lv_arc_create(ringWrap);
            lv_obj_set_size(restArc_, 134, 134);
            lv_obj_center(restArc_);
            lv_arc_set_rotation(restArc_, 270);
            lv_arc_set_bg_angles(restArc_, 0, 360);
            lv_arc_set_range(restArc_, 0, 1000);
            lv_obj_remove_style(restArc_, nullptr, LV_PART_KNOB);
            lv_obj_set_clickable(restArc_, false);
            lv_obj_set_style_arc_width(restArc_, 9, LV_PART_MAIN);
            lv_obj_set_style_arc_width(restArc_, 9, LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(restArc_, lv_color_hex(theme_.TrackHex()), LV_PART_MAIN);
            lv_obj_set_style_arc_color(
                restArc_,
                lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex()),
                LV_PART_INDICATOR);
            lv_obj_set_style_arc_rounded(restArc_, true, LV_PART_INDICATOR);

            lv_obj_t* centerCol = lv_obj_create(ringWrap);
            lv_obj_set_size(centerCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(centerCol, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(centerCol, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(centerCol, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(centerCol, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(centerCol, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(centerCol, false);
            lv_obj_set_clickable(centerCol, false);
            lv_obj_center(centerCol);
            restTimeLbl_ = lv_label_create(centerCol);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            lv_obj_set_style_text_font(restTimeLbl_, &lv_font_montserrat_24, LV_PART_MAIN);
            lv_obj_t* rTag = lv_label_create(centerCol);
            lv_label_set_text(rTag, "REST");
            lv_obj_add_style(rTag, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(rTag, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* btns = lv_obj_create(restRow_);
            lv_obj_set_size(btns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(btns, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btns, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(btns, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(btns, false);
            lv_obj_t* bMinus = makeChipBtn(
                btns, "-5s", MediaIcon::Next, false, false, 30, 11, &restMinusLbl_, nullptr,
                [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(-static_cast<int>(CurrentRestStep()));
                    }
                });
            lv_obj_t* bSkip = makeChipBtn(
                btns, "Skip", MediaIcon::Next, true, true, 30, 14, nullptr, nullptr, [this]() {
                    if (svc_ != nullptr) svc_->SkipRest();
                });
            lv_obj_t* bPlus = makeChipBtn(
                btns, "+5s", MediaIcon::Next, false, false, 30, 11, &restPlusLbl_, nullptr,
                [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(static_cast<int>(CurrentRestStep()));
                    }
                });
            restControls_ = {bMinus, bSkip, bPlus};

            lv_obj_t* upNext = lv_obj_create(restRow_);
            lv_obj_set_size(upNext, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(upNext, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(upNext, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(upNext, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(upNext, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(upNext, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(upNext, false);
            lv_obj_set_clickable(upNext, false);
            lv_obj_t* uHdr = lv_label_create(upNext);
            lv_label_set_text(uHdr, "UP NEXT");
            lv_obj_add_style(uHdr, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(uHdr, &lv_font_montserrat_10, LV_PART_MAIN);
            restExLbl_ = lv_label_create(upNext);
            lv_obj_add_style(restExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(restExLbl_, &lv_font_montserrat_12);
        } else {
            // PillWide Rest: countdown + -{step} | Skip (icon, +text >=400px) | +{step}
            lv_obj_set_flex_flow(restRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(restRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(restRow_, 5, LV_PART_MAIN);
            lv_obj_set_style_pad_left(restRow_, 6, LV_PART_MAIN);

            lv_obj_t* leftCol = lv_obj_create(restRow_);
            lv_obj_set_height(leftCol, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(leftCol, 1);
            lv_obj_set_style_bg_opa(leftCol, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(leftCol, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(leftCol, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(leftCol, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(leftCol, false);
            lv_obj_set_clickable(leftCol, false);
            restTimeLbl_ = lv_label_create(leftCol);
            lv_obj_add_style(restTimeLbl_, theme_.LabelAccent(), LV_PART_MAIN);
            SetLine(restTimeLbl_, isQvga ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
            restExLbl_ = lv_label_create(leftCol);
            lv_obj_add_style(restExLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(restExLbl_, &lv_font_montserrat_10);

            lv_obj_t* ctrls = lv_obj_create(restRow_);
            lv_obj_set_size(ctrls, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(ctrls, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(ctrls, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(ctrls, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(ctrls, isQvga ? 3 : 5, LV_PART_MAIN);
            lv_obj_set_flex_flow(ctrls, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(ctrls, false);

            const int32_t btnH = isQvga ? 26 : 30;
            lv_obj_t* bMinus = makeChipBtn(
                ctrls, "-5", MediaIcon::Next, false, false, btnH, isQvga ? 7 : 9, &restMinusLbl_,
                nullptr, [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(-static_cast<int>(CurrentRestStep()));
                    }
                });
            lv_obj_t* bSkip = makeChipBtn(
                ctrls, showSkipText ? "Skip" : "", MediaIcon::Next, true, true, btnH,
                showSkipText ? 10 : 8, nullptr, nullptr, [this]() {
                    if (svc_ != nullptr) svc_->SkipRest();
                });
            lv_obj_t* bPlus = makeChipBtn(
                ctrls, "+5", MediaIcon::Next, false, false, btnH, isQvga ? 7 : 9, &restPlusLbl_,
                nullptr, [this]() {
                    if (svc_ != nullptr) {
                        svc_->AddRestSeconds(static_cast<int>(CurrentRestStep()));
                    }
                });
            restControls_ = {bMinus, bSkip, bPlus};
        }

        // ---- ACTIVE container (NOT resting) ----
        activeRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(activeRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(activeRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            activeElapsedLbl_ = lv_label_create(top);
            lv_obj_set_style_text_color(activeElapsedLbl_, lv_color_hex(theme_.SuccessTextHex()),
                                          LV_PART_MAIN);
            lv_obj_set_style_text_font(activeElapsedLbl_, &lv_font_montserrat_12, LV_PART_MAIN);
            lv_obj_t* bPause = makeRoundIconBtn(top, 30, MediaIcon::Pause, &heroPauseImg_,
                                                [this]() {
                                                    if (svc_ != nullptr) {
                                                        svc_->SetPaused(!svc_->Active().paused);
                                                    }
                                                });

            lv_obj_t* exBox = lv_obj_create(activeRow_);
            lv_obj_set_size(exBox, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(exBox, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(exBox, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(exBox, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_row(exBox, 3, LV_PART_MAIN);
            lv_obj_set_flex_flow(exBox, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(exBox, false);
            lv_obj_set_clickable(exBox, false);
            activeExLbl_ = lv_label_create(exBox);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, &lv_font_montserrat_18);
            activeSubLbl_ = lv_label_create(exBox);
            lv_obj_add_style(activeSubLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(activeSubLbl_, &lv_font_montserrat_10);

            heroSetChipsHost_ = lv_obj_create(activeRow_);
            lv_obj_set_size(heroSetChipsHost_, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(heroSetChipsHost_, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(heroSetChipsHost_, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(heroSetChipsHost_, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(heroSetChipsHost_, 5, LV_PART_MAIN);
            lv_obj_set_style_pad_row(heroSetChipsHost_, 5, LV_PART_MAIN);
            lv_obj_set_flex_flow(heroSetChipsHost_, LV_FLEX_FLOW_ROW_WRAP);
            lv_obj_set_scrollable(heroSetChipsHost_, false);
            lv_obj_set_clickable(heroSetChipsHost_, false);

            lv_obj_t* prBox = lv_obj_create(activeRow_);
            lv_obj_set_size(prBox, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(prBox, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(prBox, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(prBox, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(prBox, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(prBox, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(prBox, false);
            lv_obj_set_clickable(prBox, false);
            lv_obj_t* prH = lv_label_create(prBox);
            lv_label_set_text(prH, "PR CHASE");
            lv_obj_add_style(prH, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(prH, &lv_font_montserrat_10, LV_PART_MAIN);
            heroPrLbl_ = lv_label_create(prBox);
            lv_obj_add_style(heroPrLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(heroPrLbl_, &lv_font_montserrat_12);

            lv_obj_t* bOpen = makeChipBtn(
                activeRow_, "Open Active Workout", MediaIcon::Dumbbell, true, true, 34, 14, nullptr,
                nullptr, [navTo]() { navTo(WorkoutRoute::Active); });
            lv_obj_set_width(bOpen, LV_PCT(100));
            activeControls_ = {bPause, bOpen};
        } else {
            // PillWide Active: dumbbell badge | exercise name + HH:MM:SS | Pause icon (NO "PAUSE" word, NO cancel!)
            lv_obj_set_flex_flow(activeRow_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(activeRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(activeRow_, 8, LV_PART_MAIN);
            CreateMediaIcon(activeRow_, MediaIcon::Dumbbell,
                            theme_.IsLightMode() ? theme_.SuccessTextHex()
                                                 : AppBadgeColors::kWorkout,
                            16);

            lv_obj_t* col = lv_obj_create(activeRow_);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_row(col, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(col, false);
            lv_obj_set_clickable(col, false);
            activeExLbl_ = lv_label_create(col);
            lv_obj_add_style(activeExLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(activeExLbl_, &lv_font_montserrat_12);
            activeElapsedLbl_ = lv_label_create(col);
            lv_obj_add_style(activeElapsedLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetLine(activeElapsedLbl_, &lv_font_montserrat_10);

            lv_obj_t* bPause = makeRoundIconBtn(
                activeRow_, isQvga ? 28 : 32, MediaIcon::Pause, &pillPauseImg_, [this]() {
                    if (svc_ != nullptr) {
                        svc_->SetPaused(!svc_->Active().paused);
                    }
                });
            activeControls_ = {bPause};
        }

        // ---- IDLE container ----
        idleRow_ = MakeTransparentContainer(root_);
        if (isHero) {
            lv_obj_set_flex_flow(idleRow_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(idleRow_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(idleRow_, 8, LV_PART_MAIN);

            lv_obj_t* top = lv_obj_create(idleRow_);
            lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(top, false);
            lv_obj_t* wkTitle = lv_label_create(top);
            lv_label_set_text(wkTitle, "WORKOUT");
            lv_obj_add_style(wkTitle, theme_.LabelMuted(), LV_PART_MAIN);
            lv_obj_set_style_text_font(wkTitle, &lv_font_montserrat_10, LV_PART_MAIN);

            lv_obj_t* badge = lv_obj_create(top);
            lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, LV_PART_MAIN);
            const uint32_t flameHex = theme_.IsLightMode() ? 0xEA580CU : 0xFF7A1AU;
            lv_obj_set_style_bg_color(badge, lv_color_hex(flameHex), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(badge, theme_.IsLightMode() ? 32U : 40U, LV_PART_MAIN);
            lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_hor(badge, 8, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(badge, 3, LV_PART_MAIN);
            lv_obj_set_style_pad_column(badge, 4, LV_PART_MAIN);
            lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(badge, false);
            CreateMediaIcon(badge, MediaIcon::Flame, flameHex, 12);
            heroStreakLbl_ = lv_label_create(badge);
            lv_obj_set_style_text_color(
                heroStreakLbl_,
                lv_color_hex(theme_.IsLightMode() ? 0x9A3412U : 0xFF944DU), LV_PART_MAIN);
            lv_obj_set_style_text_font(heroStreakLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

            heroCalHost_ = lv_obj_create(idleRow_);
            lv_obj_set_size(heroCalHost_, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_add_style(heroCalHost_, theme_.CardSm(), LV_PART_MAIN);
            lv_obj_set_style_pad_hor(heroCalHost_, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(heroCalHost_, 7, LV_PART_MAIN);
            lv_obj_set_style_pad_row(heroCalHost_, 2, LV_PART_MAIN);
            lv_obj_set_flex_flow(heroCalHost_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(heroCalHost_, false);
            lv_obj_set_clickable(heroCalHost_, false);

            lv_obj_t* statsRow = lv_obj_create(idleRow_);
            lv_obj_set_size(statsRow, LV_PCT(100), LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(statsRow, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(statsRow, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(statsRow, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(statsRow, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(statsRow, LV_FLEX_FLOW_ROW);
            lv_obj_set_scrollable(statsRow, false);
            auto makeStat = [&](const char* k, lv_obj_t*& outV) {
                lv_obj_t* c = lv_obj_create(statsRow);
                lv_obj_set_size(c, 0, LV_SIZE_CONTENT);
                lv_obj_set_flex_grow(c, 1);
                lv_obj_add_style(c, theme_.CardSm(), LV_PART_MAIN);
                lv_obj_set_style_pad_hor(c, 8, LV_PART_MAIN);
                lv_obj_set_style_pad_ver(c, 6, LV_PART_MAIN);
                lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
                lv_obj_set_scrollable(c, false);
                lv_obj_t* kl = lv_label_create(c);
                lv_label_set_text(kl, k);
                lv_obj_add_style(kl, theme_.LabelMuted(), LV_PART_MAIN);
                lv_obj_set_style_text_font(kl, &lv_font_montserrat_10, LV_PART_MAIN);
                outV = lv_label_create(c);
                lv_obj_add_style(outV, theme_.LabelPrimary(), LV_PART_MAIN);
                SetLine(outV, &lv_font_montserrat_12);
            };
            makeStat("THIS WEEK", heroWeekLbl_);
            makeStat("LAST", heroLastLbl_);

            lv_obj_t* bOpen = makeChipBtn(
                idleRow_, "Start Workout", MediaIcon::Play, true, true, 34, 14, nullptr, nullptr,
                [navTo]() { navTo(WorkoutRoute::Hub); });
            lv_obj_set_width(bOpen, LV_PCT(100));
            idleControls_ = {bOpen};
        } else {
            // PillWide Idle: clickable full row with orange Flame + weekly streak
            lv_obj_t* rowBtn = lv_button_create(idleRow_);
            lv_obj_set_size(rowBtn, LV_PCT(100), LV_PCT(100));
            lv_obj_set_style_bg_opa(rowBtn, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(rowBtn, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_column(rowBtn, 8, LV_PART_MAIN);
            lv_obj_set_flex_flow(rowBtn, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(rowBtn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            theme_.ApplyInsetFocusRing(rowBtn, ringHex);
            CreateMediaIcon(rowBtn, MediaIcon::Flame,
                            theme_.IsLightMode() ? 0xEA580CU : 0xFF7A1AU, 16);

            lv_obj_t* col = lv_obj_create(rowBtn);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_scrollable(col, false);
            lv_obj_set_clickable(col, false);
            idleStreakLbl_ = lv_label_create(col);
            lv_obj_add_style(idleStreakLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetLine(idleStreakLbl_, &lv_font_montserrat_12);
            if (!isQvga) {
                lv_obj_t* sub = lv_label_create(col);
                lv_label_set_text(sub, "Open Workout");
                lv_obj_add_style(sub, theme_.LabelMuted(), LV_PART_MAIN);
                SetLine(sub, &lv_font_montserrat_10);
            }
            CreateMediaIcon(rowBtn, MediaIcon::ChevronRight, theme_.MutedHex(), 12);
            lv_obj_set_clickable(rowBtn, false);
            if (!previewMode_) {
                auto* b = new PillActionBinding{[navTo]() { navTo(WorkoutRoute::Hub); }};
                bindings_.push_back(b);
                lv_obj_add_event_cb(rowBtn, &PillClickCb, LV_EVENT_CLICKED, b);
                lv_obj_add_event_cb(rowBtn, &PillDeleteCb, LV_EVENT_DELETE, b);
            }
            idleControls_ = {rowBtn};
        }

        ApplyMode(ComputeMode(), /*force=*/true);
        Sync(ctx.telemetry);
    }


std::unique_ptr<IHomeSlotInstance> CreateWorkoutLivePillSlot(
    lv_obj_t* parent, WorkbenchTheme& theme,
    std::function<int16_t()> getEffectiveTzOffsetMin, core::WorkoutService* svc,
    WorkoutModuleCallbacks& callbacks, HomeSlotSize size, const HomeSlotRenderContext& ctx) {
    return std::make_unique<WorkoutLivePillInstance>(parent, theme,
                                                     std::move(getEffectiveTzOffsetMin), svc,
                                                     callbacks, size, ctx);
}

}  // namespace player::presentation::workout_slot
