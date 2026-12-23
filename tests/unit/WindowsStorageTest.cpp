#include "WindowsInternalStorage.hpp"
#include "WindowsRemovableStorage.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace player::platform {
namespace {

namespace fs = std::filesystem;

std::atomic<uint64_t> g_dir_seq{0};

std::vector<uint8_t> ToBytes(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

std::string FromBytes(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

class TempDirGuard {
public:
    TempDirGuard() {
        const uint64_t id = g_dir_seq.fetch_add(1, std::memory_order_relaxed);
        path_ = fs::temp_directory_path() / ("modern_player_storage_test_" + std::to_string(id));
        std::error_code ec;
        fs::remove_all(path_, ec);
        fs::create_directories(path_, ec);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }

    const fs::path& Path() const { return path_; }

private:
    fs::path path_;
};

TEST(WindowsStorageTest, CreatesDefaultTwoTierDirectoryLayout) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    EXPECT_TRUE(fs::is_directory(tmp.Path() / "internal/app_data/workout"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "internal/app_data/music"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "internal/app_data/settings"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "internal/cache"));

    EXPECT_TRUE(fs::is_directory(tmp.Path() / "sdcard/Music"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "sdcard/Workouts/Imports"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "sdcard/Workouts/Exports"));
    EXPECT_TRUE(fs::is_directory(tmp.Path() / "sdcard/Playlists"));
}

TEST(WindowsStorageTest, AtomicWriteCreateAndOverwriteLeavesNoTempFiles) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");

    ASSERT_EQ(internal.WriteFileAtomic("app_data/settings/test.cfg", ToBytes("v=1\n")),
              StorageError::Ok);
    ASSERT_EQ(internal.WriteFileAtomic("app_data/settings/test.cfg", ToBytes("v=2\n")),
              StorageError::Ok);

    std::vector<uint8_t> read_back;
    ASSERT_EQ(internal.ReadFile("app_data/settings/test.cfg", read_back, 1024), StorageError::Ok);
    EXPECT_EQ(FromBytes(read_back), "v=2\n");

    std::vector<StorageEntry> entries;
    ASSERT_EQ(internal.ListDirectory("app_data/settings", entries), StorageError::Ok);
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0].name, "test.cfg");
}

TEST(WindowsStorageTest, MissingAndOversizedReadsReturnExpectedErrors) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");

    std::vector<uint8_t> out;
    EXPECT_EQ(internal.ReadFile("app_data/settings/missing.cfg", out, 1024),
              StorageError::NotFound);

    ASSERT_EQ(internal.WriteFileAtomic("app_data/settings/big.bin", std::vector<uint8_t>(256, 7)),
              StorageError::Ok);
    EXPECT_EQ(internal.ReadFile("app_data/settings/big.bin", out, 64), StorageError::TooLarge);
    EXPECT_TRUE(out.empty());
}

TEST(WindowsStorageTest, RejectsInvalidAndTraversalPaths) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");
    std::string embedded_null("a\0b", 3);

    const std::vector<std::string> bad_paths{
        "",
        "../x",
        "a/../../x",
        "..\\x",
        "/abs",
        "\\abs",
        "C:\\foo",
        "foo:bar",
        embedded_null,
    };

    std::vector<uint8_t> out;
    for (const std::string& p : bad_paths) {
        EXPECT_EQ(internal.ReadFile(p, out, 64), StorageError::InvalidPath) << "path=" << p;
        EXPECT_EQ(internal.WriteFileAtomic(p, ToBytes("x")), StorageError::InvalidPath)
            << "path=" << p;
        EXPECT_EQ(internal.RemoveFile(p), StorageError::InvalidPath) << "path=" << p;
    }
}

