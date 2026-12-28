#pragma once

#include "platform/StorageTypes.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace player::platform {

inline StorageError TranslateWin32Error(DWORD code) {
    if (code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL) {
        return StorageError::StorageFull;
    }
    if (code == ERROR_ACCESS_DENIED || code == ERROR_WRITE_PROTECT) {
        return StorageError::ReadOnly;
    }
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
        return StorageError::NotFound;
    }
    return StorageError::IoError;
}

}  // namespace player::platform
#endif
