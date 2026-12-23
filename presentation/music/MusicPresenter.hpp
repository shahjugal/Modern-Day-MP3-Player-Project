#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "music/MusicViewState.hpp"
#include "platform/IRemovableStorage.hpp"

namespace player::presentation {

// Coordinates live Music screens with MusicLibraryService, PlaybackService, and IRemovableStorage.
// Keeps presentation screens free of direct storage/decoder ownership and preserves visual tests.
struct PagedGroupInfo {
    std::string name;
    std::string subtitle;
    std::string coverPath;
    uint32_t coverTrackId = 0;
    uint32_t trackCount = 0;
    bool hasCover = false;
    bool hasEmbeddedArt = false;
    bool hasGif = false;
};

class MusicPresenter {
public:
    MusicPresenter(core::MusicLibraryService& library, core::PlaybackService& playback,
                   platform::IRemovableStorage& sdStorage, MusicViewState& viewState);

    core::LibraryStatus Initialize(const std::function<void(const char*)>& onStage = {});
    core::LibraryStatus RescanLibrary();
    void RebuildLibraryView();
    void SyncFromPlayback();
    void HandleStorageChanged();

    void PlaySubset(const std::vector<std::size_t>& trackIndices, std::size_t startPos,
                    bool shuffleNow);
    void PlayTrackIds(const std::vector<uint32_t>& trackIds, std::size_t startPos,
                      bool shuffleNow);
    bool FetchPagedTrackAt(uint32_t sortedIndex, TrackInfo& out);
    bool FetchTrackById(uint32_t trackId, TrackInfo& out) const;
    bool FetchQueueTrackAt(std::size_t queuePos, TrackInfo& out) const;
    void PlayPagedTrackAt(uint32_t sortedIndex, bool shuffleNow = false);
    uint32_t GroupCount(MusicCategory category) const;
    bool FetchPagedGroupAt(MusicCategory category, uint32_t groupIndex, PagedGroupInfo& out) const;
    bool FetchPagedGroupTrackAt(MusicCategory category, uint32_t groupIndex, uint32_t trackOffset,
                                TrackInfo& out) const;
    void PlayPagedGroupTrackAt(MusicCategory category, uint32_t groupIndex, uint32_t trackOffset,
                               bool shuffleNow = false);
    void ShuffleAll();
    void TogglePlayPause();
    void Next();
    void Previous();
    void SeekRelativeMs(int64_t deltaMs);
    void ToggleShuffle();
    void CycleRepeatMode();
    void JumpToQueuePosition(std::size_t queuePos);
    bool RemoveFromQueue(std::size_t queuePos);
    void SetCurrentRating(uint8_t rating);
    void SetVolume(uint8_t percent);

    std::string NextAutoPlaylistName() const;
    bool CreatePlaylistWithTracks(const std::string& name,
                                  const std::vector<uint32_t>& trackIds);
    std::string AddCurrentTrackToPlaylist();
    std::string AddCurrentTrackToPlaylistById(uint32_t playlistId);

    // Artwork access strictly routed through IRemovableStorage & ArtworkPolicy caps.
    bool ValidateSidecarGif(const std::string& relativePath) const;
    bool LoadTrackCover(const TrackInfo& track, std::vector<uint8_t>& outBytes,
                        std::string& outSidecarPath) const;

    uint32_t LibraryVersion() const { return libraryVersion_; }
    bool HasLoadedTrack() const { return hasLoadedTrack_; }
    core::PlaybackState PlaybackState() const { return playbackState_; }
    bool IsPagedLibrary() const { return library_.IsUsingPagedIndex(); }
    bool UseDiskIndex() const { return library_.HasOpenIndex(); }
    uint32_t TotalTrackCount() const { return library_.GetIndexedTrackCount(); }

private:
    void SyncQueueIfChanged(const core::PlaybackSnapshot& snap);
    void RefreshStatusMessage(const std::string& playbackError);
    std::vector<std::size_t> MapTrackIdsToIndices(const std::vector<uint32_t>& ids) const;

    core::MusicLibraryService& library_;
    core::PlaybackService& playback_;
    platform::IRemovableStorage& sdStorage_;
    MusicViewState& viewState_;

    std::unordered_map<uint32_t, std::size_t> idToIndex_;
    std::vector<uint32_t> lastQueueIds_;
    uint32_t libraryVersion_ = 0;
    bool hasLoadedTrack_ = false;
    core::PlaybackState playbackState_ = core::PlaybackState::Stopped;
};

}  // namespace player::presentation
