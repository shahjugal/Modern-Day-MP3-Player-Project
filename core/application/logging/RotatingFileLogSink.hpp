#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "application/logging/ILogSink.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/IRemovableStorage.hpp"
#include "platform/StorageTypes.hpp"

namespace player::core {

struct LogExportProgress {
    std::size_t doneBytes = 0;
    std::size_t totalBytes = 0;
    std::size_t doneFiles = 0;
    std::size_t totalFiles = 0;
    std::size_t chunksCopied = 0;
};

struct LogExportResult {
    platform::StorageError error = platform::StorageError::Ok;
    std::size_t exportedFiles = 0;
    uint64_t exportedBytes = 0;
    std::size_t chunksCopied = 0;
};

// Bounded two-tier hourly-rotating file log sink:
// - Stages entries in a fixed 16 KB RAM buffer (minimal flash wear / zero per-line disk writes).
// - Flushes active hour to IInternalStorage (app_data/logs/active.log).
// - Seals completed previous hours into immutable files (YYYY-MM/DD_HH.log or boot_XXXX/hXX.log).
// - Exports ONLY completed previous-hour files in bounded 4 KB chunks to IRemovableStorage.
class RotatingFileLogSink final : public ILogSink {
public:
    using ClockFn = std::function<LogTimestamp()>;
    using ProgressFn = std::function<void(const LogExportProgress&)>;

    static constexpr const char* kInternalRoot = "app_data/logs";
    static constexpr const char* kActivePath = "app_data/logs/active.log";
    static constexpr const char* kSdExportRoot = "Logs";
    static constexpr std::size_t kRamBufferCapacity = 16U * 1024U;
    static constexpr std::size_t kFlushThresholdBytes = 12U * 1024U;
    static constexpr std::size_t kMaxSingleLogBytes = 64U * 1024U;
    static constexpr std::size_t kMaxClosedFiles = 48U;
    static constexpr std::size_t kMaxTotalClosedBytes = 512U * 1024U;
    // 4 KB aligns with ESP32-S3 LittleFS block size and FAT32 512 B sectors (8 sectors/chunk),
    // keeping peak RAM tiny and each copy step non-blocking for the UI/watchdog.
    static constexpr std::size_t kCopyChunkBytes = 4096U;

    RotatingFileLogSink(platform::IInternalStorage& internalStorage, ClockFn clockFn);
    ~RotatingFileLogSink() override;

    RotatingFileLogSink(const RotatingFileLogSink&) = delete;
    RotatingFileLogSink& operator=(const RotatingFileLogSink&) = delete;

    const char* Name() const override { return "RotatingFile"; }
    void Write(const LogRecord& record) override;
    void Flush() override;

    std::size_t ClosedHourFileCount() const;
    std::size_t ClearLogs();
    void SetAutoPrune(bool enabled);
    bool IsAutoPruneEnabled() const;
    LogExportResult ExportClosedHours(platform::IRemovableStorage& sdStorage,
                                      ProgressFn onProgress = {},
                                      std::size_t chunkBytes = kCopyChunkBytes);

private:
    struct ClosedFileEntry {
        std::string relativePath;  // relative to IInternalStorage root
        std::string subDir;        // e.g. "2026-12" or "boot_0001"
        std::string fileName;      // e.g. "22_14.log" or "h00.log"
        uint64_t sizeBytes = 0;
    };

    static void MakeHourParts(const LogTimestamp& ts, std::string& outSubDir,
                              std::string& outFileName);
    static std::string HourKeyFor(const LogTimestamp& ts);

    void FlushLocked();
    void RotateIfNeededLocked(const LogTimestamp& nowTs);
    void SealActiveHourLocked(const std::string& subDir, const std::string& fileName);
    void PruneClosedFilesLocked();
    void AppendSubDirFilesLocked(const std::string& subDirName,
                                 std::vector<ClosedFileEntry>& out) const;
    std::vector<ClosedFileEntry> CollectClosedFilesLocked() const;
    platform::StorageError CheckSdReady(const platform::IRemovableStorage& sdStorage) const;
    platform::StorageError CopyFileChunked(const ClosedFileEntry& entry,
                                           platform::IRemovableStorage& sdStorage,
                                           std::size_t chunkBytes,
                                           LogExportProgress& progress,
                                           const ProgressFn& onProgress) const;

    platform::IInternalStorage& internalStorage_;
    ClockFn clockFn_;

    // Lock order: exportMutex_ -> mutex_ (prevents ClearLogs() deleting files mid-export).
    // Note: onProgress must not re-enter ExportClosedHours() or ClearLogs().
    // exportInProgress_ (guarded by mutex_) defers auto-pruning during active export without
    // blocking Write()/Flush() on slow SD I/O.
    mutable std::mutex exportMutex_;
    mutable std::mutex mutex_;
    std::string ramBuffer_;
    std::string activeHourKey_;
    std::string activeSubDir_;
    std::string activeFileName_;
    bool hasActiveHour_ = false;
    bool autoPrune_ = true;
    bool exportInProgress_ = false;
};

}  // namespace player::core
