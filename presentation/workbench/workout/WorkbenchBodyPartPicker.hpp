#pragma once

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "application/workout/WorkoutService.hpp"
#include "common/LvglCallback.hpp"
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

inline void PageFlipFocusCb(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_FOCUSED) {
        return;
    }
    auto* binding = static_cast<PageFlipBinding*>(lv_event_get_user_data(event));
    if (binding == nullptr || binding->state == nullptr || binding->state->suppressPageFlip) {
        return;
    }
    binding->state->suppressPageFlip = true;
    binding->state->pageAnimDir = (binding->targetPage > binding->state->page) ? 1 : -1;
    binding->state->page = binding->targetPage;
    binding->state->savedGridFocus = binding->targetFocus;
    if (binding->onNeedRebuild) {
        // Copy locally so synchronous host cleanup cannot free binding mid-call.
        std::function<void()> onRebuild = binding->onNeedRebuild;
        onRebuild();
    }
}

inline std::vector<BodyPartTileSpec> BuildBodyPartTiles(const core::WorkoutService& service) {
    std::vector<BodyPartTileSpec> tiles;
    // Page 1: Chest, Back, Legs, Shoulders, Biceps, Triceps
    static constexpr std::array<core::BodyPart, 6> kPrimary = {
        core::BodyPart::Chest,     core::BodyPart::Back,   core::BodyPart::Legs,
        core::BodyPart::Shoulders, core::BodyPart::Biceps, core::BodyPart::Triceps,
    };
    for (core::BodyPart bodyPart : kPrimary) {
        tiles.push_back(
            {false, bodyPart, core::BodyPartLabel(bodyPart), service.CountExercisesByBodyPart(bodyPart)});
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

inline void AddPickerSpacer(lv_obj_t* gridRow) {
    lv_obj_t* spacer = lv_obj_create(gridRow);
    lv_obj_set_size(spacer, 0, LV_PCT(100));
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(spacer, 0, LV_PART_MAIN);
    lv_obj_set_clickable(spacer, false);
}

inline void BuildBodyPartTile(lv_obj_t* gridRow, const WorkbenchTheme& theme,
                              const BodyPartTileSpec& spec, int32_t iconPx, bool isQvga,
                              bool isWide, BodyPartPickerState& pickerState,
                              const std::function<void()>& onNeedRebuild,
                              std::vector<lv_obj_t*>& outFocusables) {
    lv_obj_t* tile = lv_button_create(gridRow);
    lv_obj_add_style(tile, theme.ContentCard(), LV_PART_MAIN);
    theme.ApplyFocusable(tile);
    lv_obj_set_size(tile, 0, LV_PCT(100));
    lv_obj_set_flex_grow(tile, 1);
    lv_obj_set_style_pad_all(tile, isQvga ? 4 : 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(tile, isQvga ? 2 : 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(tile, false);

    const lv_image_dsc_t* dsc =
        spec.isAll ? GetAllBodyPartsIconDsc() : GetBodyPartIconDsc(spec.part);
    CreateBodyPartIcon(tile, dsc, theme.AccentTextHex(), iconPx);

    lv_obj_t* nameLbl = lv_label_create(tile);
    lv_label_set_text(nameLbl, spec.label);
    lv_obj_add_style(nameLbl, theme.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(
        nameLbl, theme.ScaleFont(isWide ? &lv_font_montserrat_14 : &lv_font_montserrat_10),
        LV_PART_MAIN);

    const std::string countText = std::to_string(spec.count) + " ex";
    lv_obj_t* countLbl = lv_label_create(tile);
    lv_label_set_text(countLbl, countText.c_str());
    lv_obj_add_style(countLbl, theme.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(countLbl, &lv_font_montserrat_10, LV_PART_MAIN);

    const std::size_t localFocusIdx = outFocusables.size();
    BindClick(tile, [&pickerState, spec, localFocusIdx, onNeedRebuild]() {
        pickerState.savedGridFocus = localFocusIdx;
        pickerState.selectedAll = spec.isAll;
        pickerState.selectedPart = spec.part;
        pickerState.showingList = true;
        pickerState.pageAnimDir = 1;
        if (onNeedRebuild) {
            onNeedRebuild();
        }
    });
    outFocusables.push_back(tile);
}

inline lv_obj_t* CreatePageSentinel(lv_obj_t* host, BodyPartPickerState& pickerState,
                                    uint8_t targetPage, std::size_t targetFocus,
                                    const std::function<void()>& onNeedRebuild) {
    lv_obj_t* sentinel = lv_obj_create(host);
    lv_obj_set_ignore_layout(sentinel, true);
    lv_obj_set_pos(sentinel, -200, -200);
    lv_obj_set_size(sentinel, 1, 1);
    lv_obj_set_style_bg_opa(sentinel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(sentinel, 0, LV_PART_MAIN);
    lv_obj_set_clickable(sentinel, false);
    lvgl_cb::AttachOwnedUserData(
        sentinel, LV_EVENT_FOCUSED, &PageFlipFocusCb,
        std::make_unique<PageFlipBinding>(
            PageFlipBinding{&pickerState, targetPage, targetFocus, onNeedRebuild}));
    return sentinel;
}

inline void AttachPickerGridGroup(lv_obj_t* host, lv_group_t* group,
                                  BodyPartPickerState& pickerState, uint8_t pageCount,
                                  std::size_t totalTiles,
                                  const std::function<void()>& onNeedRebuild,
                                  const std::vector<lv_obj_t*>& outFocusables) {
    if (group == nullptr) {
        return;
    }
    // Suppress sentinel callbacks while rebuilding group (LVGL auto-focuses first added obj).
    pickerState.suppressPageFlip = true;
    lv_group_remove_all_objs(group);
    lv_group_set_wrap(group, pageCount <= 1U);
    if (pageCount > 1U && pickerState.page > 0U) {
        const std::size_t prevStart = static_cast<std::size_t>(pickerState.page - 1U) * 6U;
        const std::size_t prevEnd = std::min(prevStart + 6U, totalTiles);
        const std::size_t prevLastIdx = (prevEnd > prevStart) ? (prevEnd - prevStart - 1U) : 0U;
        lv_group_add_obj(
            group, CreatePageSentinel(host, pickerState, static_cast<uint8_t>(pickerState.page - 1U),
                                      prevLastIdx, onNeedRebuild));
    }
    for (lv_obj_t* tile : outFocusables) {
        lv_group_add_obj(group, tile);
    }
    if (pageCount > 1U && pickerState.page + 1U < pageCount) {
        lv_group_add_obj(
            group, CreatePageSentinel(host, pickerState, static_cast<uint8_t>(pickerState.page + 1U),
                                      0U, onNeedRebuild));
    }
    if (!outFocusables.empty()) {
        const std::size_t focusIdx =
            std::min(pickerState.savedGridFocus, outFocusables.size() - 1U);
        pickerState.savedGridFocus = focusIdx;
        lv_group_focus_obj(outFocusables[focusIdx]);
    }
    pickerState.suppressPageFlip = false;
}

inline void MakePickerPageBtn(lv_obj_t* pager, const WorkbenchTheme& theme,
                              BodyPartPickerState& pickerState, MediaIcon icon, uint8_t targetPage,
                              bool enabled, bool isQvga,
                              const std::function<void()>& onNeedRebuild) {
    lv_obj_t* btn = lv_button_create(pager);
    lv_obj_set_size(btn, isQvga ? 22 : 28, isQvga ? 20 : 24);
    lv_obj_set_style_radius(btn, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_add_style(btn, theme.ContentCard(), LV_PART_MAIN);
    lv_obj_t* iconObj = CreateMediaIcon(btn, icon, enabled ? theme.TextHex() : theme.MutedHex(),
                                        isQvga ? 11 : 13);
    lv_obj_center(iconObj);
    if (!enabled) {
        lv_obj_set_clickable(btn, false);
        lv_obj_set_style_opa(btn, 145U, LV_PART_MAIN);
        return;
    }
    BindClick(btn, [&pickerState, targetPage, onNeedRebuild]() {
        pickerState.suppressPageFlip = true;
        pickerState.pageAnimDir = (targetPage > pickerState.page) ? 1 : -1;
        pickerState.page = targetPage;
        pickerState.savedGridFocus = 0U;
        if (onNeedRebuild) {
            onNeedRebuild();
        }
    });
}

inline void PopulateBodyPartGridRow(lv_obj_t* host, const WorkbenchTheme& theme,
                                    const std::vector<BodyPartTileSpec>& tiles,
                                    std::size_t rowStartIdx, std::size_t endIdx, int32_t rowGap,
                                    int32_t iconPx, bool isQvga, bool isWide,
                                    BodyPartPickerState& pickerState,
                                    const std::function<void()>& onNeedRebuild,
                                    std::vector<lv_obj_t*>& outFocusables) {
    lv_obj_t* gridRow = MakeRow(host, rowGap, LV_FLEX_ALIGN_START);
    lv_obj_set_width(gridRow, LV_PCT(100));
    lv_obj_set_flex_grow(gridRow, 1);
    lv_obj_set_height(gridRow, 0);
    for (std::size_t colIdx = 0; colIdx < 3U; ++colIdx) {
        const std::size_t tileIdx = rowStartIdx + colIdx;
        if (tileIdx >= endIdx) {
            AddPickerSpacer(gridRow);
        } else {
            BuildBodyPartTile(gridRow, theme, tiles[tileIdx], iconPx, isQvga, isWide, pickerState,
                              onNeedRebuild, outFocusables);
        }
    }
}

inline void PopulateBodyPartGridView(lv_obj_t* host, const WorkbenchTheme& theme,
                                     const core::DisplayProfile& profile,
                                     const std::vector<BodyPartTileSpec>& tiles, uint8_t pageCount,
                                     BodyPartPickerState& pickerState, lv_group_t* group,
                                     const std::function<void()>& onNeedRebuild,
                                     std::vector<lv_obj_t*>& outFocusables) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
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
    if (pageCount > 1U) {
        MakePickerPageBtn(pager, theme, pickerState, MediaIcon::ChevronLeft,
                          pickerState.page > 0U ? static_cast<uint8_t>(pickerState.page - 1U) : 0U,
                          pickerState.page > 0U, isQvga, onNeedRebuild);
        const std::string pageTxt =
            std::to_string(pickerState.page + 1U) + "/" + std::to_string(pageCount);
        MakeLabel(pager, pageTxt.c_str(), theme.LabelMuted(), &lv_font_montserrat_10);
        MakePickerPageBtn(
            pager, theme, pickerState, MediaIcon::ChevronRight,
            pickerState.page + 1U < pageCount ? static_cast<uint8_t>(pickerState.page + 1U)
                                              : pickerState.page,
            pickerState.page + 1U < pageCount, isQvga, onNeedRebuild);
    }

    const std::size_t startIdx = static_cast<std::size_t>(pickerState.page) * 6U;
    const std::size_t endIdx = std::min(startIdx + 6U, tiles.size());
    const int32_t iconPx = isQvga ? 34 : (isWide ? 56 : 42);
    const int32_t rowGap = isQvga ? 5 : (isWide ? 12 : 8);

    for (std::size_t rowIdx = 0; rowIdx < 2U; ++rowIdx) {
        PopulateBodyPartGridRow(host, theme, tiles, startIdx + rowIdx * 3U, endIdx, rowGap, iconPx,
                                isQvga, isWide, pickerState, onNeedRebuild, outFocusables);
    }

    AttachPickerGridGroup(host, group, pickerState, pageCount, tiles.size(), onNeedRebuild,
                          outFocusables);
    if (pickerState.sheetOpenAnim) {
        pickerState.sheetOpenAnim = false;
        pickerState.pageAnimDir = 0;
        motion::SlideInY(host, profile.height > 0U ? static_cast<int32_t>(profile.height) : 240,
                         motion::kSheetInMs);
    } else if (pickerState.pageAnimDir != 0) {
        const int32_t dir = pickerState.pageAnimDir;
        pickerState.pageAnimDir = 0;
        motion::SlideInX(host, dir * std::max<int32_t>(48, static_cast<int32_t>(profile.width) / 2),
                         motion::kPageSlideMs);
    }
}

inline void AppendExercisePickerRow(lv_obj_t* host, const WorkbenchTheme& theme,
                                    const core::ExerciseDef& ex, const BodyPartPickerState& state,
                                    bool showMuscleHeaders, std::string& lastMuscle,
                                    const char* actionTag, MediaIcon actionIcon, bool isQvga,
                                    const std::function<void(const std::string&)>& onPickExercise,
                                    std::vector<lv_obj_t*>& outFocusables) {
    if (showMuscleHeaders && ex.primaryMuscle != lastMuscle) {
        lastMuscle = ex.primaryMuscle;
        MakeLabel(host, FormatMuscleName(lastMuscle).c_str(), theme.LabelAccent(),
                  &lv_font_montserrat_10);
    }
    const char* badge = core::ExerciseTypeBadge(ex.type);
    std::string right = (badge[0] != '\0') ? std::string(badge) : "";
    const bool hasTag = (actionTag != nullptr && actionTag[0] != '\0');
    if (hasTag) {
        right = right.empty() ? std::string(actionTag) : (right + "  " + actionTag);
    } else if (state.selectedAll && right.empty()) {
        right = FormatMuscleName(ex.primaryMuscle);
    }
    const std::string exId = ex.id;
    MakeActionRow(host, theme, ex.title.c_str(), right,
                  hasTag ? theme.AccentTextHex() : theme.MutedHex(),
                  [exId, onPickExercise]() {
                      if (onPickExercise) {
                          onPickExercise(exId);
                      }
                  },
                  outFocusables, isQvga, hasTag ? actionIcon : MediaIcon::Count);
}

inline void PopulateBodyPartPicker(
    lv_obj_t* host, const WorkbenchTheme& theme, const core::DisplayProfile& profile,
    const core::WorkoutService& service, BodyPartPickerState& state,
    const char* actionTag, MediaIcon actionIcon,
    lv_group_t* group,
    std::function<void()> onNeedRebuild,
    std::function<void(const std::string& exId)> onPickExercise,
    std::function<void()> onCancel,
    std::vector<lv_obj_t*>& outFocusables) {
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const auto tiles = BuildBodyPartTiles(service);
    const auto pageCount = static_cast<uint8_t>((tiles.size() + 5U) / 6U);
    if (state.page >= pageCount) {
        state.page = 0U;
    }
    if (!state.showingList) {
        PopulateBodyPartGridView(host, theme, profile, tiles, pageCount, state, group,
                                 onNeedRebuild, outFocusables);
        (void)onCancel;
        return;
    }

    // Exercise list view for selected body part (or All A-Z).
    state.suppressPageFlip = false;
    MakeScrollBody(host, theme, isQvga ? 6 : (isWide ? 14 : 10), isQvga ? 4 : 6);
    lv_obj_t* hdr = MakeRow(host, 6, LV_FLEX_ALIGN_SPACE_BETWEEN);
    MakeIconPillBtn(hdr, theme, MediaIcon::ChevronLeft, "Groups", false, false,
                    [&state, onNeedRebuild]() {
                        state.showingList = false;
                        state.pageAnimDir = -1;
                        if (onNeedRebuild) {
                            onNeedRebuild();
                        }
                    },
                    outFocusables, isQvga);

    const char* titleTxt =
        state.selectedAll ? "All Exercises" : core::BodyPartLabel(state.selectedPart);
    lv_obj_t* ttl = MakeLabel(hdr, titleTxt, theme.LabelPrimary(),
                              theme.ScaleFont(isWide ? &lv_font_montserrat_16
                                                     : &lv_font_montserrat_12));
    lv_obj_set_flex_grow(ttl, 1);
    lv_obj_set_style_text_align(ttl, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

    const auto list = state.selectedAll ? service.QueryExercises(false, "")
                                        : service.QueryExercisesByBodyPart(state.selectedPart);
    if (list.empty()) {
        MakeBannerCard(host, theme, "No exercises in this group yet.", theme.MutedHex());
    } else {
        const bool showMuscleHeaders =
            !state.selectedAll &&
            (state.selectedPart == core::BodyPart::Back ||
             state.selectedPart == core::BodyPart::Legs ||
             state.selectedPart == core::BodyPart::Other);
        std::string lastMuscle;
        for (const core::ExerciseDef* ex : list) {
            if (ex == nullptr) {
                continue;
            }
            AppendExercisePickerRow(host, theme, *ex, state, showMuscleHeaders, lastMuscle,
                                    actionTag, actionIcon, isQvga, onPickExercise, outFocusables);
        }
    }
    if (group != nullptr) {
        lv_group_set_wrap(group, true);
        ReplaceGroup(group, outFocusables);
        if (!outFocusables.empty()) {
            lv_group_focus_obj(outFocusables.front());
        }
    }
    if (state.pageAnimDir != 0) {
        const int32_t dir = state.pageAnimDir;
        state.pageAnimDir = 0;
        motion::SlideInX(host, dir * std::max<int32_t>(48, static_cast<int32_t>(profile.width) / 2),
                         motion::kPageSlideMs);
    }
}

}  // namespace player::presentation::wb_workout