TEST(WindowsStorageTest, SdUnmountedReturnsNotPresentWhileInternalWorks) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    ASSERT_EQ(sd.WriteFileAtomic("Playlists/test.m3u", ToBytes("track.mp3")), StorageError::Ok);
    sd.SetMounted(false);

    EXPECT_FALSE(sd.GetInfo().available);
    EXPECT_STREQ(WindowsRemovableStorage::FormatHudStatus(sd.GetInfo()), "OUT");

    std::vector<uint8_t> out;
    std::vector<StorageEntry> entries;
    EXPECT_FALSE(sd.Exists("Playlists/test.m3u"));
    EXPECT_EQ(sd.ReadFile("Playlists/test.m3u", out, 128), StorageError::NotPresent);
    EXPECT_EQ(sd.WriteFileAtomic("Playlists/new.m3u", ToBytes("x")), StorageError::NotPresent);
    EXPECT_EQ(sd.ListDirectory("Playlists", entries), StorageError::NotPresent);
    EXPECT_EQ(sd.RemoveFile("Playlists/test.m3u"), StorageError::NotPresent);
    EXPECT_EQ(sd.EnsureDirectory("Playlists/Sub"), StorageError::NotPresent);

    EXPECT_EQ(internal.WriteFileAtomic("app_data/settings/ok.cfg", ToBytes("ok")),
              StorageError::Ok);
    EXPECT_EQ(internal.ReadFile("app_data/settings/ok.cfg", out, 64), StorageError::Ok);
    EXPECT_EQ(FromBytes(out), "ok");
}

TEST(WindowsStorageTest, SdReadOnlyAllowsReadsAndRejectsMutations) {
    TempDirGuard tmp;
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    ASSERT_EQ(sd.WriteFileAtomic("Playlists/a.m3u", ToBytes("hello")), StorageError::Ok);
    sd.SetReadOnly(true);
    EXPECT_STREQ(WindowsRemovableStorage::FormatHudStatus(sd.GetInfo()), "RO");

    std::vector<uint8_t> out;
    std::vector<StorageEntry> entries;
    EXPECT_EQ(sd.ReadFile("Playlists/a.m3u", out, 128), StorageError::Ok);
    EXPECT_EQ(FromBytes(out), "hello");
    EXPECT_EQ(sd.ListDirectory("Playlists", entries), StorageError::Ok);

    EXPECT_EQ(sd.WriteFileAtomic("Playlists/a.m3u", ToBytes("nope")), StorageError::ReadOnly);
    EXPECT_EQ(sd.RemoveFile("Playlists/a.m3u"), StorageError::ReadOnly);
    EXPECT_EQ(sd.EnsureDirectory("Playlists/NewDir"), StorageError::ReadOnly);
}

TEST(WindowsStorageTest, SimulatedFullRejectsWritesOnSdAndInternal) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    sd.SetSimulatedFull(true);
    EXPECT_STREQ(WindowsRemovableStorage::FormatHudStatus(sd.GetInfo()), "FULL");
    EXPECT_EQ(sd.WriteFileAtomic("Workouts/Exports/a.json", ToBytes("{}")),
              StorageError::StorageFull);

    sd.SetReadOnly(true);
    EXPECT_STREQ(WindowsRemovableStorage::FormatHudStatus(sd.GetInfo()), "RO/FULL");

    internal.SetSimulatedFull(true);
    EXPECT_EQ(internal.WriteFileAtomic("app_data/settings/s.cfg", ToBytes("k=v")),
              StorageError::StorageFull);
}

TEST(WindowsStorageTest, ReadFileRangeReadsSlicesAndHandlesEofAndUnmount) {
    TempDirGuard tmp;
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");
    ASSERT_EQ(sd.WriteFileAtomic("Music/sample.bin", ToBytes("0123456789ABCDEF")), StorageError::Ok);

    std::vector<uint8_t> out;
    ASSERT_EQ(sd.ReadFileRange("Music/sample.bin", 4, out, 6), StorageError::Ok);
    EXPECT_EQ(FromBytes(out), "456789");

    ASSERT_EQ(sd.ReadFileRange("Music/sample.bin", 12, out, 10), StorageError::Ok);
    EXPECT_EQ(FromBytes(out), "CDEF");

    ASSERT_EQ(sd.ReadFileRange("Music/sample.bin", 100, out, 8), StorageError::Ok);
    EXPECT_TRUE(out.empty());

    EXPECT_EQ(sd.ReadFileRange("Music/missing.bin", 0, out, 8), StorageError::NotFound);
    EXPECT_EQ(sd.ReadFileRange("../escape.bin", 0, out, 8), StorageError::InvalidPath);

    sd.SetMounted(false);
    EXPECT_EQ(sd.ReadFileRange("Music/sample.bin", 0, out, 4), StorageError::NotPresent);
}

