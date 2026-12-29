#include "application/logging/RotatingFileLogSink.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace player::core {

RotatingFileLogSink::RotatingFileLogSink(platform::IInternalStorage& internalStorage,
                                         ClockFn clockFn)
    : internalStorage_(internalStorage), clockFn_(std::move(clockFn)) {
    ramBuffer_.reserve(kRamBufferCapacity);
    internalStorage_.EnsureDirectory(kInternalRoot);
}

RotatingFileLogSink::~RotatingFileLogSink() {
    Flush();
}

void RotatingFileLogSink::MakeHourParts(const LogTimestamp& ts, std::string& outSubDir,
                                        std::string& outFileName) {
    char sub[32]{};
    char file[32]{};
    if (ts.hasWallClock) {
        std::snprintf(sub, sizeof(sub), "%04u-%02u", static_cast<unsigned>(ts.year),
                      static_cast<unsigned>(ts.month));
        std::snprintf(file, sizeof(file), "%02u_%02u.log", static_cast<unsigned>(ts.day),
                      static_cast<unsigned>(ts.hour));
    } else {
        std::snprintf(sub, sizeof(sub), "boot_%04u", static_cast<unsigned>(ts.bootSession));
        std::snprintf(file, sizeof(file), "h%02u.log", static_cast<unsigned>(ts.hour));
    }
    outSubDir = sub;
    outFileName = file;
}

std::string RotatingFileLogSink::HourKeyFor(const LogTimestamp& ts) {
    std::string sub;
    std::string file;
    MakeHourParts(ts, sub, file);
    return sub + "/" + file;
}

void RotatingFileLogSink::Write(const LogRecord& record) {
    std::lock_guard<std::mutex> lock(mutex_);
    RotateIfNeededLocked(record.timestamp);
    if (ramBuffer_.size() + record.formattedLine.size() > kRamBufferCapacity) {
        FlushLocked();
    }
    ramBuffer_ += record.formattedLine;
    if (ramBuffer_.size() >= kFlushThresholdBytes) {
        FlushLocked();
    }
}

void RotatingFileLogSink::Flush() {
    const LogTimestamp ts = clockFn_ ? clockFn_() : LogTimestamp{};
    std::lock_guard<std::mutex> lock(mutex_);
    RotateIfNeededLocked(ts);
    FlushLocked();
}

std::size_t RotatingFileLogSink::ClosedHourFileCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return CollectClosedFilesLocked().size();
}

std::size_t RotatingFileLogSink::ClearLogs() {
    std::lock_guard<std::mutex> exportLock(exportMutex_);
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t removed = 0;
    ramBuffer_.clear();
    if (internalStorage_.Exists(kActivePath) &&
        internalStorage_.RemoveFile(kActivePath) == platform::StorageError::Ok) {
        ++removed;
    }
    const std::vector<ClosedFileEntry> closed = CollectClosedFilesLocked();
    for (const auto& entry : closed) {
        if (internalStorage_.RemoveFile(entry.relativePath) == platform::StorageError::Ok) {
            ++removed;
        }
    }
    hasActiveHour_ = false;
    activeHourKey_.clear();
    activeSubDir_.clear();
    activeFileName_.clear();
    return removed;
}

void RotatingFileLogSink::RotateIfNeededLocked(const LogTimestamp& nowTs) {
    const std::string key = HourKeyFor(nowTs);
    if (!hasActiveHour_) {
        activeHourKey_ = key;
        MakeHourParts(nowTs, activeSubDir_, activeFileName_);
        hasActiveHour_ = true;
        return;
    }
    if (key == activeHourKey_) {
        return;
    }
    FlushLocked();
    SealActiveHourLocked(activeSubDir_, activeFileName_);
    activeHourKey_ = key;
    MakeHourParts(nowTs, activeSubDir_, activeFileName_);
}

void RotatingFileLogSink::FlushLocked() {
    if (ramBuffer_.empty()) {
        return;
    }
    std::vector<uint8_t> merged;
    if (internalStorage_.Exists(kActivePath)) {
        internalStorage_.ReadFile(kActivePath, merged, kMaxSingleLogBytes);
    }
    const std::size_t avail =
        merged.size() < kMaxSingleLogBytes ? (kMaxSingleLogBytes - merged.size()) : 0U;
    if (avail > 0U) {
        const std::size_t take = std::min(avail, ramBuffer_.size());
        merged.insert(merged.end(), ramBuffer_.begin(),
                      ramBuffer_.begin() + static_cast<std::ptrdiff_t>(take));
        internalStorage_.WriteFileAtomic(kActivePath, merged);
    }
    ramBuffer_.clear();
}

void RotatingFileLogSink::SealActiveHourLocked(const std::string& subDir,
                                               const std::string& fileName) {
    std::vector<uint8_t> bytes;
    if (internalStorage_.ReadFile(kActivePath, bytes, kMaxSingleLogBytes) !=
            platform::StorageError::Ok ||
        bytes.empty()) {
        internalStorage_.RemoveFile(kActivePath);
        return;
    }
    const std::string dirPath = std::string(kInternalRoot) + "/" + subDir;
    internalStorage_.EnsureDirectory(dirPath);
    const std::string closedPath = dirPath + "/" + fileName;
    if (internalStorage_.WriteFileAtomic(closedPath, bytes) == platform::StorageError::Ok) {
        internalStorage_.RemoveFile(kActivePath);
        PruneClosedFilesLocked();
    }
}

void RotatingFileLogSink::AppendSubDirFilesLocked(const std::string& subDirName,
                                                  std::vector<ClosedFileEntry>& out) const {
    const std::string subPath = std::string(kInternalRoot) + "/" + subDirName;
    std::vector<platform::StorageEntry> files;
    if (internalStorage_.ListDirectory(subPath, files) != platform::StorageError::Ok) {
        return;
    }
    for (const auto& f : files) {
        if (!f.is_directory) {
            out.push_back(ClosedFileEntry{subPath + "/" + f.name, subDirName, f.name, f.size_bytes});
        }
    }
}

