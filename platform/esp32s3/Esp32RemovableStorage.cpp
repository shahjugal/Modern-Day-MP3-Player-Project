#include "Esp32RemovableStorage.hpp"
#include "Esp32PosixFileStreams.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>

#include "board_config.hpp"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#include "driver/sdmmc_host.h"

namespace player::platform {
namespace {

constexpr const char* kTag = "Esp32SdFS";
using namespace esp32_posix;

}  // namespace

Esp32RemovableStorage::Esp32RemovableStorage(const char* mountPoint)
    : mountPoint_(mountPoint != nullptr ? mountPoint : "/sdcard"),
      mutex_(xSemaphoreCreateMutex()) {}

Esp32RemovableStorage::~Esp32RemovableStorage() {
    Unmount();
    if (mutex_ != nullptr) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

bool Esp32RemovableStorage::TryMount() {
    if (mutex_ == nullptr) {
        return false;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return true;
    }
    esp_vfs_fat_sdmmc_mount_config_t mountCfg{};
    mountCfg.format_if_mount_failed = false;
    mountCfg.max_files = 16;  // 9 index streams + audio + art/GIF + export + headroom
    mountCfg.allocation_unit_size = 16U * 1024U;

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.flags = (board::kSdMode == 4 && !PLAYER_BOARD_PROFILE_QEMU) ? SDMMC_HOST_FLAG_4BIT
                                                                     : SDMMC_HOST_FLAG_1BIT;
    sdmmc_slot_config_t slotCfg = SDMMC_SLOT_CONFIG_DEFAULT();
    slotCfg.width = (board::kSdMode == 4 && !PLAYER_BOARD_PROFILE_QEMU) ? 4 : 1;
    slotCfg.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    if (board::kSdClkPin >= 0) slotCfg.clk = static_cast<gpio_num_t>(board::kSdClkPin);
    if (board::kSdCmdPin >= 0) slotCfg.cmd = static_cast<gpio_num_t>(board::kSdCmdPin);
    if (board::kSdD0Pin >= 0) slotCfg.d0 = static_cast<gpio_num_t>(board::kSdD0Pin);
#if PLAYER_BOARD_PROFILE_QEMU
    // ESP32-S3 SDMMC_SLOT_CONFIG_DEFAULT() leaves pins as GPIO_NUM_NC; assign valid non-PSRAM
    // pins so QEMU's dwc_sdmmc peripheral can mount an attached -drive if=sd FAT image.
    if (board::kSdClkPin < 0) slotCfg.clk = GPIO_NUM_39;
    if (board::kSdCmdPin < 0) slotCfg.cmd = GPIO_NUM_38;
    if (board::kSdD0Pin < 0) slotCfg.d0 = GPIO_NUM_40;
#endif

    sdmmc_card_t* card = nullptr;
    const esp_err_t err =
        esp_vfs_fat_sdmmc_mount(mountPoint_.c_str(), &host, &slotCfg, &mountCfg, &card);
    if (err != ESP_OK) {
        xSemaphoreGive(mutex_);
        ESP_LOGW(kTag, "SD mount failed (%s)", esp_err_to_name(err));
        return false;
    }
    cardHandle_ = card;
    cachedTotalBytes_ = 0ULL;
    cachedUsedBytes_ = 0ULL;
    uint64_t totalBytes = 0ULL;
    uint64_t freeBytes = 0ULL;
    if (esp_vfs_fat_info(mountPoint_.c_str(), &totalBytes, &freeBytes) == ESP_OK) {
        cachedTotalBytes_ = totalBytes;
        cachedUsedBytes_ = (totalBytes >= freeBytes) ? (totalBytes - freeBytes) : 0ULL;
    }
    mountGen_.fetch_add(1U, std::memory_order_release);
    mounted_.store(true, std::memory_order_release);
    xSemaphoreGive(mutex_);
    ESP_LOGI(kTag, "Mounted microSD at %s", mountPoint_.c_str());
    return true;
}

void Esp32RemovableStorage::Unmount() {
    if (mutex_ == nullptr) {
        return;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return;
    }
    mounted_.store(false, std::memory_order_release);
    cachedTotalBytes_ = 0ULL;
    cachedUsedBytes_ = 0ULL;
    mountGen_.fetch_add(1U, std::memory_order_release);
    for (FILE* f : activeFiles_) {
        if (f != nullptr) {
            std::fclose(f);
        }
    }
    activeFiles_.clear();
    if (cardHandle_ != nullptr) {
        esp_vfs_fat_sdcard_unmount(mountPoint_.c_str(), static_cast<sdmmc_card_t*>(cardHandle_));
        cardHandle_ = nullptr;
    }
    xSemaphoreGive(mutex_);
}

bool Esp32RemovableStorage::PollCardDetectDesired(bool& outWantMounted) const {
    if (board::kSdCardDetectPin < 0) {
        return false;
    }
    const int level = gpio_get_level(static_cast<gpio_num_t>(board::kSdCardDetectPin));
    const bool present = board::kSdCardDetectActiveLow ? (level == 0) : (level != 0);
    if (present == mounted_.load(std::memory_order_acquire)) {
        return false;
    }
    outWantMounted = present;
    return true;
}


bool Esp32RemovableStorage::BuildFullPath(const std::string& rel, std::string& outFull) const {
    if (!IsSafeRelativePath(rel)) {
        return false;
    }
    outFull = mountPoint_ + "/" + rel;
    return true;
}

StorageError Esp32RemovableStorage::EnsureParentDirsLocked(const std::string& fullPath) const {
    for (std::size_t i = mountPoint_.size() + 1U; i < fullPath.size(); ++i) {
        if (fullPath[i] != '/') {
            continue;
        }
        const std::string cur = fullPath.substr(0U, i);
        struct stat st{};
        if (stat(cur.c_str(), &st) == 0) {
            continue;
        }
        if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) {
            return MapErrno(errno);
        }
    }
    return StorageError::Ok;
}

StorageError Esp32RemovableStorage::ReadFile(const std::string& relative_path,
                                             std::vector<uint8_t>& out_bytes,
                                             std::size_t max_bytes) const {
    out_bytes.clear();
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    struct stat st{};
    if (stat(full.c_str(), &st) != 0) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    if (static_cast<uint64_t>(st.st_size) > max_bytes) {
        xSemaphoreGive(mutex_);
        return StorageError::TooLarge;
    }
    FILE* f = std::fopen(full.c_str(), "rb");
    if (f == nullptr) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    const std::size_t sz = static_cast<std::size_t>(std::max<off_t>(0, st.st_size));
    out_bytes.resize(sz);
    const std::size_t got = (sz > 0U) ? std::fread(out_bytes.data(), 1U, sz, f) : 0U;
    std::fclose(f);
    xSemaphoreGive(mutex_);
    if (got != sz) {
        out_bytes.clear();
        return StorageError::IoError;
    }
    return StorageError::Ok;
}

StorageError Esp32RemovableStorage::ReadFileRange(const std::string& relative_path, uint64_t offset,
                                                  std::vector<uint8_t>& out_bytes,
                                                  std::size_t max_bytes) const {
    out_bytes.clear();
    if (offset > static_cast<uint64_t>(LONG_MAX)) {
        return StorageError::InvalidPath;
    }
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    struct stat st{};
    if (stat(full.c_str(), &st) != 0) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    const uint64_t fsize = static_cast<uint64_t>(std::max<off_t>(0, st.st_size));
    if (offset >= fsize || max_bytes == 0U) {
        xSemaphoreGive(mutex_);
        return StorageError::Ok;
    }
    FILE* f = std::fopen(full.c_str(), "rb");
    if (f == nullptr) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0) {
        const int err = errno != 0 ? errno : EIO;
        std::fclose(f);
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    const std::size_t count =
        static_cast<std::size_t>(std::min<uint64_t>(max_bytes, fsize - offset));
    out_bytes.resize(count);
    const std::size_t got = std::fread(out_bytes.data(), 1U, count, f);
    std::fclose(f);
    xSemaphoreGive(mutex_);
    out_bytes.resize(got);
    return StorageError::Ok;
}

StorageError Esp32RemovableStorage::OpenReadStream(
    const std::string& relative_path, std::unique_ptr<IByteStream>& out_stream) const {
    out_stream.reset();
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    struct stat st{};
    if (stat(full.c_str(), &st) != 0) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    FILE* f = std::fopen(full.c_str(), "rb");
    const uint32_t openGen = mountGen_.load(std::memory_order_acquire);
    const int openErr = (f == nullptr) ? errno : 0;
    if (f != nullptr) {
        activeFiles_.push_back(f);
    }
    xSemaphoreGive(mutex_);
    if (f == nullptr) {
        return MapErrno(openErr);
    }
    out_stream.reset(new PosixReadStream(f, static_cast<uint64_t>(std::max<off_t>(0, st.st_size)),
                                      mutex_, mountGen_, openGen, activeFiles_));
    return StorageError::Ok;
}

StorageError Esp32RemovableStorage::WriteFileAtomic(const std::string& relative_path,
                                                    const std::vector<uint8_t>& data) {
    std::unique_ptr<IAtomicWriteStream> stream;
    StorageError err = OpenAtomicWriteStream(relative_path, stream);
    if (err != StorageError::Ok || !stream) {
        return err;
    }
    if (!data.empty()) {
        err = stream->Write(data.data(), data.size());
        if (err != StorageError::Ok) {
            stream->Abort();
            return err;
        }
    }
    return stream->Commit();
}

StorageError Esp32RemovableStorage::OpenAtomicWriteStream(
    const std::string& relative_path, std::unique_ptr<IAtomicWriteStream>& out_stream) {
    out_stream.reset();
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    const std::string tmp =
        full + ".tmp." + std::to_string(tmpSeq_.fetch_add(1U, std::memory_order_relaxed));
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    if (readOnly_.load(std::memory_order_relaxed)) {
        xSemaphoreGive(mutex_);
        return StorageError::ReadOnly;
    }
    const StorageError dirErr = EnsureParentDirsLocked(full);
    if (dirErr != StorageError::Ok) {
        xSemaphoreGive(mutex_);
        return dirErr;
    }
    FILE* f = std::fopen(tmp.c_str(), "wb");
    const uint32_t openGen = mountGen_.load(std::memory_order_acquire);
    const int openErr = (f == nullptr) ? errno : 0;
    if (f != nullptr) {
        activeFiles_.push_back(f);
    }
    xSemaphoreGive(mutex_);
    if (f == nullptr) {
        return MapErrno(openErr);
    }
    out_stream.reset(
        new PosixAtomicWriteStream(f, tmp, full, mutex_, mountGen_, openGen, activeFiles_, /*unlinkOnEexist=*/true));
    return StorageError::Ok;
}

bool Esp32RemovableStorage::Exists(const std::string& relative_path) const {
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return false;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return false;
    }
    struct stat st{};
    const bool ok = (stat(full.c_str(), &st) == 0);
    xSemaphoreGive(mutex_);
    return ok;
}

