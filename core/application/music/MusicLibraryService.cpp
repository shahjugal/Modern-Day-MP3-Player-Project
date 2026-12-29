#include "application/music/MusicLibraryService.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <map>
#include <set>
#include <sstream>

#include "application/music/FlacParser.hpp"
#include "application/music/Id3Parser.hpp"

namespace player::core {
namespace {

constexpr std::array<uint8_t, 4> kCacheMagic = {'M', 'P', 'L', 'Y'};
constexpr std::size_t kMaxCacheStringBytes = 1024U;
constexpr std::array<const char*, 5> kCoverNames = {
    "cover.jpg", "cover.jpeg", "cover.png", "folder.jpg", "album.jpg",
};
constexpr std::array<const char*, 2> kFolderGifNames = {"cover.gif", "animated.gif"};

std::string ToLowerAscii(const std::string& raw) {
    std::string out = raw;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

void SortTracksDeterministically(std::vector<Track>& tracks) {
    std::sort(tracks.begin(), tracks.end(), [](const Track& a, const Track& b) {
        if (a.artist != b.artist) return ToLowerAscii(a.artist) < ToLowerAscii(b.artist);
        if (a.album != b.album) return ToLowerAscii(a.album) < ToLowerAscii(b.album);
        if (a.track_number != b.track_number) return a.track_number < b.track_number;
        if (a.title != b.title) return ToLowerAscii(a.title) < ToLowerAscii(b.title);
        return a.relative_path < b.relative_path;
    });
}

bool IsIgnoredEntryName(const std::string& name) {
    if (name.empty() || name[0] == '.') {
        return true;
    }
    const std::string lower = ToLowerAscii(name);
    return lower == "thumbs.db" || lower == "desktop.ini";
}

bool HasExtensionCi(const std::string& name, const char* ext_lower) {
    const std::string lower = ToLowerAscii(name);
    const std::size_t ext_len = std::strlen(ext_lower);
    if (lower.size() <= ext_len) {
        return false;
    }
    return lower.compare(lower.size() - ext_len, ext_len, ext_lower) == 0;
}

std::string FindFirstMatchingFile(const std::unordered_map<std::string, std::string>& files_ci,
                                  const char* const* names, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        const auto it = files_ci.find(names[i]);
        if (it != files_ci.end()) {
            return it->second;
        }
    }
    return {};
}

std::string ResolveTrackGif(const std::string& mp3_name,
                            const std::unordered_map<std::string, std::string>& files_ci,
                            const std::string& folder_gif) {
    const std::string stem_gif = ToLowerAscii(Id3Parser::ExtractFilenameStem(mp3_name)) + ".gif";
    const auto it = files_ci.find(stem_gif);
    if (it != files_ci.end()) {
        return it->second;
    }
    return folder_gif;
}

void AppendLe32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
}

void AppendLe16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
}

void AppendLe64(std::vector<uint8_t>& buf, uint64_t v) {
    for (unsigned shift = 0; shift < 64U; shift += 8U) {
        buf.push_back(static_cast<uint8_t>((v >> shift) & 0xFFU));
    }
}

void AppendString(std::vector<uint8_t>& buf, const std::string& s) {
    const uint32_t len = static_cast<uint32_t>(std::min(s.size(), kMaxCacheStringBytes));
    AppendLe32(buf, len);
    buf.insert(buf.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(len));
}

bool ReadLe16(const std::vector<uint8_t>& buf, std::size_t& pos, uint16_t& out) {
    if (pos + 2 > buf.size()) {
        return false;
    }
    out = static_cast<uint16_t>(buf[pos] | (static_cast<uint16_t>(buf[pos + 1]) << 8U));
    pos += 2;
    return true;
}

bool ReadLe32(const std::vector<uint8_t>& buf, std::size_t& pos, uint32_t& out) {
    if (pos + 4 > buf.size()) {
        return false;
    }
    out = static_cast<uint32_t>(buf[pos]) | (static_cast<uint32_t>(buf[pos + 1]) << 8U) |
          (static_cast<uint32_t>(buf[pos + 2]) << 16U) |
          (static_cast<uint32_t>(buf[pos + 3]) << 24U);
    pos += 4;
    return true;
}

bool ReadLe64(const std::vector<uint8_t>& buf, std::size_t& pos, uint64_t& out) {
    if (pos + 8 > buf.size()) {
        return false;
    }
    out = 0;
    for (unsigned i = 0; i < 8U; ++i) {
        out |= static_cast<uint64_t>(buf[pos + i]) << (i * 8U);
    }
    pos += 8;
    return true;
}

