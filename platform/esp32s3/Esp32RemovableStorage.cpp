#include "Esp32RemovableStorage.hpp"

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

bool IsSafeRelativePath(const std::string& rel) {
    if (rel.empty() || rel.front() == '/' || rel.front() == '\\') {
        return false;
    }
    std::size_t start = 0U;
    while (start <= rel.size()) {
        std::size_t end = rel.find_first_of("/\\", start);
        if (end == std::string::npos) {
            end = rel.size();
        }
        const std::size_t len = end - start;
        if (len == 1U && rel[start] == '.') {
            return false;
        }
        if (len == 2U && rel[start] == '.' && rel[start + 1U] == '.') {
            return false;
        }
        if (end == rel.size()) {
            break;
        }
        start = end + 1U;
    }
    return true;
}

void UntrackFileLocked(std::vector<FILE*>& activeFiles, FILE* f) {
    if (f == nullptr) {
        return;
    }
    auto it = std::find(activeFiles.begin(), activeFiles.end(), f);
    if (it != activeFiles.end()) {
        activeFiles.erase(it);
    }
}

StorageError MapErrno(int err) {
    switch (err) {
        case 0:
            return StorageError::Ok;
        case ENOENT:
            return StorageError::NotFound;
        case ENOSPC:
            return StorageError::StorageFull;
        case EROFS:
        case EACCES:
            return StorageError::ReadOnly;
        case EINVAL:
            return StorageError::InvalidPath;
        default:
            return StorageError::IoError;
    }
}

class SdReadStream final : public IByteStream {
public:
    SdReadStream(FILE* f, uint64_t size, SemaphoreHandle_t mutex,
                 const std::atomic<uint32_t>& gen, uint32_t openGen,
                 std::vector<FILE*>& activeFiles)
        : file_(f),
          size_(size),
          mutex_(mutex),
          gen_(gen),
          openGen_(openGen),
          activeFiles_(activeFiles) {}

    ~SdReadStream() override {
        if (file_ != nullptr) {
            xSemaphoreTake(mutex_, portMAX_DELAY);
            if (gen_.load(std::memory_order_acquire) == openGen_) {
                UntrackFileLocked(activeFiles_, file_);
                std::fclose(file_);
            }
            xSemaphoreGive(mutex_);
            file_ = nullptr;
        }
    }

    StorageError Read(uint8_t* out, std::size_t max_bytes, std::size_t& out_read) override {
        out_read = 0U;
        if (file_ == nullptr || out == nullptr) {
            return StorageError::InvalidPath;
        }
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (gen_.load(std::memory_order_acquire) != openGen_) {
            xSemaphoreGive(mutex_);
            return StorageError::NotPresent;
        }
        const std::size_t got = std::fread(out, 1U, max_bytes, file_);
        const int err = std::ferror(file_) ? (errno != 0 ? errno : EIO) : 0;
        pos_.fetch_add(got, std::memory_order_relaxed);
        xSemaphoreGive(mutex_);
        out_read = got;
        return (got == 0U && err != 0) ? MapErrno(err) : StorageError::Ok;
    }

    StorageError Seek(int64_t offset, SeekOrigin origin, uint64_t& out_pos) override {
        if (file_ == nullptr) {
            return StorageError::InvalidPath;
        }
        if (offset < static_cast<int64_t>(LONG_MIN) || offset > static_cast<int64_t>(LONG_MAX)) {
            return StorageError::InvalidPath;
        }
        int whence = SEEK_SET;
        if (origin == SeekOrigin::Current) whence = SEEK_CUR;
        if (origin == SeekOrigin::End) whence = SEEK_END;
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (gen_.load(std::memory_order_acquire) != openGen_) {
            xSemaphoreGive(mutex_);
            return StorageError::NotPresent;
        }
        const int rc = std::fseek(file_, static_cast<long>(offset), whence);
        const int err = (rc != 0) ? (errno != 0 ? errno : EIO) : 0;
        if (rc == 0) {
            const long p = std::ftell(file_);
            pos_.store((p >= 0) ? static_cast<uint64_t>(p) : 0U, std::memory_order_relaxed);
        }
        out_pos = pos_.load(std::memory_order_relaxed);
        xSemaphoreGive(mutex_);
        return (rc == 0) ? StorageError::Ok : MapErrno(err);
    }

