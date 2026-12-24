#pragma once

#include <lvgl.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "application/workout/WorkoutService.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/workout/WorkbenchBodyPartIcons.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation::wb_workout {

struct BodyPartTileSpec {
    bool isAll = false;
    core::BodyPart part = core::BodyPart::Chest;
    const char* label = "";
    std::size_t count = 0U;
};

struct BodyPartPickerState {
    uint8_t page = 0U;
    bool showingList = false;
    bool selectedAll = false;
    core::BodyPart selectedPart = core::BodyPart::Chest;
    std::size_t savedGridFocus = 0U;
    bool suppressPageFlip = false;
    int8_t pageAnimDir = 0;     // -1 = prev page, +1 = next page, 0 = none
    bool sheetOpenAnim = false; // True when popup opens from bottom (modal sheet feel).
};

struct PageFlipBinding {
    BodyPartPickerState* state = nullptr;
    uint8_t targetPage = 0U;
    std::size_t targetFocus = 0U;
    std::function<void()> onNeedRebuild;
};

inline void PageFlipFocusCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* b = static_cast<PageFlipBinding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->state == nullptr || b->state->suppressPageFlip) {
        return;
    }
    b->state->suppressPageFlip = true;
    b->state->pageAnimDir = (b->targetPage > b->state->page) ? 1 : -1;
    b->state->page = b->targetPage;
    b->state->savedGridFocus = b->targetFocus;
    if (b->onNeedRebuild) {
        b->onNeedRebuild();
    }
}

inline void PageFlipDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<PageFlipBinding*>(lv_event_get_user_data(e));
}

inline std::vector<BodyPartTileSpec> BuildBodyPartTiles(const core::WorkoutService& service) {
    std::vector<BodyPartTileSpec> tiles;
    // Page 1: Chest, Back, Legs, Shoulders, Biceps, Triceps
    static constexpr core::BodyPart kPrimary[6] = {
        core::BodyPart::Chest,     core::BodyPart::Back,   core::BodyPart::Legs,
        core::BodyPart::Shoulders, core::BodyPart::Biceps, core::BodyPart::Triceps,
    };
    for (core::BodyPart bp : kPrimary) {
        tiles.push_back({false, bp, core::BodyPartLabel(bp), service.CountExercisesByBodyPart(bp)});
    }
    // Page 2: Core, All (A-Z), plus Other only when custom imported muscles exist.
    tiles.push_back({false, core::BodyPart::Core, core::BodyPartLabel(core::BodyPart::Core),
                     service.CountExercisesByBodyPart(core::BodyPart::Core)});
    tiles.push_back({true, core::BodyPart::Other, "All (A-Z)", service.Exercises().size()});
    const std::size_t otherCount = service.CountExercisesByBodyPart(core::BodyPart::Other);
    if (otherCount > 0U) {
        tiles.push_back({false, core::BodyPart::Other, "Other", otherCount});
    }
    return tiles;
}

