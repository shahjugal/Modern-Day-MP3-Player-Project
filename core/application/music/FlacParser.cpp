#include "application/music/FlacParser.hpp"

#include <algorithm>
#include <cctype>

namespace player::core {
namespace {

uint32_t ReadBe24(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 16U) | (static_cast<uint32_t>(p[1]) << 8U) |
           static_cast<uint32_t>(p[2]);
}

uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24U) | (static_cast<uint32_t>(p[1]) << 16U) |
           (static_cast<uint32_t>(p[2]) << 8U) | static_cast<uint32_t>(p[3]);
}

uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

std::string ToUpperAscii(const std::string& raw) {
    std::string out = raw;
    for (char& ch : out) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return out;
}

uint16_t ParseLeadingUint(const std::string& raw) {
    uint32_t acc = 0U;
    bool sawDigit = false;
    for (char ch : raw) {
        if (ch < '0' || ch > '9') {
            break;
        }
        sawDigit = true;
        acc = acc * 10U + static_cast<uint32_t>(ch - '0');
        if (acc > 65535U) {
            return 65535U;
        }
    }
    return sawDigit ? static_cast<uint16_t>(acc) : 0U;
}

void ApplyVorbisPair(const std::string& keyUpper, const std::string& val, ParsedTrackTags& out) {
    if (keyUpper == "TITLE" && out.title.empty()) {
        out.title = val.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "ARTIST" && out.artist.empty()) {
        out.artist = val.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if ((keyUpper == "ALBUMARTIST" || keyUpper == "ALBUM ARTIST") &&
               out.album_artist.empty()) {
        out.album_artist = val.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "ALBUM" && out.album.empty()) {
        out.album = val.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "GENRE" && out.genre.empty()) {
        out.genre = val.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "TRACKNUMBER" && out.track_number == 0U) {
        out.track_number = ParseLeadingUint(val);
    } else if ((keyUpper == "DATE" || keyUpper == "YEAR") && out.year == 0U) {
        const uint16_t y = ParseLeadingUint(val);
        if (y >= 1000U && y <= 9999U) {
            out.year = y;
        }
    }
}

void ParseStreamInfo(const std::vector<uint8_t>& block, ParsedTrackTags& out) {
    if (block.size() < 18U) {
        return;
    }
    const uint32_t sampleRate = (static_cast<uint32_t>(block[10]) << 12U) |
                                (static_cast<uint32_t>(block[11]) << 4U) |
                                (static_cast<uint32_t>(block[12]) >> 4U);
    const uint64_t totalSamples = (static_cast<uint64_t>(block[13] & 0x0FU) << 32U) |
                                  (static_cast<uint64_t>(block[14]) << 24U) |
                                  (static_cast<uint64_t>(block[15]) << 16U) |
                                  (static_cast<uint64_t>(block[16]) << 8U) |
                                  static_cast<uint64_t>(block[17]);
    if (sampleRate > 0U && totalSamples > 0U) {
        const uint64_t ms = (totalSamples * 1000ULL) / static_cast<uint64_t>(sampleRate);
        out.duration_ms = static_cast<uint32_t>(std::min<uint64_t>(ms, 0xFFFFFFFFULL));
    }
}

void ParseVorbisComment(const std::vector<uint8_t>& block, ParsedTrackTags& out) {
    if (block.size() < 8U) {
        return;
    }
    std::size_t pos = 0U;
    const uint32_t vendorLen = ReadLe32(block.data() + pos);
    pos += 4U;
    if (vendorLen > block.size() - pos) {
        return;
    }
    pos += vendorLen;
    if (block.size() - pos < 4U) {
        return;
    }
    const uint32_t count = std::min<uint32_t>(ReadLe32(block.data() + pos), 256U);
    pos += 4U;
    for (uint32_t i = 0U; i < count; ++i) {
        if (block.size() - pos < 4U) {
            break;
        }
        const uint32_t entryLen = ReadLe32(block.data() + pos);
        pos += 4U;
        if (entryLen > block.size() - pos) {
            break;
        }
        const std::string entry(reinterpret_cast<const char*>(block.data() + pos), entryLen);
        pos += entryLen;
        const std::size_t eq = entry.find('=');
        if (eq == std::string::npos || eq == 0U || eq + 1U >= entry.size()) {
            continue;
        }
        ApplyVorbisPair(ToUpperAscii(entry.substr(0U, eq)), entry.substr(eq + 1U), out);
    }
}

bool ParsePictureHeader(const std::vector<uint8_t>& hdr, uint64_t blockOffset, uint32_t blockLen,
                        uint32_t& outPicType, std::string& outMime, uint64_t& outDataOffset,
                        uint32_t& outDataLen) {
    if (hdr.size() < 16U) {
        return false;
    }
    std::size_t pos = 0U;
    outPicType = ReadBe32(hdr.data() + pos);
    pos += 4U;
    const uint32_t mimeLen = ReadBe32(hdr.data() + pos);
    pos += 4U;
    if (mimeLen > hdr.size() - pos) {
        return false;
    }
    outMime.assign(reinterpret_cast<const char*>(hdr.data() + pos), mimeLen);
    pos += mimeLen;
    if (hdr.size() - pos < 4U) {
        return false;
    }
    const uint32_t descLen = ReadBe32(hdr.data() + pos);
    pos += 4U;
    if (descLen > hdr.size() - pos || hdr.size() - pos - descLen < 20U) {
        return false;
    }
    pos += descLen + 16U;  // Skip description + width/height/depth/colors.
    outDataLen = ReadBe32(hdr.data() + pos);
    pos += 4U;
    if (outDataLen == 0U || static_cast<uint64_t>(pos) + outDataLen > blockLen) {
        return false;
    }
    outDataOffset = blockOffset + pos;
    return true;
}

bool ReadRangeExact(const platform::IRemovableStorage& storage, const std::string& path,
                    uint64_t offset, std::size_t len, std::vector<uint8_t>& out) {
    return storage.ReadFileRange(path, offset, out, len) == platform::StorageError::Ok &&
           out.size() == len;
}

}  // namespace

