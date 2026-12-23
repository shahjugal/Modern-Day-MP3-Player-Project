#pragma once

#include <cstdint>
#include <string>

namespace player::platform {

enum class StorageError {
    Ok,
    NotPresent,
    ReadOnly,
    StorageFull,
    NotFound,
    InvalidPath,
    TooLarge,
    IoError,
};

inline const char* ToString(StorageError error) {
    switch (error) {
        case StorageError::Ok:
            return "Ok";
        case StorageError::NotPresent:
            return "NotPresent";
        case StorageError::ReadOnly:
            return "ReadOnly";
        case StorageError::StorageFull:
            return "StorageFull";
        case StorageError::NotFound:
            return "NotFound";
        case StorageError::InvalidPath:
            return "InvalidPath";
        case StorageError::TooLarge:
            return "TooLarge";
        case StorageError::IoError:
            return "IoError";
    }
    return "IoError";
}

struct StorageInfo {
    bool available = false;
    bool read_only = false;
    bool simulated_full = false;
    uint64_t total_bytes = 0;
    uint64_t used_bytes = 0;
};

struct StorageEntry {
    std::string name;
    std::string relative_path;
    bool is_directory = false;
    uint64_t size_bytes = 0;
};

}  // namespace player::platform
