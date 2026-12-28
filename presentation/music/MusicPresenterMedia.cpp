#include "music/MusicPresenter.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "application/music/ArtworkPolicy.hpp"
#include "application/music/FlacParser.hpp"
#include "application/music/Id3Parser.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"

namespace player::presentation {

bool MusicPresenter::ValidateSidecarGif(const std::string& relativePath) const {
    if (relativePath.empty() || !sdStorage_.GetInfo().available) {
        return false;
    }
    std::unique_ptr<platform::IByteStream> stream;
    if (sdStorage_.OpenReadStream(relativePath, stream) != platform::StorageError::Ok || !stream) {
        return false;
    }
    const uint64_t size = stream->Size();
    if (size == 0ULL || size > core::ArtworkPolicy::kMaxGifBytes) {
        return false;
    }
    uint8_t header[10]{};
    std::size_t got = 0U;
    if (stream->Read(header, sizeof(header), got) != platform::StorageError::Ok || got < 10U) {
        return false;
    }
    core::ImageDimensions dim;
    return core::ArtworkPolicy::InspectGifDimensions(header, got, dim) &&
           core::ArtworkPolicy::IsGifAllowed(static_cast<std::size_t>(size), dim);
}

bool MusicPresenter::LoadTrackCover(const TrackInfo& track, std::vector<uint8_t>& outBytes,
                                    std::string& outSidecarPath) const {
    outBytes.clear();
    outSidecarPath.clear();
    if (!sdStorage_.GetInfo().available) {
        return false;
    }

    if (!track.coverPath.empty()) {
        std::vector<uint8_t> fileBytes;
        if (sdStorage_.ReadFile(track.coverPath, fileBytes, core::ArtworkPolicy::kMaxCoverBytes) ==
            platform::StorageError::Ok) {
            core::ImageDimensions dim;
            if (core::ArtworkPolicy::InspectImageDimensions(fileBytes.data(), fileBytes.size(),
                                                            dim) &&
                core::ArtworkPolicy::IsCoverAllowed(fileBytes.size(), dim)) {
                outBytes = std::move(fileBytes);
                outSidecarPath = track.coverPath;
                return true;
            }
        }
    }

    if (!track.hasEmbeddedArt || track.id == 0U) {
        return false;
    }
    core::Track full{};
    if (!library_.FindTrackCopy(track.id, full)) {
        return false;
    }
    std::string mime;
    std::vector<uint8_t> raw;
    std::string lowerPath = full.relative_path;
    for (char& ch : lowerPath) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    const bool isFlac = (lowerPath.size() > 5U &&
                         lowerPath.compare(lowerPath.size() - 5U, 5U, ".flac") == 0);
    const bool gotArt =
        isFlac ? core::FlacParser::ReadEmbeddedArtwork(sdStorage_, full.relative_path,
                                                       full.file_size_bytes,
                                                       core::ArtworkPolicy::kMaxCoverBytes, raw,
                                                       mime)
               : core::Id3Parser::ReadEmbeddedArtwork(sdStorage_, full.relative_path,
                                                      full.file_size_bytes,
                                                      core::ArtworkPolicy::kMaxCoverBytes, raw,
                                                      mime);
    if (!gotArt) {
        return false;
    }
    core::ImageDimensions dim;
    if (!core::ArtworkPolicy::InspectImageDimensions(raw.data(), raw.size(), dim) ||
        !core::ArtworkPolicy::IsCoverAllowed(raw.size(), dim)) {
        return false;
    }
    outBytes = std::move(raw);
    return true;
}

void MusicPresenter::SyncQueueIfChanged(const core::PlaybackSnapshot& snap) {
    const std::vector<uint32_t> qIds = playback_.GetQueue();
    if (qIds != lastQueueIds_) {
        lastQueueIds_ = qIds;
        viewState_.queueTrackIds = qIds;
        viewState_.queue = MapTrackIdsToIndices(qIds);
    }
    const std::size_t qSize = MusicViewState::QueueSize(viewState_);
    if (qSize == 0U) {
        viewState_.queueCursor = 0;
        return;
    }
    viewState_.queueCursor = std::min(snap.queue_index, qSize - 1U);
}

void MusicPresenter::RefreshStatusMessage(const std::string& playbackError) {
    if (!playbackError.empty()) {
        viewState_.statusMessage = playbackError;
        return;
    }
    if (!viewState_.sdAvailable) {
        viewState_.statusMessage =
            viewState_.totalTrackCount == 0U ? "SD card removed" : "SD removed (cached library)";
        return;
    }
    const platform::StorageError persistErr = library_.IndexPersistError();
    if (persistErr == platform::StorageError::ReadOnly) {
        viewState_.statusMessage = "SD read-only (index not saved)";
        return;
    }
    if (persistErr == platform::StorageError::StorageFull) {
        viewState_.statusMessage = "SD full (index not saved)";
        return;
    }
    if (library_.IsScanCapped()) {
        viewState_.statusMessage =
            "Capped at " + std::to_string(core::MusicLibraryService::kMaxTracks) + " songs";
        return;
    }
    if (viewState_.totalTrackCount == 0U && viewState_.tracks.empty()) {
        viewState_.statusMessage = "No audio files in sdcard/Music/";
        return;
    }
    viewState_.statusMessage.clear();
}

std::vector<std::size_t> MusicPresenter::MapTrackIdsToIndices(
    const std::vector<uint32_t>& ids) const {
    std::vector<std::size_t> out;
    out.reserve(ids.size());
    for (uint32_t id : ids) {
        const auto it = idToIndex_.find(id);
        if (it != idToIndex_.end()) {
            out.push_back(it->second);
        }
    }
    return out;
}

}  // namespace player::presentation
