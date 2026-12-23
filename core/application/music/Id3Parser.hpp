#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "platform/IRemovableStorage.hpp"

namespace player::core {

struct ParsedTrackTags {
    std::string title;
    std::string artist;
    std::string album_artist;
    std::string album;
    std::string genre;
    uint16_t track_number = 0;
    uint16_t year = 0;
    uint32_t duration_ms = 0;
    bool has_embedded_art = false;
    uint64_t embedded_art_offset = 0;
    uint32_t embedded_art_size = 0;
    bool has_id3v2 = false;
    bool has_id3v1 = false;
};

// Zero-dependency bounded ID3v2.3/v2.4 + ID3v1 parser reading strictly via IRemovableStorage.
// Never buffers embedded APIC image payloads or entire MP3 files into memory.
class Id3Parser {
public:
    static constexpr uint32_t kMaxTagScanLimit = 16U * 1024U * 1024U;
    static constexpr std::size_t kMaxUnsyncTagBytes = 64U * 1024U;
    static constexpr std::size_t kMaxTextFrameBytes = 1024U;
    static constexpr std::size_t kMaxFramesPerTag = 128U;
    static constexpr std::size_t kMp3ProbeBytes = 8192U;

    static bool ParseFile(const platform::IRemovableStorage& storage,
                          const std::string& relative_path, uint64_t file_size_bytes,
                          ParsedTrackTags& out_tags);
    // Extracts raw embedded APIC image bytes (bounded by max_bytes) without buffering full MP3.
    static bool ReadEmbeddedArtwork(const platform::IRemovableStorage& storage,
                                    const std::string& relative_path, uint64_t file_size_bytes,
                                    std::size_t max_bytes, std::vector<uint8_t>& out_bytes,
                                    std::string& out_mime);
    static bool ParseId3v1(const uint8_t* data, std::size_t size, ParsedTrackTags& out_tags);
    static std::string ExtractFilenameStem(const std::string& relative_path);
};

}  // namespace player::core
