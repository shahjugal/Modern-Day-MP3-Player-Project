#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/IRemovableStorage.hpp"

namespace {

using player::core::ILogSink;
using player::core::LogCapture;
using player::core::LogCaptureLevel;
using player::core::LogExportProgress;
using player::core::LogExportResult;
using player::core::LogLevel;
using player::core::LogRecord;
using player::core::LogTimestamp;
using player::core::RotatingFileLogSink;
using player::platform::StorageEntry;
using player::platform::StorageError;
using player::platform::StorageInfo;

class SpySink final : public ILogSink {
public:
    explicit SpySink(const char* name) : name_(name) {}
    const char* Name() const override { return name_; }
    void Write(const LogRecord& record) override { lines.push_back(record.formattedLine); }
    std::vector<std::string> lines;

private:
    const char* name_;
};

class MemoryStorage {
public:
    StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                          std::size_t maxBytes) const {
        if (!mounted) {
            return StorageError::NotPresent;
        }
        auto it = files.find(path);
        if (it == files.end()) {
            return StorageError::NotFound;
        }
        if (it->second.size() > maxBytes) {
            return StorageError::TooLarge;
        }
        out = it->second;
        return StorageError::Ok;
    }

    StorageError WriteFileAtomic(const std::string& path, const std::vector<uint8_t>& data) {
        if (!mounted) {
            return StorageError::NotPresent;
        }
        if (readOnly) {
            return StorageError::ReadOnly;
        }
        if (full) {
            return StorageError::StorageFull;
        }
        files[path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& path) const {
        return mounted && files.find(path) != files.end();
    }

    StorageError RemoveFile(const std::string& path) {
        if (!mounted) {
            return StorageError::NotPresent;
        }
        if (readOnly) {
            return StorageError::ReadOnly;
        }
        files.erase(path);
        return StorageError::Ok;
    }

    StorageError ListDirectory(const std::string& dir, std::vector<StorageEntry>& out) const {
        out.clear();
        if (!mounted) {
            return StorageError::NotPresent;
        }
        const std::string prefix = dir.empty() ? "" : (dir + "/");
        std::map<std::string, StorageEntry> unique;
        for (const auto& kv : files) {
            if (kv.first.rfind(prefix, 0) != 0) {
                continue;
            }
            const std::string rest = kv.first.substr(prefix.size());
            const std::size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                unique[rest] = StorageEntry{rest, kv.first, false, kv.second.size()};
            } else {
                const std::string sub = rest.substr(0, slash);
                unique[sub] = StorageEntry{sub, prefix + sub, true, 0};
            }
        }
        for (const auto& kv : unique) {
            out.push_back(kv.second);
        }
        return StorageError::Ok;
    }

    StorageInfo GetInfo() const {
        return StorageInfo{mounted, readOnly, full, 16ULL * 1024ULL * 1024ULL, 0ULL};
    }

    std::map<std::string, std::vector<uint8_t>> files;
    bool mounted = true;
    bool readOnly = false;
    bool full = false;
};

class MemInternal final : public player::platform::IInternalStorage {
public:
    StorageError ReadFile(const std::string& p, std::vector<uint8_t>& o,
                          std::size_t m) const override {
        return store.ReadFile(p, o, m);
    }
    StorageError WriteFileAtomic(const std::string& p, const std::vector<uint8_t>& d) override {
        return store.WriteFileAtomic(p, d);
    }
    bool Exists(const std::string& p) const override { return store.Exists(p); }
    StorageError RemoveFile(const std::string& p) override { return store.RemoveFile(p); }
    StorageError ListDirectory(const std::string& p,
                               std::vector<StorageEntry>& o) const override {
        return store.ListDirectory(p, o);
    }
    StorageError EnsureDirectory(const std::string&) override { return StorageError::Ok; }
    StorageInfo GetInfo() const override { return store.GetInfo(); }
    MemoryStorage store;
};

