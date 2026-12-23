#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "domain/music/MusicTypes.hpp"
#include "platform/IAtomicWriteStream.hpp"
#include "platform/IByteStream.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/StorageTypes.hpp"

namespace player::platform {
class IRemovableStorage;
}

namespace player::core {

enum class IndexStatus {
    Ok,
    NotFound,
    Corrupted,
    IoError,
    NotPresent,
};

enum class SortOrder : uint8_t {
    Title = 0,
    Artist = 1,
    Album = 2,
    Genre = 3,
};

// Non-owning facade over IInternalStorage or IRemovableStorage so the streaming index writer
// and paged reader operate identically on microSD (.modern_player/index/) and test storage.
class IndexStorageRef {
public:
    explicit IndexStorageRef(platform::IInternalStorage& internal) : internal_(&internal) {}
    explicit IndexStorageRef(platform::IRemovableStorage& removable) : removable_(&removable) {}

    platform::StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                                    std::size_t maxBytes) const;
    platform::StorageError ReadFileRange(const std::string& path, uint64_t offset,
                                         std::vector<uint8_t>& out, std::size_t maxBytes) const;
    platform::StorageError OpenReadStream(const std::string& path,
                                          std::unique_ptr<platform::IByteStream>& out) const;
    platform::StorageError WriteFileAtomic(const std::string& path,
                                           const std::vector<uint8_t>& data) const;
    platform::StorageError OpenAtomicWriteStream(
        const std::string& path, std::unique_ptr<platform::IAtomicWriteStream>& out) const;
    platform::StorageError RemoveFile(const std::string& path) const;
    platform::StorageError EnsureDirectory(const std::string& path) const;
    platform::StorageInfo GetInfo() const;

private:
    platform::IInternalStorage* internal_ = nullptr;
    platform::IRemovableStorage* removable_ = nullptr;
};

// Disk-backed summary of one contiguous Artist, Album, or Genre slice inside music_by_*.ord.
struct GroupEntry {
    std::string name;
    std::string subtitle;  // Artist name for Album groups.
    std::string coverPath;
    std::string gifPath;
    uint32_t coverTrackId = 0;
    uint32_t firstOrdPos = 0;
    uint32_t trackCount = 0;
    bool hasCover = false;
    bool hasEmbeddedArt = false;
    bool hasGif = false;
};

// Metadata-only fingerprint of sdcard/Music/ used to skip ID3 rescan & sorting on boot.
struct LibraryDirStamp {
    uint32_t dirCount = 0;
    uint32_t mp3Count = 0;
    uint64_t totalSizeBytes = 0;
    uint64_t hash = 0;

    bool operator==(const LibraryDirStamp& o) const {
        return dirCount == o.dirCount && mp3Count == o.mp3Count &&
               totalSizeBytes == o.totalSizeBytes && hash == o.hash;
    }
    bool operator!=(const LibraryDirStamp& o) const { return !(*this == o); }
};

// Fast directory fingerprint walk using ListDirectory only (zero ID3 file opens).
platform::StorageError ComputeDirFingerprint(const platform::IRemovableStorage& sd,
                                             const std::string& musicRoot,
                                             LibraryDirStamp& out,
                                             std::size_t maxDepth = 8U);

// Streaming writer for the v2 random-access binary music index.
// Writes fixed 64-byte little-endian records + UTF-8 string pool in bounded 4 KB chunks
// so indexing 100,000 tracks uses < 20 KB RAM on ESP32-S3.
class LibraryIndexWriter {
public:
    static constexpr const char* kIndexDir = ".modern_player/index";
    static constexpr const char* kHeaderPath = ".modern_player/index/music_index.hdr";
    static constexpr const char* kRecordsPath = ".modern_player/index/music_records.bin";
    static constexpr const char* kStringsPath = ".modern_player/index/music_strings.bin";
    static constexpr const char* kStampPath = ".modern_player/index/music_index.stamp";
    static constexpr const char* kOrdPaths[4] = {
        ".modern_player/index/music_by_title.ord",
        ".modern_player/index/music_by_artist.ord",
        ".modern_player/index/music_by_album.ord",
        ".modern_player/index/music_by_genre.ord",
    };
    static constexpr const char* kGrpPaths[3] = {
        ".modern_player/index/music_groups_artist.bin",
        ".modern_player/index/music_groups_album.bin",
        ".modern_player/index/music_groups_genre.bin",
    };
    static constexpr std::size_t kGroupRecordBytes = 20U;

