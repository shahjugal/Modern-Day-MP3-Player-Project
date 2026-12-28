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

std::string TrimAscii(const std::string& raw) {
    std::size_t start = 0;
    while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start])) != 0) {
        ++start;
    }
    std::size_t end = raw.size();
    while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1])) != 0) {
        --end;
    }
    return raw.substr(start, end - start);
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

bool ParseUint32Strict(const std::string& raw, uint32_t& out) {
    if (raw.empty()) {
        return false;
    }
    uint64_t acc = 0;
    for (char ch : raw) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        acc = acc * 10U + static_cast<uint64_t>(ch - '0');
        if (acc > 0xFFFFFFFFULL) {
            return false;
        }
    }
    out = static_cast<uint32_t>(acc);
    return true;
}

std::string EscapeField(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char ch : raw) {
        if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '|') {
            out += "\\|";
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::string UnescapeField(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '\\' || i + 1 >= raw.size()) {
            out.push_back(raw[i]);
            continue;
        }
        const char next = raw[++i];
        if (next == 'n') {
            out.push_back('\n');
        } else if (next == 'r') {
            out.push_back('\r');
        } else {
            out.push_back(next);
        }
    }
    return out;
}

std::size_t FindUnescapedPipe(const std::string& s, std::size_t start) {
    for (std::size_t i = start; i < s.size(); ++i) {
        if (s[i] == '\\') {
            ++i;
            continue;
        }
        if (s[i] == '|') {
            return i;
        }
    }
    return std::string::npos;
}

void ParseTrackIdList(const std::string& raw, std::vector<uint32_t>& out_ids) {
    out_ids.clear();
    std::size_t pos = 0;
    while (pos < raw.size()) {
        const std::size_t comma = raw.find(',', pos);
        const std::string token =
            (comma == std::string::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos);
        uint32_t id = 0;
        if (ParseUint32Strict(TrimAscii(token), id) && id != 0U) {
            out_ids.push_back(id);
        }
        if (comma == std::string::npos) {
            break;
        }
        pos = comma + 1;
    }
}

bool ParsePlaylistLine(const std::string& value, Playlist& out) {
    const std::size_t p1 = FindUnescapedPipe(value, 0);
    if (p1 == std::string::npos) {
        return false;
    }
    const std::size_t p2 = FindUnescapedPipe(value, p1 + 1);
    if (p2 == std::string::npos) {
        return false;
    }
    uint32_t id = 0;
    if (!ParseUint32Strict(value.substr(0, p1), id) || id == 0U) {
        return false;
    }
    out.id = id;
    out.name = UnescapeField(value.substr(p1 + 1, p2 - p1 - 1));
    ParseTrackIdList(value.substr(p2 + 1), out.track_ids);
    return !out.name.empty();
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

void AssignStorageError(platform::StorageError* out_err, platform::StorageError err) {
    if (out_err != nullptr) {
        *out_err = err;
    }
}

bool ParseUserStateLine(const std::string& key, const std::string& value, bool& schema_ok,
                        std::unordered_map<uint32_t, uint8_t>& ratings,
                        std::vector<uint32_t>& recent) {
    if (key == "schema_version") {
        uint32_t ver = 0;
        schema_ok = ParseUint32Strict(value, ver) &&
                    ver == MusicLibraryService::kUserStateSchemaVersion;
        return schema_ok;
    }
    if (key == "rating") {
        const std::size_t colon = value.find(':');
        uint32_t id = 0;
        uint32_t stars = 0;
        if (colon == std::string::npos || !ParseUint32Strict(value.substr(0, colon), id) ||
            !ParseUint32Strict(value.substr(colon + 1), stars)) {
            return false;
        }
        if (id != 0U && stars >= 1U && stars <= 5U) {
            ratings[id] = static_cast<uint8_t>(stars);
        }
        return true;
    }
    if (key == "recent") {
        uint32_t id = 0;
        if (!ParseUint32Strict(value, id)) {
            return false;
        }
        if (id != 0U && recent.size() < MusicLibraryService::kMaxRecentPlayed &&
            std::find(recent.begin(), recent.end(), id) == recent.end()) {
            recent.push_back(id);
        }
    }
    return true;
}

bool SplitKeyValue(const std::string& raw_line, std::string& out_key, std::string& out_value) {
    const std::string line = TrimAscii(raw_line);
    if (line.empty() || line[0] == '#') {
        return false;
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos || eq == 0) {
        return false;
    }
    out_key = TrimAscii(line.substr(0, eq));
    out_value = line.substr(eq + 1);
    return !out_key.empty();
}

bool ApplyPlaylistKv(const std::string& key, const std::string& value, bool& schema_ok,
                     uint32_t& file_next_id, uint32_t& max_id, std::vector<Playlist>& parsed) {
    if (key == "schema_version") {
        uint32_t ver = 0;
        schema_ok =
            ParseUint32Strict(TrimAscii(value), ver) && ver == MusicLibraryService::kUserStateSchemaVersion;
        return schema_ok;
    }
    if (key == "next_id") {
        ParseUint32Strict(TrimAscii(value), file_next_id);
        return true;
    }
    if (key != "playlist") {
        return true;
    }
    Playlist pl;
    if (!ParsePlaylistLine(value, pl)) {
        return false;
    }
    max_id = std::max(max_id, pl.id);
    parsed.push_back(std::move(pl));
    return true;
}

}  // namespace

