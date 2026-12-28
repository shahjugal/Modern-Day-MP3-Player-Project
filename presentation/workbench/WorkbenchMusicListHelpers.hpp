#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "music/MusicViewState.hpp"
#include "workbench/WorkbenchTheme.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;
typedef struct _lv_font_t lv_font_t;

namespace player::presentation::music_list_helpers {

bool ParsePagedGroupFilter(const std::string& filter, uint32_t& outIdx, std::string& outName);

void AttachClick(lv_obj_t* obj, void* screen, std::size_t index,
                 void (*fn)(void*, std::size_t));

void SetSingleLineLabel(lv_obj_t* lbl, const lv_font_t* font);

lv_obj_t* MakeScrollColumn(lv_obj_t* parent, int32_t pad, int32_t gap, bool lightMode);

lv_obj_t* MakeTextColumn(lv_obj_t* parent);

void ApplyTierBadge(lv_obj_t* badge, lv_obj_t* lbl, const WorkbenchTheme& theme,
                    const TrackInfo& track, bool animEnabled);

void BuildSdCardRemovedPane(lv_obj_t* root, const WorkbenchTheme& theme, lv_group_t* group,
                            std::vector<lv_obj_t*>& focusables, void* screen,
                            void (*backFn)(void*, std::size_t), bool hasBack);

std::size_t FindFocused(lv_group_t* group, const std::vector<lv_obj_t*>& focusables,
                        std::size_t fallback);

}  // namespace player::presentation::music_list_helpers
