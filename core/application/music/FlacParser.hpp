#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "application/music/Id3Parser.hpp"
#include "platform/IRemovableStorage.hpp"

namespace player::core {

// Zero-dependency bounded FLAC metadata parser (STREAMINFO, VORBIS_COMMENT, PICTURE presence).
// Reads strictly via IRemovableStorage::ReadFileRange without buffering audio or large images.
class FlacParser {
public:
    static constexpr std::size_t kMaxMetadataBlocks = 64U;
    static constexpr std::size_t kMaxVorbisBlockBytes = 64U * 1024U;
    static constexpr std::size_t kMaxPictureHeaderBytes = 2048U;

    static bool ParseFile(const platform::IRemovableStorage& storage,
                          const std::string& relative_path, uint64_t file_size_bytes,
                          ParsedTrackTags& out_tags);

    // Extracts raw embedded PICTURE image bytes (prefers Front Cover type 3; bounded by max_bytes).
    static bool ReadEmbeddedArtwork(const platform::IRemovableStorage& storage,
                                    const std::string& relative_path, uint64_t file_size_bytes,
                                    std::size_t max_bytes, std::vector<uint8_t>& out_bytes,
                                    std::string& out_mime);
};

}  // namespace player::core