bool FlacParser::ParseFile(const platform::IRemovableStorage& storage,
                           const std::string& relative_path, uint64_t file_size_bytes,
                           ParsedTrackTags& out_tags) {
    out_tags = ParsedTrackTags{};
    if (file_size_bytes >= 8U) {
        std::vector<uint8_t> magic;
        if (ReadRangeExact(storage, relative_path, 0U, 4U, magic) &&
            magic[0] == 'f' && magic[1] == 'L' && magic[2] == 'a' && magic[3] == 'C') {
            uint64_t pos = 4U;
            for (std::size_t idx = 0U; idx < kMaxMetadataBlocks && pos + 4U <= file_size_bytes;
                 ++idx) {
                std::vector<uint8_t> bh;
                if (!ReadRangeExact(storage, relative_path, pos, 4U, bh)) {
                    break;
                }
                const bool isLast = (bh[0] & 0x80U) != 0U;
                const uint8_t type = static_cast<uint8_t>(bh[0] & 0x7FU);
                const uint32_t len = ReadBe24(bh.data() + 1U);
                const uint64_t bodyOff = pos + 4U;
                if (bodyOff + len > file_size_bytes) {
                    break;
                }
                if (type == 0U && len >= 18U) {
                    std::vector<uint8_t> si;
                    if (ReadRangeExact(storage, relative_path, bodyOff,
                                       std::min<uint32_t>(len, 34U), si)) {
                        ParseStreamInfo(si, out_tags);
                    }
                } else if (type == 4U && len <= kMaxVorbisBlockBytes) {
                    std::vector<uint8_t> vc;
                    if (ReadRangeExact(storage, relative_path, bodyOff, len, vc)) {
                        ParseVorbisComment(vc, out_tags);
                    }
                } else if (type == 6U && !out_tags.has_embedded_art) {
                    std::vector<uint8_t> ph;
                    const std::size_t peek = std::min<std::size_t>(len, kMaxPictureHeaderBytes);
                    if (ReadRangeExact(storage, relative_path, bodyOff, peek, ph)) {
                        uint32_t picType = 0U;
                        uint64_t dataOff = 0U;
                        uint32_t dataLen = 0U;
                        std::string mime;
                        if (ParsePictureHeader(ph, bodyOff, len, picType, mime, dataOff,
                                               dataLen)) {
                            out_tags.has_embedded_art = true;
                            out_tags.embedded_art_offset = dataOff;
                            out_tags.embedded_art_size = dataLen;
                        }
                    }
                }
                pos = bodyOff + len;
                if (isLast) {
                    break;
                }
            }
        }
    }

    if (out_tags.title.empty()) {
        out_tags.title = Id3Parser::ExtractFilenameStem(relative_path);
    }
    if (out_tags.artist.empty()) {
        out_tags.artist = "Unknown Artist";
    }
    if (out_tags.album.empty()) {
        out_tags.album = "Unknown Album";
    }
    return true;
}

