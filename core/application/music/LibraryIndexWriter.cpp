#include "application/music/LibraryIndexInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "platform/IRemovableStorage.hpp"

namespace player::core {
using namespace lib_idx;
namespace {
uint64_t Fnv1a64Byte(uint64_t h, uint8_t b) {
    h ^= b;
    h *= 1099511628211ULL;
    return h;
}

uint64_t Fnv1a64Str(uint64_t h, const std::string& s) {
    for (char ch : s) {
        h = Fnv1a64Byte(h, static_cast<uint8_t>(ch));
    }
    return Fnv1a64Byte(h, 0U);
}

uint64_t Fnv1a64U64(uint64_t h, uint64_t v) {
    for (unsigned i = 0; i < 8U; ++i) {
        h = Fnv1a64Byte(h, static_cast<uint8_t>((v >> (i * 8U)) & 0xFFU));
    }
    return h;
}

std::string ToLowerAscii(const std::string& raw) {
    std::string out = raw;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

bool IsIgnoredEntryName(const std::string& name) {
    if (name.empty() || name[0] == '.') {
        return true;
    }
    const std::string lower = ToLowerAscii(name);
    return lower == "thumbs.db" || lower == "desktop.ini";
}

bool IsSupportedAudioExtensionCi(const std::string& name) {
    if (name.size() > 4U && ToLowerAscii(name.substr(name.size() - 4U)) == ".mp3") {
        return true;
    }
    return name.size() > 5U && ToLowerAscii(name.substr(name.size() - 5U)) == ".flac";
}

platform::StorageError FingerprintDirRecursive(const platform::IRemovableStorage& sd,
                                               const std::string& relDir, std::size_t depth,
                                               std::size_t maxDepth, LibraryDirStamp& out) {
    if (depth > maxDepth) {
        return platform::StorageError::Ok;
    }
    std::vector<platform::StorageEntry> entries;
    const platform::StorageError err = sd.ListDirectory(relDir, entries);
    if (err == platform::StorageError::NotPresent) {
        return err;
    }
    if (err == platform::StorageError::NotFound && depth == 0U) {
        return platform::StorageError::Ok;
    }
    if (err != platform::StorageError::Ok) {
        return err;
    }

    std::sort(entries.begin(), entries.end(),
              [](const platform::StorageEntry& a, const platform::StorageEntry& b) {
                  return a.relative_path < b.relative_path;
              });
    std::vector<std::string> subdirs;
    for (const platform::StorageEntry& e : entries) {
        if (IsIgnoredEntryName(e.name)) {
            continue;
        }
        if (e.is_directory) {
            ++out.dirCount;
            out.hash = Fnv1a64Str(out.hash, e.relative_path);
            subdirs.push_back(e.relative_path);
            continue;
        }
        if (!IsSupportedAudioExtensionCi(e.name)) {
            continue;
        }
        ++out.mp3Count;
        out.totalSizeBytes += e.size_bytes;
        out.hash = Fnv1a64Str(out.hash, e.relative_path);
        out.hash = Fnv1a64U64(out.hash, e.size_bytes);
    }
    for (const std::string& sub : subdirs) {
        const platform::StorageError subErr =
            FingerprintDirRecursive(sd, sub, depth + 1U, maxDepth, out);
        if (subErr != platform::StorageError::Ok) {
            return subErr;
        }
    }
    return platform::StorageError::Ok;
}

// 4 KB sliding cache over music_strings.bin to keep sequential prefix scans fast.
class PoolPrefixReader {
public:
    explicit PoolPrefixReader(platform::IByteStream& stream)
        : stream_(stream), buf_(4096U) {
        totalSize_ = stream_.Size();
    }

    void ReadPrefix16(uint32_t offset, uint16_t len, uint64_t& p0, uint64_t& p1) {
        p0 = 0;
        p1 = 0;
        const std::size_t n = std::min<std::size_t>(len, 16U);
        for (std::size_t i = 0; i < n; ++i) {
            uint8_t b = 0;
            if (!ReadByte(static_cast<uint64_t>(offset) + i, b)) {
                break;
            }
            const uint8_t lo = static_cast<uint8_t>(std::tolower(b));
            if (i < 8U) {
                p0 |= static_cast<uint64_t>(lo) << ((7U - i) * 8U);
            } else {
                p1 |= static_cast<uint64_t>(lo) << ((15U - i) * 8U);
            }
        }
    }

    bool ReadFullLower(uint32_t offset, uint16_t len, std::string& out) {
        out.resize(len);
        for (std::size_t i = 0; i < len; ++i) {
            uint8_t b = 0;
            if (!ReadByte(static_cast<uint64_t>(offset) + i, b)) {
                return false;
            }
            out[i] = static_cast<char>(std::tolower(b));
        }
        return true;
    }

private:
    bool ReadByte(uint64_t off, uint8_t& out) {
        if (off >= totalSize_) {
            return false;
        }
        if (off < bufStart_ || off >= bufStart_ + bufLen_) {
            uint64_t pos = 0;
            std::size_t got = 0;
            const std::size_t want = static_cast<std::size_t>(
                std::min<uint64_t>(buf_.size(), totalSize_ - off));
            if (stream_.Seek(static_cast<int64_t>(off), platform::SeekOrigin::Set, pos) !=
                    platform::StorageError::Ok ||
                stream_.Read(buf_.data(), want, got) != platform::StorageError::Ok || got == 0U) {
                return false;
            }
            bufStart_ = off;
            bufLen_ = got;
        }
        out = buf_[off - bufStart_];
        return true;
    }

    platform::IByteStream& stream_;
    uint64_t totalSize_ = 0;
    uint64_t bufStart_ = 0;
    std::size_t bufLen_ = 0;
    std::vector<uint8_t> buf_;
};

struct SortKey {
    uint64_t p0 = 0;
    uint64_t p1 = 0;
    uint32_t recIdx = 0;
    uint8_t clampedLen = 0;  // min(len, 17): 17 means >16 bytes (may need tie-break read).
};

void FieldOffsetsForOrder(SortOrder order, std::size_t& offField, std::size_t& lenField) {
    switch (order) {
        case SortOrder::Title:
            offField = 10U;
            lenField = 14U;
            return;
        case SortOrder::Artist:
            offField = 64U;
            lenField = 68U;
            return;
        case SortOrder::Album:
            offField = 22U;
            lenField = 26U;
            return;
        case SortOrder::Genre:
            offField = 28U;
            lenField = 32U;
            return;
    }
    offField = 10U;
    lenField = 14U;
}

bool ReadRecordFieldSpan(platform::IByteStream& recStream, uint32_t recIdx, std::size_t offField,
                         std::size_t lenField, uint32_t& outOff, uint16_t& outLen) {
    uint8_t rec[LibraryIndexWriter::kRecordBytes]{};
    uint64_t pos = 0;
    std::size_t got = 0;
    const uint64_t byteOff = static_cast<uint64_t>(recIdx) * LibraryIndexWriter::kRecordBytes;
    if (recStream.Seek(static_cast<int64_t>(byteOff), platform::SeekOrigin::Set, pos) !=
            platform::StorageError::Ok ||
        recStream.Read(rec, sizeof(rec), got) != platform::StorageError::Ok || got != sizeof(rec)) {
        return false;
    }
    outOff = GetLe32(rec + offField);
    outLen = GetLe16(rec + lenField);
    return true;
}

}  // namespace

namespace lib_idx {

platform::StorageError BuildSingleSortedIndex(const IndexStorageRef& storage,
                                              platform::IByteStream& recStream,
                                              platform::IByteStream& strStream,
                                              uint32_t trackCount, SortOrder order) {
    std::size_t offField = 0;
    std::size_t lenField = 0;
    FieldOffsetsForOrder(order, offField, lenField);

    std::vector<SortKey> keys;
    keys.reserve(trackCount);
    PoolPrefixReader pool(strStream);

    static constexpr uint32_t kChunkRecs = 64U;
    std::vector<uint8_t> buf(kChunkRecs * LibraryIndexWriter::kRecordBytes);
    uint64_t pos = 0;
    if (recStream.Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        return platform::StorageError::IoError;
    }
    for (uint32_t base = 0; base < trackCount; base += kChunkRecs) {
        const uint32_t batch = std::min(kChunkRecs, trackCount - base);
        const std::size_t want = static_cast<std::size_t>(batch) * LibraryIndexWriter::kRecordBytes;
        std::size_t got = 0;
        if (recStream.Read(buf.data(), want, got) != platform::StorageError::Ok || got != want) {
            return platform::StorageError::IoError;
        }
        for (uint32_t i = 0; i < batch; ++i) {
            const uint8_t* rec =
                buf.data() + static_cast<std::size_t>(i) * LibraryIndexWriter::kRecordBytes;
            SortKey k{};
            const uint32_t strOff = GetLe32(rec + offField);
            const uint16_t strLen = GetLe16(rec + lenField);
            k.recIdx = base + i;
            k.clampedLen = static_cast<uint8_t>(std::min<uint16_t>(strLen, 17U));
            pool.ReadPrefix16(strOff, strLen, k.p0, k.p1);
            keys.push_back(k);
        }
    }

    std::string tmpA;
    std::string tmpB;
    std::sort(keys.begin(), keys.end(), [&](const SortKey& a, const SortKey& b) {
        if (a.p0 != b.p0) return a.p0 < b.p0;
        if (a.p1 != b.p1) return a.p1 < b.p1;
        if (a.clampedLen < 17U || b.clampedLen < 17U) {
            if (a.clampedLen != b.clampedLen) return a.clampedLen < b.clampedLen;
            return a.recIdx < b.recIdx;
        }
        uint32_t offA = 0, offB = 0;
        uint16_t lenA = 0, lenB = 0;
        const bool okA = ReadRecordFieldSpan(recStream, a.recIdx, offField, lenField, offA, lenA) &&
                         pool.ReadFullLower(offA, lenA, tmpA);
        const bool okB = ReadRecordFieldSpan(recStream, b.recIdx, offField, lenField, offB, lenB) &&
                         pool.ReadFullLower(offB, lenB, tmpB);
        if (okA && okB && tmpA != tmpB) return tmpA < tmpB;
        return a.recIdx < b.recIdx;
    });

    std::unique_ptr<platform::IAtomicWriteStream> out;
    const std::size_t ordIdx = static_cast<std::size_t>(order);
    const platform::StorageError oErr =
        storage.OpenAtomicWriteStream(LibraryIndexWriter::kOrdPaths[ordIdx], out);
    if (oErr != platform::StorageError::Ok || out == nullptr) {
        return oErr == platform::StorageError::Ok ? platform::StorageError::IoError : oErr;
    }

    std::vector<uint8_t> chunk(LibraryIndexWriter::kFlushChunkBytes);
    std::size_t fill = 0;
    for (const SortKey& k : keys) {
        PutLe32(chunk.data() + fill, k.recIdx);
        fill += 4U;
        if (fill < chunk.size()) {
            continue;
        }
        const platform::StorageError wErr = out->Write(chunk.data(), fill);
        if (wErr != platform::StorageError::Ok) {
            out->Abort();
            return wErr;
        }
        fill = 0;
    }
    if (fill > 0U) {
        const platform::StorageError wErr = out->Write(chunk.data(), fill);
        if (wErr != platform::StorageError::Ok) {
            out->Abort();
            return wErr;
        }
    }
    return out->Commit();
}

// Writes one 20-byte GroupIndexRecord per contiguous unique lowercase field value in *.ord.
// Zero string duplication: names and cover paths resolve straight from repRecIdx/coverRecIdx.
platform::StorageError BuildSingleGroupIndex(const IndexStorageRef& storage,
                                             platform::IByteStream& recStream,
                                             platform::IByteStream& strStream,
                                             uint32_t trackCount, SortOrder order) {
    if (order == SortOrder::Title) {
        return platform::StorageError::Ok;
    }
    const std::size_t ordIdx = static_cast<std::size_t>(order);
    const std::size_t grpIdx = ordIdx - 1U;
    std::size_t offField = 0;
    std::size_t lenField = 0;
    FieldOffsetsForOrder(order, offField, lenField);

    std::unique_ptr<platform::IByteStream> ordStream;
    if (storage.OpenReadStream(LibraryIndexWriter::kOrdPaths[ordIdx], ordStream) !=
            platform::StorageError::Ok ||
        ordStream == nullptr) {
        return platform::StorageError::IoError;
    }
    std::unique_ptr<platform::IAtomicWriteStream> out;
    const platform::StorageError oErr =
        storage.OpenAtomicWriteStream(LibraryIndexWriter::kGrpPaths[grpIdx], out);
    if (oErr != platform::StorageError::Ok || out == nullptr) {
        return oErr == platform::StorageError::Ok ? platform::StorageError::IoError : oErr;
    }

    PoolPrefixReader pool(strStream);
    std::vector<uint8_t> ordChunk(LibraryIndexWriter::kFlushChunkBytes);
    std::vector<uint8_t> outChunk(LibraryIndexWriter::kFlushChunkBytes);
    std::size_t outFill = 0;

    auto emitGroup = [&](uint32_t firstOrd, uint32_t count, uint32_t repRec, uint32_t coverRec,
                         uint32_t flags) -> platform::StorageError {
        if (outFill + LibraryIndexWriter::kGroupRecordBytes > outChunk.size()) {
            const platform::StorageError wErr = out->Write(outChunk.data(), outFill);
            if (wErr != platform::StorageError::Ok) {
                return wErr;
            }
            outFill = 0;
        }
        PutLe32(outChunk.data() + outFill + 0, firstOrd);
        PutLe32(outChunk.data() + outFill + 4, count);
        PutLe32(outChunk.data() + outFill + 8, repRec);
        PutLe32(outChunk.data() + outFill + 12, coverRec);
        PutLe32(outChunk.data() + outFill + 16, flags);
        outFill += LibraryIndexWriter::kGroupRecordBytes;
        return platform::StorageError::Ok;
    };

    bool hasGroup = false;
    std::string prevLower;
    std::string curLower;
    uint32_t firstOrd = 0;
    uint32_t curCount = 0;
    uint32_t repRec = 0;
    uint32_t coverRec = 0;
    uint32_t flags = 0;
    uint8_t rec[LibraryIndexWriter::kRecordBytes]{};

    static constexpr uint32_t kOrdBatch = LibraryIndexWriter::kFlushChunkBytes / 4U;
    for (uint32_t base = 0; base < trackCount; base += kOrdBatch) {
        const uint32_t batch = std::min(kOrdBatch, trackCount - base);
        const std::size_t want = static_cast<std::size_t>(batch) * 4U;
        std::size_t got = 0;
        if (ordStream->Read(ordChunk.data(), want, got) != platform::StorageError::Ok ||
            got != want) {
            out->Abort();
            return platform::StorageError::IoError;
        }
        for (uint32_t i = 0; i < batch; ++i) {
            const uint32_t ordPos = base + i;
            const uint32_t recIdx = GetLe32(ordChunk.data() + static_cast<std::size_t>(i) * 4U);
            uint64_t pos = 0;
            std::size_t rgot = 0;
            const uint64_t rOff = static_cast<uint64_t>(recIdx) * LibraryIndexWriter::kRecordBytes;
            if (recStream.Seek(static_cast<int64_t>(rOff), platform::SeekOrigin::Set, pos) !=
                    platform::StorageError::Ok ||
                recStream.Read(rec, sizeof(rec), rgot) != platform::StorageError::Ok ||
                rgot != sizeof(rec)) {
                out->Abort();
                return platform::StorageError::IoError;
            }
            const uint32_t strOff = GetLe32(rec + offField);
            const uint16_t strLen = GetLe16(rec + lenField);
            const bool hasCov = GetLe16(rec + 38U) > 0U;
            const bool hasGif = GetLe16(rec + 44U) > 0U;
            if (!pool.ReadFullLower(strOff, strLen, curLower)) {
                out->Abort();
                return platform::StorageError::IoError;
            }
            if (hasGroup && curLower == prevLower) {
                ++curCount;
                if ((flags & 1U) == 0U && hasCov) {
                    coverRec = recIdx;
                    flags |= 1U;
                }
                if (hasGif) {
                    flags |= 2U;
                }
                continue;
            }
            if (hasGroup) {
                const platform::StorageError eErr =
                    emitGroup(firstOrd, curCount, repRec, coverRec, flags);
                if (eErr != platform::StorageError::Ok) {
                    out->Abort();
                    return eErr;
                }
            }
            hasGroup = true;
            prevLower = curLower;
            firstOrd = ordPos;
            curCount = 1U;
            repRec = recIdx;
            coverRec = recIdx;
            flags = (hasCov ? 1U : 0U) | (hasGif ? 2U : 0U);
        }
    }
    if (hasGroup) {
        const platform::StorageError eErr = emitGroup(firstOrd, curCount, repRec, coverRec, flags);
        if (eErr != platform::StorageError::Ok) {
            out->Abort();
            return eErr;
        }
    }
    if (outFill > 0U) {
        const platform::StorageError wErr = out->Write(outChunk.data(), outFill);
        if (wErr != platform::StorageError::Ok) {
            out->Abort();
            return wErr;
        }
    }
    return out->Commit();
}

}  // namespace lib_idx


// ---------------------------------------------------------------------------
// IndexStorageRef
// ---------------------------------------------------------------------------

platform::StorageError IndexStorageRef::ReadFile(const std::string& path, std::vector<uint8_t>& out,
                                                 std::size_t maxBytes) const {
    return internal_ != nullptr ? internal_->ReadFile(path, out, maxBytes)
                                : removable_->ReadFile(path, out, maxBytes);
}

platform::StorageError IndexStorageRef::ReadFileRange(const std::string& path, uint64_t offset,
                                                      std::vector<uint8_t>& out,
                                                      std::size_t maxBytes) const {
    return internal_ != nullptr ? internal_->ReadFileRange(path, offset, out, maxBytes)
                                : removable_->ReadFileRange(path, offset, out, maxBytes);
}

platform::StorageError IndexStorageRef::OpenReadStream(
    const std::string& path, std::unique_ptr<platform::IByteStream>& out) const {
    return internal_ != nullptr ? internal_->OpenReadStream(path, out)
                                : removable_->OpenReadStream(path, out);
}

platform::StorageError IndexStorageRef::WriteFileAtomic(
    const std::string& path, const std::vector<uint8_t>& data) const {
    return internal_ != nullptr ? internal_->WriteFileAtomic(path, data)
                                : removable_->WriteFileAtomic(path, data);
}

platform::StorageError IndexStorageRef::OpenAtomicWriteStream(
    const std::string& path, std::unique_ptr<platform::IAtomicWriteStream>& out) const {
    return internal_ != nullptr ? internal_->OpenAtomicWriteStream(path, out)
                                : removable_->OpenAtomicWriteStream(path, out);
}

platform::StorageError IndexStorageRef::RemoveFile(const std::string& path) const {
    return internal_ != nullptr ? internal_->RemoveFile(path) : removable_->RemoveFile(path);
}

platform::StorageError IndexStorageRef::EnsureDirectory(const std::string& path) const {
    return internal_ != nullptr ? internal_->EnsureDirectory(path)
                                : removable_->EnsureDirectory(path);
}

platform::StorageInfo IndexStorageRef::GetInfo() const {
    return internal_ != nullptr ? internal_->GetInfo() : removable_->GetInfo();
}

platform::StorageError ComputeDirFingerprint(const platform::IRemovableStorage& sd,
                                             const std::string& musicRoot,
                                             LibraryDirStamp& out, std::size_t maxDepth) {
    out = LibraryDirStamp{};
    out.hash = 14695981039346656037ULL;
    return FingerprintDirRecursive(sd, musicRoot, 0U, maxDepth, out);
}

// ---------------------------------------------------------------------------
// LibraryIndexWriter
// ---------------------------------------------------------------------------

LibraryIndexWriter::LibraryIndexWriter(platform::IInternalStorage& storage) : storage_(storage) {}
LibraryIndexWriter::LibraryIndexWriter(platform::IRemovableStorage& storage) : storage_(storage) {}

LibraryIndexWriter::~LibraryIndexWriter() {
    if (open_) {
        Abort();
    }
}

platform::StorageError LibraryIndexWriter::Begin() {
    if (open_) {
        Abort();
    }
    const platform::StorageError dirErr = storage_.EnsureDirectory(kIndexDir);
    if (dirErr != platform::StorageError::Ok) {
        return dirErr;
    }
    const platform::StorageError rErr = storage_.OpenAtomicWriteStream(kRecordsPath, recStream_);
    if (rErr != platform::StorageError::Ok || recStream_ == nullptr) {
        return rErr == platform::StorageError::Ok ? platform::StorageError::IoError : rErr;
    }
    const platform::StorageError sErr = storage_.OpenAtomicWriteStream(kStringsPath, strStream_);
    if (sErr != platform::StorageError::Ok || strStream_ == nullptr) {
        recStream_->Abort();
        recStream_.reset();
        return sErr == platform::StorageError::Ok ? platform::StorageError::IoError : sErr;
    }
    recBuf_.clear();
    strBuf_.clear();
    recBuf_.reserve(kFlushChunkBytes);
    strBuf_.reserve(kFlushChunkBytes);
    recordsBytes_ = 0;
    stringsBytes_ = 0;
    count_ = 0;
    lastArtist_.clear();
    lastAlbumArtist_.clear();
    lastAlbum_.clear();
    lastGenre_.clear();
    lastCover_.clear();
    lastGif_.clear();
    open_ = true;
    return platform::StorageError::Ok;
}

LibraryIndexWriter::StrSpan LibraryIndexWriter::AppendString(const std::string& value,
                                                             bool dedupLast, std::string& lastVal,
                                                             StrSpan& lastSpan) {
    if (value.empty()) {
        return StrSpan{0, 0};
    }
    if (dedupLast && value == lastVal) {
        return lastSpan;
    }
    const uint16_t len = static_cast<uint16_t>(std::min<std::size_t>(value.size(), kMaxStringBytes));
    const uint32_t offset = static_cast<uint32_t>(stringsBytes_ + strBuf_.size());
    strBuf_.insert(strBuf_.end(), value.begin(), value.begin() + static_cast<std::ptrdiff_t>(len));
    StrSpan span{offset, len};
    if (dedupLast) {
        lastVal.assign(value, 0, len);
        lastSpan = span;
    }
    return span;
}

platform::StorageError LibraryIndexWriter::FlushRecordsIfNeeded(bool force) {
    if (recBuf_.empty() || (!force && recBuf_.size() < kFlushChunkBytes)) {
        return platform::StorageError::Ok;
    }
    const platform::StorageError err = recStream_->Write(recBuf_.data(), recBuf_.size());
    if (err != platform::StorageError::Ok) {
        return err;
    }
    recordsBytes_ += recBuf_.size();
    recBuf_.clear();
    return platform::StorageError::Ok;
}

platform::StorageError LibraryIndexWriter::FlushStringsIfNeeded(bool force) {
    if (strBuf_.empty() || (!force && strBuf_.size() < kFlushChunkBytes)) {
        return platform::StorageError::Ok;
    }
    const platform::StorageError err = strStream_->Write(strBuf_.data(), strBuf_.size());
    if (err != platform::StorageError::Ok) {
        return err;
    }
    stringsBytes_ += strBuf_.size();
    strBuf_.clear();
    return platform::StorageError::Ok;
}

platform::StorageError LibraryIndexWriter::Append(const Track& track) {
    if (!open_) {
        return platform::StorageError::IoError;
    }
    if (count_ >= kMaxIndexedTracks) {
        return platform::StorageError::StorageFull;
    }
    if (stringsBytes_ + strBuf_.size() > 0xFFF00000ULL) {
        return platform::StorageError::StorageFull;
    }

    std::string unused;
    StrSpan unusedSpan{};
    const StrSpan pathSp = AppendString(track.relative_path, false, unused, unusedSpan);
    const StrSpan titleSp = AppendString(track.title, false, unused, unusedSpan);
    const StrSpan artistSp = AppendString(track.artist, true, lastArtist_, lastArtistSpan_);
    const std::string& groupArtist =
        !track.album_artist.empty() ? track.album_artist : track.artist;
    const StrSpan albumArtistSp =
        AppendString(groupArtist, true, lastAlbumArtist_, lastAlbumArtistSpan_);
    const StrSpan albumSp = AppendString(track.album, true, lastAlbum_, lastAlbumSpan_);
    const StrSpan genreSp = AppendString(track.genre, true, lastGenre_, lastGenreSpan_);
    const StrSpan coverSp = AppendString(track.cover_path, true, lastCover_, lastCoverSpan_);
    const StrSpan gifSp = AppendString(track.gif_path, true, lastGif_, lastGifSpan_);

    uint8_t rec[kRecordBytes]{};
    PutLe32(rec + 0, track.id);
    PutLe32(rec + 4, pathSp.offset);
    PutLe16(rec + 8, pathSp.length);
    PutLe32(rec + 10, titleSp.offset);
    PutLe16(rec + 14, titleSp.length);
    PutLe32(rec + 16, artistSp.offset);
    PutLe16(rec + 20, artistSp.length);
    PutLe32(rec + 22, albumSp.offset);
    PutLe16(rec + 26, albumSp.length);
    PutLe32(rec + 28, genreSp.offset);
    PutLe16(rec + 32, genreSp.length);
    PutLe32(rec + 34, coverSp.offset);
    PutLe16(rec + 38, coverSp.length);
    PutLe32(rec + 40, gifSp.offset);
    PutLe16(rec + 44, gifSp.length);
    PutLe16(rec + 46, track.track_number);
    PutLe16(rec + 48, track.year);
    PutLe32(rec + 50, track.duration_ms);
    PutLe64(rec + 54, track.file_size_bytes);
    rec[62] = track.has_embedded_art ? 1U : 0U;
    rec[63] = 0U;
    PutLe32(rec + 64, albumArtistSp.offset);
    PutLe16(rec + 68, albumArtistSp.length);
    PutLe16(rec + 70, 0U);
    recBuf_.insert(recBuf_.end(), rec, rec + kRecordBytes);
    ++count_;

    const platform::StorageError rErr = FlushRecordsIfNeeded(false);
    if (rErr != platform::StorageError::Ok) {
        Abort();
        return rErr;
    }
    const platform::StorageError sErr = FlushStringsIfNeeded(false);
    if (sErr != platform::StorageError::Ok) {
        Abort();
        return sErr;
    }
    return platform::StorageError::Ok;
}

platform::StorageError LibraryIndexWriter::Commit() {
    if (!open_) {
        return platform::StorageError::IoError;
    }
    platform::StorageError err = FlushRecordsIfNeeded(true);
    if (err == platform::StorageError::Ok) {
        err = FlushStringsIfNeeded(true);
    }
    if (err == platform::StorageError::Ok) {
        err = recStream_->Commit();
    }
    if (err == platform::StorageError::Ok) {
        err = strStream_->Commit();
    }
    if (err != platform::StorageError::Ok) {
        Abort();
        return err;
    }

    std::vector<uint8_t> hdr(kHeaderBytes, 0U);
    std::copy(kMagicV2.begin(), kMagicV2.end(), hdr.begin());
    PutLe32(hdr.data() + 4, kSchemaVersion);
    PutLe32(hdr.data() + 8, count_);
    PutLe64(hdr.data() + 12, recordsBytes_);
    PutLe32(hdr.data() + 20, static_cast<uint32_t>(stringsBytes_));
    PutLe32(hdr.data() + 24, Fnv1a(hdr.data(), 24U));

    recStream_.reset();
    strStream_.reset();
    open_ = false;
    return storage_.WriteFileAtomic(kHeaderPath, hdr);
}

void LibraryIndexWriter::Abort() {
    if (recStream_ != nullptr) {
        recStream_->Abort();
        recStream_.reset();
    }
    if (strStream_ != nullptr) {
        strStream_->Abort();
        strStream_.reset();
    }
    recBuf_.clear();
    strBuf_.clear();
    open_ = false;
}

}  // namespace player::core
