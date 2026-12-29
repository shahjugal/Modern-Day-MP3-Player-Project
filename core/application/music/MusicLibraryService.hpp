#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "application/music/LibraryIndexStore.hpp"
#include "domain/music/MusicTypes.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/IRemovableStorage.hpp"

namespace player::core {

enum class LibraryStatus {
    Ok,
    LoadedFromCache,
    SdNotPresent,
    CacheNotFound,
    CacheCorrupted,
    IoError,
};

inline const char* ToString(LibraryStatus status) {
    switch (status) {
        case LibraryStatus::Ok:
            return "Ok";
        case LibraryStatus::LoadedFromCache:
            return "LoadedFromCache";
        case LibraryStatus::SdNotPresent:
            return "SdNotPresent";
        case LibraryStatus::CacheNotFound:
            return "CacheNotFound";
        case LibraryStatus::CacheCorrupted:
            return "CacheCorrupted";
        case LibraryStatus::IoError:
            return "IoError";
    }
    return "IoError";
}

// Manages music library scanning (IRemovableStorage), rebuildable metadata cache,
// and persistent playlists/ratings/recently-played state (IInternalStorage).
class MusicLibraryService {
public:
    static constexpr const char* kMusicRoot = "Music";
    static constexpr const char* kCachePath = "cache/music_library.idx";
    static constexpr const char* kPlaylistsPath = "app_data/music/playlists.cfg";
    static constexpr const char* kLibraryStatePath = "app_data/music/library_state.cfg";

    static constexpr std::size_t kMaxTracks = LibraryIndexWriter::kMaxScanTracks;
    static constexpr std::size_t kPagedThreshold = 2000U;
    static constexpr std::size_t kMaxRecentPlayed = 50;
    static constexpr std::size_t kMaxScanDepth = 8;
    static constexpr std::size_t kMaxCacheBytes = 512U * 1024U;
    static constexpr std::size_t kMaxUserStateBytes = 128U * 1024U;
    static constexpr uint32_t kCacheSchemaVersion = 1;
    static constexpr uint32_t kUserStateSchemaVersion = 1;

    MusicLibraryService(platform::IRemovableStorage& sd_storage,
                        platform::IInternalStorage& internal_storage);

    LibraryStatus Load();
    LibraryStatus LoadOrRebuildIfChanged(
        const std::function<void(const char*)>& on_stage = {});
    LibraryStatus ScanAndRebuildCache();
    // Removes cached library index files under cache/ without touching playlists,
    // ratings, settings, or SD card media.
    platform::StorageError ClearCache();

    // Persistent user state (stored on IInternalStorage; survives SD removal).
    platform::StorageError SetRating(uint32_t track_id, uint8_t rating);
    uint8_t GetRating(uint32_t track_id) const;
    platform::StorageError RecordPlayed(uint32_t track_id);

    // Playlist CRUD (persisted atomically on IInternalStorage).
    bool CreatePlaylist(const std::string& name, uint32_t& out_id,
                        platform::StorageError* out_err = nullptr);
    bool RenamePlaylist(uint32_t playlist_id, const std::string& new_name,
                        platform::StorageError* out_err = nullptr);
    bool DeletePlaylist(uint32_t playlist_id, platform::StorageError* out_err = nullptr);
    bool AddTrackToPlaylist(uint32_t playlist_id, uint32_t track_id,
                            platform::StorageError* out_err = nullptr);
    bool RemoveTrackFromPlaylist(uint32_t playlist_id, uint32_t track_id,
                                 platform::StorageError* out_err = nullptr);
    bool MoveTrackInPlaylist(uint32_t playlist_id, std::size_t from_index, std::size_t to_index,
                             platform::StorageError* out_err = nullptr);

    // Queries (small libraries live in tracks_; >2000-track libraries page from v2 index).
    // Concurrent callers should prefer CopyAllSongs()/CopyPlaylists()/FindTrackCopy().
    const std::vector<Track>& ListAllSongs() const { return tracks_; }
    std::vector<Track> CopyAllSongs() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return tracks_;
    }
    uint32_t GetIndexedTrackCount() const;
    bool ReadIndexedTrackAt(uint32_t index, Track& out);
    bool ReadSortedTrackAt(SortOrder order, uint32_t sorted_pos, Track& out);
    uint32_t GetGroupCount(SortOrder order) const;
    bool ReadGroupAt(SortOrder order, uint32_t group_index, GroupEntry& out) const;
    bool ReadGroupTrackAt(SortOrder order, uint32_t group_index, uint32_t track_offset,
                          Track& out) const;
    bool ReadIndexedTrackSlice(uint32_t startIndex, uint32_t count, std::vector<Track>& out);
    bool IsUsingPagedIndex() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return using_paged_index_;
    }
    bool HasOpenIndex() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return index_store_.IsOpen();
    }
    bool IsScanCapped() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return scan_capped_;
    }
    platform::StorageError IndexPersistError() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return index_persist_error_;
    }
    bool FindTrackCopy(uint32_t track_id, Track& out) const;
    const Track* FindTrack(uint32_t track_id) const;
    std::vector<Album> ListAlbums() const;
    std::vector<Artist> ListArtists() const;
    std::vector<std::string> ListGenres() const;
    std::vector<Track> ListRecentlyPlayed() const;
    const std::vector<Playlist>& ListPlaylists() const { return playlists_; }
    std::vector<Playlist> CopyPlaylists() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return playlists_;
    }
    const Playlist* FindPlaylist(uint32_t playlist_id) const;

    std::vector<Track> GetTracksForAlbum(const std::string& album) const;
    std::vector<Track> GetTracksForArtist(const std::string& artist) const;
    std::vector<Track> GetTracksForGenre(const std::string& genre) const;
    std::vector<Track> GetTracksForPlaylist(uint32_t playlist_id) const;

    LibraryStatus LastStatus() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return last_status_;
    }

private:
    void ScanDirectoryRecursive(const std::string& rel_dir, std::size_t depth,
                                std::vector<Track>& out_tracks, bool& out_scan_capped) const;
    uint8_t GetRatingLocked(uint32_t track_id) const;
    bool FindTrackCopyLocked(uint32_t track_id, Track& out) const;
    const Track* FindTrackLocked(uint32_t track_id) const;
    void ApplyRatingsToTracksLocked();
    void LoadUserStateLocked();
    void LoadPlaylistsLocked();
    LibraryStatus LoadCacheLocked();
    platform::StorageError SaveCacheLocked(const LibraryDirStamp* stamp = nullptr) const;
    platform::StorageError SaveUserStateLocked() const;
    platform::StorageError SavePlaylistsLocked() const;
    Playlist* FindPlaylistMutableLocked(uint32_t playlist_id);
    const Playlist* FindPlaylistLocked(uint32_t playlist_id) const;

    // Lock order: PlaybackService::mutex_ -> MusicLibraryService::mutex_
    //             -> LibraryIndexStore::ioMutex_ -> storage mutex.
    mutable std::mutex mutex_;
    platform::IRemovableStorage& sd_storage_;
    platform::IInternalStorage& internal_storage_;
    LibraryIndexStore index_store_;
    bool using_paged_index_ = false;
    bool scan_capped_ = false;
    platform::StorageError index_persist_error_ = platform::StorageError::Ok;
    std::vector<Track> tracks_;
    std::vector<Playlist> playlists_;
    std::unordered_map<uint32_t, uint8_t> ratings_;
    std::vector<uint32_t> recent_played_;
    uint32_t next_playlist_id_ = 1;
    LibraryStatus last_status_ = LibraryStatus::CacheNotFound;
};

}  // namespace player::core
