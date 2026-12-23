#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "platform/IAtomicWriteStream.hpp"
#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::platform {

// Lean contract for internal persistent storage (e.g., LittleFS/flash or app data dir).
class IInternalStorage {
public:
    virtual ~IInternalStorage() = default;

    virtual StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                                  std::size_t max_bytes) const = 0;
    // Reads up to max_bytes starting at byte offset so copies stream in bounded chunks.
    // Default fallback keeps existing test fakes working without duplicating boilerplate.
    virtual StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                                       std::vector<uint8_t>& out_bytes,
                                       std::size_t max_bytes) const {
        out_bytes.clear();
        std::vector<uint8_t> full;
        const StorageError err = ReadFile(relative_path, full, 1024U * 1024U);
        if (err != StorageError::Ok || offset >= full.size() || max_bytes == 0U) {
            return err;
        }
        const std::size_t start = static_cast<std::size_t>(offset);
        const std::size_t count = std::min(max_bytes, full.size() - start);
        out_bytes.assign(full.begin() + static_cast<std::ptrdiff_t>(start),
                         full.begin() + static_cast<std::ptrdiff_t>(start + count));
        return StorageError::Ok;
    }
    virtual StorageError WriteFileAtomic(const std::string& relative_path,
                                         const std::vector<uint8_t>& data) = 0;
    virtual StorageError OpenReadStream(const std::string& relative_path,
                                        std::unique_ptr<IByteStream>& out_stream) const {
        (void)relative_path;
        out_stream.reset();
        return StorageError::IoError;
    }
    virtual StorageError OpenAtomicWriteStream(
        const std::string& relative_path, std::unique_ptr<IAtomicWriteStream>& out_stream) {
        (void)relative_path;
        out_stream.reset();
        return StorageError::IoError;
    }
    virtual bool Exists(const std::string& relative_path) const = 0;
    virtual StorageError RemoveFile(const std::string& relative_path) = 0;
    // Atomic rename/replace within internal storage (used for corrupt-file quarantine).
    // Default returns IoError so existing test doubles compile unchanged.
    virtual StorageError RenameFile(const std::string& from_relative_path,
                                    const std::string& to_relative_path) {
        (void)from_relative_path;
        (void)to_relative_path;
        return StorageError::IoError;
    }
    virtual StorageError ListDirectory(const std::string& relative_path,
                                       std::vector<StorageEntry>& out_entries) const = 0;
    virtual StorageError EnsureDirectory(const std::string& relative_path) = 0;
    virtual StorageInfo GetInfo() const = 0;
};

}  // namespace player::platform
