#pragma once

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "platform/IInternalStorage.hpp"

namespace player::platform::esp32_posix {

inline bool IsSafeRelativePath(const std::string& rel) {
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

inline StorageError MapErrno(int err) {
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

inline void UntrackFileLocked(std::vector<FILE*>& activeFiles, FILE* f) {
    if (f == nullptr) {
        return;
    }
    auto it = std::find(activeFiles.begin(), activeFiles.end(), f);
    if (it != activeFiles.end()) {
        activeFiles.erase(it);
    }
}

class PosixReadStream final : public IByteStream {
public:
    PosixReadStream(FILE* f, uint64_t size, SemaphoreHandle_t mutex,
                    const std::atomic<uint32_t>& gen, uint32_t openGen,
                    std::vector<FILE*>& activeFiles)
        : file_(f),
          size_(size),
          mutex_(mutex),
          gen_(gen),
          openGen_(openGen),
          activeFiles_(activeFiles) {}

    ~PosixReadStream() override {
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
        if (max_bytes == 0U) {
            xSemaphoreGive(mutex_);
            return StorageError::Ok;
        }
        errno = 0;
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
        errno = 0;
        const int rc = std::fseek(file_, static_cast<long>(offset), whence);
        const int err = (rc != 0) ? (errno != 0 ? errno : EIO) : 0;
        if (rc == 0) {
            const long p = std::ftell(file_);
            pos_.store((p >= 0) ? static_cast<uint64_t>(p) : 0U, std::memory_order_relaxed);
            out_pos = pos_.load(std::memory_order_relaxed);
        }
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

class PosixAtomicWriteStream final : public IAtomicWriteStream {
public:
    PosixAtomicWriteStream(FILE* f, std::string tmpPath, std::string finalPath,
                           SemaphoreHandle_t mutex, const std::atomic<uint32_t>& gen,
                           uint32_t openGen, std::vector<FILE*>& activeFiles,
                           bool unlinkOnEexist)
        : file_(f),
          tmpPath_(std::move(tmpPath)),
          finalPath_(std::move(finalPath)),
          mutex_(mutex),
          gen_(gen),
          openGen_(openGen),
          activeFiles_(activeFiles),
          unlinkOnEexist_(unlinkOnEexist) {}

    ~PosixAtomicWriteStream() override {
        if (!committed_ && !aborted_) {
            Abort();
        }
    }

    StorageError Write(const uint8_t* data, std::size_t size) override {
        if (aborted_ || committed_ || file_ == nullptr) {
            return StorageError::IoError;
        }
        xSemaphoreTake(mutex_, portMAX_DELAY);
        if (gen_.load(std::memory_order_acquire) != openGen_) {
            xSemaphoreGive(mutex_);
            return StorageError::NotPresent;
        }
        if (data == nullptr || size == 0U) {
            xSemaphoreGive(mutex_);
            return StorageError::Ok;
        }
        errno = 0;
        const std::size_t written = std::fwrite(data, 1U, size, file_);
        const int err = (written != size) ? (errno != 0 ? errno : EIO) : 0;
        xSemaphoreGive(mutex_);
        return (written == size) ? StorageError::Ok : MapErrno(err);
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
        errno = 0;
        if (std::fflush(file_) != 0) {
            ioErr = errno != 0 ? errno : EIO;
        }
        if (ioErr == 0) {
            errno = 0;
            if (fsync(fileno(file_)) != 0) {
                ioErr = errno != 0 ? errno : EIO;
            }
        }
        UntrackFileLocked(activeFiles_, file_);
        errno = 0;
        if (std::fclose(file_) != 0 && ioErr == 0) {
            ioErr = errno != 0 ? errno : EIO;
        }
        file_ = nullptr;
        if (ioErr != 0) {
            unlink(tmpPath_.c_str());
            xSemaphoreGive(mutex_);
            return MapErrno(ioErr);
        }
        // LittleFS rename() replaces atomically; FatFs rename() returns EEXIST when destination exists.
        errno = 0;
        int renRc = std::rename(tmpPath_.c_str(), finalPath_.c_str());
        int renErr = (renRc != 0) ? (errno != 0 ? errno : EIO) : 0;
        if (unlinkOnEexist_ && renRc != 0 && renErr == EEXIST) {
            unlink(finalPath_.c_str());
            errno = 0;
            renRc = std::rename(tmpPath_.c_str(), finalPath_.c_str());
            renErr = (renRc != 0) ? (errno != 0 ? errno : EIO) : 0;
        }
        if (renRc != 0) {
            unlink(tmpPath_.c_str());
        }
        xSemaphoreGive(mutex_);
        return (renRc == 0) ? StorageError::Ok : MapErrno(renErr);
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
            unlink(tmpPath_.c_str());
        }
        file_ = nullptr;
        xSemaphoreGive(mutex_);
    }

private:
    FILE* file_ = nullptr;
    std::string tmpPath_;
    std::string finalPath_;
    SemaphoreHandle_t mutex_ = nullptr;
    const std::atomic<uint32_t>& gen_;
    uint32_t openGen_ = 0U;
    std::vector<FILE*>& activeFiles_;
    bool unlinkOnEexist_ = false;
    bool committed_ = false;
    bool aborted_ = false;
};

}  // namespace player::platform::esp32_posix
