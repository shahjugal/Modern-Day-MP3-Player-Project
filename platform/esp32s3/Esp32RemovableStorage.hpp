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
#include "platform/IRemovableStorage.hpp"

namespace player::platform {

// Hot-plug-safe ESP32-S3 microSD (SDMMC / SDSPI FATFS) backend.
// Active streams check mountGen_ on every operation so pulling the card returns NotPresent cleanly.
class Esp32RemovableStorage final : public IRemovableStorage {
public:
    explicit Esp32RemovableStorage(const char* mountPoint = "/sdcard");
    ~Esp32RemovableStorage() override;

    Esp32RemovableStorage(const Esp32RemovableStorage&) = delete;
    Esp32RemovableStorage& operator=(const Esp32RemovableStorage&) = delete;

    bool TryMount();
    void Unmount();
    bool IsMounted() const { return mounted_.load(std::memory_order_acquire); }
    void PollCardDetect();
    // Non-mutating card-detect check so the caller can run two-phase SdRemoving -> Unmount.
    bool PollCardDetectDesired(bool& outWantMounted) const;
    void SetReadOnlyOverride(bool ro) { readOnly_.store(ro, std::memory_order_relaxed); }

    StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                          std::size_t max_bytes) const override;
    StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                               std::vector<uint8_t>& out_bytes,
                               std::size_t max_bytes) const override;
    StorageError OpenReadStream(const std::string& relative_path,
                                std::unique_ptr<IByteStream>& out_stream) const override;
    StorageError WriteFileAtomic(const std::string& relative_path,
                                 const std::vector<uint8_t>& data) override;
    StorageError OpenAtomicWriteStream(
        const std::string& relative_path,
        std::unique_ptr<IAtomicWriteStream>& out_stream) override;
    bool Exists(const std::string& relative_path) const override;
    StorageError RemoveFile(const std::string& relative_path) override;
    StorageError ListDirectory(const std::string& relative_path,
                               std::vector<StorageEntry>& out_entries) const override;
    StorageError EnsureDirectory(const std::string& relative_path) override;
    StorageInfo GetInfo() const override;

private:
    bool BuildFullPath(const std::string& rel, std::string& outFull) const;
    StorageError EnsureParentDirsLocked(const std::string& fullPath) const;

    std::string mountPoint_;
    SemaphoreHandle_t mutex_ = nullptr;
    void* cardHandle_ = nullptr;
    mutable std::vector<FILE*> activeFiles_;
    uint64_t cachedTotalBytes_ = 0ULL;
    uint64_t cachedUsedBytes_ = 0ULL;
    std::atomic<bool> mounted_{false};
    std::atomic<bool> readOnly_{false};
    std::atomic<uint32_t> mountGen_{1U};
    std::atomic<uint32_t> tmpSeq_{0U};
};

}  // namespace player::platform