class MemSd final : public player::platform::IRemovableStorage {
public:
    StorageError ReadFile(const std::string& p, std::vector<uint8_t>& o,
                          std::size_t m) const override {
        return store.ReadFile(p, o, m);
    }
    StorageError ReadFileRange(const std::string&, uint64_t, std::vector<uint8_t>&,
                               std::size_t) const override {
        return StorageError::NotFound;
    }
    StorageError OpenReadStream(const std::string&,
                                std::unique_ptr<player::platform::IByteStream>&) const override {
        return StorageError::NotFound;
    }
    StorageError WriteFileAtomic(const std::string& p, const std::vector<uint8_t>& d) override {
        return store.WriteFileAtomic(p, d);
    }
    bool Exists(const std::string& p) const override { return store.Exists(p); }
    StorageError RemoveFile(const std::string& p) override { return store.RemoveFile(p); }
    StorageError ListDirectory(const std::string& p,
                               std::vector<StorageEntry>& o) const override {
        return store.ListDirectory(p, o);
    }
    StorageError EnsureDirectory(const std::string&) override { return StorageError::Ok; }
    StorageInfo GetInfo() const override { return store.GetInfo(); }
    MemoryStorage store;
};

TEST(LogCaptureTest, FormatsLinesWithTimestampLevelAndSourceAndFansOutToMultipleSinks) {
    LogTimestamp now{true, 2026, 12, 22, 14, 34, 58, 1};
    LogCapture logs([&now]() { return now; });
    SpySink console("Console");
    SpySink mirror("Mirror");
    logs.AddSink(&console);
    logs.AddSink(&mirror);

    logs.Info("Logs.Export", "Started copy");
    now.hasWallClock = false;
    now.bootSession = 7;
    now.hour = 0;
    now.minute = 5;
    now.second = 12;
    logs.Warn("Music.Rescan", "Empty folder");

    ASSERT_EQ(console.lines.size(), 2u);
    ASSERT_EQ(mirror.lines.size(), 2u);
    EXPECT_EQ(console.lines[0], "[2026-12-22 14:34:58] [INFO] [Logs.Export] Started copy\n");
    EXPECT_EQ(console.lines[1], "[b0007 00:05:12] [WARN] [Music.Rescan] Empty folder\n");
    EXPECT_EQ(mirror.lines, console.lines);
}

TEST(LogCaptureTest, FiltersEntriesAccordingToConfiguredCaptureLevel) {
    LogTimestamp now{true, 2026, 12, 22, 14, 0, 0, 1};
    LogCapture logs([&now]() { return now; });
    SpySink spy("Spy");
    logs.AddSink(&spy);

    logs.SetCaptureLevel(LogCaptureLevel::None);
    logs.Info("A.B", "i");
    logs.Warn("A.B", "w");
    logs.Error("A.B", "e");
    EXPECT_EQ(spy.lines.size(), 0u);

    logs.SetCaptureLevel(LogCaptureLevel::Error);
    logs.Info("A.B", "i");
    logs.Warn("A.B", "w");
    logs.Error("A.B", "e");
    EXPECT_EQ(spy.lines.size(), 1u);

    logs.SetCaptureLevel(LogCaptureLevel::Warn);
    logs.Info("A.B", "i");
    logs.Warn("A.B", "w");
    logs.Error("A.B", "e");
    EXPECT_EQ(spy.lines.size(), 3u);

    logs.SetCaptureLevel(LogCaptureLevel::Info);
    logs.Info("A.B", "i");
    EXPECT_EQ(spy.lines.size(), 4u);
}