    uint64_t Tell() const override { return pos_.load(std::memory_order_relaxed); }
    uint64_t Size() const override { return size_; }

private:
    FILE* file_ = nullptr;
    uint64_t size_ = 0U;
    std::atomic<uint64_t> pos_{0U};
    SemaphoreHandle_t mutex_ = nullptr;
    const std::atomic<uint32_t>& gen_;
    uint32_t openGen_ = 0U;
    std::vector<FILE*>& activeFiles_;
};

class SdAtomicWriteStream final : public IAtomicWriteStream {
public:
    SdAtomicWriteStream(FILE* f, std::string tmp, std::string dst, SemaphoreHandle_t mutex,
                        const std::atomic<uint32_t>& gen, uint32_t openGen,
                        std::vector<FILE*>& activeFiles)
        : file_(f),
          tmp_(std::move(tmp)),
          dst_(std::move(dst)),
          mutex_(mutex),
          gen_(gen),
          openGen_(openGen),
          activeFiles_(activeFiles) {}

    ~SdAtomicWriteStream() override {
        if (!committed_ && !aborted_) {
            Abort();
        }
    }

    StorageError Write(const uint8_t* data, std::size_t size) override {
        if (aborted_ || committed_ || file_ == nullptr) {
            return StorageError::IoError;
        }
        if (data == nullptr || size == 0U) {
            return StorageError::Ok;
        }
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (gen_.load(std::memory_order_acquire) != openGen_) {
            xSemaphoreGive(mutex_);
            return StorageError::NotPresent;
        }
        const std::size_t n = std::fwrite(data, 1U, size, file_);
        const int err = (n != size) ? (errno != 0 ? errno : EIO) : 0;
        xSemaphoreGive(mutex_);
        return (n == size) ? StorageError::Ok : MapErrno(err);
    }

    StorageError Commit() override {
        if (aborted_ || committed_ || file_ == nullptr) {
            return StorageError::IoError;
        }
        committed_ = true;
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (gen_.load(std::memory_order_acquire) != openGen_) {
            file_ = nullptr;
            xSemaphoreGive(mutex_);
            return StorageError::NotPresent;
        }
        int ioErr = 0;
        if (std::fflush(file_) != 0) {
            ioErr = errno != 0 ? errno : EIO;
        }
        if (ioErr == 0 && fsync(fileno(file_)) != 0) {
            ioErr = errno != 0 ? errno : EIO;
        }
        UntrackFileLocked(activeFiles_, file_);
        if (std::fclose(file_) != 0 && ioErr == 0) {
            ioErr = errno != 0 ? errno : EIO;
        }
        file_ = nullptr;
        if (ioErr != 0) {
            unlink(tmp_.c_str());
            xSemaphoreGive(mutex_);
            return MapErrno(ioErr);
        }
        // FatFs rename() returns EEXIST when destination exists; unlink only on that case.
        int rc = std::rename(tmp_.c_str(), dst_.c_str());
        int err = (rc != 0) ? errno : 0;
        if (rc != 0 && err == EEXIST) {
            unlink(dst_.c_str());
            rc = std::rename(tmp_.c_str(), dst_.c_str());
            err = (rc != 0) ? errno : 0;
        }
        if (rc != 0) {
            unlink(tmp_.c_str());
        }
        xSemaphoreGive(mutex_);
        return (rc == 0) ? StorageError::Ok : MapErrno(err);
    }

    void Abort() override {
        if (aborted_ || committed_) {
            return;
        }
        aborted_ = true;
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (file_ != nullptr && gen_.load(std::memory_order_acquire) == openGen_) {
            UntrackFileLocked(activeFiles_, file_);
            std::fclose(file_);
            unlink(tmp_.c_str());
        }
        file_ = nullptr;
        xSemaphoreGive(mutex_);
    }

private:
    FILE* file_ = nullptr;
    std::string tmp_;
    std::string dst_;
    SemaphoreHandle_t mutex_ = nullptr;
    const std::atomic<uint32_t>& gen_;
    uint32_t openGen_ = 0U;
    std::vector<FILE*>& activeFiles_;
    bool committed_ = false;
    bool aborted_ = false;
};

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

void Esp32RemovableStorage::PollCardDetect() {
    bool wantMounted = false;
    if (!PollCardDetectDesired(wantMounted)) {
        return;
    }
    if (!wantMounted) {
        Unmount();
    } else {
        TryMount();
    }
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
    out_stream.reset(new SdReadStream(f, static_cast<uint64_t>(std::max<off_t>(0, st.st_size)),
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
        new SdAtomicWriteStream(f, tmp, full, mutex_, mountGen_, openGen, activeFiles_));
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
