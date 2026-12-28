#include "Esp32InternalStorage.hpp"
#include "Esp32PosixFileStreams.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>

#include "esp_littlefs.h"
#include "esp_log.h"

namespace player::platform {
namespace {

constexpr const char* kTag = "Esp32IntFS";
using namespace esp32_posix;

}  // namespace

Esp32InternalStorage::Esp32InternalStorage(const char* mountPoint, const char* partitionLabel)
    : mountPoint_(mountPoint != nullptr ? mountPoint : "/internal"),
      partitionLabel_(partitionLabel != nullptr ? partitionLabel : "internal"),
      mutex_(xSemaphoreCreateMutex()) {}

Esp32InternalStorage::~Esp32InternalStorage() {
    Unmount();
    if (mutex_ != nullptr) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

bool Esp32InternalStorage::Mount(bool formatIfFailed) {
    if (mutex_ == nullptr) {
        return false;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return true;
    }
    esp_vfs_littlefs_conf_t conf{};
    conf.base_path = mountPoint_.c_str();
    conf.partition_label = partitionLabel_.c_str();
    conf.format_if_mount_failed = formatIfFailed ? 1U : 0U;
    conf.dont_mount = 0U;
    const esp_err_t err = esp_vfs_littlefs_register(&conf);
    if (err != ESP_OK) {
        xSemaphoreGive(mutex_);
        ESP_LOGW(kTag, "LittleFS mount failed (%s) on partition '%s'", esp_err_to_name(err),
                 partitionLabel_.c_str());
        return false;
    }
    mountGen_.fetch_add(1U, std::memory_order_release);
    mounted_.store(true, std::memory_order_release);
    xSemaphoreGive(mutex_);
    ESP_LOGI(kTag, "Mounted LittleFS at %s", mountPoint_.c_str());
    return true;
}

void Esp32InternalStorage::Unmount() {
    if (mutex_ == nullptr) {
        return;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return;
    }
    mounted_.store(false, std::memory_order_release);
    mountGen_.fetch_add(1U, std::memory_order_release);
    for (FILE* f : activeFiles_) {
        if (f != nullptr) {
            std::fclose(f);
        }
    }
    activeFiles_.clear();
    esp_vfs_littlefs_unregister(partitionLabel_.c_str());
    xSemaphoreGive(mutex_);
}

bool Esp32InternalStorage::BuildFullPath(const std::string& rel, std::string& outFull) const {
    if (!IsSafeRelativePath(rel)) {
        return false;
    }
    outFull = mountPoint_ + "/" + rel;
    return true;
}

StorageError Esp32InternalStorage::EnsureParentDirsLocked(const std::string& fullPath) const {
    std::string cur;
    for (std::size_t i = mountPoint_.size() + 1U; i < fullPath.size(); ++i) {
        if (fullPath[i] != '/') {
            continue;
        }
        cur = fullPath.substr(0U, i);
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

StorageError Esp32InternalStorage::ReadFile(const std::string& relative_path,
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

StorageError Esp32InternalStorage::ReadFileRange(const std::string& relative_path, uint64_t offset,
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

StorageError Esp32InternalStorage::WriteFileAtomic(const std::string& relative_path,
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

StorageError Esp32InternalStorage::OpenReadStream(const std::string& relative_path,
                                                  std::unique_ptr<IByteStream>& out_stream) const {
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
    out_stream.reset(new PosixReadStream(
        f, static_cast<uint64_t>(std::max<off_t>(0, st.st_size)), mutex_, mountGen_, openGen,
        activeFiles_));
    return StorageError::Ok;
}

StorageError Esp32InternalStorage::OpenAtomicWriteStream(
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
    out_stream.reset(new PosixAtomicWriteStream(f, tmp, full, mutex_, mountGen_, openGen,
                                                activeFiles_, /*unlinkOnEexist=*/false));
    return StorageError::Ok;
}

bool Esp32InternalStorage::Exists(const std::string& relative_path) const {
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

StorageError Esp32InternalStorage::RemoveFile(const std::string& relative_path) {
    std::string full;
    if (!BuildFullPath(relative_path, full)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    const int rc = unlink(full.c_str());
    const int err = (rc != 0) ? errno : 0;
    xSemaphoreGive(mutex_);
    return (rc == 0) ? StorageError::Ok : MapErrno(err);
}

StorageError Esp32InternalStorage::RenameFile(const std::string& from_relative_path,
                                              const std::string& to_relative_path) {
    std::string fromFull;
    std::string toFull;
    if (!BuildFullPath(from_relative_path, fromFull) || !BuildFullPath(to_relative_path, toFull)) {
        return StorageError::InvalidPath;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!mounted_.load(std::memory_order_acquire)) {
        xSemaphoreGive(mutex_);
        return StorageError::NotPresent;
    }
    const StorageError dirErr = EnsureParentDirsLocked(toFull);
    if (dirErr != StorageError::Ok) {
        xSemaphoreGive(mutex_);
        return dirErr;
    }
    const int rc = std::rename(fromFull.c_str(), toFull.c_str());
    const int err = (rc != 0) ? errno : 0;
    xSemaphoreGive(mutex_);
    return (rc == 0) ? StorageError::Ok : MapErrno(err);
}

StorageError Esp32InternalStorage::ListDirectory(const std::string& relative_path,
                                                 std::vector<StorageEntry>& out_entries) const {
    out_entries.clear();
    const std::string full = relative_path.empty() ? mountPoint_ : (mountPoint_ + "/" + relative_path);
    if (!relative_path.empty() && !IsSafeRelativePath(relative_path)) {
        return StorageError::InvalidPath;
    }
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
        const std::string entryRel = relative_path.empty() ? name : (relative_path + "/" + name);
        const std::string entryFull = full + "/" + name;
        struct stat st{};
        StorageEntry item{};
        item.name = name;
        item.relative_path = entryRel;
        if (stat(entryFull.c_str(), &st) == 0) {
            item.is_directory = S_ISDIR(st.st_mode);
            item.size_bytes = item.is_directory ? 0U : static_cast<uint64_t>(st.st_size);
        }
        out_entries.push_back(std::move(item));
    }
    closedir(dir);
    xSemaphoreGive(mutex_);
    return StorageError::Ok;
}

StorageError Esp32InternalStorage::EnsureDirectory(const std::string& relative_path) {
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
    const StorageError parentErr = EnsureParentDirsLocked(full + "/");
    xSemaphoreGive(mutex_);
    return parentErr;
}

StorageInfo Esp32InternalStorage::GetInfo() const {
    StorageInfo info{};
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const bool m = mounted_.load(std::memory_order_acquire);
    info.available = m;
    if (m) {
        size_t total = 0U;
        size_t used = 0U;
        if (esp_littlefs_info(partitionLabel_.c_str(), &total, &used) == ESP_OK) {
            info.total_bytes = static_cast<uint64_t>(total);
            info.used_bytes = static_cast<uint64_t>(used);
        }
    }
    xSemaphoreGive(mutex_);
    return info;
}

}  // namespace player::platform