    // Legacy internal-flash paths cleaned up by ClearCache() during migration.
    static constexpr const char* kLegacyHeaderPath = "cache/music_index.hdr";
    static constexpr const char* kLegacyRecordsPath = "cache/music_records.bin";
    static constexpr const char* kLegacyStringsPath = "cache/music_strings.bin";
    static constexpr const char* kLegacyStampPath = "cache/music_index.stamp";
    static constexpr const char* kLegacyOrdPaths[4] = {
        "cache/music_by_title.ord",
        "cache/music_by_artist.ord",
        "cache/music_by_album.ord",
        "cache/music_by_genre.ord",
    };

    static constexpr uint32_t kSchemaVersion = 3U;
    static constexpr uint32_t kStampVersion = 1U;
    static constexpr std::size_t kRecordBytes = 72U;
    static constexpr std::size_t kHeaderBytes = 28U;
    static constexpr std::size_t kStampBytes = 36U;
    static constexpr std::size_t kMaxStringBytes = 1024U;
    static constexpr std::size_t kFlushChunkBytes = 4096U;
    static constexpr uint32_t kMaxIndexedTracks = 100000U;
#if defined(PLAYER_MAX_SCAN_TRACKS)
    static constexpr uint32_t kMaxScanTracks = PLAYER_MAX_SCAN_TRACKS;
#elif defined(ESP_PLATFORM)
    static constexpr uint32_t kMaxScanTracks = 20000U;
#else
    static constexpr uint32_t kMaxScanTracks = 100000U;
#endif

    explicit LibraryIndexWriter(platform::IInternalStorage& storage);
    explicit LibraryIndexWriter(platform::IRemovableStorage& storage);
    ~LibraryIndexWriter();

    LibraryIndexWriter(const LibraryIndexWriter&) = delete;
    LibraryIndexWriter& operator=(const LibraryIndexWriter&) = delete;

    platform::StorageError Begin();
    platform::StorageError Append(const Track& track);
    platform::StorageError Commit();
    void Abort();

    uint32_t Count() const { return count_; }

private:
    struct StrSpan {
        uint32_t offset = 0;
        uint16_t length = 0;
    };

    StrSpan AppendString(const std::string& value, bool dedupLast, std::string& lastVal,
                         StrSpan& lastSpan);
    platform::StorageError FlushRecordsIfNeeded(bool force);
    platform::StorageError FlushStringsIfNeeded(bool force);

    IndexStorageRef storage_;
    std::unique_ptr<platform::IAtomicWriteStream> recStream_;
    std::unique_ptr<platform::IAtomicWriteStream> strStream_;
    std::vector<uint8_t> recBuf_;
    std::vector<uint8_t> strBuf_;
    uint64_t recordsBytes_ = 0;
    uint64_t stringsBytes_ = 0;
    uint32_t count_ = 0;
    bool open_ = false;

    std::string lastArtist_;
    StrSpan lastArtistSpan_{};
    std::string lastAlbumArtist_;
    StrSpan lastAlbumArtistSpan_{};
    std::string lastAlbum_;
    StrSpan lastAlbumSpan_{};
    std::string lastGenre_;
    StrSpan lastGenreSpan_{};
    std::string lastCover_;
    StrSpan lastCoverSpan_{};
    std::string lastGif_;
    StrSpan lastGifSpan_{};
};

