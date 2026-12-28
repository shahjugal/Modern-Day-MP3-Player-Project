#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "platform/IInternalStorage.hpp"

namespace player::platform {

// Thread-safe POSIX/LittleFS implementation of IInternalStorage for ESP32-S3 flash.
// All mutations stage to a temp file, fsync(), and atomically rename() into place.
class Esp32InternalStorage final : public IInternalStorage {
public:
    explicit Esp32InternalStorage(const char* mountPoint = "/internal",
                                  const char* partitionLabel = "internal");
    ~Esp32InternalStorage() override;

    Esp32InternalStorage(const Esp32InternalStorage&) = delete;
    Esp32InternalStorage& operator=(const Esp32InternalStorage&) = delete;

    bool Mount(bool formatIfFailed = true);
    void Unmount();
    bool IsMounted() const { return mounted_.load(std::memory_order_acquire); }

    StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                          std::size_t max_bytes) const override;
    StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                               std::vector<uint8_t>& out_bytes,
                               std::size_t max_bytes) const override;
    StorageError WriteFileAtomic(const std::string& relative_path,
                                 const std::vector<uint8_t>& data) override;
    StorageError OpenReadStream(const std::string& relative_path,
                                std::unique_ptr<IByteStream>& out_stream) const override;
    StorageError OpenAtomicWriteStream(
        const std::string& relative_path,
        std::unique_ptr<IAtomicWriteStream>& out_stream) override;
    bool Exists(const std::string& relative_path) const override;
    StorageError RemoveFile(const std::string& relative_path) override;
    StorageError RenameFile(const std::string& from_relative_path,
                            const std::string& to_relative_path) override;
    StorageError ListDirectory(const std::string& relative_path,
                               std::vector<StorageEntry>& out_entries) const override;
    StorageError EnsureDirectory(const std::string& relative_path) override;
    StorageInfo GetInfo() const override;

private:
    bool BuildFullPath(const std::string& rel, std::string& outFull) const;
    StorageError EnsureParentDirsLocked(const std::string& fullPath) const;

    std::string mountPoint_;
    std::string partitionLabel_;
    SemaphoreHandle_t mutex_ = nullptr;
    mutable std::vector<FILE*> activeFiles_;
    std::atomic<bool> mounted_{false};
    std::atomic<uint32_t> mountGen_{1U};
    std::atomic<uint32_t> tmpSeq_{0U};
};

}  // namespace player::platform