inline void PopulateBodyPartPicker(
    lv_obj_t* host, const WorkbenchTheme& theme, const core::DisplayProfile& profile,
    const core::WorkoutService& service, BodyPartPickerState& st,
    const char* actionTag, MediaIcon actionIcon,
    lv_group_t* group,
    std::function<void()> onNeedRebuild,
    std::function<void(const std::string& exId)> onPickExercise,
    std::function<void()> onCancel,
    std::vector<lv_obj_t*>& outFocusables) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const auto tiles = BuildBodyPartTiles(service);
    const uint8_t pageCount = static_cast<uint8_t>((tiles.size() + 5U) / 6U);
    if (st.page >= pageCount) {
        st.page = 0U;
    }

    if (!st.showingList) {
        lv_obj_add_style(host, theme.ScreenRoot(), LV_PART_MAIN);
        lv_obj_set_style_pad_all(host, isQvga ? 6 : (isWide ? 14 : 10), LV_PART_MAIN);
        lv_obj_set_style_pad_row(host, isQvga ? 5 : 8, LV_PART_MAIN);
        lv_obj_set_style_pad_column(host, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(host, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(host, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_scrollable(host, false);

        lv_obj_t* hdr = MakeRow(host, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
        lv_obj_t* title = MakeLabel(hdr, "Select Body Part", theme.LabelPrimary(),
                                    theme.ScaleFont(isWide ? &lv_font_montserrat_16
                                                           : &lv_font_montserrat_12));
        lv_obj_set_flex_grow(title, 1);

        // Crisp SDF chevron pager indicator (touch/mouse clickable; rotary auto-flips at page edges).
        lv_obj_t* pager = MakeRow(hdr, 4, LV_FLEX_ALIGN_END);
        lv_obj_set_width(pager, LV_SIZE_CONTENT);
        auto makePgBtn = [&](MediaIcon icon, uint8_t targetPage, bool enabled) {
            lv_obj_t* btn = lv_button_create(pager);
            lv_obj_set_size(btn, isQvga ? 22 : 28, isQvga ? 20 : 24);
            lv_obj_set_style_radius(btn, 6, LV_PART_MAIN);
            lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
            lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
            lv_obj_add_style(btn, theme.ContentCard(), LV_PART_MAIN);
            lv_obj_t* ic = CreateMediaIcon(
                btn, icon, enabled ? theme.TextHex() : theme.MutedHex(), isQvga ? 11 : 13);
            lv_obj_center(ic);
            if (enabled) {
                BindClick(btn, [&st, targetPage, onNeedRebuild]() {
                    st.suppressPageFlip = true;
                    st.pageAnimDir = (targetPage > st.page) ? 1 : -1;
                    st.page = targetPage;
                    st.savedGridFocus = 0U;
                    if (onNeedRebuild) onNeedRebuild();
                });
            } else {
                lv_obj_set_clickable(btn, false);
                lv_obj_set_style_opa(btn, 110U, LV_PART_MAIN);
            }
        };
        if (pageCount > 1U) {
            makePgBtn(MediaIcon::ChevronLeft,
                      st.page > 0U ? static_cast<uint8_t>(st.page - 1U) : 0U, st.page > 0U);
            const std::string pgTxt =
                std::to_string(st.page + 1U) + "/" + std::to_string(pageCount);
            MakeLabel(pager, pgTxt.c_str(), theme.LabelMuted(), &lv_font_montserrat_10);
            makePgBtn(MediaIcon::ChevronRight,
                      st.page + 1U < pageCount ? static_cast<uint8_t>(st.page + 1U) : st.page,
                      st.page + 1U < pageCount);
        }

        const std::size_t startIdx = static_cast<std::size_t>(st.page) * 6U;
        const std::size_t endIdx = std::min(startIdx + 6U, tiles.size());
        const int32_t iconPx = isQvga ? 34 : (isWide ? 56 : 42);
        const int32_t rowGap = isQvga ? 5 : (isWide ? 12 : 8);

        for (int r = 0; r < 2; ++r) {
            lv_obj_t* gridRow = MakeRow(host, rowGap, LV_FLEX_ALIGN_START);
            lv_obj_set_width(gridRow, LV_PCT(100));
            lv_obj_set_flex_grow(gridRow, 1);
            lv_obj_set_height(gridRow, 0);
            for (int c = 0; c < 3; ++c) {
                const std::size_t idx = startIdx + static_cast<std::size_t>(r * 3 + c);
                if (idx >= endIdx) {
                    lv_obj_t* spacer = lv_obj_create(gridRow);
                    lv_obj_set_size(spacer, 0, LV_PCT(100));
                    lv_obj_set_flex_grow(spacer, 1);
                    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, LV_PART_MAIN);
                    lv_obj_set_style_border_width(spacer, 0, LV_PART_MAIN);
                    lv_obj_set_clickable(spacer, false);
                    continue;
                }
                const BodyPartTileSpec spec = tiles[idx];
                lv_obj_t* tile = lv_button_create(gridRow);
                lv_obj_add_style(tile, theme.ContentCard(), LV_PART_MAIN);
                theme.ApplyFocusable(tile);
                lv_obj_set_size(tile, 0, LV_PCT(100));
                lv_obj_set_flex_grow(tile, 1);
                lv_obj_set_style_pad_all(tile, isQvga ? 4 : 8, LV_PART_MAIN);
                lv_obj_set_style_pad_row(tile, isQvga ? 2 : 4, LV_PART_MAIN);
                lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
                lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                      LV_FLEX_ALIGN_CENTER);
                lv_obj_set_scrollable(tile, false);

                const lv_image_dsc_t* dsc =
                    spec.isAll ? GetAllBodyPartsIconDsc() : GetBodyPartIconDsc(spec.part);
                CreateBodyPartIcon(tile, dsc, theme.AccentTextHex(), iconPx);

                lv_obj_t* nm = lv_label_create(tile);
                lv_label_set_text(nm, spec.label);
                lv_obj_add_style(nm, theme.LabelPrimary(), LV_PART_MAIN);
                lv_obj_set_style_text_font(
                    nm, theme.ScaleFont(isWide ? &lv_font_montserrat_14 : &lv_font_montserrat_10),
                    LV_PART_MAIN);

                const std::string cnt = std::to_string(spec.count) + " ex";
                lv_obj_t* ct = lv_label_create(tile);
                lv_label_set_text(ct, cnt.c_str());
                lv_obj_add_style(ct, theme.LabelMuted(), LV_PART_MAIN);
                lv_obj_set_style_text_font(ct, &lv_font_montserrat_10, LV_PART_MAIN);

                const std::size_t localFocusIdx = outFocusables.size();
                BindClick(tile, [&st, spec, localFocusIdx, onNeedRebuild]() {
                    st.savedGridFocus = localFocusIdx;
                    st.selectedAll = spec.isAll;
                    st.selectedPart = spec.part;
                    st.showingList = true;
                    st.pageAnimDir = 1;
                    if (onNeedRebuild) onNeedRebuild();
                });
                outFocusables.push_back(tile);
            }
        }

        if (group != nullptr) {
            auto makeSentinel = [&](uint8_t targetPage, std::size_t targetFocus) {
                lv_obj_t* s = lv_obj_create(host);
                lv_obj_set_ignore_layout(s, true);
                lv_obj_set_pos(s, -200, -200);
                lv_obj_set_size(s, 1, 1);
                lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_MAIN);
                lv_obj_set_style_border_width(s, 0, LV_PART_MAIN);
                lv_obj_set_clickable(s, false);
                auto* b = new PageFlipBinding{&st, targetPage, targetFocus, onNeedRebuild};
                lv_obj_add_event_cb(s, &PageFlipFocusCb, LV_EVENT_FOCUSED, b);
                lv_obj_add_event_cb(s, &PageFlipDeleteCb, LV_EVENT_DELETE, b);
                return s;
            };

            // Suppress sentinel callbacks while rebuilding group (LVGL auto-focuses first added obj).
            st.suppressPageFlip = true;
            lv_group_remove_all_objs(group);
            lv_group_set_wrap(group, pageCount <= 1U);
            if (pageCount > 1U && st.page > 0U) {
                const std::size_t prevStart = static_cast<std::size_t>(st.page - 1U) * 6U;
                const std::size_t prevEnd = std::min(prevStart + 6U, tiles.size());
                const std::size_t prevLastIdx = (prevEnd > prevStart) ? (prevEnd - prevStart - 1U) : 0U;
                lv_group_add_obj(group,
                                 makeSentinel(static_cast<uint8_t>(st.page - 1U), prevLastIdx));
            }
            for (lv_obj_t* t : outFocusables) {
                lv_group_add_obj(group, t);
            }
            if (pageCount > 1U && st.page + 1U < pageCount) {
                lv_group_add_obj(group, makeSentinel(static_cast<uint8_t>(st.page + 1U), 0U));
            }
            if (!outFocusables.empty()) {
                const std::size_t f = std::min(st.savedGridFocus, outFocusables.size() - 1U);
                st.savedGridFocus = f;
                lv_group_focus_obj(outFocusables[f]);
            }
            st.suppressPageFlip = false;
        }
        if (st.sheetOpenAnim) {
            st.sheetOpenAnim = false;
            st.pageAnimDir = 0;
            motion::SlideInY(host, profile.height > 0U ? static_cast<int32_t>(profile.height) : 240,
                             motion::kSheetInMs);
        } else if (st.pageAnimDir != 0) {
            const int32_t dir = st.pageAnimDir;
            st.pageAnimDir = 0;
            motion::SlideInX(host, dir * std::max<int32_t>(48, static_cast<int32_t>(profile.width) / 2),
                             motion::kPageSlideMs);
        }
        (void)onCancel;
        return;
    }

    // Exercise list view for selected body part (or All A-Z).
    st.suppressPageFlip = false;
    MakeScrollBody(host, theme, isQvga ? 6 : (isWide ? 14 : 10), isQvga ? 4 : 6);
    lv_obj_t* hdr = MakeRow(host, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
    MakeIconPillBtn(hdr, theme, MediaIcon::ChevronLeft, "Groups", false, false,
                    [&st, onNeedRebuild]() {
                        st.showingList = false;
                        st.pageAnimDir = -1;
                        if (onNeedRebuild) onNeedRebuild();
                    },
                    outFocusables, isQvga);

    const char* titleTxt = st.selectedAll ? "All Exercises" : core::BodyPartLabel(st.selectedPart);
    lv_obj_t* ttl = MakeLabel(hdr, titleTxt, theme.LabelPrimary(),
                              theme.ScaleFont(isWide ? &lv_font_montserrat_16
                                                     : &lv_font_montserrat_12));
    lv_obj_set_flex_grow(ttl, 1);
    lv_obj_set_style_text_align(ttl, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

    const auto list = st.selectedAll ? service.QueryExercises(false, "")
                                     : service.QueryExercisesByBodyPart(st.selectedPart);
    if (list.empty()) {
        MakeBannerCard(host, theme, "No exercises in this group yet.", theme.MutedHex());
    } else {
        const bool showMuscleHeaders =
            !st.selectedAll &&
            (st.selectedPart == core::BodyPart::Back || st.selectedPart == core::BodyPart::Legs ||
             st.selectedPart == core::BodyPart::Other);
        std::string lastMuscle;
        for (const core::ExerciseDef* ex : list) {
            if (ex == nullptr) continue;
            if (showMuscleHeaders && ex->primaryMuscle != lastMuscle) {
                lastMuscle = ex->primaryMuscle;
                MakeLabel(host, FormatMuscleName(lastMuscle).c_str(), theme.LabelAccent(),
                          &lv_font_montserrat_10);
            }
            const char* badge = core::ExerciseTypeBadge(ex->type);
            std::string right = (badge[0] != '\0') ? std::string(badge) : "";
            const bool hasTag = (actionTag != nullptr && actionTag[0] != '\0');
            if (hasTag) {
                right = right.empty() ? std::string(actionTag) : (right + "  " + actionTag);
            } else if (st.selectedAll && right.empty()) {
                right = FormatMuscleName(ex->primaryMuscle);
            }
            const std::string exId = ex->id;
            MakeActionRow(host, theme, ex->title.c_str(), right,
                          hasTag ? theme.AccentTextHex() : theme.MutedHex(),
                          [exId, onPickExercise]() {
                              if (onPickExercise) onPickExercise(exId);
                          },
                          outFocusables, isQvga, hasTag ? actionIcon : MediaIcon::Count);
        }
    }
    if (group != nullptr) {
        lv_group_set_wrap(group, true);
        ReplaceGroup(group, outFocusables);
        if (!outFocusables.empty()) {
            lv_group_focus_obj(outFocusables.front());
        }
    }
    if (st.pageAnimDir != 0) {
        const int32_t dir = st.pageAnimDir;
        st.pageAnimDir = 0;
        motion::SlideInX(host, dir * std::max<int32_t>(48, static_cast<int32_t>(profile.width) / 2),
                         motion::kPageSlideMs);
    }
}

}  // namespace player::presentation::wb_workout
