#include "music/MusicPresenter.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

#include "application/music/ArtworkPolicy.hpp"
#include "application/music/FlacParser.hpp"
#include "application/music/Id3Parser.hpp"

namespace player::presentation {
namespace {

RepeatMode MapRepeatMode(core::RepeatMode mode) {
    switch (mode) {
        case core::RepeatMode::Off:
            return RepeatMode::Off;
        case core::RepeatMode::All:
            return RepeatMode::All;
        case core::RepeatMode::One:
            return RepeatMode::One;
    }
    return RepeatMode::Off;
}

bool SortOrderForCategory(MusicCategory category, core::SortOrder& outOrder) {
    if (category == MusicCategory::Artists) {
        outOrder = core::SortOrder::Artist;
        return true;
    }
    if (category == MusicCategory::Albums) {
        outOrder = core::SortOrder::Album;
        return true;
    }
    if (category == MusicCategory::Genres) {
        outOrder = core::SortOrder::Genre;
        return true;
    }
    return false;
}

uint32_t AccentTintForTrack(const uint32_t id) {
    static constexpr std::array<uint32_t, 5> kTints = {0x1F3A5F, 0x3E234A, 0x3B2B1F, 0x1B3B3A,
                                                       0x2D2A4A};
    return kTints[id % kTints.size()];
}

TrackInfo MapTrack(const core::Track& t) {
    TrackInfo info;
    info.id = t.id;
    info.title = t.title;
    info.artist = t.artist;
    info.albumArtist = t.album_artist;
    info.album = t.album;
    info.genre = t.genre;
    info.durationSec = t.duration_ms / 1000U;
    info.coverTintHex = AccentTintForTrack(t.id);
    info.hasGif = !t.gif_path.empty();
    info.hasCoverColor = !t.cover_path.empty() || t.has_embedded_art;
    info.rating = t.rating;
    info.coverPath = t.cover_path;
    info.gifPath = t.gif_path;
    info.hasEmbeddedArt = t.has_embedded_art;
    const std::size_t dot = t.relative_path.rfind('.');
    if (dot != std::string::npos) {
        std::string ext = t.relative_path.substr(dot + 1U);
        for (char& ch : ext) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        info.codecLabel = std::move(ext);
    }
    return info;
}

}  // namespace

MusicPresenter::MusicPresenter(core::MusicLibraryService& library, core::PlaybackService& playback,
                               platform::IRemovableStorage& sdStorage, MusicViewState& viewState)
    : library_(library), playback_(playback), sdStorage_(sdStorage), viewState_(viewState) {
    viewState_.liveMode = true;
}

core::LibraryStatus MusicPresenter::Initialize(const std::function<void(const char*)>& onStage) {
    const core::LibraryStatus status = library_.LoadOrRebuildIfChanged(onStage);
    RebuildLibraryView();
    SyncFromPlayback();
    return status;
}

core::LibraryStatus MusicPresenter::RescanLibrary() {
    const core::LibraryStatus status = library_.ScanAndRebuildCache();
    RebuildLibraryView();
    if (status == core::LibraryStatus::SdNotPresent) {
        viewState_.statusMessage = "SD removed (using cache)";
    } else if (status == core::LibraryStatus::Ok && viewState_.totalTrackCount == 0U) {
        viewState_.statusMessage = "No audio files in sdcard/Music/";
    } else if (status == core::LibraryStatus::Ok) {
        char buf[80]{};
        if (library_.IndexPersistError() != platform::StorageError::Ok) {
            std::snprintf(buf, sizeof(buf), "Scanned %u tracks (index not saved)",
                          static_cast<unsigned>(viewState_.totalTrackCount));
        } else if (library_.IsScanCapped()) {
            std::snprintf(buf, sizeof(buf), "Capped at %u tracks",
                          static_cast<unsigned>(viewState_.totalTrackCount));
        } else {
            std::snprintf(buf, sizeof(buf), "Scanned %u tracks",
                          static_cast<unsigned>(viewState_.totalTrackCount));
        }
        viewState_.statusMessage = buf;
    } else {
        viewState_.statusMessage = std::string("Scan error: ") + core::ToString(status);
    }
    SyncFromPlayback();
    return status;
}

void MusicPresenter::RebuildLibraryView() {
    viewState_.liveMode = true;
    viewState_.sdAvailable = sdStorage_.GetInfo().available;
    viewState_.tracks.clear();
    idToIndex_.clear();
    viewState_.isPagedLibrary = library_.IsUsingPagedIndex();
    viewState_.totalTrackCount = library_.GetIndexedTrackCount();

    if (!viewState_.isPagedLibrary) {
        const std::vector<core::Track> songs = library_.CopyAllSongs();
        viewState_.tracks.reserve(songs.size());
        for (std::size_t i = 0; i < songs.size(); ++i) {
            viewState_.tracks.push_back(MapTrack(songs[i]));
            idToIndex_[songs[i].id] = i;
        }
    }

    viewState_.playlists.clear();
    for (const core::Playlist& pl : library_.CopyPlaylists()) {
        viewState_.playlists.push_back(
            PlaylistInfo{pl.id, pl.name, MapTrackIdsToIndices(pl.track_ids), pl.track_ids});
    }

    viewState_.recentlyPlayed.clear();
    viewState_.recentTrackIds.clear();
    for (const core::Track& recent : library_.ListRecentlyPlayed()) {
        viewState_.recentTrackIds.push_back(recent.id);
        const auto it = idToIndex_.find(recent.id);
        if (it != idToIndex_.end()) {
            viewState_.recentlyPlayed.push_back(it->second);
        }
    }

    lastQueueIds_.clear();
    ++libraryVersion_;
    RefreshStatusMessage({});
}

void MusicPresenter::SyncFromPlayback() {
    const core::PlaybackSnapshot snap = playback_.GetSnapshot();
    const bool sdNow = sdStorage_.GetInfo().available;
    viewState_.sdAvailable = sdNow;
    playbackState_ = snap.state;
    hasLoadedTrack_ = snap.has_track;
    viewState_.isPlaying = (snap.state == core::PlaybackState::Playing);
    viewState_.shuffleEnabled = snap.shuffle;
    viewState_.repeatMode = MapRepeatMode(snap.repeat_mode);
    viewState_.elapsedSec = static_cast<uint32_t>(snap.position_ms / 1000ULL);
    SyncQueueIfChanged(snap);
    RefreshStatusMessage(snap.last_error);

    viewState_.hasActiveTrack = snap.has_track;
    if (snap.has_track) {
        viewState_.activeTrack = MapTrack(snap.current_track);
        viewState_.activeTrack.rating = library_.GetRating(snap.current_track.id);
        if (snap.duration_ms > 0ULL) {
            viewState_.activeTrack.durationSec =
                static_cast<uint32_t>(snap.duration_ms / 1000ULL);
        }
        const auto it = idToIndex_.find(snap.current_track.id);
        if (it != idToIndex_.end()) {
            viewState_.tracks[it->second].rating = viewState_.activeTrack.rating;
            if (snap.duration_ms > 0ULL) {
                viewState_.tracks[it->second].durationSec = viewState_.activeTrack.durationSec;
            }
        }
    }
}

void MusicPresenter::HandleStorageChanged() {
    const bool sdNow = sdStorage_.GetInfo().available;
    viewState_.sdAvailable = sdNow;
    if (!sdNow) {
        playback_.HandleStorageRemoved();
    }
    SyncFromPlayback();
}

void MusicPresenter::PlaySubset(const std::vector<std::size_t>& trackIndices, std::size_t startPos,
                                bool shuffleNow) {
    if (trackIndices.empty()) {
        return;
    }
    std::vector<uint32_t> ids;
    ids.reserve(trackIndices.size());
    for (std::size_t idx : trackIndices) {
        if (idx < viewState_.tracks.size()) {
            ids.push_back(viewState_.tracks[idx].id);
        }
    }
    if (ids.empty()) {
        return;
    }
    const std::size_t clampedStart = std::min(startPos, ids.size() - 1);
    playback_.PlayQueue(ids, clampedStart, shuffleNow);
    SyncFromPlayback();
    // Refresh Recently Played ordering after track start.
    viewState_.recentlyPlayed.clear();
    viewState_.recentTrackIds.clear();
    for (const core::Track& recent : library_.ListRecentlyPlayed()) {
        viewState_.recentTrackIds.push_back(recent.id);
        const auto it = idToIndex_.find(recent.id);
        if (it != idToIndex_.end()) {
            viewState_.recentlyPlayed.push_back(it->second);
        }
    }
}

void MusicPresenter::PlayTrackIds(const std::vector<uint32_t>& trackIds, std::size_t startPos,
                                  bool shuffleNow) {
    if (trackIds.empty()) {
        return;
    }
    const std::size_t clampedStart = std::min(startPos, trackIds.size() - 1U);
    playback_.PlayQueue(trackIds, clampedStart, shuffleNow);
    SyncFromPlayback();
    viewState_.recentlyPlayed.clear();
    viewState_.recentTrackIds.clear();
    for (const core::Track& recent : library_.ListRecentlyPlayed()) {
        viewState_.recentTrackIds.push_back(recent.id);
        const auto it = idToIndex_.find(recent.id);
        if (it != idToIndex_.end()) {
            viewState_.recentlyPlayed.push_back(it->second);
        }
    }
}

bool MusicPresenter::FetchTrackById(uint32_t trackId, TrackInfo& out) const {
    if (trackId == 0U) {
        return false;
    }
    const auto it = idToIndex_.find(trackId);
    if (it != idToIndex_.end() && it->second < viewState_.tracks.size()) {
        out = viewState_.tracks[it->second];
        return true;
    }
    core::Track t{};
    if (!library_.FindTrackCopy(trackId, t)) {
        return false;
    }
    out = MapTrack(t);
    return true;
}

bool MusicPresenter::FetchQueueTrackAt(std::size_t queuePos, TrackInfo& out) const {
    if (queuePos < viewState_.queueTrackIds.size()) {
        return FetchTrackById(viewState_.queueTrackIds[queuePos], out);
    }
    if (queuePos < viewState_.queue.size()) {
        const std::size_t idx = viewState_.queue[queuePos];
        if (idx < viewState_.tracks.size()) {
            out = viewState_.tracks[idx];
            return true;
        }
    }
    return false;
}

namespace {

template <typename FetchFn>
void PlayWindowFromRange(uint32_t total, uint32_t focusIdx, FetchFn&& fetch,
                         core::PlaybackService& playback, bool shuffleNow) {
    if (focusIdx >= total) {
        return;
    }
    static constexpr uint32_t kMaxWindowQueue = 500U;
    uint32_t start = 0U;
    uint32_t count = total;
    if (total > kMaxWindowQueue) {
        const uint32_t half = kMaxWindowQueue / 2U;
        start = (focusIdx > half) ? (focusIdx - half) : 0U;
        if (start + kMaxWindowQueue > total) {
            start = total - kMaxWindowQueue;
        }
        count = kMaxWindowQueue;
    }
    std::vector<uint32_t> ids;
    ids.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        core::Track t{};
        if (fetch(start + i, t)) {
            ids.push_back(t.id);
        }
    }
    if (ids.empty()) {
        return;
    }
    const std::size_t cursor = std::min<std::size_t>(focusIdx - start, ids.size() - 1U);
    playback.PlayQueue(ids, cursor, shuffleNow);
}

}  // namespace

