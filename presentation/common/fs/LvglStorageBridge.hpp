#pragma once

#include "platform/IRemovableStorage.hpp"

typedef struct _lv_fs_drv_t lv_fs_drv_t;

namespace player::presentation {

// Read-only LVGL filesystem bridge ('S:') routed strictly through IRemovableStorage.
// Ensures LVGL image/GIF loaders obey F5 simulated SD removal with zero direct C file bypasses.
class LvglStorageBridge {
public:
    static constexpr char kDriveLetter = 'S';

    explicit LvglStorageBridge(platform::IRemovableStorage& storage);
    ~LvglStorageBridge();

    LvglStorageBridge(const LvglStorageBridge&) = delete;
    LvglStorageBridge& operator=(const LvglStorageBridge&) = delete;

    void Register();
    void Unregister();

private:
    platform::IRemovableStorage& storage_;
    bool registered_ = false;
};

}  // namespace player::presentation