MusicLibraryService::MusicLibraryService(platform::IRemovableStorage& sd_storage,
                                         platform::IInternalStorage& internal_storage)
    : sd_storage_(sd_storage), internal_storage_(internal_storage), index_store_(sd_storage) {}

LibraryStatus MusicLibraryService::Load() {
    LoadUserState();
    LoadPlaylists();
    last_status_ = LoadCache();
    ApplyRatingsToTracks();
    return last_status_;
}

LibraryStatus MusicLibraryService::LoadOrRebuildIfChanged(
    const std::function<void(const char*)>& on_stage) {
    LoadUserState();
    LoadPlaylists();
    index_persist_error_ = platform::StorageError::Ok;

    LibraryDirStamp live_stamp{};
    const platform::StorageError fp_err =
        ComputeDirFingerprint(sd_storage_, kMusicRoot, live_stamp, kMaxScanDepth);
    if (fp_err == platform::StorageError::NotPresent) {
        last_status_ = LoadCache();
        ApplyRatingsToTracks();
        if (last_status_ != LibraryStatus::LoadedFromCache) {
            last_status_ = LibraryStatus::SdNotPresent;
        }
        return last_status_;
    }

    const platform::StorageInfo sd_info = sd_storage_.GetInfo();
    if (fp_err == platform::StorageError::Ok) {
        const LibraryStatus cache_status = LoadCache();
        if (cache_status == LibraryStatus::LoadedFromCache && index_store_.IsOpen() &&
            index_store_.IsStampValid(live_stamp) && index_store_.HasAllSortedOrders() &&
            index_store_.HasAllGroupIndices()) {
            scan_capped_ = (live_stamp.mp3Count > index_store_.TrackCount());
            ApplyRatingsToTracks();
            last_status_ = LibraryStatus::LoadedFromCache;
            return last_status_;
        }
        if (cache_status == LibraryStatus::LoadedFromCache && index_store_.IsOpen() &&
            (sd_info.read_only || sd_info.simulated_full)) {
            index_persist_error_ = sd_info.read_only ? platform::StorageError::ReadOnly
                                                     : platform::StorageError::StorageFull;
            ApplyRatingsToTracks();
            last_status_ = LibraryStatus::LoadedFromCache;
            return last_status_;
        }
    }

    if (on_stage) {
        on_stage("Indexing library...");
    }
    return ScanAndRebuildCache();
}

