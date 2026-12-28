#include "application/music/LibraryIndexInternal.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#include "platform/IRemovableStorage.hpp"

namespace player::core {
using namespace lib_idx;

// ---------------------------------------------------------------------------
// LibraryIndexStore
// ---------------------------------------------------------------------------

LibraryIndexStore::LibraryIndexStore(platform::IInternalStorage& storage) : storage_(storage) {
    lru_.reserve(kLruCapacity);
}

LibraryIndexStore::LibraryIndexStore(platform::IRemovableStorage& storage) : storage_(storage) {
    lru_.reserve(kLruCapacity);
}

platform::StorageError LibraryIndexStore::SaveStamp(platform::IInternalStorage& storage,
                                                    const LibraryDirStamp& stamp) {
    return SaveStampImpl(IndexStorageRef(storage), stamp);
}

platform::StorageError LibraryIndexStore::SaveStamp(platform::IRemovableStorage& storage,
                                                    const LibraryDirStamp& stamp) {
    return SaveStampImpl(IndexStorageRef(storage), stamp);
}

platform::StorageError LibraryIndexStore::SaveStampImpl(const IndexStorageRef& storage,
                                                        const LibraryDirStamp& stamp) {
    const platform::StorageError dirErr = storage.EnsureDirectory(LibraryIndexWriter::kIndexDir);
    if (dirErr != platform::StorageError::Ok) {
        return dirErr;
    }
    std::vector<uint8_t> buf(LibraryIndexWriter::kStampBytes, 0U);
    std::copy(kStampMagic.begin(), kStampMagic.end(), buf.begin());
    PutLe32(buf.data() + 4, LibraryIndexWriter::kStampVersion);
    PutLe32(buf.data() + 8, stamp.dirCount);
    PutLe32(buf.data() + 12, stamp.mp3Count);
    PutLe64(buf.data() + 16, stamp.totalSizeBytes);
    PutLe64(buf.data() + 24, stamp.hash);
    PutLe32(buf.data() + 32, Fnv1a(buf.data(), 32U));
    return storage.WriteFileAtomic(LibraryIndexWriter::kStampPath, buf);
}

bool LibraryIndexStore::LoadStamp(const IndexStorageRef& storage, LibraryDirStamp& out) {
    std::vector<uint8_t> buf;
    if (storage.ReadFile(LibraryIndexWriter::kStampPath, buf, LibraryIndexWriter::kStampBytes) !=
            platform::StorageError::Ok ||
        buf.size() != LibraryIndexWriter::kStampBytes ||
        !std::equal(kStampMagic.begin(), kStampMagic.end(), buf.begin())) {
        return false;
    }
    if (GetLe32(buf.data() + 4) != LibraryIndexWriter::kStampVersion ||
        GetLe32(buf.data() + 32) != Fnv1a(buf.data(), 32U)) {
        return false;
    }
    out.dirCount = GetLe32(buf.data() + 8);
    out.mp3Count = GetLe32(buf.data() + 12);
    out.totalSizeBytes = GetLe64(buf.data() + 16);
    out.hash = GetLe64(buf.data() + 24);
    return true;
}

platform::StorageError LibraryIndexStore::BuildSortedIndices(platform::IInternalStorage& storage,
                                                             uint32_t trackCount) {
    return BuildSortedIndicesImpl(IndexStorageRef(storage), trackCount);
}

platform::StorageError LibraryIndexStore::BuildSortedIndices(platform::IRemovableStorage& storage,
                                                             uint32_t trackCount) {
    return BuildSortedIndicesImpl(IndexStorageRef(storage), trackCount);
}

platform::StorageError LibraryIndexStore::BuildSortedIndicesImpl(const IndexStorageRef& storage,
                                                                 uint32_t trackCount) {
    std::unique_ptr<platform::IByteStream> recStream;
    std::unique_ptr<platform::IByteStream> strStream;
    if (storage.OpenReadStream(LibraryIndexWriter::kRecordsPath, recStream) !=
            platform::StorageError::Ok ||
        recStream == nullptr ||
        storage.OpenReadStream(LibraryIndexWriter::kStringsPath, strStream) !=
            platform::StorageError::Ok ||
        strStream == nullptr) {
        return platform::StorageError::IoError;
    }
    for (uint8_t o = 0; o < 4U; ++o) {
        const auto order = static_cast<SortOrder>(o);
        platform::StorageError err =
            BuildSingleSortedIndex(storage, *recStream, *strStream, trackCount, order);
        if (err == platform::StorageError::Ok && o > 0U) {
            err = BuildSingleGroupIndex(storage, *recStream, *strStream, trackCount, order);
        }
        if (err != platform::StorageError::Ok) {
            return err;
        }
    }
    return platform::StorageError::Ok;
}

IndexStatus LibraryIndexStore::Open() {
    std::lock_guard<std::mutex> lock(ioMutex_);
    recStream_.reset();
    strStream_.reset();
    for (auto& os : ordStreams_) {
        os.reset();
    }
    for (auto& gs : grpStreams_) {
        gs.reset();
    }
    grpCounts_.fill(0U);
    lru_.clear();
    hasStamp_ = false;
    stamp_ = LibraryDirStamp{};
    count_ = 0;
    recordsBytes_ = 0;
    stringsBytes_ = 0;
    open_ = false;

    std::vector<uint8_t> hdr;
    const platform::StorageError err =
        storage_.ReadFile(LibraryIndexWriter::kHeaderPath, hdr, LibraryIndexWriter::kHeaderBytes);
    if (err == platform::StorageError::NotPresent) {
        return IndexStatus::NotPresent;
    }
    if (err == platform::StorageError::NotFound) {
        return IndexStatus::NotFound;
    }
    if (err != platform::StorageError::Ok) {
        return IndexStatus::IoError;
    }
    if (hdr.size() != LibraryIndexWriter::kHeaderBytes ||
        !std::equal(kMagicV2.begin(), kMagicV2.end(), hdr.begin())) {
        return IndexStatus::Corrupted;
    }
    const uint32_t version = GetLe32(hdr.data() + 4);
    const uint32_t count = GetLe32(hdr.data() + 8);
    const uint64_t recBytes = GetLe64(hdr.data() + 12);
    const uint64_t strBytes = GetLe32(hdr.data() + 20);
    const uint32_t storedSum = GetLe32(hdr.data() + 24);
    if (version != LibraryIndexWriter::kSchemaVersion ||
        count > LibraryIndexWriter::kMaxIndexedTracks ||
        recBytes != static_cast<uint64_t>(count) * LibraryIndexWriter::kRecordBytes ||
        storedSum != Fnv1a(hdr.data(), 24U)) {
        return IndexStatus::Corrupted;
    }
    if (storage_.OpenReadStream(LibraryIndexWriter::kRecordsPath, recStream_) !=
            platform::StorageError::Ok ||
        recStream_ == nullptr || recStream_->Size() != recBytes) {
        recStream_.reset();
        return IndexStatus::Corrupted;
    }
    if (storage_.OpenReadStream(LibraryIndexWriter::kStringsPath, strStream_) !=
            platform::StorageError::Ok ||
        strStream_ == nullptr || strStream_->Size() != strBytes) {
        recStream_.reset();
        strStream_.reset();
        return IndexStatus::Corrupted;
    }
    const uint64_t expectedOrdBytes = static_cast<uint64_t>(count) * sizeof(uint32_t);
    for (std::size_t i = 0; i < 4U; ++i) {
        std::unique_ptr<platform::IByteStream> os;
        if (storage_.OpenReadStream(LibraryIndexWriter::kOrdPaths[i], os) ==
                platform::StorageError::Ok &&
            os != nullptr && os->Size() == expectedOrdBytes) {
            ordStreams_[i] = std::move(os);
        }
    }
    for (std::size_t g = 0; g < 3U; ++g) {
        std::unique_ptr<platform::IByteStream> gs;
        if (storage_.OpenReadStream(LibraryIndexWriter::kGrpPaths[g], gs) ==
                platform::StorageError::Ok &&
            gs != nullptr && (gs->Size() % LibraryIndexWriter::kGroupRecordBytes) == 0ULL) {
            grpCounts_[g] =
                static_cast<uint32_t>(gs->Size() / LibraryIndexWriter::kGroupRecordBytes);
            grpStreams_[g] = std::move(gs);
        }
    }
    hasStamp_ = LoadStamp(storage_, stamp_);
    count_ = count;
    recordsBytes_ = recBytes;
    stringsBytes_ = strBytes;
    open_ = true;
    return IndexStatus::Ok;
}

void LibraryIndexStore::Close() {
    std::lock_guard<std::mutex> lock(ioMutex_);
    recStream_.reset();
    strStream_.reset();
    for (auto& os : ordStreams_) {
        os.reset();
    }
    for (auto& gs : grpStreams_) {
        gs.reset();
    }
    grpCounts_.fill(0U);
    lru_.clear();
    hasStamp_ = false;
    stamp_ = LibraryDirStamp{};
    count_ = 0;
    recordsBytes_ = 0;
    stringsBytes_ = 0;
    open_ = false;
}

platform::StorageError LibraryIndexStore::Clear() {
    Close();
    storage_.RemoveFile(LibraryIndexWriter::kHeaderPath);
    storage_.RemoveFile(LibraryIndexWriter::kRecordsPath);
    storage_.RemoveFile(LibraryIndexWriter::kStampPath);
    for (const char* ordPath : LibraryIndexWriter::kOrdPaths) {
        storage_.RemoveFile(ordPath);
    }
    for (const char* grpPath : LibraryIndexWriter::kGrpPaths) {
        storage_.RemoveFile(grpPath);
    }
    return storage_.RemoveFile(LibraryIndexWriter::kStringsPath);
}

bool LibraryIndexStore::IsOpen() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return open_;
}

