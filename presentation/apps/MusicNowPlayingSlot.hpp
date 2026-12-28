#pragma once

#include <memory>

#include "apps/MusicAppModule.hpp"

namespace player::presentation::music_slot {

std::unique_ptr<IHomeSlotInstance> CreateMusicNowPlayingSlot(
    lv_obj_t* parent, WorkbenchTheme& theme, const MusicViewState& musicState,
    MusicPresenter& presenter, MusicModuleCallbacks& cbs, HomeSlotSize size,
    const HomeSlotRenderContext& ctx);

}  // namespace player::presentation::music_slot