LibraryStatus MusicLibraryService::ScanAndRebuildCache() {
    scan_capped_ = false;
    index_persist_error_ = platform::StorageError::Ok;
    LibraryDirStamp live_stamp{};
    const platform::StorageError err =
        ComputeDirFingerprint(sd_storage_, kMusicRoot, live_stamp, kMaxScanDepth);
    if (err == platform::StorageError::NotPresent) {
        last_status_ = LibraryStatus::SdNotPresent;
        return last_status_;
    }
    if (err != platform::StorageError::Ok && err != platform::StorageError::NotFound) {
        last_status_ = LibraryStatus::IoError;
        return last_status_;
    }

    std::vector<Track> scanned;
    ScanDirectoryRecursive(kMusicRoot, 0, scanned);
    SortTracksDeterministically(scanned);
    tracks_ = std::move(scanned);
    ApplyRatingsToTracks();

    const platform::StorageError save_err = SaveCache(&live_stamp);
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
                                                 std::vector<Track>& out_tracks) {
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

        std::vector<std::string> subdirs;
        std::vector<platform::StorageEntry> mp3_files;
        std::unordered_map<std::string, std::string> files_ci;
        for (const platform::StorageEntry& entry : entries) {
            if (IsIgnoredEntryName(entry.name)) {
                continue;
            }
            if (entry.is_directory) {
                subdirs.push_back(entry.relative_path);
                continue;
            }
            files_ci[ToLowerAscii(entry.name)] = entry.relative_path;
            if (HasExtensionCi(entry.name, ".mp3") || HasExtensionCi(entry.name, ".flac")) {
                mp3_files.push_back(entry);
            }
        }

        const std::string folder_cover =
            FindFirstMatchingFile(files_ci, kCoverNames.data(), kCoverNames.size());
        const std::string folder_gif =
            FindFirstMatchingFile(files_ci, kFolderGifNames.data(), kFolderGifNames.size());

        for (const platform::StorageEntry& mp3 : mp3_files) {
            if (out_tracks.size() >= kMaxTracks) {
                scan_capped_ = true;
                return;
            }
            ParsedTrackTags tags;
            const bool is_flac = HasExtensionCi(mp3.name, ".flac");
            const bool parsed = is_flac ? FlacParser::ParseFile(sd_storage_, mp3.relative_path,
                                                                mp3.size_bytes, tags)
                                        : Id3Parser::ParseFile(sd_storage_, mp3.relative_path,
                                                               mp3.size_bytes, tags);
            if (!parsed) {
                continue;
            }
            Track track;
            track.id = ComputeTrackId(mp3.relative_path);
            track.relative_path = mp3.relative_path;
            track.title = std::move(tags.title);
            track.artist = std::move(tags.artist);
            track.album_artist =
                !tags.album_artist.empty() ? std::move(tags.album_artist) : track.artist;
            track.album = std::move(tags.album);
            track.genre = std::move(tags.genre);
            track.track_number = tags.track_number;
            track.year = tags.year;
            track.duration_ms = tags.duration_ms;
            track.file_size_bytes = mp3.size_bytes;
            track.cover_path = folder_cover;
            track.gif_path = ResolveTrackGif(mp3.name, files_ci, folder_gif);
            track.has_embedded_art = tags.has_embedded_art;
            out_tracks.push_back(std::move(track));
        }

        // Push in reverse so traversal order matches recursive DFS.
        for (auto it = subdirs.rbegin(); it != subdirs.rend(); ++it) {
            stack.push_back({std::move(*it), cur.depth + 1U});
        }
    }
}

void MusicLibraryService::ApplyRatingsToTracks() {
    for (Track& track : tracks_) {
        const auto it = ratings_.find(track.id);
        track.rating = (it != ratings_.end()) ? it->second : 0U;
    }
}

uint32_t MusicLibraryService::GetIndexedTrackCount() const {
    return using_paged_index_ ? index_store_.TrackCount()
                              : static_cast<uint32_t>(tracks_.size());
}

bool MusicLibraryService::ReadIndexedTrackAt(uint32_t index, Track& out) {
    if (using_paged_index_) {
        if (!index_store_.ReadTrackAt(index, out)) {
            return false;
        }
        out.rating = GetRating(out.id);
        return true;
    }
    if (index >= tracks_.size()) {
        return false;
    }
    out = tracks_[index];
    return true;
}

bool MusicLibraryService::ReadSortedTrackAt(SortOrder order, uint32_t sorted_pos, Track& out) {
    if (!index_store_.ReadSortedTrackAt(order, sorted_pos, out)) {
        return false;
    }
    out.rating = GetRating(out.id);
    return true;
}

uint32_t MusicLibraryService::GetGroupCount(SortOrder order) const {
    return index_store_.GroupCount(order);
}

bool MusicLibraryService::ReadGroupAt(SortOrder order, uint32_t group_index,
                                      GroupEntry& out) const {
    return index_store_.ReadGroupAt(order, group_index, out);
}

bool MusicLibraryService::ReadGroupTrackAt(SortOrder order, uint32_t group_index,
                                           uint32_t track_offset, Track& out) const {
    if (!index_store_.ReadGroupTrackAt(order, group_index, track_offset, out)) {
        return false;
    }
    out.rating = GetRating(out.id);
    return true;
}