uint32_t LibraryIndexStore::TrackCount() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return count_;
}

std::size_t LibraryIndexStore::CachedSlotCount() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return lru_.size();
}

bool LibraryIndexStore::HasSortedOrder(SortOrder order) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return open_ && ordStreams_[static_cast<std::size_t>(order)] != nullptr;
}

bool LibraryIndexStore::HasAllSortedOrders() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_) {
        return false;
    }
    for (const auto& os : ordStreams_) {
        if (os == nullptr) {
            return false;
        }
    }
    return true;
}

bool LibraryIndexStore::HasAllGroupIndices() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_) {
        return false;
    }
    for (const auto& gs : grpStreams_) {
        if (gs == nullptr) {
            return false;
        }
    }
    return true;
}

bool LibraryIndexStore::IsStampValid(const LibraryDirStamp& liveStamp) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return open_ && hasStamp_ && stamp_ == liveStamp;
}

bool LibraryIndexStore::ReadBytesAt(const std::string& path, platform::IByteStream* stream,
                                    uint64_t offset, uint8_t* out, std::size_t len) const {
    if (len == 0U) {
        return true;
    }
    if (stream != nullptr) {
        uint64_t pos = 0;
        std::size_t got = 0;
        return stream->Seek(static_cast<int64_t>(offset), platform::SeekOrigin::Set, pos) ==
                   platform::StorageError::Ok &&
               stream->Read(out, len, got) == platform::StorageError::Ok && got == len;
    }
    std::vector<uint8_t> tmp;
    if (storage_.ReadFileRange(path, offset, tmp, len) != platform::StorageError::Ok ||
        tmp.size() != len) {
        return false;
    }
    std::memcpy(out, tmp.data(), len);
    return true;
}

