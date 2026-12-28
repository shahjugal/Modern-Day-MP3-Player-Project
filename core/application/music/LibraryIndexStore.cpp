#include "application/music/LibraryIndexStore.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

#include "platform/IRemovableStorage.hpp"

namespace player::core {
namespace {

constexpr std::array<uint8_t, 4> kMagicV2 = {'M', 'P', 'L', '2'};
constexpr std::array<uint8_t, 4> kStampMagic = {'M', 'P', 'S', 'T'};

void PutLe16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
}

void PutLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
}

void PutLe64(uint8_t* p, uint64_t v) {
    for (unsigned i = 0; i < 8U; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8U)) & 0xFFU);
    }
}

uint16_t GetLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8U));
}

uint32_t GetLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

uint64_t GetLe64(const uint8_t* p) {
    uint64_t out = 0;
    for (unsigned i = 0; i < 8U; ++i) {
        out |= static_cast<uint64_t>(p[i]) << (i * 8U);
    }
    return out;
}

uint32_t Fnv1a(const uint8_t* data, std::size_t len) {
    uint32_t h = 2166136261U;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 16777619U;
    }
    return h;
}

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

}  // namespace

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

bool LibraryIndexStore::ReadTrackSlice(uint32_t startIndex, uint32_t maxCount,
                                       std::vector<Track>& out) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    out.clear();
    if (!open_ || startIndex >= count_ || maxCount == 0U) {
        return open_ && startIndex >= count_;
    }
    const uint32_t avail = count_ - startIndex;
    const uint32_t n = std::min(avail, maxCount);
    out.reserve(n);
    for (uint32_t i = 0; i < n; ++i) {
        Track t{};
        if (!ReadTrackAtLocked(startIndex + i, t)) {
            return false;
        }
        out.push_back(std::move(t));
    }
    return true;
}

bool LibraryIndexStore::FindTrackById(uint32_t trackId, Track& out, uint32_t* outIndex) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!open_ || trackId == 0U) {
        return false;
    }
    for (LruSlot& slot : lru_) {
        if (slot.track.id == trackId) {
            slot.lastUseTick = ++lruTick_;
            out = slot.track;
            if (outIndex != nullptr) {
                *outIndex = slot.index;
            }
            return true;
        }
    }
    static constexpr uint32_t kChunkRecs = 64U;
    std::vector<uint8_t> buf(kChunkRecs * LibraryIndexWriter::kRecordBytes);
    for (uint32_t base = 0; base < count_; base += kChunkRecs) {
        const uint32_t batch = std::min(kChunkRecs, count_ - base);
        const uint64_t off = static_cast<uint64_t>(base) * LibraryIndexWriter::kRecordBytes;
        const std::size_t bytes = static_cast<std::size_t>(batch) * LibraryIndexWriter::kRecordBytes;
        if (!ReadBytesAt(LibraryIndexWriter::kRecordsPath, recStream_.get(), off, buf.data(),
                         bytes)) {
            return false;
        }
        for (uint32_t i = 0; i < batch; ++i) {
            const uint8_t* rec =
                buf.data() + static_cast<std::size_t>(i) * LibraryIndexWriter::kRecordBytes;
            if (GetLe32(rec) == trackId) {
                if (!DecodeTrackRecord(rec, out)) {
                    return false;
                }
                InsertLruLocked(base + i, out);
                if (outIndex != nullptr) {
                    *outIndex = base + i;
                }
                return true;
            }
        }
    }
    return false;
}

}  // namespace player::core