bool MusicLibraryService::ReadIndexedTrackSlice(uint32_t startIndex, uint32_t count,
                                                std::vector<Track>& out) {
    out.clear();
    if (using_paged_index_) {
        if (!index_store_.ReadTrackSlice(startIndex, count, out)) {
            return false;
        }
        for (Track& t : out) {
            t.rating = GetRating(t.id);
        }
        return true;
    }
    if (startIndex >= tracks_.size() || count == 0U) {
        return startIndex >= tracks_.size();
    }
    const std::size_t n = std::min<std::size_t>(count, tracks_.size() - startIndex);
    out.assign(tracks_.begin() + static_cast<std::ptrdiff_t>(startIndex),
               tracks_.begin() + static_cast<std::ptrdiff_t>(startIndex + n));
    return true;
}

LibraryStatus MusicLibraryService::LoadCache() {
    using_paged_index_ = false;
    const IndexStatus v2Status = index_store_.Open();
    if (v2Status == IndexStatus::Ok) {
        const uint32_t total = index_store_.TrackCount();
        if (total <= kPagedThreshold) {
            tracks_.clear();
            if (index_store_.ReadTrackSlice(0U, total, tracks_)) {
                return LibraryStatus::LoadedFromCache;
            }
            index_store_.Close();
            return LibraryStatus::CacheCorrupted;
        }
        // Large library (>2000 songs): stay disk-paged with bounded 128-slot LRU.
        tracks_.clear();
        using_paged_index_ = true;
        return LibraryStatus::LoadedFromCache;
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

platform::StorageError MusicLibraryService::SaveCache(const LibraryDirStamp* stamp) const {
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

void MusicLibraryService::LoadUserState() {
    ratings_.clear();
    recent_played_.clear();
    std::vector<uint8_t> bytes;
    if (internal_storage_.ReadFile(kLibraryStatePath, bytes, kMaxUserStateBytes) !=
        platform::StorageError::Ok) {
        return;
    }
    const std::string text(bytes.begin(), bytes.end());
    std::istringstream stream(text);
    std::string line;
    bool schema_ok = false;
    std::unordered_map<uint32_t, uint8_t> parsed_ratings;
    std::vector<uint32_t> parsed_recent;
    while (std::getline(stream, line)) {
        std::string key;
        std::string value;
        if (!SplitKeyValue(line, key, value)) {
            continue;
        }
        if (!ParseUserStateLine(key, TrimAscii(value), schema_ok, parsed_ratings, parsed_recent)) {
            return;
        }
    }
    if (!schema_ok) {
        return;
    }
    ratings_ = std::move(parsed_ratings);
    recent_played_ = std::move(parsed_recent);
}

platform::StorageError MusicLibraryService::SaveUserState() const {
    std::ostringstream oss;
    oss << "# Modern Player music library state\n"
        << "schema_version=" << kUserStateSchemaVersion << "\n";
    std::map<uint32_t, uint8_t> sorted_ratings(ratings_.begin(), ratings_.end());
    for (const auto& entry : sorted_ratings) {
        oss << "rating=" << entry.first << ":" << static_cast<unsigned>(entry.second) << "\n";
    }
    for (uint32_t id : recent_played_) {
        oss << "recent=" << id << "\n";
    }
    const std::string text = oss.str();
    return internal_storage_.WriteFileAtomic(kLibraryStatePath,
                                             std::vector<uint8_t>(text.begin(), text.end()));
}

void MusicLibraryService::LoadPlaylists() {
    playlists_.clear();
    next_playlist_id_ = 1;
    std::vector<uint8_t> bytes;
    if (internal_storage_.ReadFile(kPlaylistsPath, bytes, kMaxUserStateBytes) !=
        platform::StorageError::Ok) {
        return;
    }
    const std::string text(bytes.begin(), bytes.end());
    std::istringstream stream(text);
    std::string line;
    bool schema_ok = false;
    uint32_t max_id = 0;
    uint32_t file_next_id = 1;
    std::vector<Playlist> parsed;

    while (std::getline(stream, line)) {
        std::string key;
        std::string value;
        if (!SplitKeyValue(line, key, value)) {
            continue;
        }
        if (!ApplyPlaylistKv(key, value, schema_ok, file_next_id, max_id, parsed)) {
            return;
        }
    }
    if (!schema_ok) {
        return;
    }
    playlists_ = std::move(parsed);
    next_playlist_id_ = std::max(file_next_id, max_id + 1U);
}

platform::StorageError MusicLibraryService::SavePlaylists() const {
    std::ostringstream oss;
    oss << "# Modern Player playlists\n"
        << "schema_version=" << kUserStateSchemaVersion << "\n"
        << "next_id=" << next_playlist_id_ << "\n";
    for (const Playlist& pl : playlists_) {
        oss << "playlist=" << pl.id << "|" << EscapeField(pl.name) << "|";
        for (std::size_t i = 0; i < pl.track_ids.size(); ++i) {
            if (i > 0) oss << ",";
            oss << pl.track_ids[i];
        }
        oss << "\n";
    }
    const std::string text = oss.str();
    return internal_storage_.WriteFileAtomic(kPlaylistsPath,
                                             std::vector<uint8_t>(text.begin(), text.end()));
}

platform::StorageError MusicLibraryService::SetRating(uint32_t track_id, uint8_t rating) {
    if (track_id == 0U) {
        return platform::StorageError::InvalidPath;
    }
    const uint8_t clamped = std::min<uint8_t>(rating, 5U);
    if (clamped == 0U) {
        ratings_.erase(track_id);
    } else {
        ratings_[track_id] = clamped;
    }
    for (Track& track : tracks_) {
        if (track.id == track_id) {
            track.rating = clamped;
            break;
        }
    }
    return SaveUserState();
}

uint8_t MusicLibraryService::GetRating(uint32_t track_id) const {
    const auto it = ratings_.find(track_id);
    return (it != ratings_.end()) ? it->second : 0U;
}

platform::StorageError MusicLibraryService::RecordPlayed(uint32_t track_id) {
    if (track_id == 0U) {
        return platform::StorageError::InvalidPath;
    }
    recent_played_.erase(std::remove(recent_played_.begin(), recent_played_.end(), track_id),
                         recent_played_.end());
    recent_played_.insert(recent_played_.begin(), track_id);
    if (recent_played_.size() > kMaxRecentPlayed) {
        recent_played_.resize(kMaxRecentPlayed);
    }
    return SaveUserState();
}

Playlist* MusicLibraryService::FindPlaylistMutable(uint32_t playlist_id) {
    for (Playlist& pl : playlists_) {
        if (pl.id == playlist_id) {
            return &pl;
        }
    }
    return nullptr;
}

const Playlist* MusicLibraryService::FindPlaylist(uint32_t playlist_id) const {
    for (const Playlist& pl : playlists_) {
        if (pl.id == playlist_id) {
            return &pl;
        }
    }
    return nullptr;
}

bool MusicLibraryService::CreatePlaylist(const std::string& name, uint32_t& out_id,
                                         platform::StorageError* out_err) {
    const std::string trimmed = TrimAscii(name);
    if (trimmed.empty()) {
        AssignStorageError(out_err, platform::StorageError::InvalidPath);
        return false;
    }
    out_id = next_playlist_id_++;
    playlists_.push_back(Playlist{out_id, trimmed, {}});
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::RenamePlaylist(uint32_t playlist_id, const std::string& new_name,
                                         platform::StorageError* out_err) {
    const std::string trimmed = TrimAscii(new_name);
    Playlist* pl = FindPlaylistMutable(playlist_id);
    if (pl == nullptr || trimmed.empty()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    pl->name = trimmed;
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::DeletePlaylist(uint32_t playlist_id, platform::StorageError* out_err) {
    const auto it = std::find_if(playlists_.begin(), playlists_.end(),
                                 [playlist_id](const Playlist& pl) { return pl.id == playlist_id; });
    if (it == playlists_.end()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    playlists_.erase(it);
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::AddTrackToPlaylist(uint32_t playlist_id, uint32_t track_id,
                                             platform::StorageError* out_err) {
    Playlist* pl = FindPlaylistMutable(playlist_id);
    if (pl == nullptr || track_id == 0U) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    pl->track_ids.push_back(track_id);
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::RemoveTrackFromPlaylist(uint32_t playlist_id, uint32_t track_id,
                                                  platform::StorageError* out_err) {
    Playlist* pl = FindPlaylistMutable(playlist_id);
    if (pl == nullptr) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    const auto old_size = pl->track_ids.size();
    pl->track_ids.erase(std::remove(pl->track_ids.begin(), pl->track_ids.end(), track_id),
                        pl->track_ids.end());
    if (pl->track_ids.size() == old_size) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::MoveTrackInPlaylist(uint32_t playlist_id, std::size_t from_index,
                                              std::size_t to_index,
                                              platform::StorageError* out_err) {
    Playlist* pl = FindPlaylistMutable(playlist_id);
    if (pl == nullptr || from_index >= pl->track_ids.size() ||
        to_index >= pl->track_ids.size()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    const uint32_t id = pl->track_ids[from_index];
    pl->track_ids.erase(pl->track_ids.begin() + static_cast<std::ptrdiff_t>(from_index));
    pl->track_ids.insert(pl->track_ids.begin() + static_cast<std::ptrdiff_t>(to_index), id);
    const platform::StorageError err = SavePlaylists();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::FindTrackCopy(uint32_t track_id, Track& out) const {
    if (const Track* mem = FindTrack(track_id)) {
        out = *mem;
        return true;
    }
    if (!using_paged_index_ || !index_store_.FindTrackById(track_id, out)) {
        return false;
    }
    out.rating = GetRating(out.id);
    return true;
}

const Track* MusicLibraryService::FindTrack(uint32_t track_id) const {
    for (const Track& track : tracks_) {
        if (track.id == track_id) {
            return &track;
        }
    }
    return nullptr;
}

std::vector<Album> MusicLibraryService::ListAlbums() const {
    std::map<std::string, Album> grouped;
    for (const Track& t : tracks_) {
        Album& album = grouped[t.album];
        if (album.track_count == 0) {
            album.name = t.album;
            album.artist = t.artist;
        }
        if (album.cover_path.empty() && !t.cover_path.empty()) {
            album.cover_path = t.cover_path;
        }
        if (album.gif_path.empty() && !t.gif_path.empty()) {
            album.gif_path = t.gif_path;
        }
        album.track_ids.push_back(t.id);
        ++album.track_count;
    }
    std::vector<Album> out;
    out.reserve(grouped.size());
    for (auto& kv : grouped) {
        out.push_back(std::move(kv.second));
    }
    return out;
}

std::vector<Artist> MusicLibraryService::ListArtists() const {
    std::map<std::string, Artist> grouped;
    std::map<std::string, std::set<std::string>> album_sets;
    for (const Track& t : tracks_) {
        const std::string& key = !t.album_artist.empty() ? t.album_artist : t.artist;
        Artist& artist = grouped[key];
        artist.name = key;
        artist.track_ids.push_back(t.id);
        ++artist.track_count;
        album_sets[key].insert(t.album);
    }
    std::vector<Artist> out;
    out.reserve(grouped.size());
    for (auto& kv : grouped) {
        kv.second.album_count = static_cast<uint32_t>(album_sets[kv.first].size());
        out.push_back(std::move(kv.second));
    }
    return out;
}

std::vector<std::string> MusicLibraryService::ListGenres() const {
    std::set<std::string> unique;
    for (const Track& t : tracks_) {
        if (!t.genre.empty()) {
            unique.insert(t.genre);
        }
    }
    return std::vector<std::string>(unique.begin(), unique.end());
}

std::vector<Track> MusicLibraryService::ListRecentlyPlayed() const {
    std::vector<Track> out;
    for (uint32_t id : recent_played_) {
        Track t{};
        if (FindTrackCopy(id, t)) {
            out.push_back(std::move(t));
        }
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForAlbum(const std::string& album) const {
    std::vector<Track> out;
    for (const Track& t : tracks_) {
        if (t.album == album) {
            out.push_back(t);
        }
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForArtist(const std::string& artist) const {
    std::vector<Track> out;
    for (const Track& t : tracks_) {
        const std::string& key = !t.album_artist.empty() ? t.album_artist : t.artist;
        if (key == artist) {
            out.push_back(t);
        }
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForGenre(const std::string& genre) const {
    std::vector<Track> out;
    for (const Track& t : tracks_) {
        if (t.genre == genre) {
            out.push_back(t);
        }
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForPlaylist(uint32_t playlist_id) const {
    const Playlist* pl = FindPlaylist(playlist_id);
    if (pl == nullptr) {
        return {};
    }
    std::vector<Track> out;
    for (uint32_t id : pl->track_ids) {
        Track t{};
        if (FindTrackCopy(id, t)) {
            out.push_back(std::move(t));
        }
    }
    return out;
}

}  // namespace player::core