bool LibraryIndexStore::ReadStringAt(uint32_t offset, uint16_t len, std::string& out) const {
    if (len == 0U) {
        out.clear();
        return true;
    }
    if (len > LibraryIndexWriter::kMaxStringBytes ||
        static_cast<uint64_t>(offset) + len > stringsBytes_) {
        return false;
    }
    out.resize(len);
    return ReadBytesAt(LibraryIndexWriter::kStringsPath, strStream_.get(), offset,
                       reinterpret_cast<uint8_t*>(&out[0]), len);
}

bool LibraryIndexStore::DecodeTrackRecord(const uint8_t* rec, Track& out) const {
    out.id = GetLe32(rec + 0);
    const bool ok =
        out.id != 0U && ReadStringAt(GetLe32(rec + 4), GetLe16(rec + 8), out.relative_path) &&
        !out.relative_path.empty() && ReadStringAt(GetLe32(rec + 10), GetLe16(rec + 14), out.title) &&
        ReadStringAt(GetLe32(rec + 16), GetLe16(rec + 20), out.artist) &&
        ReadStringAt(GetLe32(rec + 22), GetLe16(rec + 26), out.album) &&
        ReadStringAt(GetLe32(rec + 28), GetLe16(rec + 32), out.genre) &&
        ReadStringAt(GetLe32(rec + 34), GetLe16(rec + 38), out.cover_path) &&
        ReadStringAt(GetLe32(rec + 40), GetLe16(rec + 44), out.gif_path);
    if (!ok) {
        return false;
    }
    out.track_number = GetLe16(rec + 46);
    out.year = GetLe16(rec + 48);
    out.duration_ms = GetLe32(rec + 50);
    out.file_size_bytes = GetLe64(rec + 54);
    out.has_embedded_art = (rec[62] & 1U) != 0U;
    if (!ReadStringAt(GetLe32(rec + 64), GetLe16(rec + 68), out.album_artist)) {
        return false;
    }
    if (out.album_artist.empty()) {
        out.album_artist = out.artist;
    }
    out.rating = 0;
    return true;
}