bool ReadString(const std::vector<uint8_t>& buf, std::size_t& pos, std::string& out) {
    uint32_t len = 0;
    if (!ReadLe32(buf, pos, len) || len > kMaxCacheStringBytes || pos + len > buf.size()) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(buf.data() + pos), len);
    pos += len;
    return true;
}

std::vector<uint8_t> SerializeCache(const std::vector<Track>& tracks) {
    std::vector<uint8_t> buf;
    buf.reserve(16 + tracks.size() * 128);
    buf.insert(buf.end(), kCacheMagic.begin(), kCacheMagic.end());
    AppendLe32(buf, MusicLibraryService::kCacheSchemaVersion);
    AppendLe32(buf, static_cast<uint32_t>(tracks.size()));

    for (const Track& t : tracks) {
        AppendLe32(buf, t.id);
        AppendString(buf, t.relative_path);
        AppendString(buf, t.title);
        AppendString(buf, t.artist);
        AppendString(buf, t.album);
        AppendString(buf, t.genre);
        AppendLe16(buf, t.track_number);
        AppendLe16(buf, t.year);
        AppendLe32(buf, t.duration_ms);
        AppendLe64(buf, t.file_size_bytes);
        AppendString(buf, t.cover_path);
        AppendString(buf, t.gif_path);
        buf.push_back(t.has_embedded_art ? 1U : 0U);
    }
    return buf;
}

bool ReadCacheTrack(const std::vector<uint8_t>& buf, std::size_t& pos, Track& out) {
    uint8_t art_flag = 0;
    const bool ok = ReadLe32(buf, pos, out.id) && ReadString(buf, pos, out.relative_path) &&
                    ReadString(buf, pos, out.title) && ReadString(buf, pos, out.artist) &&
                    ReadString(buf, pos, out.album) && ReadString(buf, pos, out.genre) &&
                    ReadLe16(buf, pos, out.track_number) && ReadLe16(buf, pos, out.year) &&
                    ReadLe32(buf, pos, out.duration_ms) && ReadLe64(buf, pos, out.file_size_bytes) &&
                    ReadString(buf, pos, out.cover_path) && ReadString(buf, pos, out.gif_path) &&
                    pos < buf.size();
    if (!ok) {
        return false;
    }
    art_flag = buf[pos++];
    out.has_embedded_art = (art_flag != 0U);
    return out.id != 0U && !out.relative_path.empty() && art_flag <= 1U;
}

bool DeserializeCache(const std::vector<uint8_t>& buf, std::vector<Track>& out_tracks) {
    if (buf.size() < 12 || !std::equal(kCacheMagic.begin(), kCacheMagic.end(), buf.begin())) {
        return false;
    }
    std::size_t pos = 4;
    uint32_t version = 0;
    uint32_t count = 0;
    if (!ReadLe32(buf, pos, version) || !ReadLe32(buf, pos, count)) {
        return false;
    }
    if (version != MusicLibraryService::kCacheSchemaVersion ||
        count > MusicLibraryService::kMaxTracks) {
        return false;
    }

    std::vector<Track> parsed;
    parsed.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        Track t;
        if (!ReadCacheTrack(buf, pos, t)) {
            return false;
        }
        parsed.push_back(std::move(t));
    }
    if (pos != buf.size()) {
        return false;
    }
    out_tracks = std::move(parsed);
    return true;
}

struct DirScanContents {
    std::vector<std::string> subdirs;
    std::vector<platform::StorageEntry> audioFiles;
    std::unordered_map<std::string, std::string> filesCi;
};

DirScanContents ClassifyDirectoryEntries(const std::vector<platform::StorageEntry>& entries) {
    DirScanContents contents;
    for (const platform::StorageEntry& entry : entries) {
        if (IsIgnoredEntryName(entry.name)) {
            continue;
        }
        if (entry.is_directory) {
            contents.subdirs.push_back(entry.relative_path);
            continue;
        }
        contents.filesCi[ToLowerAscii(entry.name)] = entry.relative_path;
        if (HasExtensionCi(entry.name, ".mp3") || HasExtensionCi(entry.name, ".flac")) {
            contents.audioFiles.push_back(entry);
        }
    }
    return contents;
}

}  // namespace

MusicLibraryService::MusicLibraryService(platform::IRemovableStorage& sd_storage,
                                         platform::IInternalStorage& internal_storage)
    : sd_storage_(sd_storage), internal_storage_(internal_storage), index_store_(sd_storage) {}