StorageError Esp32RemovableStorage::RemoveFile(const std::string& relative_path) {
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    if (readOnly_.load(std::memory_order_relaxed)) {
        xSemaphoreGive(mutex_);
        return StorageError::ReadOnly;
    }
    const int rc = unlink(full.c_str());
    const int err = (rc != 0) ? errno : 0;
    xSemaphoreGive(mutex_);
    return (rc == 0) ? StorageError::Ok : MapErrno(err);
}

StorageError Esp32RemovableStorage::ListDirectory(const std::string& relative_path,
                                                  std::vector<StorageEntry>& out_entries) const {
    out_entries.clear();
    if (!relative_path.empty() && !IsSafeRelativePath(relative_path)) {
        return StorageError::InvalidPath;
    }
    const std::string full =
        relative_path.empty() ? mountPoint_ : (mountPoint_ + "/" + relative_path);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    DIR* dir = opendir(full.c_str());
    if (dir == nullptr) {
        const int err = errno;
        xSemaphoreGive(mutex_);
        return MapErrno(err);
    }
    while (struct dirent* ent = readdir(dir)) {
        const std::string name = ent->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        StorageEntry item{};
        item.name = name;
        item.relative_path = relative_path.empty() ? name : (relative_path + "/" + name);
        struct stat st{};
        if (stat((full + "/" + name).c_str(), &st) == 0) {
            item.is_directory = S_ISDIR(st.st_mode);
            item.size_bytes = item.is_directory ? 0U : static_cast<uint64_t>(st.st_size);
        }
        out_entries.push_back(std::move(item));
    }
    closedir(dir);
    xSemaphoreGive(mutex_);
    return StorageError::Ok;
}

StorageError Esp32RemovableStorage::EnsureDirectory(const std::string& relative_path) {
    if (relative_path.empty()) {
        return mounted_.load(std::memory_order_acquire) ? StorageError::Ok
                                                         : StorageError::NotPresent;
    }
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    if (readOnly_.load(std::memory_order_relaxed)) {
        xSemaphoreGive(mutex_);
        return StorageError::ReadOnly;
    }
    const StorageError err = EnsureParentDirsLocked(full + "/");
    xSemaphoreGive(mutex_);
    return err;
}

StorageInfo Esp32RemovableStorage::GetInfo() const {
    StorageInfo info{};
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const bool m = mounted_.load(std::memory_order_acquire);
    info.available = m;
    info.read_only = readOnly_.load(std::memory_order_relaxed);
    if (m) {
        info.total_bytes = cachedTotalBytes_;
        info.used_bytes = cachedUsedBytes_;
    }
    xSemaphoreGive(mutex_);
    return info;
}

}  // namespace player::platform