const Track* LibraryIndexStore::LookupLruLocked(uint32_t index) const {
    for (LruSlot& slot : lru_) {
        if (slot.index == index) {
            slot.lastUseTick = ++lruTick_;
            return &slot.track;
        }
    }
    return nullptr;
}

void LibraryIndexStore::InsertLruLocked(uint32_t index, const Track& track) const {
    if (lru_.size() < kLruCapacity) {
        lru_.push_back(LruSlot{index, ++lruTick_, track});
        return;
    }
    std::size_t victim = 0;
    for (std::size_t i = 1; i < lru_.size(); ++i) {
        if (lru_[i].lastUseTick < lru_[victim].lastUseTick) {
            victim = i;
        }
    }
    lru_[victim] = LruSlot{index, ++lruTick_, track};
}

bool LibraryIndexStore::ReadTrackAtLocked(uint32_t index, Track& out) const {
    if (!open_ || index >= count_) {
        return false;
    }
    if (const Track* hit = LookupLruLocked(index)) {
        out = *hit;
        return true;
    }
    uint8_t rec[LibraryIndexWriter::kRecordBytes]{};
    const uint64_t off = static_cast<uint64_t>(index) * LibraryIndexWriter::kRecordBytes;
    if (!ReadBytesAt(LibraryIndexWriter::kRecordsPath, recStream_.get(), off, rec, sizeof(rec))) {
        return false;
    }
    if (!DecodeTrackRecord(rec, out)) {
        return false;
    }
    InsertLruLocked(index, out);
    return true;
}

bool LibraryIndexStore::ReadTrackAt(uint32_t index, Track& out) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    return ReadTrackAtLocked(index, out);
}

