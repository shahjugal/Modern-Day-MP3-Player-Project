#pragma once

#include <memory>
#include <vector>

#include "shell/AppContracts.hpp"
#include "workbench/WorkbenchTheme.hpp"

namespace player::presentation {

// Shell/system-owned offline-ready Home slot providers (Storage, Battery, Clock).
// Non-copyable / non-movable so AppRegistry pointers remain valid for the process lifetime.
class SystemSlotProviders {
public:
    explicit SystemSlotProviders(WorkbenchTheme& theme);
    ~SystemSlotProviders();

    SystemSlotProviders(const SystemSlotProviders&) = delete;
    SystemSlotProviders& operator=(const SystemSlotProviders&) = delete;
    SystemSlotProviders(SystemSlotProviders&&) = delete;
    SystemSlotProviders& operator=(SystemSlotProviders&&) = delete;

    std::vector<IHomeSlotProvider*> All();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace player::presentation