bool MusicPresenter::FetchPagedTrackAt(uint32_t sortedIndex, TrackInfo& out) {
    core::Track t{};
    if (!library_.ReadSortedTrackAt(core::SortOrder::Title, sortedIndex, t)) {
        return false;
    }
    out = MapTrack(t);
    return true;
}

void MusicPresenter::PlayPagedTrackAt(uint32_t sortedIndex, bool shuffleNow) {
    PlayWindowFromRange(
        library_.GetIndexedTrackCount(), sortedIndex,
        [this](uint32_t idx, core::Track& t) {
            return library_.ReadSortedTrackAt(core::SortOrder::Title, idx, t);
        },
        playback_, shuffleNow);
    SyncFromPlayback();
}

uint32_t MusicPresenter::GroupCount(MusicCategory category) const {
    core::SortOrder order = core::SortOrder::Album;
    if (!SortOrderForCategory(category, order)) {
        return 0U;
    }
    return library_.GetGroupCount(order);
}

bool MusicPresenter::FetchPagedGroupAt(MusicCategory category, uint32_t groupIndex,
                                       PagedGroupInfo& out) const {
    core::SortOrder order = core::SortOrder::Album;
    if (!SortOrderForCategory(category, order)) {
        return false;
    }
    core::GroupEntry g{};
    if (!library_.ReadGroupAt(order, groupIndex, g)) {
        return false;
    }
    out = PagedGroupInfo{g.name, g.subtitle, g.coverPath, g.coverTrackId,
                         g.trackCount, g.hasCover, g.hasEmbeddedArt, g.hasGif};
    return true;
}