LibraryStatus MusicLibraryService::Load() {
    std::lock_guard<std::mutex> lock(mutex_);
    LoadUserStateLocked();
    LoadPlaylistsLocked();
    last_status_ = LoadCacheLocked();
    ApplyRatingsToTracksLocked();
    return last_status_;
}

LibraryStatus MusicLibraryService::LoadOrRebuildIfChanged(
    const std::function<void(const char*)>& on_stage) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        LoadUserStateLocked();
        LoadPlaylistsLocked();
        index_persist_error_ = platform::StorageError::Ok;
    }

    LibraryDirStamp live_stamp{};
    const platform::StorageError fp_err =
        ComputeDirFingerprint(sd_storage_, kMusicRoot, live_stamp, kMaxScanDepth);
    if (fp_err == platform::StorageError::NotPresent) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_status_ = LoadCacheLocked();
        ApplyRatingsToTracksLocked();
        if (last_status_ != LibraryStatus::LoadedFromCache) {
            last_status_ = LibraryStatus::SdNotPresent;
        }
        return last_status_;
    }

    const platform::StorageInfo sd_info = sd_storage_.GetInfo();
    if (fp_err == platform::StorageError::Ok) {
        std::lock_guard<std::mutex> lock(mutex_);
        const LibraryStatus cache_status = LoadCacheLocked();
        if (cache_status == LibraryStatus::LoadedFromCache && index_store_.IsOpen() &&
            index_store_.IsStampValid(live_stamp) && index_store_.HasAllSortedOrders() &&
            index_store_.HasAllGroupIndices()) {
            scan_capped_ = (live_stamp.mp3Count > index_store_.TrackCount());
            ApplyRatingsToTracksLocked();
            last_status_ = LibraryStatus::LoadedFromCache;
            return last_status_;
        }
        if (cache_status == LibraryStatus::LoadedFromCache && index_store_.IsOpen() &&
            (sd_info.read_only || sd_info.simulated_full)) {
            index_persist_error_ = sd_info.read_only ? platform::StorageError::ReadOnly
                                                     : platform::StorageError::StorageFull;
            ApplyRatingsToTracksLocked();
            last_status_ = LibraryStatus::LoadedFromCache;
            return last_status_;
        }
    }

    if (on_stage) on_stage("Indexing library...");
    return ScanAndRebuildCache();
}

LibraryStatus MusicLibraryService::ScanAndRebuildCache() {
    LibraryDirStamp live_stamp{};
    const platform::StorageError err =
        ComputeDirFingerprint(sd_storage_, kMusicRoot, live_stamp, kMaxScanDepth);
    if (err == platform::StorageError::NotPresent) {
        std::lock_guard<std::mutex> lock(mutex_);
        scan_capped_ = false;
        index_persist_error_ = platform::StorageError::Ok;
        last_status_ = LibraryStatus::SdNotPresent;
        return last_status_;
    }
    if (err != platform::StorageError::Ok && err != platform::StorageError::NotFound) {
        std::lock_guard<std::mutex> lock(mutex_);
        scan_capped_ = false;
        index_persist_error_ = platform::StorageError::Ok;
        last_status_ = LibraryStatus::IoError;
        return last_status_;
    }

    // Build full track list outside mutex_ so concurrent readers never stall on SD I/O.
    std::vector<Track> scanned;
    bool scanCapped = false;
    ScanDirectoryRecursive(kMusicRoot, 0, scanned, scanCapped);
    SortTracksDeterministically(scanned);

    std::lock_guard<std::mutex> lock(mutex_);
    scan_capped_ = scanCapped;
    index_persist_error_ = platform::StorageError::Ok;
    tracks_ = std::move(scanned);
    ApplyRatingsToTracksLocked();

    const platform::StorageError save_err = SaveCacheLocked(&live_stamp);
    if (save_err == platform::StorageError::ReadOnly ||
        save_err == platform::StorageError::StorageFull) {
        index_persist_error_ = save_err;
        using_paged_index_ = false;
        last_status_ = (tracks_.size() <= kPagedThreshold) ? LibraryStatus::Ok
                                                           : LibraryStatus::IoError;
        return last_status_;
    }
    if (save_err != platform::StorageError::Ok) {
        last_status_ = LibraryStatus::IoError;
        return last_status_;
    }
    if (index_store_.Open() == IndexStatus::Ok && index_store_.TrackCount() > kPagedThreshold) {
        tracks_.clear();
        using_paged_index_ = true;
    } else {
        using_paged_index_ = false;
    }
    last_status_ = LibraryStatus::Ok;
    return last_status_;
}