bool LibraryIndexStore::ReadSortedTrackAt(SortOrder order, uint32_t sortedPos, Track& out) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || sortedPos >= count_) {
        return false;
    }
    const std::size_t ordIdx = static_cast<std::size_t>(order);
    if (ordStreams_[ordIdx] == nullptr) {
        return false;
    }
    uint8_t raw[4]{};
    const uint64_t off = static_cast<uint64_t>(sortedPos) * 4ULL;
    if (!ReadBytesAt(LibraryIndexWriter::kOrdPaths[ordIdx], ordStreams_[ordIdx].get(), off, raw,
                     sizeof(raw))) {
        return false;
    }
    return ReadTrackAtLocked(GetLe32(raw), out);
}

uint32_t LibraryIndexStore::GroupCount(SortOrder order) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || order == SortOrder::Title) {
        return 0U;
    }
    return grpCounts_[static_cast<std::size_t>(order) - 1U];
}

bool LibraryIndexStore::ReadGroupAt(SortOrder order, uint32_t groupIndex, GroupEntry& out) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || order == SortOrder::Title) {
        return false;
    }
    const std::size_t grpIdx = static_cast<std::size_t>(order) - 1U;
    if (grpStreams_[grpIdx] == nullptr || groupIndex >= grpCounts_[grpIdx]) {
        return false;
    }
    uint8_t raw[LibraryIndexWriter::kGroupRecordBytes]{};
    const uint64_t off =
        static_cast<uint64_t>(groupIndex) * LibraryIndexWriter::kGroupRecordBytes;
    if (!ReadBytesAt(LibraryIndexWriter::kGrpPaths[grpIdx], grpStreams_[grpIdx].get(), off, raw,
                     sizeof(raw))) {
        return false;
    }
    const uint32_t firstOrd = GetLe32(raw + 0);
    const uint32_t trackCount = GetLe32(raw + 4);
    const uint32_t repRec = GetLe32(raw + 8);
    const uint32_t coverRec = GetLe32(raw + 12);
    const uint32_t flags = GetLe32(raw + 16);

    Track rep{};
    if (!ReadTrackAtLocked(repRec, rep)) {
        return false;
    }
    out = GroupEntry{};
    out.firstOrdPos = firstOrd;
    out.trackCount = trackCount;
    out.hasCover = (flags & 1U) != 0U;
    out.hasGif = (flags & 2U) != 0U;
    out.coverPath = rep.cover_path;
    out.gifPath = rep.gif_path;
    out.coverTrackId = rep.id;
    out.hasEmbeddedArt = rep.has_embedded_art;
    if (out.hasCover && out.coverPath.empty() && coverRec != repRec) {
        Track cov{};
        if (ReadTrackAtLocked(coverRec, cov)) {
            out.coverPath = cov.cover_path;
            out.coverTrackId = cov.id;
            out.hasEmbeddedArt = cov.has_embedded_art;
        }
    }
    if (order == SortOrder::Album) {
        out.name = rep.album;
        out.subtitle = !rep.album_artist.empty() ? rep.album_artist : rep.artist;
    } else if (order == SortOrder::Artist) {
        out.name = !rep.album_artist.empty() ? rep.album_artist : rep.artist;
    } else {
        out.name = rep.genre;
    }
    return true;
}