bool MusicPresenter::FetchPagedGroupTrackAt(MusicCategory category, uint32_t groupIndex,
                                            uint32_t trackOffset, TrackInfo& out) const {
    core::SortOrder order = core::SortOrder::Album;
    if (!SortOrderForCategory(category, order)) {
        return false;
    }
    core::Track t{};
    if (!library_.ReadGroupTrackAt(order, groupIndex, trackOffset, t)) {
        return false;
    }
    out = MapTrack(t);
    return true;
}

void MusicPresenter::PlayPagedGroupTrackAt(MusicCategory category, uint32_t groupIndex,
                                           uint32_t trackOffset, bool shuffleNow) {
    core::SortOrder order = core::SortOrder::Album;
    if (!SortOrderForCategory(category, order)) {
        return;
    }
    core::GroupEntry g{};
    if (!library_.ReadGroupAt(order, groupIndex, g)) {
        return;
    }
    PlayWindowFromRange(
        g.trackCount, trackOffset,
        [this, order, groupIndex](uint32_t idx, core::Track& t) {
            return library_.ReadGroupTrackAt(order, groupIndex, idx, t);
        },
        playback_, shuffleNow);
    SyncFromPlayback();
}

void MusicPresenter::ShuffleAll() {
    playback_.ShuffleAll();
    SyncFromPlayback();
}