void MusicLibraryService::ScanDirectoryRecursive(const std::string& rel_dir, std::size_t depth,
                                                 std::vector<Track>& out_tracks,
                                                 bool& out_scan_capped) const {
    struct ScanFrame {
        std::string dir;
        std::size_t depth;
    };
    std::vector<ScanFrame> stack;
    stack.push_back({rel_dir, depth});

    while (!stack.empty() && out_tracks.size() < kMaxTracks) {
        ScanFrame cur = std::move(stack.back());
        stack.pop_back();
        if (cur.depth > kMaxScanDepth) {
            continue;
        }
        std::vector<platform::StorageEntry> entries;
        if (sd_storage_.ListDirectory(cur.dir, entries) != platform::StorageError::Ok) {
            continue;
        }

        const DirScanContents contents = ClassifyDirectoryEntries(entries);
        const std::string folderCover =
            FindFirstMatchingFile(contents.filesCi, kCoverNames.data(), kCoverNames.size());
        const std::string folderGif =
            FindFirstMatchingFile(contents.filesCi, kFolderGifNames.data(), kFolderGifNames.size());

        for (const platform::StorageEntry& audioFile : contents.audioFiles) {
            if (out_tracks.size() >= kMaxTracks) {
                out_scan_capped = true;
                return;
            }
            ParsedTrackTags tags;
            const bool isFlac = HasExtensionCi(audioFile.name, ".flac");
            const bool parsed =
                isFlac ? FlacParser::ParseFile(sd_storage_, audioFile.relative_path,
                                               audioFile.size_bytes, tags)
                       : Id3Parser::ParseFile(sd_storage_, audioFile.relative_path,
                                              audioFile.size_bytes, tags);
            if (!parsed) {
                continue;
            }
            Track track;
            track.id = ComputeTrackId(audioFile.relative_path);
            track.relative_path = audioFile.relative_path;
            track.title = std::move(tags.title);
            track.artist = std::move(tags.artist);
            track.album_artist =
                !tags.album_artist.empty() ? std::move(tags.album_artist) : track.artist;
            track.album = std::move(tags.album);
            track.genre = std::move(tags.genre);
            track.track_number = tags.track_number;
            track.year = tags.year;
            track.duration_ms = tags.duration_ms;
            track.file_size_bytes = audioFile.size_bytes;
            track.cover_path = folderCover;
            track.gif_path = ResolveTrackGif(audioFile.name, contents.filesCi, folderGif);
            track.has_embedded_art = tags.has_embedded_art;
            out_tracks.push_back(std::move(track));
        }

        // Push in reverse so traversal order matches recursive DFS.
        for (auto it = contents.subdirs.rbegin(); it != contents.subdirs.rend(); ++it) {
            stack.push_back({std::move(*it), cur.depth + 1U});
        }
    }
}

void MusicLibraryService::ApplyRatingsToTracksLocked() {
    for (Track& track : tracks_) {
        const auto it = ratings_.find(track.id);
        track.rating = (it != ratings_.end()) ? it->second : 0U;
    }
}

uint32_t MusicLibraryService::GetIndexedTrackCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return using_paged_index_ ? index_store_.TrackCount() : static_cast<uint32_t>(tracks_.size());
}

bool MusicLibraryService::ReadIndexedTrackAt(uint32_t index, Track& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (using_paged_index_) {
        if (!index_store_.ReadTrackAt(index, out)) return false;
        out.rating = GetRatingLocked(out.id);
        return true;
    }
    if (index >= tracks_.size()) return false;
    out = tracks_[index];
    return true;
}

bool MusicLibraryService::ReadSortedTrackAt(SortOrder order, uint32_t sorted_pos, Track& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!index_store_.ReadSortedTrackAt(order, sorted_pos, out)) return false;
    out.rating = GetRatingLocked(out.id);
    return true;
}

uint32_t MusicLibraryService::GetGroupCount(SortOrder order) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_store_.GroupCount(order);
}

bool MusicLibraryService::ReadGroupAt(SortOrder order, uint32_t group_index,
                                      GroupEntry& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_store_.ReadGroupAt(order, group_index, out);
}

bool MusicLibraryService::ReadGroupTrackAt(SortOrder order, uint32_t group_index,
                                           uint32_t track_offset, Track& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!index_store_.ReadGroupTrackAt(order, group_index, track_offset, out)) return false;
    out.rating = GetRatingLocked(out.id);
    return true;
}