// Thread-safe paged random-access reader for the v2 binary music index (fixed 128-slot LRU),
// fast directory stamp check, and sorted uint32_t side-indices for Title/Artist/Album/Genre.
class LibraryIndexStore {
public:
    static constexpr std::size_t kLruCapacity = 128U;

    explicit LibraryIndexStore(platform::IInternalStorage& storage);
    explicit LibraryIndexStore(platform::IRemovableStorage& storage);

    IndexStatus Open();
    void Close();
    platform::StorageError Clear();

    bool IsOpen() const;
    uint32_t TrackCount() const;
    std::size_t CachedSlotCount() const;
    bool HasSortedOrder(SortOrder order) const;
    bool HasAllSortedOrders() const;
    bool HasAllGroupIndices() const;
    bool IsStampValid(const LibraryDirStamp& liveStamp) const;

    bool ReadTrackAt(uint32_t index, Track& out) const;
    bool ReadSortedTrackAt(SortOrder order, uint32_t sortedPos, Track& out) const;
    uint32_t GroupCount(SortOrder order) const;
    bool ReadGroupAt(SortOrder order, uint32_t groupIndex, GroupEntry& out) const;
    bool ReadGroupTrackAt(SortOrder order, uint32_t groupIndex, uint32_t trackOffset,
                          Track& out) const;
    bool ReadTrackSlice(uint32_t startIndex, uint32_t maxCount, std::vector<Track>& out) const;
    bool FindTrackById(uint32_t trackId, Track& out, uint32_t* outIndex = nullptr) const;

    static platform::StorageError SaveStamp(platform::IInternalStorage& storage,
                                            const LibraryDirStamp& stamp);
    static platform::StorageError SaveStamp(platform::IRemovableStorage& storage,
                                            const LibraryDirStamp& stamp);
    static bool LoadStamp(const IndexStorageRef& storage, LibraryDirStamp& out);
    static platform::StorageError BuildSortedIndices(platform::IInternalStorage& storage,
                                                     uint32_t trackCount);
    static platform::StorageError BuildSortedIndices(platform::IRemovableStorage& storage,
                                                     uint32_t trackCount);

private:
    struct LruSlot {
        uint32_t index = 0;
        uint64_t lastUseTick = 0;
        Track track{};
    };

    static platform::StorageError SaveStampImpl(const IndexStorageRef& storage,
                                                const LibraryDirStamp& stamp);
    static platform::StorageError BuildSortedIndicesImpl(const IndexStorageRef& storage,
                                                         uint32_t trackCount);

    bool ReadBytesAt(const std::string& path, platform::IByteStream* stream, uint64_t offset,
                     uint8_t* out, std::size_t len) const;
    bool ReadStringAt(uint32_t offset, uint16_t len, std::string& out) const;
    bool DecodeTrackRecord(const uint8_t* rec, Track& out) const;
    bool ReadTrackAtLocked(uint32_t index, Track& out) const;
    const Track* LookupLruLocked(uint32_t index) const;
    void InsertLruLocked(uint32_t index, const Track& track) const;

    IndexStorageRef storage_;
    mutable std::mutex ioMutex_;
    mutable std::unique_ptr<platform::IByteStream> recStream_;
    mutable std::unique_ptr<platform::IByteStream> strStream_;
    mutable std::array<std::unique_ptr<platform::IByteStream>, 4> ordStreams_{};
    mutable std::array<std::unique_ptr<platform::IByteStream>, 3> grpStreams_{};
    std::array<uint32_t, 3> grpCounts_{};
    LibraryDirStamp stamp_{};
    bool hasStamp_ = false;
    uint32_t count_ = 0;
    uint64_t recordsBytes_ = 0;
    uint64_t stringsBytes_ = 0;
    bool open_ = false;

    mutable uint64_t lruTick_ = 0;
    mutable std::vector<LruSlot> lru_;
};

}  // namespace player::core
