#include "application/music/LibraryIndexInternal.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "platform/IRemovableStorage.hpp"

namespace player::core {
using namespace lib_idx;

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
