#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "platform/IAtomicWriteStream.hpp"
#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::platform {

// Lean contract for removable media storage (e.g., microSD card or desktop media dir).
// Availability and read-only / simulated-full states are surfaced via GetInfo().
class IRemovableStorage {
public:
    virtual ~IRemovableStorage() = default;

    virtual StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                                  std::size_t max_bytes) const = 0;
    // Reads up to max_bytes starting at byte offset without loading the whole file into RAM.
    // Returns Ok with empty out_bytes when offset >= file size.
    virtual StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                                       std::vector<uint8_t>& out_bytes,
                                       std::size_t max_bytes) const = 0;
    // Opens a sequential read stream backed by storage state so unmounts fail active reads immediately.
    virtual StorageError OpenReadStream(const std::string& relative_path,
                                        std::unique_ptr<IByteStream>& out_stream) const = 0;
    virtual StorageError WriteFileAtomic(const std::string& relative_path,
                                         const std::vector<uint8_t>& data) = 0;
    // Opens a chunked atomic write stream. Default fallback buffers in RAM and commits
    // via WriteFileAtomic so existing test doubles require zero boilerplate changes.
    virtual StorageError OpenAtomicWriteStream(
        const std::string& relative_path,
        std::unique_ptr<IAtomicWriteStream>& out_stream) {
        class BufferedFallback final : public IAtomicWriteStream {
        public:
            BufferedFallback(IRemovableStorage& owner, std::string path)
                : owner_(owner), path_(std::move(path)) {}
            StorageError Write(const uint8_t* data, std::size_t size) override {
                if (aborted_ || committed_) {
                    return StorageError::IoError;
                }
                const StorageInfo info = owner_.GetInfo();
                if (!info.available) {
                    return StorageError::NotPresent;
                }
                if (info.read_only) {
                    return StorageError::ReadOnly;
                }
                if (info.simulated_full) {
                    return StorageError::StorageFull;
                }
                if (data != nullptr && size > 0U) {
                    buf_.insert(buf_.end(), data, data + size);
                }
                return StorageError::Ok;
            }
            StorageError Commit() override {
                if (aborted_ || committed_) {
                    return StorageError::IoError;
                }
                committed_ = true;
                return owner_.WriteFileAtomic(path_, buf_);
            }
            void Abort() override {
                aborted_ = true;
                buf_.clear();
            }

        private:
            IRemovableStorage& owner_;
            std::string path_;
            std::vector<uint8_t> buf_;
            bool committed_ = false;
            bool aborted_ = false;
        };

        out_stream.reset();
        const StorageInfo info = GetInfo();
        if (!info.available) {
            return StorageError::NotPresent;
        }
        if (info.read_only) {
            return StorageError::ReadOnly;
        }
        if (info.simulated_full) {
            return StorageError::StorageFull;
        }
        out_stream = std::make_unique<BufferedFallback>(*this, relative_path);
        return StorageError::Ok;
    }
    virtual bool Exists(const std::string& relative_path) const = 0;
    virtual StorageError RemoveFile(const std::string& relative_path) = 0;
    virtual StorageError ListDirectory(const std::string& relative_path,
                                       std::vector<StorageEntry>& out_entries) const = 0;
    virtual StorageError EnsureDirectory(const std::string& relative_path) = 0;
    virtual StorageInfo GetInfo() const = 0;
};

}  // namespace player::platform
