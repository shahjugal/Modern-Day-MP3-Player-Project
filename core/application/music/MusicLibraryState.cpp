#include "application/music/Id3TagHelpers.hpp"
#include "application/music/MusicLibraryService.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace player::core {
namespace {

using id3_helpers::TrimAscii;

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

void MusicLibraryService::LoadUserStateLocked() {
    ratings_.clear();
    recent_played_.clear();
    std::vector<uint8_t> bytes;
    if (internal_storage_.ReadFile(kLibraryStatePath, bytes, kMaxUserStateBytes) !=
        platform::StorageError::Ok) {
        return;
    }
    std::istringstream stream(std::string(bytes.begin(), bytes.end()));
    std::string line;
    bool schema_ok = false;
    std::unordered_map<uint32_t, uint8_t> parsed_ratings;
    std::vector<uint32_t> parsed_recent;
    while (std::getline(stream, line)) {
        std::string key;
        std::string value;
        if (!SplitKeyValue(line, key, value)) continue;
        if (!ParseUserStateLine(key, TrimAscii(value), schema_ok, parsed_ratings, parsed_recent)) {
            return;
        }
    }
    if (!schema_ok) return;
    ratings_ = std::move(parsed_ratings);
    recent_played_ = std::move(parsed_recent);
}

platform::StorageError MusicLibraryService::SaveUserStateLocked() const {
    std::ostringstream oss;
    oss << "# Modern Player music library state\n"
        << "schema_version=" << kUserStateSchemaVersion << "\n";
    std::map<uint32_t, uint8_t> sorted_ratings(ratings_.begin(), ratings_.end());
    for (const auto& entry : sorted_ratings) {
        oss << "rating=" << entry.first << ":" << static_cast<unsigned>(entry.second) << "\n";
    }
    for (uint32_t id : recent_played_) oss << "recent=" << id << "\n";
    const std::string text = oss.str();
    return internal_storage_.WriteFileAtomic(kLibraryStatePath,
                                             std::vector<uint8_t>(text.begin(), text.end()));
}

void MusicLibraryService::LoadPlaylistsLocked() {
    playlists_.clear();
    next_playlist_id_ = 1;
    std::vector<uint8_t> bytes;
    if (internal_storage_.ReadFile(kPlaylistsPath, bytes, kMaxUserStateBytes) !=
        platform::StorageError::Ok) {
        return;
    }
    std::istringstream stream(std::string(bytes.begin(), bytes.end()));
    std::string line;
    bool schema_ok = false;
    uint32_t max_id = 0;
    uint32_t file_next_id = 1;
    std::vector<Playlist> parsed;
    while (std::getline(stream, line)) {
        std::string key;
        std::string value;
        if (!SplitKeyValue(line, key, value)) continue;
        if (!ApplyPlaylistKv(key, value, schema_ok, file_next_id, max_id, parsed)) return;
    }
    if (!schema_ok) return;
    playlists_ = std::move(parsed);
    next_playlist_id_ = std::max(file_next_id, max_id + 1U);
}

platform::StorageError MusicLibraryService::SavePlaylistsLocked() const {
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
    if (track_id == 0U) return platform::StorageError::InvalidPath;
    std::lock_guard<std::mutex> lock(mutex_);
    const uint8_t clamped = std::min<uint8_t>(rating, 5U);
    if (clamped == 0U) {
        ratings_.erase(track_id);
    } else {
        ratings_[track_id] = clamped;
    }
    for (Track& track : tracks_) {
        if (track.id == track_id) { track.rating = clamped; break; }
    }
    return SaveUserStateLocked();
}

uint8_t MusicLibraryService::GetRatingLocked(uint32_t track_id) const {
    const auto it = ratings_.find(track_id);
    return (it != ratings_.end()) ? it->second : 0U;
}

uint8_t MusicLibraryService::GetRating(uint32_t track_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return GetRatingLocked(track_id);
}

platform::StorageError MusicLibraryService::RecordPlayed(uint32_t track_id) {
    if (track_id == 0U) return platform::StorageError::InvalidPath;
    std::lock_guard<std::mutex> lock(mutex_);
    recent_played_.erase(std::remove(recent_played_.begin(), recent_played_.end(), track_id),
                         recent_played_.end());
    recent_played_.insert(recent_played_.begin(), track_id);
    if (recent_played_.size() > kMaxRecentPlayed) recent_played_.resize(kMaxRecentPlayed);
    return SaveUserStateLocked();
}

Playlist* MusicLibraryService::FindPlaylistMutableLocked(uint32_t playlist_id) {
    for (Playlist& pl : playlists_) {
        if (pl.id == playlist_id) return &pl;
    }
    return nullptr;
}

const Playlist* MusicLibraryService::FindPlaylistLocked(uint32_t playlist_id) const {
    for (const Playlist& pl : playlists_) {
        if (pl.id == playlist_id) return &pl;
    }
    return nullptr;
}

const Playlist* MusicLibraryService::FindPlaylist(uint32_t playlist_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return FindPlaylistLocked(playlist_id);
}

bool MusicLibraryService::CreatePlaylist(const std::string& name, uint32_t& out_id,
                                         platform::StorageError* out_err) {
    const std::string trimmed = TrimAscii(name);
    if (trimmed.empty()) {
        AssignStorageError(out_err, platform::StorageError::InvalidPath);
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    out_id = next_playlist_id_++;
    playlists_.push_back(Playlist{out_id, trimmed, {}});
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::RenamePlaylist(uint32_t playlist_id, const std::string& new_name,
                                         platform::StorageError* out_err) {
    const std::string trimmed = TrimAscii(new_name);
    std::lock_guard<std::mutex> lock(mutex_);
    Playlist* pl = FindPlaylistMutableLocked(playlist_id);
    if (pl == nullptr || trimmed.empty()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    pl->name = trimmed;
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::DeletePlaylist(uint32_t playlist_id, platform::StorageError* out_err) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = std::find_if(playlists_.begin(), playlists_.end(),
                                 [playlist_id](const Playlist& pl) { return pl.id == playlist_id; });
    if (it == playlists_.end()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    playlists_.erase(it);
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::AddTrackToPlaylist(uint32_t playlist_id, uint32_t track_id,
                                             platform::StorageError* out_err) {
    std::lock_guard<std::mutex> lock(mutex_);
    Playlist* pl = FindPlaylistMutableLocked(playlist_id);
    if (pl == nullptr || track_id == 0U) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    pl->track_ids.push_back(track_id);
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::RemoveTrackFromPlaylist(uint32_t playlist_id, uint32_t track_id,
                                                  platform::StorageError* out_err) {
    std::lock_guard<std::mutex> lock(mutex_);
    Playlist* pl = FindPlaylistMutableLocked(playlist_id);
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
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::MoveTrackInPlaylist(uint32_t playlist_id, std::size_t from_index,
                                              std::size_t to_index,
                                              platform::StorageError* out_err) {
    std::lock_guard<std::mutex> lock(mutex_);
    Playlist* pl = FindPlaylistMutableLocked(playlist_id);
    if (pl == nullptr || from_index >= pl->track_ids.size() || to_index >= pl->track_ids.size()) {
        AssignStorageError(out_err, platform::StorageError::NotFound);
        return false;
    }
    const uint32_t id = pl->track_ids[from_index];
    pl->track_ids.erase(pl->track_ids.begin() + static_cast<std::ptrdiff_t>(from_index));
    pl->track_ids.insert(pl->track_ids.begin() + static_cast<std::ptrdiff_t>(to_index), id);
    const platform::StorageError err = SavePlaylistsLocked();
    AssignStorageError(out_err, err);
    return err == platform::StorageError::Ok;
}

bool MusicLibraryService::FindTrackCopyLocked(uint32_t track_id, Track& out) const {
    if (const Track* mem = FindTrackLocked(track_id)) { out = *mem; return true; }
    if (!using_paged_index_ || !index_store_.FindTrackById(track_id, out)) return false;
    out.rating = GetRatingLocked(out.id);
    return true;
}

bool MusicLibraryService::FindTrackCopy(uint32_t track_id, Track& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return FindTrackCopyLocked(track_id, out);
}

const Track* MusicLibraryService::FindTrackLocked(uint32_t track_id) const {
    for (const Track& track : tracks_) {
        if (track.id == track_id) return &track;
    }
    return nullptr;
}

const Track* MusicLibraryService::FindTrack(uint32_t track_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return FindTrackLocked(track_id);
}

std::vector<Album> MusicLibraryService::ListAlbums() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::map<std::string, Album> grouped;
    for (const Track& t : tracks_) {
        Album& album = grouped[t.album];
        if (album.track_count == 0) { album.name = t.album; album.artist = t.artist; }
        if (album.cover_path.empty() && !t.cover_path.empty()) album.cover_path = t.cover_path;
        if (album.gif_path.empty() && !t.gif_path.empty()) album.gif_path = t.gif_path;
        album.track_ids.push_back(t.id);
        ++album.track_count;
    }
    std::vector<Album> out;
    out.reserve(grouped.size());
    for (auto& kv : grouped) out.push_back(std::move(kv.second));
    return out;
}

std::vector<Artist> MusicLibraryService::ListArtists() const {
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
    std::set<std::string> unique;
    for (const Track& t : tracks_) {
        if (!t.genre.empty()) unique.insert(t.genre);
    }
    return std::vector<std::string>(unique.begin(), unique.end());
}

std::vector<Track> MusicLibraryService::ListRecentlyPlayed() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Track> out;
    for (uint32_t id : recent_played_) {
        Track t{};
        if (FindTrackCopyLocked(id, t)) out.push_back(std::move(t));
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForAlbum(const std::string& album) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Track> out;
    for (const Track& t : tracks_) if (t.album == album) out.push_back(t);
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForArtist(const std::string& artist) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Track> out;
    for (const Track& t : tracks_) {
        if ((!t.album_artist.empty() ? t.album_artist : t.artist) == artist) out.push_back(t);
    }
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForGenre(const std::string& genre) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Track> out;
    for (const Track& t : tracks_) if (t.genre == genre) out.push_back(t);
    return out;
}

std::vector<Track> MusicLibraryService::GetTracksForPlaylist(uint32_t playlist_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const Playlist* pl = FindPlaylistLocked(playlist_id);
    if (pl == nullptr) return {};
    std::vector<Track> out;
    for (uint32_t id : pl->track_ids) {
        Track t{};
        if (FindTrackCopyLocked(id, t)) out.push_back(std::move(t));
    }
    return out;
}

}  // namespace player::core
