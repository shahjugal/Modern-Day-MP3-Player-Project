#include "music/MusicViewState.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace player::presentation {

namespace {

bool LessAsciiCi(const std::string& a, const std::string& b) {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
        const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
        if (ca != cb) {
            return ca < cb;
        }
    }
    return a.size() < b.size();
}

void AppendUnique(std::vector<std::string>& out, const std::string& value) {
    if (std::find(out.begin(), out.end(), value) == out.end()) {
        out.push_back(value);
    }
}

void RotateTracksForShuffle(std::vector<std::size_t>& queue, std::size_t trackCount) {
    queue.clear();
    for (std::size_t i = 0; i < trackCount; ++i) {
        queue.push_back((i * 5 + 1) % trackCount);
    }
}

}  // namespace

MusicViewState MusicViewState::CreateSeeded() {
    MusicViewState state;
    state.tracks = {
        {0, "Midnight Drive", "Kairo", "Midnight Echoes", "Synthwave", 222, 0x1F3A5F, true, true, 4,
         "", "", false},
        {0, "Neon Rain", "Vespera", "City Lights", "Lo-Fi", 189, 0x3E234A, false, true, 5, "", "",
         false},
        {0, "Quiet Harbor", "Solen", "Harbor Dawn", "Ambient", 254, 0x1A1E28, false, false, 3, "",
         "", false},
        {0, "Analog Sunset", "Kairo", "Midnight Echoes", "Synthwave", 206, 0x3B2B1F, true, true, 4,
         "", "", false},
        {0, "Glass Skyline", "Vespera", "City Lights", "Lo-Fi", 175, 0x1B3B3A, false, true, 3, "",
         "", false},
        {0, "Still Water", "Solen", "Harbor Dawn", "Ambient", 290, 0x1A1E28, false, false, 5, "", "",
         false},
    };
    state.playlists = {
        {0, "Night Drive", {0, 3, 1}},
        {0, "Focus Flow", {2, 4, 5}},
    };
    state.queue = {0, 1, 2, 3, 4, 5};
    state.recentlyPlayed = {1, 0, 3};
    state.queueCursor = 0;
    state.elapsedSec = 74;
    return state;
}

std::size_t MusicViewState::CurrentTrackIndex() const {
    if (queue.empty() || tracks.empty()) {
        return 0;
    }
    const std::size_t safeCursor = std::min(queueCursor, queue.size() - 1);
    return std::min(queue[safeCursor], tracks.size() - 1);
}

const TrackInfo& MusicViewState::CurrentTrack() const {
    static const TrackInfo kEmptyTrack{0, "No Track", "Music Library", "", "", 0,
                                       0x1A1E28, false, false, 0, "", "", false};
    if (hasActiveTrack && isPagedLibrary) {
        return activeTrack;
    }
    if (tracks.empty()) {
        return hasActiveTrack ? activeTrack : kEmptyTrack;
    }
    return tracks[CurrentTrackIndex()];
}

TrackInfo& MusicViewState::CurrentTrackMutable() {
    if (hasActiveTrack && isPagedLibrary) {
        return activeTrack;
    }
    return tracks[CurrentTrackIndex()];
}

void MusicViewState::TogglePlayPause() {
    isPlaying = !isPlaying;
}

void MusicViewState::NextTrack() {
    if (queue.empty()) {
        return;
    }
    if (repeatMode == RepeatMode::One) {
        elapsedSec = 0;
        return;
    }
    queueCursor = (queueCursor + 1) % queue.size();
    elapsedSec = 0;
    elapsedRemainderMs = 0;
}

void MusicViewState::PrevTrack() {
    if (queue.empty()) {
        return;
    }
    if (elapsedSec > 5) {
        elapsedSec = 0;
        elapsedRemainderMs = 0;
        return;
    }
    queueCursor = (queueCursor == 0) ? (queue.size() - 1) : (queueCursor - 1);
    elapsedSec = 0;
    elapsedRemainderMs = 0;
}

void MusicViewState::ToggleShuffle() {
    shuffleEnabled = !shuffleEnabled;
}

void MusicViewState::CycleRepeat() {
    switch (repeatMode) {
        case RepeatMode::Off:
            repeatMode = RepeatMode::All;
            return;
        case RepeatMode::All:
            repeatMode = RepeatMode::One;
            return;
        case RepeatMode::One:
            repeatMode = RepeatMode::Off;
            return;
    }
}

void MusicViewState::SelectTrack(std::size_t trackIndex) {
    if (trackIndex >= tracks.size()) {
        return;
    }
    const auto it = std::find(queue.begin(), queue.end(), trackIndex);
    if (it != queue.end()) {
        queueCursor = static_cast<std::size_t>(it - queue.begin());
    } else {
        queue.push_back(trackIndex);
        queueCursor = queue.size() - 1;
    }
    elapsedSec = 0;
    elapsedRemainderMs = 0;
    isPlaying = true;
}

void MusicViewState::JumpToQueuePosition(std::size_t queuePos) {
    if (queuePos >= queue.size()) {
        return;
    }
    queueCursor = queuePos;
    elapsedSec = 0;
    elapsedRemainderMs = 0;
    isPlaying = true;
}

