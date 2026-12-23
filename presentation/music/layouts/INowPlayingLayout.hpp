#pragma once

#include <functional>
#include <memory>

#include "common/theme/Theme.hpp"
#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

enum class NowPlayingAction {
    Prev,
    PlayPause,
    Next,
    Shuffle,
    Repeat,
    QueueAndRate,
};

struct NowPlayingWidgets {
    lv_obj_t* backdrop = nullptr;
    lv_obj_t* artBox = nullptr;
    lv_obj_t* artIcon = nullptr;
    lv_obj_t* bgBadgeLabel = nullptr;
    lv_obj_t* titleLabel = nullptr;
    lv_obj_t* metaLabel = nullptr;
    lv_obj_t* progressBar = nullptr;
    lv_obj_t* elapsedLabel = nullptr;
    lv_obj_t* durationLabel = nullptr;
    lv_obj_t* playLabel = nullptr;
    lv_obj_t* shuffleLabel = nullptr;
    lv_obj_t* repeatLabel = nullptr;
    lv_obj_t* controls[6]{};
};

using NowPlayingActionCallback = std::function<void(NowPlayingAction)>;

// Strategy interface isolating Now Playing geometry per LayoutClass.
class INowPlayingLayout {
public:
    virtual ~INowPlayingLayout() = default;

    virtual void Build(lv_obj_t* root, lv_group_t* group, Theme& theme,
                       NowPlayingWidgets& outWidgets, NowPlayingActionCallback onAction) = 0;
};

std::unique_ptr<INowPlayingLayout> CreateNowPlayingLayout(core::LayoutClass layout);

}  // namespace player::presentation
