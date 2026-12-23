#pragma once

#include <cstddef>
#include <string>

#include "core/DisplayProfile.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class IScreen {
public:
    virtual ~IScreen() = default;

    virtual std::string Title() const = 0;

    virtual void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) = 0;
    virtual void DestroyView() = 0;

    virtual lv_group_t* Group() const = 0;
    virtual std::size_t FocusIndex() const = 0;
    virtual void SetFocusIndex(std::size_t index) = 0;

    virtual void OnShow() {}
    virtual void OnHide() {}
    virtual bool HandleBack() { return false; }
    virtual bool HandleSelectLong() { return false; }
    virtual void OnResize(const core::DisplayProfile& profile) = 0;
    virtual void SyncFromState() {}
};

}  // namespace player::presentation