bool LibraryIndexStore::ReadGroupTrackAt(SortOrder order, uint32_t groupIndex, uint32_t trackOffset,
                                         Track& out) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || order == SortOrder::Title) {
        return false;
    }
    const std::size_t ordIdx = static_cast<std::size_t>(order);
    const std::size_t grpIdx = ordIdx - 1U;
    if (grpStreams_[grpIdx] == nullptr || ordStreams_[ordIdx] == nullptr ||
        groupIndex >= grpCounts_[grpIdx]) {
        return false;
    }
    uint8_t raw[LibraryIndexWriter::kGroupRecordBytes]{};
    const uint64_t gOff =
        static_cast<uint64_t>(groupIndex) * LibraryIndexWriter::kGroupRecordBytes;
    if (!ReadBytesAt(LibraryIndexWriter::kGrpPaths[grpIdx], grpStreams_[grpIdx].get(), gOff, raw,
                     sizeof(raw))) {
        return false;
    }
    const uint32_t firstOrd = GetLe32(raw + 0);
    const uint32_t trackCount = GetLe32(raw + 4);
    if (trackOffset >= trackCount) {
        return false;
    }
    uint8_t ordRaw[4]{};
    const uint64_t oOff = static_cast<uint64_t>(firstOrd + trackOffset) * 4ULL;
    if (!ReadBytesAt(LibraryIndexWriter::kOrdPaths[ordIdx], ordStreams_[ordIdx].get(), oOff, ordRaw,
                     sizeof(ordRaw))) {
        return false;
    }
    return ReadTrackAtLocked(GetLe32(ordRaw), out);
}

bool LibraryIndexStore::ReadTrackSlice(const uint32_t startIndex, const uint32_t maxCount,
                                       std::vector<Track>& outTracks) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    outTracks.clear();
    if (!open_ || startIndex >= count_ || maxCount == 0U) {
        return open_ && startIndex >= count_;
    }
    const uint32_t available = count_ - startIndex;
    const uint32_t readCount = std::min(available, maxCount);
    outTracks.reserve(readCount);
    for (uint32_t offset = 0U; offset < readCount; ++offset) {
        Track track{};
        if (!ReadTrackAtLocked(startIndex + offset, track)) {
            return false;
        }
        outTracks.push_back(std::move(track));
    }
    return true;
}

bool LibraryIndexStore::FindTrackById(const uint32_t trackId, Track& outTrack,
                                      uint32_t* outIndex) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || trackId == 0U) {
        return false;
    }
    for (LruSlot& slot : lru_) {
        if (slot.track.id != trackId) {
            continue;
        }
        slot.lastUseTick = ++lruTick_;
        outTrack = slot.track;
        if (outIndex != nullptr) {
            *outIndex = slot.index;
        }
        return true;
    }
    static constexpr uint32_t kChunkRecs = 64U;
    std::vector<uint8_t> buffer(kChunkRecs * LibraryIndexWriter::kRecordBytes);
    auto matchInBatch = [&](const uint32_t baseIndex, const uint32_t batchCount, bool& outFound) {
        outFound = false;
        for (uint32_t slotOffset = 0U; slotOffset < batchCount; ++slotOffset) {
            const uint8_t* recordPtr =
                buffer.data() + static_cast<std::size_t>(slotOffset) * LibraryIndexWriter::kRecordBytes;
            if (GetLe32(recordPtr) != trackId) {
                continue;
            }
            if (!DecodeTrackRecord(recordPtr, outTrack)) {
                return false;
            }
            InsertLruLocked(baseIndex + slotOffset, outTrack);
            if (outIndex != nullptr) {
                *outIndex = baseIndex + slotOffset;
            }
            outFound = true;
            return true;
        }
        return true;
    };
    for (uint32_t baseIndex = 0U; baseIndex < count_; baseIndex += kChunkRecs) {
        const uint32_t batchCount = std::min(kChunkRecs, count_ - baseIndex);
        const uint64_t byteOffset = static_cast<uint64_t>(baseIndex) * LibraryIndexWriter::kRecordBytes;
        const std::size_t readBytes = static_cast<std::size_t>(batchCount) * LibraryIndexWriter::kRecordBytes;
        if (!ReadBytesAt(LibraryIndexWriter::kRecordsPath, recStream_.get(), byteOffset,
                         buffer.data(), readBytes)) {
            return false;
        }
        bool foundInBatch = false;
        if (!matchInBatch(baseIndex, batchCount, foundInBatch)) {
            return false;
        }
        if (foundInBatch) {
            return true;
        }
    }
    return false;
}

}  // namespace player::core