TEST(WindowsStorageTest, OpenReadStreamCutsOffImmediatelyOnUnmount) {
    TempDirGuard tmp;
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");
    ASSERT_EQ(sd.WriteFileAtomic("Music/stream.bin", std::vector<uint8_t>(4096, 0x5A)),
              StorageError::Ok);

    std::unique_ptr<IByteStream> stream;
    ASSERT_EQ(sd.OpenReadStream("Music/stream.bin", stream), StorageError::Ok);
    ASSERT_NE(stream, nullptr);
    EXPECT_EQ(stream->Size(), 4096u);

    std::vector<uint8_t> chunk(64, 0);
    std::size_t read = 0;
    ASSERT_EQ(stream->Read(chunk.data(), chunk.size(), read), StorageError::Ok);
    EXPECT_EQ(read, 64u);
    EXPECT_EQ(stream->Tell(), 64u);

    // Even with remaining bytes inside the 16 KB read-ahead buffer, F5 unmount fails immediately.
    sd.SetMounted(false);
    EXPECT_EQ(stream->Read(chunk.data(), chunk.size(), read), StorageError::NotPresent);
    EXPECT_EQ(read, 0u);
    uint64_t pos = 0;
    EXPECT_EQ(stream->Seek(0, SeekOrigin::Set, pos), StorageError::NotPresent);
}

TEST(WindowsStorageTest, ChunkedAtomicWriteStreamCommitsAndAbortsCleanly) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");

    const std::string payload(10000U, 'Z');
    ASSERT_EQ(internal.WriteFileAtomic("app_data/logs/test.log", ToBytes(payload)),
              StorageError::Ok);

    std::unique_ptr<IAtomicWriteStream> writer;
    ASSERT_EQ(sd.OpenAtomicWriteStream("Logs/2026-12/22_14.log", writer), StorageError::Ok);
    ASSERT_NE(writer, nullptr);

    uint64_t offset = 0;
    std::vector<uint8_t> chunk;
    while (true) {
        ASSERT_EQ(internal.ReadFileRange("app_data/logs/test.log", offset, chunk, 4096U),
                  StorageError::Ok);
        if (chunk.empty()) {
            break;
        }
        ASSERT_EQ(writer->Write(chunk.data(), chunk.size()), StorageError::Ok);
        offset += chunk.size();
    }
    ASSERT_EQ(writer->Commit(), StorageError::Ok);

    std::vector<uint8_t> readBack;
    ASSERT_EQ(sd.ReadFile("Logs/2026-12/22_14.log", readBack, 16384U), StorageError::Ok);
    EXPECT_EQ(FromBytes(readBack), payload);

    // Abort mid-stream leaves no target or temp file behind.
    std::unique_ptr<IAtomicWriteStream> aborted;
    ASSERT_EQ(sd.OpenAtomicWriteStream("Logs/2026-12/aborted.log", aborted), StorageError::Ok);
    const std::vector<uint8_t> part = ToBytes("partial");
    ASSERT_EQ(aborted->Write(part.data(), part.size()), StorageError::Ok);
    aborted->Abort();
    EXPECT_FALSE(sd.Exists("Logs/2026-12/aborted.log"));
    std::vector<StorageEntry> entries;
    ASSERT_EQ(sd.ListDirectory("Logs/2026-12", entries), StorageError::Ok);
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0].name, "22_14.log");

    // Unmount mid-stream fails Write cleanly.
    std::unique_ptr<IAtomicWriteStream> cut;
    ASSERT_EQ(sd.OpenAtomicWriteStream("Logs/2026-12/cut.log", cut), StorageError::Ok);
    sd.SetMounted(false);
    EXPECT_EQ(cut->Write(part.data(), part.size()), StorageError::NotPresent);
}

TEST(WindowsStorageTest, ResolveDefaultStoragePrefersWorkspaceEvenWithEmptyExeSideStorage) {
    TempDirGuard tmp;
    const fs::path repo = tmp.Path() / "workspace";
    const fs::path exeDir = repo / "build" / "windows-release" / "simulator" / "desktop";
    fs::create_directories(repo / "device_storage" / "sdcard" / "Music");
    fs::create_directories(exeDir / "device_storage" / "sdcard" / "Music");

    {
        WindowsInternalStorage marker(repo / "device_storage" / "internal");
        ASSERT_EQ(marker.WriteFileAtomic("app_data/settings/settings.cfg", ToBytes("schema_version=1\n")),
                  StorageError::Ok);
    }
    WindowsInternalStorage repoCmake(repo);
    ASSERT_EQ(repoCmake.WriteFileAtomic("CMakeLists.txt", ToBytes("cmake_minimum_required(VERSION 3.20)\n")),
              StorageError::Ok);

    const fs::path resolved =
        LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot(exeDir, exeDir);
    EXPECT_EQ(fs::weakly_canonical(resolved), fs::weakly_canonical(repo / "device_storage"));
}