bool MusicLibraryService::ReadIndexedTrackSlice(uint32_t startIndex, uint32_t count,
                                                std::vector<Track>& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    out.clear();
    if (using_paged_index_) {
        if (!index_store_.ReadTrackSlice(startIndex, count, out)) return false;
        for (Track& t : out) t.rating = GetRatingLocked(t.id);
        return true;
    }
    if (startIndex >= tracks_.size() || count == 0U) return startIndex >= tracks_.size();
    const std::size_t n = std::min<std::size_t>(count, tracks_.size() - startIndex);
    out.assign(tracks_.begin() + static_cast<std::ptrdiff_t>(startIndex),
               tracks_.begin() + static_cast<std::ptrdiff_t>(startIndex + n));
    return true;
}

LibraryStatus MusicLibraryService::LoadCacheLocked() {
    using_paged_index_ = false;
    const IndexStatus v2Status = index_store_.Open();
    if (v2Status == IndexStatus::Ok) {
        const uint32_t total = index_store_.TrackCount();
        tracks_.clear();
        if (total > kPagedThreshold) {
            // Large library (>2000 songs): stay disk-paged with bounded 128-slot LRU.
            using_paged_index_ = true;
            return LibraryStatus::LoadedFromCache;
        }
        if (index_store_.ReadTrackSlice(0U, total, tracks_)) {
            return LibraryStatus::LoadedFromCache;
        }
        index_store_.Close();
        return LibraryStatus::CacheCorrupted;
    }
    if (v2Status == IndexStatus::Corrupted) {
        return LibraryStatus::CacheCorrupted;
    }

    std::vector<uint8_t> bytes;
    const platform::StorageError err = internal_storage_.ReadFile(kCachePath, bytes, kMaxCacheBytes);
    if (err == platform::StorageError::NotFound) {
        return LibraryStatus::CacheNotFound;
    }
    if (err == platform::StorageError::TooLarge) {
        return LibraryStatus::CacheCorrupted;
    }
    if (err != platform::StorageError::Ok) {
        return LibraryStatus::IoError;
    }
    std::vector<Track> parsed;
    if (!DeserializeCache(bytes, parsed)) {
        return LibraryStatus::CacheCorrupted;
    }
    tracks_ = std::move(parsed);
    return LibraryStatus::LoadedFromCache;
}

platform::StorageError MusicLibraryService::SaveCacheLocked(const LibraryDirStamp* stamp) const {
    LibraryIndexWriter writer(sd_storage_);
    platform::StorageError v2Err = writer.Begin();
    if (v2Err == platform::StorageError::Ok) {
        for (const Track& t : tracks_) {
            v2Err = writer.Append(t);
            if (v2Err != platform::StorageError::Ok) {
                break;
            }
        }
        if (v2Err == platform::StorageError::Ok) {
            v2Err = writer.Commit();
        }
        if (v2Err == platform::StorageError::Ok) {
            v2Err = LibraryIndexStore::BuildSortedIndices(sd_storage_,
                                                          static_cast<uint32_t>(tracks_.size()));
        }
        if (v2Err == platform::StorageError::Ok && stamp != nullptr) {
            v2Err = LibraryIndexStore::SaveStamp(sd_storage_, *stamp);
        }
        if (v2Err != platform::StorageError::Ok) {
            // Never leave an orphan v2 header when .ord/stamp persistence did not complete.
            sd_storage_.RemoveFile(LibraryIndexWriter::kHeaderPath);
        }
    }
    if (tracks_.size() > kPagedThreshold) {
        return v2Err;
    }
    const platform::StorageError legacyErr =
        internal_storage_.WriteFileAtomic(kCachePath, SerializeCache(tracks_));
    if (v2Err == platform::StorageError::ReadOnly ||
        v2Err == platform::StorageError::StorageFull) {
        return v2Err;
    }
    return legacyErr;
}

platform::StorageError MusicLibraryService::ClearCache() {
    std::lock_guard<std::mutex> lock(mutex_);
    using_paged_index_ = false;
    scan_capped_ = false;
    index_persist_error_ = platform::StorageError::Ok;
    index_store_.Clear();
    internal_storage_.RemoveFile(LibraryIndexWriter::kLegacyHeaderPath);
    internal_storage_.RemoveFile(LibraryIndexWriter::kLegacyRecordsPath);
    internal_storage_.RemoveFile(LibraryIndexWriter::kLegacyStampPath);
    for (const char* p : LibraryIndexWriter::kLegacyOrdPaths) {
        internal_storage_.RemoveFile(p);
    }
    internal_storage_.RemoveFile(LibraryIndexWriter::kLegacyStringsPath);
    if (!internal_storage_.Exists(kCachePath)) {
        return platform::StorageError::Ok;
    }
    return internal_storage_.RemoveFile(kCachePath);
}

}  // namespace player::core