bool FlacParser::ReadEmbeddedArtwork(const platform::IRemovableStorage& storage,
                                     const std::string& relative_path, uint64_t file_size_bytes,
                                     std::size_t max_bytes, std::vector<uint8_t>& out_bytes,
                                     std::string& out_mime) {
    out_bytes.clear();
    out_mime.clear();
    if (file_size_bytes < 8U || max_bytes == 0U) {
        return false;
    }
    std::vector<uint8_t> magic;
    if (!ReadRangeExact(storage, relative_path, 0U, 4U, magic) || magic[0] != 'f' ||
        magic[1] != 'L' || magic[2] != 'a' || magic[3] != 'C') {
        return false;
    }

    uint64_t bestOff = 0U;
    uint32_t bestLen = 0U;
    std::string bestMime;
    bool foundFront = false;

    uint64_t pos = 4U;
    for (std::size_t idx = 0U; idx < kMaxMetadataBlocks && pos + 4U <= file_size_bytes; ++idx) {
        std::vector<uint8_t> bh;
        if (!ReadRangeExact(storage, relative_path, pos, 4U, bh)) {
            break;
        }
        const bool isLast = (bh[0] & 0x80U) != 0U;
        const uint8_t type = static_cast<uint8_t>(bh[0] & 0x7FU);
        const uint32_t len = ReadBe24(bh.data() + 1U);
        const uint64_t bodyOff = pos + 4U;
        if (bodyOff + len > file_size_bytes) {
            break;
        }
        if (type == 6U) {
            std::vector<uint8_t> ph;
            const std::size_t peek = std::min<std::size_t>(len, kMaxPictureHeaderBytes);
            if (ReadRangeExact(storage, relative_path, bodyOff, peek, ph)) {
                uint32_t picType = 0U;
                uint64_t dataOff = 0U;
                uint32_t dataLen = 0U;
                std::string mime;
                if (ParsePictureHeader(ph, bodyOff, len, picType, mime, dataOff, dataLen) &&
                    dataLen <= max_bytes) {
                    if (picType == 3U || bestLen == 0U) {
                        bestOff = dataOff;
                        bestLen = dataLen;
                        bestMime = std::move(mime);
                        foundFront = (picType == 3U);
                    }
                }
            }
        }
        pos = bodyOff + len;
        if (isLast || foundFront) {
            break;
        }
    }

    if (bestLen == 0U) {
        return false;
    }
    if (!ReadRangeExact(storage, relative_path, bestOff, bestLen, out_bytes)) {
        out_bytes.clear();
        return false;
    }
    out_mime = std::move(bestMime);
    return true;
}

}  // namespace player::core