TEST(WindowsStorageTest, Utf8AndEmojiFilenamesListReadAndWriteCleanly) {
    TempDirGuard tmp;
    WindowsRemovableStorage sd(tmp.Path() / "sdcard");
    const std::string rel = u8"Music/test/Hanuman Chalisa \U0001F64F D\u00E9j\u00E0 Vu.mp3";
    ASSERT_EQ(sd.WriteFileAtomic(rel, ToBytes("ID3OK")), StorageError::Ok);

    std::vector<StorageEntry> entries;
    ASSERT_EQ(sd.ListDirectory("Music/test", entries), StorageError::Ok);
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0].relative_path, rel);

    std::vector<uint8_t> out;
    ASSERT_EQ(sd.ReadFile(entries[0].relative_path, out, 64U), StorageError::Ok);
    EXPECT_EQ(FromBytes(out), "ID3OK");
}

TEST(WindowsStorageTest, ResolveDefaultStorageFindsPopulatedStandaloneAndFreshWorkspace) {
    TempDirGuard tmp;
    const fs::path standalone = tmp.Path() / "portable";
    const fs::path exeSub = standalone / "bin";
    fs::create_directories(exeSub / "device_storage" / "sdcard" / "Music");
    {
        WindowsRemovableStorage sd(standalone / "device_storage" / "sdcard");
        ASSERT_EQ(sd.WriteFileAtomic("Music/song.mp3", ToBytes("mp3")), StorageError::Ok);
    }

    const fs::path foundStandalone =
        LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot(exeSub, exeSub);
    EXPECT_EQ(fs::weakly_canonical(foundStandalone),
              fs::weakly_canonical(standalone / "device_storage"));

    const fs::path freshRepo = tmp.Path() / "fresh";
    const fs::path freshExe = freshRepo / "build" / "simulator";
    fs::create_directories(freshExe);
    {
        WindowsInternalStorage cmakeWriter(freshRepo);
        ASSERT_EQ(cmakeWriter.WriteFileAtomic("CMakeLists.txt", ToBytes("# root\n")),
                  StorageError::Ok);
    }

    const fs::path foundFresh =
        LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot(freshExe, freshExe);
    EXPECT_EQ(fs::weakly_canonical(foundFresh),
              fs::weakly_canonical(freshRepo / "device_storage"));
}

TEST(WindowsStorageTest, RenameFileReplacesAndAllowsQuarantineWhenFull) {
    TempDirGuard tmp;
    WindowsInternalStorage internal(tmp.Path() / "internal");

    ASSERT_EQ(internal.RenameFile("app_data/workout/missing.json",
                                  "app_data/workout/missing.corrupt"),
              StorageError::NotFound);

    ASSERT_EQ(internal.WriteFileAtomic("app_data/workout/active_session.json", ToBytes("{bad")),
              StorageError::Ok);
    ASSERT_EQ(internal.WriteFileAtomic("app_data/workout/active_session.corrupt", ToBytes("old")),
              StorageError::Ok);

    // Must still succeed under simulated storage-full so corrupt quarantine works reliably.
    internal.SetSimulatedFull(true);
    ASSERT_EQ(internal.RenameFile("app_data/workout/active_session.json",
                                  "app_data/workout/active_session.corrupt"),
              StorageError::Ok);
    EXPECT_FALSE(internal.Exists("app_data/workout/active_session.json"));
    std::vector<uint8_t> quarantined;
    ASSERT_EQ(internal.ReadFile("app_data/workout/active_session.corrupt", quarantined, 64U),
              StorageError::Ok);
    EXPECT_EQ(FromBytes(quarantined), "{bad");
    internal.SetSimulatedFull(false);
}

}  // namespace
}  // namespace player::platform
