#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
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
};

enum class SortOrder : uint8_t {
    Title = 0,
    Artist = 1,
    Album = 2,
    Genre = 3,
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
    static constexpr const char* kHeaderPath = "cache/music_index.hdr";
    static constexpr const char* kRecordsPath = "cache/music_records.bin";
    static constexpr const char* kStringsPath = "cache/music_strings.bin";
    static constexpr const char* kStampPath = "cache/music_index.stamp";
    static constexpr const char* kOrdPaths[4] = {
        "cache/music_by_title.ord",
        "cache/music_by_artist.ord",
        "cache/music_by_album.ord",
        "cache/music_by_genre.ord",
    };
    static constexpr uint32_t kSchemaVersion = 2U;
    static constexpr uint32_t kStampVersion = 1U;
    static constexpr std::size_t kRecordBytes = 64U;
    static constexpr std::size_t kHeaderBytes = 28U;
    static constexpr std::size_t kStampBytes = 36U;
    static constexpr std::size_t kMaxStringBytes = 1024U;
    static constexpr std::size_t kFlushChunkBytes = 4096U;
    static constexpr uint32_t kMaxIndexedTracks = 100000U;

    explicit LibraryIndexWriter(platform::IInternalStorage& storage);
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

    platform::IInternalStorage& storage_;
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
    std::string lastAlbum_;
    StrSpan lastAlbumSpan_{};
    std::string lastGenre_;
    StrSpan lastGenreSpan_{};
    std::string lastCover_;
    StrSpan lastCoverSpan_{};
    std::string lastGif_;
    StrSpan lastGifSpan_{};
};

// Paged random-access reader for the v2 binary music index with a fixed 128-slot RAM LRU,
// fast directory stamp check, and sorted uint32_t side-indices for Title/Artist/Album/Genre.
class LibraryIndexStore {
public:
    static constexpr std::size_t kLruCapacity = 128U;

    explicit LibraryIndexStore(platform::IInternalStorage& storage);

    IndexStatus Open();
    void Close();
    platform::StorageError Clear();

    bool IsOpen() const { return open_; }
    uint32_t TrackCount() const { return count_; }
    std::size_t CachedSlotCount() const { return lru_.size(); }
    bool HasSortedOrder(SortOrder order) const;
    bool HasAllSortedOrders() const;
    bool IsStampValid(const LibraryDirStamp& liveStamp) const;

    bool ReadTrackAt(uint32_t index, Track& out);
    bool ReadSortedTrackAt(SortOrder order, uint32_t sortedPos, Track& out);
    bool ReadTrackSlice(uint32_t startIndex, uint32_t maxCount, std::vector<Track>& out);
    bool FindTrackById(uint32_t trackId, Track& out, uint32_t* outIndex = nullptr);

    static platform::StorageError SaveStamp(platform::IInternalStorage& storage,
                                            const LibraryDirStamp& stamp);
    static bool LoadStamp(platform::IInternalStorage& storage, LibraryDirStamp& out);
    static platform::StorageError BuildSortedIndices(platform::IInternalStorage& storage,
                                                     uint32_t trackCount);

private:
    struct LruSlot {
        uint32_t index = 0;
        uint64_t lastUseTick = 0;
        Track track{};
    };

    bool ReadBytesAt(const std::string& path, platform::IByteStream* stream, uint64_t offset,
                     uint8_t* out, std::size_t len) const;
    bool ReadStringAt(uint32_t offset, uint16_t len, std::string& out) const;
    bool DecodeTrackRecord(const uint8_t* rec, Track& out) const;
    const Track* LookupLru(uint32_t index);
    void InsertLru(uint32_t index, const Track& track);

    platform::IInternalStorage& storage_;
    std::unique_ptr<platform::IByteStream> recStream_;
    std::unique_ptr<platform::IByteStream> strStream_;
    std::array<std::unique_ptr<platform::IByteStream>, 4> ordStreams_{};
    LibraryDirStamp stamp_{};
    bool hasStamp_ = false;
    uint32_t count_ = 0;
    uint64_t recordsBytes_ = 0;
    uint64_t stringsBytes_ = 0;
    bool open_ = false;

    uint64_t lruTick_ = 0;
    std::vector<LruSlot> lru_;
};

}  // namespace player::core