TEST(LogCaptureTest, RotatesHourlyAndExportsOnlyCompletedPreviousHoursInChunks) {
    MemInternal internal;
    MemSd sd;
    LogTimestamp now{true, 2026, 12, 22, 13, 10, 0, 1};
    RotatingFileLogSink fileSink(internal, [&now]() { return now; });
    SpySink console("Console");

    LogCapture logs([&now]() { return now; });
    logs.AddSink(&fileSink);
    logs.AddSink(&console);

    // Emit enough lines (> 10 KB) so 4 KB chunked export crosses multiple chunks.
    const std::string payload(100U, 'x');
    for (int i = 0; i < 90; ++i) {
        logs.Info("App.Loop", payload);
    }
    EXPECT_EQ(console.lines.size(), 90u);
    EXPECT_EQ(fileSink.ClosedHourFileCount(), 0u);

    // Advance into hour 14 -> hour 13 seals into closed file.
    now.hour = 14;
    now.minute = 5;
    logs.Warn("Music.Scan", "Hour 14 active");
    logs.Flush();

    EXPECT_EQ(fileSink.ClosedHourFileCount(), 1u);
    EXPECT_TRUE(internal.Exists("app_data/logs/2026-12/22_13.log"));
    EXPECT_TRUE(internal.Exists("app_data/logs/active.log"));

    std::vector<LogExportProgress> steps;
    const LogExportResult res = fileSink.ExportClosedHours(
        sd, [&steps](const LogExportProgress& p) { steps.push_back(p); },
        RotatingFileLogSink::kCopyChunkBytes);
    EXPECT_EQ(res.error, StorageError::Ok);
    EXPECT_EQ(res.exportedFiles, 1u);
    EXPECT_GE(res.chunksCopied, 3u);
    EXPECT_TRUE(sd.Exists("Logs/2026-12/22_13.log"));
    EXPECT_FALSE(sd.Exists("Logs/2026-12/22_14.log"));
    EXPECT_FALSE(sd.Exists("Logs/active.log"));
    EXPECT_EQ(sd.store.files["Logs/2026-12/22_13.log"],
              internal.store.files["app_data/logs/2026-12/22_13.log"]);
    ASSERT_FALSE(steps.empty());
    EXPECT_EQ(steps.back().doneBytes, steps.back().totalBytes);

    // ClearLogs removes both active.log and closed-hour files cleanly.
    EXPECT_EQ(fileSink.ClearLogs(), 2u);
    EXPECT_EQ(fileSink.ClosedHourFileCount(), 0u);
    EXPECT_FALSE(internal.Exists("app_data/logs/active.log"));
    EXPECT_FALSE(internal.Exists("app_data/logs/2026-12/22_13.log"));
    EXPECT_EQ(fileSink.ClearLogs(), 0u);
}

TEST(LogCaptureTest, UsesBootSessionFallbackWhenClockUnsyncedAndHandlesSdFaults) {
    MemInternal internal;
    MemSd sd;
    LogTimestamp now{false, 1970, 1, 1, 0, 5, 0, 7};
    RotatingFileLogSink fileSink(internal, [&now]() { return now; });
    LogCapture logs([&now]() { return now; });
    logs.AddSink(&fileSink);

    logs.Info("Sys.Boot", "First boot hour");
    now.hour = 1;
    logs.Info("Sys.Boot", "Second boot hour");
    EXPECT_TRUE(internal.Exists("app_data/logs/boot_0007/h00.log"));

    sd.store.mounted = false;
    EXPECT_EQ(fileSink.ExportClosedHours(sd).error, StorageError::NotPresent);
    sd.store.mounted = true;
    sd.store.readOnly = true;
    EXPECT_EQ(fileSink.ExportClosedHours(sd).error, StorageError::ReadOnly);
    sd.store.readOnly = false;
    sd.store.full = true;
    EXPECT_EQ(fileSink.ExportClosedHours(sd).error, StorageError::StorageFull);
}

TEST(LogCaptureTest, PrunesOldestClosedHoursPastCountCap) {
    MemInternal internal;
    LogTimestamp now{false, 1970, 1, 1, 0, 0, 0, 1};
    RotatingFileLogSink fileSink(internal, [&now]() { return now; });
    LogCapture logs([&now]() { return now; });
    logs.AddSink(&fileSink);

    for (uint32_t i = 0; i < 55; ++i) {
        now.bootSession = 1 + (i / 24);
        now.hour = static_cast<uint8_t>(i % 24);
        logs.Info("T.Run", "entry");
    }
    EXPECT_LE(fileSink.ClosedHourFileCount(), RotatingFileLogSink::kMaxClosedFiles);
}

}  // namespace