std::vector<RotatingFileLogSink::ClosedFileEntry> RotatingFileLogSink::CollectClosedFilesLocked()
    const {
    std::vector<ClosedFileEntry> out;
    std::vector<platform::StorageEntry> topEntries;
    if (internalStorage_.ListDirectory(kInternalRoot, topEntries) != platform::StorageError::Ok) {
        return out;
    }
    for (const auto& dir : topEntries) {
        if (dir.is_directory) {
            AppendSubDirFilesLocked(dir.name, out);
        }
    }
    std::sort(out.begin(), out.end(), [](const ClosedFileEntry& a, const ClosedFileEntry& b) {
        return a.relativePath < b.relativePath;
    });
    return out;
}

void RotatingFileLogSink::SetAutoPrune(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    autoPrune_ = enabled;
}

bool RotatingFileLogSink::IsAutoPruneEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return autoPrune_;
}

void RotatingFileLogSink::PruneClosedFilesLocked() {
    if (!autoPrune_ || exportInProgress_) {
        return;
    }
    std::vector<ClosedFileEntry> files = CollectClosedFilesLocked();
    uint64_t totalBytes = 0;
    for (const auto& f : files) {
        totalBytes += f.sizeBytes;
    }
    std::size_t idx = 0;
    while (idx < files.size() &&
           (files.size() - idx > kMaxClosedFiles || totalBytes > kMaxTotalClosedBytes)) {
        internalStorage_.RemoveFile(files[idx].relativePath);
        totalBytes = totalBytes > files[idx].sizeBytes ? (totalBytes - files[idx].sizeBytes) : 0ULL;
        ++idx;
    }
}

platform::StorageError RotatingFileLogSink::CheckSdReady(
    const platform::IRemovableStorage& sdStorage) const {
    const platform::StorageInfo info = sdStorage.GetInfo();
    if (!info.available) {
        return platform::StorageError::NotPresent;
    }
    if (info.read_only) {
        return platform::StorageError::ReadOnly;
    }
    if (info.simulated_full) {
        return platform::StorageError::StorageFull;
    }
    return platform::StorageError::Ok;
}

platform::StorageError RotatingFileLogSink::CopyFileChunked(
    const ClosedFileEntry& entry, platform::IRemovableStorage& sdStorage, std::size_t chunkBytes,
    LogExportProgress& progress, const ProgressFn& onProgress) const {
    const std::string dstDir = std::string(kSdExportRoot) + "/" + entry.subDir;
    sdStorage.EnsureDirectory(dstDir);
    std::unique_ptr<platform::IAtomicWriteStream> writer;
    const platform::StorageError openErr =
        sdStorage.OpenAtomicWriteStream(dstDir + "/" + entry.fileName, writer);
    if (openErr != platform::StorageError::Ok) {
        return openErr;
    }

    uint64_t offset = 0;
    std::vector<uint8_t> chunk;
    while (true) {
        const platform::StorageError readErr =
            internalStorage_.ReadFileRange(entry.relativePath, offset, chunk, chunkBytes);
        if (readErr != platform::StorageError::Ok) {
            writer->Abort();
            return readErr;
        }
        if (chunk.empty()) {
            break;
        }
        const platform::StorageError writeErr = writer->Write(chunk.data(), chunk.size());
        if (writeErr != platform::StorageError::Ok) {
            writer->Abort();
            return writeErr;
        }
        offset += chunk.size();
        progress.doneBytes += chunk.size();
        ++progress.chunksCopied;
        if (onProgress) {
            onProgress(progress);
        }
    }
    return writer->Commit();
}

LogExportResult RotatingFileLogSink::ExportClosedHours(platform::IRemovableStorage& sdStorage,
                                                       ProgressFn onProgress,
                                                       std::size_t chunkBytes) {
    LogExportResult res;
    res.error = CheckSdReady(sdStorage);
    if (res.error != platform::StorageError::Ok) {
        return res;
    }
    const std::size_t safeChunk = std::max<std::size_t>(chunkBytes, 256U);
    std::lock_guard<std::mutex> exportLock(exportMutex_);
    const LogTimestamp ts = clockFn_ ? clockFn_() : LogTimestamp{};
    std::vector<ClosedFileEntry> closed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Seal any completed prior hour while leaving the active hour file untouched.
        RotateIfNeededLocked(ts);
        closed = CollectClosedFilesLocked();
        if (closed.empty()) {
            return res;
        }
        exportInProgress_ = true;
    }

    struct ExportFlagGuard {
        std::mutex& mutex;
        bool& flag;
        RotatingFileLogSink& self;
        ~ExportFlagGuard() {
            std::lock_guard<std::mutex> lock(mutex);
            flag = false;
            self.PruneClosedFilesLocked();
        }
    } exportGuard{mutex_, exportInProgress_, *this};

    LogExportProgress progress{};
    progress.totalFiles = closed.size();
    for (const auto& entry : closed) {
        progress.totalBytes += static_cast<std::size_t>(entry.sizeBytes);
    }

    for (const auto& entry : closed) {
        const platform::StorageError err =
            CopyFileChunked(entry, sdStorage, safeChunk, progress, onProgress);
        if (err != platform::StorageError::Ok) {
            res.error = err;
            res.chunksCopied = progress.chunksCopied;
            return res;
        }
        ++progress.doneFiles;
        ++res.exportedFiles;
        res.exportedBytes += entry.sizeBytes;
    }
    res.chunksCopied = progress.chunksCopied;
    return res;
}

}  // namespace player::core