void MusicPresenter::TogglePlayPause() {
    if (!hasLoadedTrack_ && !viewState_.tracks.empty()) {
        std::vector<std::size_t> allIndices;
        allIndices.reserve(viewState_.tracks.size());
        for (std::size_t i = 0; i < viewState_.tracks.size(); ++i) {
            allIndices.push_back(i);
        }
        PlaySubset(allIndices, std::min(viewState_.CurrentTrackIndex(), allIndices.size() - 1),
                   false);
        return;
    }
    playback_.TogglePlayPause();
    SyncFromPlayback();
}

void MusicPresenter::Next() {
    playback_.Next();
    SyncFromPlayback();
}

void MusicPresenter::Previous() {
    playback_.Previous();
    SyncFromPlayback();
}

void MusicPresenter::SeekRelativeMs(int64_t deltaMs) {
    playback_.SeekRelativeMs(deltaMs);
    SyncFromPlayback();
}

void MusicPresenter::ToggleShuffle() {
    playback_.ToggleShuffle();
    SyncFromPlayback();
}

void MusicPresenter::CycleRepeatMode() {
    playback_.CycleRepeatMode();
    SyncFromPlayback();
}

void MusicPresenter::JumpToQueuePosition(std::size_t queuePos) {
    playback_.JumpToQueueIndex(queuePos);
    SyncFromPlayback();
}

bool MusicPresenter::RemoveFromQueue(std::size_t queuePos) {
    const bool ok = playback_.RemoveFromQueue(queuePos);
    SyncFromPlayback();
    return ok;
}

void MusicPresenter::SetCurrentRating(uint8_t rating) {
    const core::PlaybackSnapshot snap = playback_.GetSnapshot();
    if (!snap.has_track) {
        return;
    }
    const uint8_t clamped = std::min<uint8_t>(rating, 5U);
    library_.SetRating(snap.current_track.id, clamped);
    const auto it = idToIndex_.find(snap.current_track.id);
    if (it != idToIndex_.end()) {
        viewState_.tracks[it->second].rating = clamped;
    }
}

void MusicPresenter::SetVolume(uint8_t percent) {
    playback_.SetVolume(percent);
}

std::string MusicPresenter::NextAutoPlaylistName() const {
    for (std::size_t n = 1; n <= 999; ++n) {
        const std::string candidate = "Playlist " + std::to_string(n);
        const bool exists = std::any_of(
            viewState_.playlists.begin(), viewState_.playlists.end(),
            [&candidate](const PlaylistInfo& pl) { return pl.name == candidate; });
        if (!exists) {
            return candidate;
        }
    }
    return "Playlist";
}

bool MusicPresenter::CreatePlaylistWithTracks(const std::string& name,
                                              const std::vector<uint32_t>& trackIds) {
    uint32_t id = 0;
    if (!library_.CreatePlaylist(name, id)) {
        return false;
    }
    for (uint32_t tid : trackIds) {
        library_.AddTrackToPlaylist(id, tid);
    }
    RebuildLibraryView();
    return true;
}

std::string MusicPresenter::AddCurrentTrackToPlaylist() {
    if (viewState_.playlists.empty()) {
        return AddCurrentTrackToPlaylistById(0U);
    }
    return AddCurrentTrackToPlaylistById(viewState_.playlists[0].id);
}

std::string MusicPresenter::AddCurrentTrackToPlaylistById(uint32_t playlistId) {
    const core::PlaybackSnapshot snap = playback_.GetSnapshot();
    if (!snap.has_track) {
        return "No track";
    }
    uint32_t plId = playlistId;
    std::string plName;
    if (plId == 0U) {
        plName = NextAutoPlaylistName();
        if (!library_.CreatePlaylist(plName, plId)) {
            return "Save failed";
        }
    } else {
        const auto it = std::find_if(
            viewState_.playlists.begin(), viewState_.playlists.end(),
            [plId](const PlaylistInfo& pl) { return pl.id == plId; });
        if (it == viewState_.playlists.end()) {
            return "Playlist not found";
        }
        plName = it->name;
    }
    if (!library_.AddTrackToPlaylist(plId, snap.current_track.id)) {
        return "Save failed";
    }
    RebuildLibraryView();
    return "Added: " + plName;
}

}  // namespace player::presentation
