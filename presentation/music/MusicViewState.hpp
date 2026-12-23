#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace player::presentation {

enum class RepeatMode {
    Off,
    All,
    One,
};

enum class ArtworkBgTier {
    SongGif,
    CoverColor,
    Fallback,
};

enum class MusicCategory {
    Albums,
    Artists,
    Genres,
    AllSongs,
    RecentlyPlayed,
    Playlists,
};

struct TrackInfo {
    uint32_t id = 0;
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    uint32_t durationSec = 0;
    uint32_t coverTintHex = 0x1A1E28;
    bool hasGif = false;
    bool hasCoverColor = false;
    uint8_t rating = 0;  // 0..5
    std::string coverPath;
    std::string gifPath;
    bool hasEmbeddedArt = false;
    std::string codecLabel;
    std::string albumArtist;
};

struct PlaylistInfo {
    uint32_t id = 0;
    std::string name;
    std::vector<std::size_t> trackIndices;
    std::vector<uint32_t> trackIds;
};

// Pure non-LVGL dummy state shared across Music screens and global transport hotkeys.
struct MusicViewState {
    std::vector<TrackInfo> tracks;
    std::vector<PlaylistInfo> playlists;
    std::vector<std::size_t> queue;
    std::vector<uint32_t> queueTrackIds;
    std::vector<std::size_t> recentlyPlayed;
    std::vector<uint32_t> recentTrackIds;

    std::size_t queueCursor = 0;
    uint32_t elapsedSec = 74;
    uint32_t elapsedRemainderMs = 0;
    bool isPlaying = false;
    bool shuffleEnabled = false;
    RepeatMode repeatMode = RepeatMode::Off;
    bool animatedArtworkEnabled = true;
    bool experimentalListThumbnails = false;

    // Live MusicLibraryService / PlaybackService fields (false in deterministic visual tests).
    bool liveMode = false;
    bool sdAvailable = true;
    bool displayAwake = true;
    bool isPagedLibrary = false;
    uint32_t totalTrackCount = 0;
    bool hasActiveTrack = false;
    TrackInfo activeTrack{};
    std::string statusMessage;

    static MusicViewState CreateSeeded();

    std::size_t CurrentTrackIndex() const;
    const TrackInfo& CurrentTrack() const;
    TrackInfo& CurrentTrackMutable();

    void TogglePlayPause();
    void NextTrack();
    void PrevTrack();
    void ToggleShuffle();
    void CycleRepeat();
    void SelectTrack(std::size_t trackIndex);
    void JumpToQueuePosition(std::size_t queuePos);
    void ShuffleAll();
    void SetCurrentRating(uint8_t rating);
    std::string CreateMockPlaylist();
    void AdvanceMs(uint64_t dtMs);

    ArtworkBgTier ActiveBgTier() const;
    static const char* RepeatModeName(RepeatMode mode);
    static const char* BgTierName(ArtworkBgTier tier);
    static const char* CategoryTitle(MusicCategory category);
    static std::string FormatDuration(uint32_t totalSec);
    static std::size_t PlaylistTrackCount(const PlaylistInfo& pl) {
        return !pl.trackIds.empty() ? pl.trackIds.size() : pl.trackIndices.size();
    }
    static std::size_t QueueSize(const MusicViewState& st) {
        return !st.queueTrackIds.empty() ? st.queueTrackIds.size() : st.queue.size();
    }
    bool HasAnyTracks() const {
        return !tracks.empty() || hasActiveTrack || totalTrackCount > 0U;
    }
    std::size_t TotalTrackCount() const {
        return (isPagedLibrary || (totalTrackCount > 0U && tracks.empty()))
                   ? static_cast<std::size_t>(totalTrackCount)
                   : tracks.size();
    }

    std::vector<std::string> UniqueAlbums() const;
    std::vector<std::string> UniqueArtists() const;
    std::vector<std::string> UniqueGenres() const;
    std::vector<std::size_t> TracksMatching(MusicCategory category,
                                            const std::string& filter) const;
};

}  // namespace player::presentation