void MusicViewState::ShuffleAll() {
    if (tracks.empty()) {
        return;
    }
    shuffleEnabled = true;
    RotateTracksForShuffle(queue, tracks.size());
    queueCursor = 0;
    elapsedSec = 0;
    elapsedRemainderMs = 0;
    isPlaying = true;
}

void MusicViewState::SetCurrentRating(uint8_t rating) {
    if (tracks.empty()) {
        return;
    }
    CurrentTrackMutable().rating = std::min<uint8_t>(rating, 5);
}

std::string MusicViewState::CreateMockPlaylist() {
    const std::string name = "Playlist " + std::to_string(playlists.size() + 1);
    std::vector<std::size_t> seedTracks;
    if (!tracks.empty()) {
        seedTracks.push_back(CurrentTrackIndex());
    }
    playlists.push_back(PlaylistInfo{0, name, std::move(seedTracks)});
    return name;
}

void MusicViewState::AdvanceMs(uint64_t dtMs) {
    if (liveMode || !isPlaying || tracks.empty()) {
        return;
    }
    const uint64_t totalMs = static_cast<uint64_t>(elapsedRemainderMs) + dtMs;
    const uint32_t addSec = static_cast<uint32_t>(totalMs / 1000U);
    elapsedRemainderMs = static_cast<uint32_t>(totalMs % 1000U);
    if (addSec == 0) {
        return;
    }
    elapsedSec += addSec;
    if (elapsedSec >= CurrentTrack().durationSec) {
        NextTrack();
    }
}

ArtworkBgTier MusicViewState::ActiveBgTier() const {
    if (tracks.empty()) {
        return ArtworkBgTier::Fallback;
    }
    const TrackInfo& track = CurrentTrack();
    if (track.hasGif && animatedArtworkEnabled) {
        return ArtworkBgTier::SongGif;
    }
    if (track.hasCoverColor) {
        return ArtworkBgTier::CoverColor;
    }
    return ArtworkBgTier::Fallback;
}

const char* MusicViewState::RepeatModeName(RepeatMode mode) {
    switch (mode) {
        case RepeatMode::Off:
            return "Off";
        case RepeatMode::All:
            return "All";
        case RepeatMode::One:
            return "1";
    }
    return "Off";
}

const char* MusicViewState::BgTierName(ArtworkBgTier tier) {
    switch (tier) {
        case ArtworkBgTier::SongGif:
            return "Song GIF";
        case ArtworkBgTier::CoverColor:
            return "Cover Color";
        case ArtworkBgTier::Fallback:
            return "Fallback";
    }
    return "Fallback";
}

const char* MusicViewState::CategoryTitle(MusicCategory category) {
    switch (category) {
        case MusicCategory::Albums:
            return "Albums";
        case MusicCategory::Artists:
            return "Artists";
        case MusicCategory::Genres:
            return "Genres";
        case MusicCategory::AllSongs:
            return "All Songs";
        case MusicCategory::RecentlyPlayed:
            return "Recently Played";
        case MusicCategory::Playlists:
            return "Playlists";
    }
    return "Music";
}

std::string MusicViewState::FormatDuration(uint32_t totalSec) {
    const uint32_t mins = totalSec / 60U;
    const uint32_t secs = totalSec % 60U;
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u:%02u", static_cast<unsigned>(mins),
                  static_cast<unsigned>(secs));
    return buf;
}

std::vector<std::string> MusicViewState::UniqueAlbums() const {
    std::vector<std::string> out;
    for (const auto& t : tracks) {
        AppendUnique(out, t.album);
    }
    std::sort(out.begin(), out.end(), LessAsciiCi);
    return out;
}

std::vector<std::string> MusicViewState::UniqueArtists() const {
    std::vector<std::string> out;
    for (const auto& t : tracks) {
        AppendUnique(out, !t.albumArtist.empty() ? t.albumArtist : t.artist);
    }
    std::sort(out.begin(), out.end(), LessAsciiCi);
    return out;
}

std::vector<std::string> MusicViewState::UniqueGenres() const {
    std::vector<std::string> out;
    for (const auto& t : tracks) {
        AppendUnique(out, t.genre);
    }
    std::sort(out.begin(), out.end(), LessAsciiCi);
    return out;
}

std::vector<std::size_t> MusicViewState::TracksMatching(MusicCategory category,
                                                        const std::string& filter) const {
    if (category == MusicCategory::RecentlyPlayed) {
        return recentlyPlayed;
    }
    if (category == MusicCategory::Playlists) {
        for (const auto& pl : playlists) {
            if (pl.name == filter) {
                return pl.trackIndices;
            }
        }
        return {};
    }
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto& t = tracks[i];
        const bool match =
            (category == MusicCategory::AllSongs) ||
            (category == MusicCategory::Albums && t.album == filter) ||
            (category == MusicCategory::Artists &&
             (!t.albumArtist.empty() ? t.albumArtist : t.artist) == filter) ||
            (category == MusicCategory::Genres && t.genre == filter);
        if (match) {
            out.push_back(i);
        }
    }
    if (category == MusicCategory::AllSongs) {
        std::sort(out.begin(), out.end(), [this](std::size_t a, std::size_t b) {
            if (tracks[a].title != tracks[b].title) {
                return LessAsciiCi(tracks[a].title, tracks[b].title);
            }
            return a < b;
        });
    }
    return out;
}

}  // namespace player::presentation
