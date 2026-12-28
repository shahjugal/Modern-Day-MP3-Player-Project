#include "application/music/Id3Parser.hpp"
#include "application/music/Id3TagHelpers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <limits>
#include <vector>

namespace player::core {
namespace {

constexpr std::size_t kId3v2HeaderSize = 10;
constexpr std::size_t kId3v1Size = 128;

using namespace id3_helpers;

bool IsValidFrameId(const uint8_t* id) {
    for (int i = 0; i < 4; ++i) {
        const uint8_t c = id[i];
        const bool upper = (c >= 'A' && c <= 'Z');
        const bool digit = (c >= '0' && c <= '9');
        if (!upper && !digit) {
            return false;
        }
    }
    return true;
}

bool IsInterestingTextFrame(const std::string& id) {
    return id == "TIT2" || id == "TPE1" || id == "TPE2" || id == "TALB" || id == "TCON" ||
           id == "TRCK" || id == "TYER" || id == "TDRC" || id == "TLEN";
}

void ApplyTextFrame(const std::string& id, const std::string& value, ParsedTrackTags& out_tags) {
    if (value.empty()) {
        return;
    }
    if (id == "TIT2") {
        out_tags.title = value;
    } else if (id == "TPE1") {
        out_tags.artist = value;
    } else if (id == "TPE2") {
        out_tags.album_artist = value;
    } else if (id == "TALB") {
        out_tags.album = value;
    } else if (id == "TCON") {
        out_tags.genre = NormalizeGenre(value);
    } else if (id == "TRCK") {
        out_tags.track_number = static_cast<uint16_t>(ParseLeadingUint(value, 65535U));
    } else if (id == "TDRC") {
        out_tags.year = static_cast<uint16_t>(ParseLeadingUint(value, 9999U));
    } else if (id == "TYER" && out_tags.year == 0) {
        out_tags.year = static_cast<uint16_t>(ParseLeadingUint(value, 9999U));
    } else if (id == "TLEN") {
        out_tags.duration_ms = ParseLeadingUint(value, std::numeric_limits<uint32_t>::max());
    }
}

struct Id3v2HeaderInfo {
    uint8_t major = 0;
    uint8_t flags = 0;
    uint32_t tag_size = 0;
    uint64_t total_size = 0;
};

bool ParseId3v2Header(const std::vector<uint8_t>& header, uint64_t file_size,
                      Id3v2HeaderInfo& out) {
    if (header.size() < kId3v2HeaderSize) {
        return false;
    }
    if (header[0] != 'I' || header[1] != 'D' || header[2] != '3') {
        return false;
    }
    const uint8_t major = header[3];
    if (major != 3 && major != 4) {
        return false;
    }
    uint32_t tag_size = 0;
    if (!ReadSynchsafe32(header.data() + 6, tag_size)) {
        return false;
    }
    if (tag_size > Id3Parser::kMaxTagScanLimit) {
        return false;
    }
    const uint64_t footer = (major == 4 && (header[5] & 0x10U) != 0U) ? 10ULL : 0ULL;
    const uint64_t total = kId3v2HeaderSize + static_cast<uint64_t>(tag_size) + footer;
    if (total > file_size) {
        return false;
    }
    out = Id3v2HeaderInfo{major, header[5], tag_size, total};
    return true;
}

bool SkipExtendedHeader(uint8_t major, const uint8_t* data, std::size_t avail,
                        std::size_t& out_skip) {
    out_skip = 0;
    if (avail < 4) {
        return false;
    }
    if (major == 3) {
        const uint32_t ext_size = ReadBigEndian32(data);
        const uint64_t total = 4ULL + ext_size;
        if (total > avail) {
            return false;
        }
        out_skip = static_cast<std::size_t>(total);
        return true;
    }
    uint32_t ext_size = 0;
    if (!ReadSynchsafe32(data, ext_size) || ext_size < 6 || ext_size > avail) {
        return false;
    }
    out_skip = ext_size;
    return true;
}

bool ParseFrameSize(uint8_t major, const uint8_t* p, uint32_t& out_size) {
    if (major == 4) {
        return ReadSynchsafe32(p, out_size);
    }
    out_size = ReadBigEndian32(p);
    return true;
}

void HandleFramePayload(const std::string& id, uint8_t major, const uint8_t* frame_flags,
                        const std::vector<uint8_t>& raw_payload, ParsedTrackTags& out_tags) {
    std::size_t start = 0;
    if (major == 4 && (frame_flags[1] & 0x01U) != 0U) {
        uint32_t ignored = 0;
        if (raw_payload.size() < 4 || !ReadSynchsafe32(raw_payload.data(), ignored)) {
            return;
        }
        start = 4;
    }

    const bool frame_unsync = (major == 4 && (frame_flags[1] & 0x02U) != 0U);
    std::vector<uint8_t> decoded;
    if (frame_unsync) {
        decoded = RemoveUnsync(raw_payload.data() + start, raw_payload.size() - start);
    } else {
        decoded.assign(raw_payload.begin() + static_cast<std::ptrdiff_t>(start), raw_payload.end());
    }
    ApplyTextFrame(id, DecodeTextFrame(decoded), out_tags);
}

void ProcessMemoryFrame(const Id3v2HeaderInfo& hdr, const uint8_t* f, std::size_t pos,
                        uint32_t frame_size, ParsedTrackTags& out_tags) {
    const std::string id(reinterpret_cast<const char*>(f), 4);
    if (id == "APIC") {
        out_tags.has_embedded_art = true;
        out_tags.embedded_art_offset = kId3v2HeaderSize + pos + 10;
        out_tags.embedded_art_size = frame_size;
        return;
    }
    if (!IsInterestingTextFrame(id)) {
        return;
    }
    const std::size_t copy_len = std::min<std::size_t>(frame_size, Id3Parser::kMaxTextFrameBytes);
    std::vector<uint8_t> payload(f + 10, f + 10 + copy_len);
    HandleFramePayload(id, hdr.major, f + 8, payload, out_tags);
}

void ParseId3v2FromMemory(const Id3v2HeaderInfo& hdr, const std::vector<uint8_t>& body,
                          ParsedTrackTags& out_tags) {
    std::size_t pos = 0;
    if ((hdr.flags & 0x40U) != 0U) {
        std::size_t skip = 0;
        if (!SkipExtendedHeader(hdr.major, body.data(), body.size(), skip)) {
            return;
        }
        pos = skip;
    }

    for (std::size_t count = 0; count < Id3Parser::kMaxFramesPerTag && pos + 10 <= body.size();
         ++count) {
        const uint8_t* f = body.data() + pos;
        if (f[0] == 0U) {
            break;
        }
        uint32_t frame_size = 0;
        if (!IsValidFrameId(f) || !ParseFrameSize(hdr.major, f + 4, frame_size) ||
            frame_size == 0 || frame_size > body.size() - pos - 10) {
            break;
        }
        ProcessMemoryFrame(hdr, f, pos, frame_size, out_tags);
        pos += 10 + frame_size;
    }
}

void RecordApicFrame(uint64_t payload_offset, uint32_t frame_size, ParsedTrackTags& out_tags) {
    out_tags.has_embedded_art = true;
    out_tags.embedded_art_offset = payload_offset;
    out_tags.embedded_art_size = frame_size;
}

void ProcessStreamedFrame(const platform::IRemovableStorage& storage, const std::string& path,
                          const Id3v2HeaderInfo& hdr, const std::vector<uint8_t>& frame_hdr,
                          uint64_t pos, uint32_t frame_size, std::vector<uint8_t>& payload,
                          ParsedTrackTags& out_tags) {
    const std::string id(reinterpret_cast<const char*>(frame_hdr.data()), 4);
    if (id == "APIC") {
        RecordApicFrame(pos + 10, frame_size, out_tags);
        return;
    }
    if (!IsInterestingTextFrame(id)) {
        return;
    }
    const std::size_t read_len = std::min<std::size_t>(frame_size, Id3Parser::kMaxTextFrameBytes);
    if (storage.ReadFileRange(path, pos + 10, payload, read_len) == platform::StorageError::Ok) {
        HandleFramePayload(id, hdr.major, frame_hdr.data() + 8, payload, out_tags);
    }
}

void ParseId3v2Streamed(const platform::IRemovableStorage& storage, const std::string& path,
                        const Id3v2HeaderInfo& hdr, ParsedTrackTags& out_tags) {
    const uint64_t tag_end = kId3v2HeaderSize + static_cast<uint64_t>(hdr.tag_size);
    uint64_t pos = kId3v2HeaderSize;

    if ((hdr.flags & 0x40U) != 0U) {
        std::vector<uint8_t> ext_buf;
        if (storage.ReadFileRange(path, pos, ext_buf, 4) != platform::StorageError::Ok ||
            ext_buf.size() < 4) {
            return;
        }
        std::size_t skip = 0;
        const std::size_t avail = static_cast<std::size_t>(tag_end - pos);
        if (!SkipExtendedHeader(hdr.major, ext_buf.data(), avail, skip)) {
            return;
        }
        pos += skip;
    }

    std::vector<uint8_t> frame_hdr;
    std::vector<uint8_t> payload;
    for (std::size_t count = 0; count < Id3Parser::kMaxFramesPerTag && pos + 10 <= tag_end;
         ++count) {
        if (storage.ReadFileRange(path, pos, frame_hdr, 10) != platform::StorageError::Ok ||
            frame_hdr.size() < 10 || frame_hdr[0] == 0U) {
            break;
        }
        uint32_t frame_size = 0;
        if (!IsValidFrameId(frame_hdr.data()) ||
            !ParseFrameSize(hdr.major, frame_hdr.data() + 4, frame_size) || frame_size == 0 ||
            frame_size > tag_end - pos - 10) {
            break;
        }
        ProcessStreamedFrame(storage, path, hdr, frame_hdr, pos, frame_size, payload, out_tags);
        pos += 10 + static_cast<uint64_t>(frame_size);
    }
}

void ParseId3v2IfPresent(const platform::IRemovableStorage& storage, const std::string& path,
                         uint64_t file_size, ParsedTrackTags& out_tags, uint64_t& out_audio_start) {
    out_audio_start = 0;
    std::vector<uint8_t> hdr_bytes;
    if (storage.ReadFileRange(path, 0, hdr_bytes, kId3v2HeaderSize) != platform::StorageError::Ok) {
        return;
    }
    Id3v2HeaderInfo hdr;
    if (!ParseId3v2Header(hdr_bytes, file_size, hdr)) {
        return;
    }
    out_tags.has_id3v2 = true;
    out_audio_start = hdr.total_size;

    if (hdr.major == 3 && (hdr.flags & 0x80U) != 0U) {
        if (hdr.tag_size > Id3Parser::kMaxUnsyncTagBytes) {
            return;
        }
        std::vector<uint8_t> raw_body;
        if (storage.ReadFileRange(path, kId3v2HeaderSize, raw_body, hdr.tag_size) !=
            platform::StorageError::Ok) {
            return;
        }
        ParseId3v2FromMemory(hdr, RemoveUnsync(raw_body.data(), raw_body.size()), out_tags);
        return;
    }

    ParseId3v2Streamed(storage, path, hdr, out_tags);
}

struct Mp3FrameInfo {
    uint32_t bitrate_bps = 0;
    uint32_t frame_bytes = 0;
};

int LookupBitrateKbps(int version_id, int layer_id, int bitrate_idx) {
    static constexpr std::array<int, 16> kM1L1 = {
        0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0};
    static constexpr std::array<int, 16> kM1L2 = {
        0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
    static constexpr std::array<int, 16> kM1L3 = {
        0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static constexpr std::array<int, 16> kM2L1 = {
        0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0};
    static constexpr std::array<int, 16> kM2L23 = {
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};

    if (bitrate_idx <= 0 || bitrate_idx >= 15) {
        return 0;
    }
    if (version_id != 3) {
        return (layer_id == 3) ? kM2L1[bitrate_idx] : kM2L23[bitrate_idx];
    }
    if (layer_id == 3) return kM1L1[bitrate_idx];
    if (layer_id == 2) return kM1L2[bitrate_idx];
    return kM1L3[bitrate_idx];
}

int LookupSampleRate(int version_id, int sr_idx) {
    static constexpr std::array<int, 3> kMpeg1 = {44100, 48000, 32000};
    static constexpr std::array<int, 3> kMpeg2 = {22050, 24000, 16000};
    static constexpr std::array<int, 3> kMpeg25 = {11025, 12000, 8000};
    if (sr_idx < 0 || sr_idx > 2) {
        return 0;
    }
    if (version_id == 3) return kMpeg1[sr_idx];
    if (version_id == 2) return kMpeg2[sr_idx];
    return kMpeg25[sr_idx];
}

bool DecodeMp3FrameHeader(const uint8_t* h, Mp3FrameInfo& out) {
    if (h[0] != 0xFFU || (h[1] & 0xE0U) != 0xE0U) {
        return false;
    }
    const int version_id = (h[1] >> 3U) & 0x03;
    const int layer_id = (h[1] >> 1U) & 0x03;
    const int bitrate_idx = (h[2] >> 4U) & 0x0F;
    const int sr_idx = (h[2] >> 2U) & 0x03;
    const int padding = (h[2] >> 1U) & 0x01;
    if (version_id == 1 || layer_id == 0) {
        return false;
    }
    const int kbps = LookupBitrateKbps(version_id, layer_id, bitrate_idx);
    const int sample_rate = LookupSampleRate(version_id, sr_idx);
    if (kbps <= 0 || sample_rate <= 0) {
        return false;
    }

    const uint32_t bps = static_cast<uint32_t>(kbps) * 1000U;
    uint32_t frame_bytes = 0;
    if (layer_id == 3) {
        frame_bytes = (12U * bps / static_cast<uint32_t>(sample_rate) + padding) * 4U;
    } else {
        const uint32_t coeff = (layer_id == 1 && version_id != 3) ? 72U : 144U;
        frame_bytes = coeff * bps / static_cast<uint32_t>(sample_rate) + padding;
    }
    if (frame_bytes < 24U) {
        return false;
    }
    out = Mp3FrameInfo{bps, frame_bytes};
    return true;
}

uint32_t EstimateCbrDurationMs(const platform::IRemovableStorage& storage, const std::string& path,
                               uint64_t audio_start, uint64_t audio_end) {
    if (audio_end <= audio_start + 4) {
        return 0;
    }
    std::vector<uint8_t> probe;
    if (storage.ReadFileRange(path, audio_start, probe, Id3Parser::kMp3ProbeBytes) !=
            platform::StorageError::Ok ||
        probe.size() < 4) {
        return 0;
    }

    const uint64_t audio_bytes = audio_end - audio_start;
    for (std::size_t i = 0; i + 4 <= probe.size(); ++i) {
        Mp3FrameInfo first;
        if (!DecodeMp3FrameHeader(probe.data() + i, first)) {
            continue;
        }
        const std::size_t next_pos = i + first.frame_bytes;
        Mp3FrameInfo second;
        if (next_pos + 4 <= probe.size() && !DecodeMp3FrameHeader(probe.data() + next_pos, second)) {
            continue;
        }
        const uint64_t ms = (audio_bytes * 8000ULL) / first.bitrate_bps;
        return static_cast<uint32_t>(
            std::min<uint64_t>(ms, std::numeric_limits<uint32_t>::max()));
    }
    return 0;
}

bool NeedsId3v1Fallback(const ParsedTrackTags& tags) {
    return tags.title.empty() || tags.artist.empty() || tags.album.empty() || tags.genre.empty() ||
           tags.year == 0 || tags.track_number == 0;
}

void ApplyId3v1Fallback(const platform::IRemovableStorage& storage, const std::string& path,
                        uint64_t file_size, ParsedTrackTags& out_tags) {
    if (file_size < kId3v1Size || !NeedsId3v1Fallback(out_tags)) {
        return;
    }
    std::vector<uint8_t> footer;
    if (storage.ReadFileRange(path, file_size - kId3v1Size, footer, kId3v1Size) !=
        platform::StorageError::Ok) {
        return;
    }
    Id3Parser::ParseId3v1(footer.data(), footer.size(), out_tags);
}

void ApplyTextFallbacks(const std::string& relative_path, ParsedTrackTags& out_tags) {
    if (out_tags.title.empty()) {
        out_tags.title = Id3Parser::ExtractFilenameStem(relative_path);
    }
    if (out_tags.artist.empty()) {
        out_tags.artist = "Unknown Artist";
    }
    if (out_tags.album.empty()) {
        out_tags.album = "Unknown Album";
    }
}

}  // namespace

std::string Id3Parser::ExtractFilenameStem(const std::string& relative_path) {
    const std::size_t slash = relative_path.find_last_of("/\\");
    const std::string name =
        (slash == std::string::npos) ? relative_path : relative_path.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0) {
        return name;
    }
    return name.substr(0, dot);
}

bool Id3Parser::ParseId3v1(const uint8_t* data, std::size_t size, ParsedTrackTags& out_tags) {
    if (data == nullptr || size < kId3v1Size) {
        return false;
    }
    if (data[0] != 'T' || data[1] != 'A' || data[2] != 'G') {
        return false;
    }
    out_tags.has_id3v1 = true;

    if (out_tags.title.empty()) {
        out_tags.title = DecodeLatin1(data + 3, 30);
    }
    if (out_tags.artist.empty()) {
        out_tags.artist = DecodeLatin1(data + 33, 30);
    }
    if (out_tags.album.empty()) {
        out_tags.album = DecodeLatin1(data + 63, 30);
    }
    if (out_tags.year == 0) {
        out_tags.year = static_cast<uint16_t>(ParseLeadingUint(DecodeLatin1(data + 93, 4), 9999U));
    }
    if (out_tags.track_number == 0 && data[125] == 0U && data[126] != 0U) {
        out_tags.track_number = data[126];
    }
    if (out_tags.genre.empty()) {
        out_tags.genre = LookupGenreIndex(data[127]);
    }
    return true;
}

bool Id3Parser::ParseFile(const platform::IRemovableStorage& storage,
                          const std::string& relative_path, uint64_t file_size_bytes,
                          ParsedTrackTags& out_tags) {
    out_tags = ParsedTrackTags{};
    if (!storage.GetInfo().available) {
        return false;
    }

    uint64_t audio_start = 0;
    ParseId3v2IfPresent(storage, relative_path, file_size_bytes, out_tags, audio_start);
    ApplyId3v1Fallback(storage, relative_path, file_size_bytes, out_tags);

    if (out_tags.duration_ms == 0) {
        const uint64_t footer =
            (out_tags.has_id3v1 && file_size_bytes >= kId3v1Size) ? kId3v1Size : 0ULL;
        const uint64_t audio_end = (file_size_bytes > footer) ? (file_size_bytes - footer) : 0ULL;
        out_tags.duration_ms = EstimateCbrDurationMs(storage, relative_path, audio_start, audio_end);
    }

    ApplyTextFallbacks(relative_path, out_tags);
    return true;
}

bool Id3Parser::ReadEmbeddedArtwork(const platform::IRemovableStorage& storage,
                                    const std::string& relative_path, uint64_t file_size_bytes,
                                    std::size_t max_bytes, std::vector<uint8_t>& out_bytes,
                                    std::string& out_mime) {
    out_bytes.clear();
    out_mime.clear();
    ParsedTrackTags tags;
    if (!ParseFile(storage, relative_path, file_size_bytes, tags) || !tags.has_embedded_art) {
        return false;
    }
    if (tags.embedded_art_size < 4U || tags.embedded_art_size > max_bytes) {
        return false;
    }
    std::vector<uint8_t> raw;
    if (storage.ReadFileRange(relative_path, tags.embedded_art_offset, raw,
                              tags.embedded_art_size) != platform::StorageError::Ok ||
        raw.size() < 4U) {
        return false;
    }

    const uint8_t enc = raw[0];
    std::size_t pos = 1U;
    while (pos < raw.size() && raw[pos] != 0U) {
        out_mime.push_back(static_cast<char>(raw[pos++]));
    }
    if (pos + 2U >= raw.size()) {
        out_mime.clear();
        return false;
    }
    pos += 2U;  // Skip MIME NUL terminator + picture type byte.

    if (enc == 1U || enc == 2U) {
        while (pos + 1U < raw.size() && !(raw[pos] == 0U && raw[pos + 1U] == 0U)) {
            pos += 2U;
        }
        pos += 2U;
    } else {
        while (pos < raw.size() && raw[pos] != 0U) {
            ++pos;
        }
        ++pos;
    }
    if (pos >= raw.size()) {
        out_mime.clear();
        return false;
    }
    out_bytes.assign(raw.begin() + static_cast<std::ptrdiff_t>(pos), raw.end());
    return !out_bytes.empty();
}

}  // namespace player::core
