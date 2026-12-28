#include "application/music/FlacParser.hpp"

#include <algorithm>
#include <cctype>

#include "application/common/BinaryCodec.hpp"

namespace player::core {
namespace {

uint32_t ReadBe24(const uint8_t* bytes) {
    return (static_cast<uint32_t>(bytes[0]) << 16U) | (static_cast<uint32_t>(bytes[1]) << 8U) |
           static_cast<uint32_t>(bytes[2]);
}

std::string ToUpperAscii(const std::string& raw) {
    std::string upper = raw;
    for (char& ch : upper) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return upper;
}

uint16_t ParseLeadingUint(const std::string& raw) {
    uint32_t accum = 0U;
    bool sawDigit = false;
    for (const char ch : raw) {
        if (ch < '0' || ch > '9') {
            break;
        }
        sawDigit = true;
        accum = accum * 10U + static_cast<uint32_t>(ch - '0');
        if (accum > 65535U) {
            return 65535U;
        }
    }
    return sawDigit ? static_cast<uint16_t>(accum) : 0U;
}

void ApplyVorbisPair(const std::string& keyUpper, const std::string& value,
                     ParsedTrackTags& outTags) {
    if (keyUpper == "TITLE" && outTags.title.empty()) {
        outTags.title = value.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "ARTIST" && outTags.artist.empty()) {
        outTags.artist = value.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if ((keyUpper == "ALBUMARTIST" || keyUpper == "ALBUM ARTIST") &&
               outTags.album_artist.empty()) {
        outTags.album_artist = value.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "ALBUM" && outTags.album.empty()) {
        outTags.album = value.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "GENRE" && outTags.genre.empty()) {
        outTags.genre = value.substr(0, Id3Parser::kMaxTextFrameBytes);
    } else if (keyUpper == "TRACKNUMBER" && outTags.track_number == 0U) {
        outTags.track_number = ParseLeadingUint(value);
    } else if ((keyUpper == "DATE" || keyUpper == "YEAR") && outTags.year == 0U) {
        const uint16_t parsedYear = ParseLeadingUint(value);
        if (parsedYear >= 1000U && parsedYear <= 9999U) {
            outTags.year = parsedYear;
        }
    }
}

void ParseStreamInfo(const std::vector<uint8_t>& block, ParsedTrackTags& outTags) {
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
        const uint64_t durationMs = (totalSamples * 1000ULL) / static_cast<uint64_t>(sampleRate);
        outTags.duration_ms = static_cast<uint32_t>(std::min<uint64_t>(durationMs, 0xFFFFFFFFULL));
    }
}

void ParseVorbisComment(const std::vector<uint8_t>& block, ParsedTrackTags& outTags) {
    if (block.size() < 8U) {
        return;
    }
    std::size_t cursor = 0U;
    const uint32_t vendorLen = binary_codec::GetLe32(block.data() + cursor);
    cursor += 4U;
    if (vendorLen > block.size() - cursor) {
        return;
    }
    cursor += vendorLen;
    if (block.size() - cursor < 4U) {
        return;
    }
    const uint32_t commentCount =
        std::min<uint32_t>(binary_codec::GetLe32(block.data() + cursor), 256U);
    cursor += 4U;
    for (uint32_t commentIndex = 0U; commentIndex < commentCount; ++commentIndex) {
        if (block.size() - cursor < 4U) {
            break;
        }
        const uint32_t entryLen = binary_codec::GetLe32(block.data() + cursor);
        cursor += 4U;
        if (entryLen > block.size() - cursor) {
            break;
        }
        const std::string entry(reinterpret_cast<const char*>(block.data() + cursor), entryLen);
        cursor += entryLen;
        const std::size_t eqPos = entry.find('=');
        if (eqPos == std::string::npos || eqPos == 0U || eqPos + 1U >= entry.size()) {
            continue;
        }
        ApplyVorbisPair(ToUpperAscii(entry.substr(0U, eqPos)), entry.substr(eqPos + 1U), outTags);
    }
}

bool ParsePictureHeader(const std::vector<uint8_t>& header, const uint64_t blockOffset,
                        const uint32_t blockLen, uint32_t& outPicType, std::string& outMime,
                        uint64_t& outDataOffset, uint32_t& outDataLen) {
    if (header.size() < 16U) {
        return false;
    }
    std::size_t cursor = 0U;
    outPicType = binary_codec::GetBe32(header.data() + cursor);
    cursor += 4U;
    const uint32_t mimeLen = binary_codec::GetBe32(header.data() + cursor);
    cursor += 4U;
    if (mimeLen > header.size() - cursor) {
        return false;
    }
    outMime.assign(reinterpret_cast<const char*>(header.data() + cursor), mimeLen);
    cursor += mimeLen;
    if (header.size() - cursor < 4U) {
        return false;
    }
    const uint32_t descLen = binary_codec::GetBe32(header.data() + cursor);
    cursor += 4U;
    if (descLen > header.size() - cursor || header.size() - cursor - descLen < 20U) {
        return false;
    }
    cursor += descLen + 16U;  // Skip description + width/height/depth/colors.
    outDataLen = binary_codec::GetBe32(header.data() + cursor);
    cursor += 4U;
    if (outDataLen == 0U || static_cast<uint64_t>(cursor) + outDataLen > blockLen) {
        return false;
    }
    outDataOffset = blockOffset + cursor;
    return true;
}

bool ReadRangeExact(const platform::IRemovableStorage& storage, const std::string& path,
                    const uint64_t offset, const std::size_t length,
                    std::vector<uint8_t>& outBytes) {
    return storage.ReadFileRange(path, offset, outBytes, length) == platform::StorageError::Ok &&
           outBytes.size() == length;
}

bool HasFlacSignature(const platform::IRemovableStorage& storage, const std::string& path,
                      const uint64_t fileSizeBytes) {
    if (fileSizeBytes < 8U) {
        return false;
    }
    std::vector<uint8_t> magic;
    return ReadRangeExact(storage, path, 0U, 4U, magic) && magic[0] == 'f' && magic[1] == 'L' &&
           magic[2] == 'a' && magic[3] == 'C';
}

struct FlacBlockRef {
    uint8_t blockType = 0U;
    uint32_t bodyLen = 0U;
    uint64_t bodyOffset = 0U;
    bool isLast = false;
};

template <typename Visitor>
void VisitFlacMetadataBlocks(const platform::IRemovableStorage& storage, const std::string& path,
                             const uint64_t fileSizeBytes, const std::size_t maxBlocks,
                             Visitor&& visitor) {
    if (!HasFlacSignature(storage, path, fileSizeBytes)) {
        return;
    }
    uint64_t cursor = 4U;
    for (std::size_t blockIndex = 0U; blockIndex < maxBlocks && cursor + 4U <= fileSizeBytes;
         ++blockIndex) {
        std::vector<uint8_t> headerBytes;
        if (!ReadRangeExact(storage, path, cursor, 4U, headerBytes)) {
            break;
        }
        FlacBlockRef block{};
        block.isLast = (headerBytes[0] & 0x80U) != 0U;
        block.blockType = static_cast<uint8_t>(headerBytes[0] & 0x7FU);
        block.bodyLen = ReadBe24(headerBytes.data() + 1U);
        block.bodyOffset = cursor + 4U;
        if (block.bodyOffset + block.bodyLen > fileSizeBytes) {
            break;
        }
        const bool keepScanning = visitor(block);
        cursor = block.bodyOffset + block.bodyLen;
        if (block.isLast || !keepScanning) {
            break;
        }
    }
}

void TryRecordEmbeddedArt(const platform::IRemovableStorage& storage, const std::string& path,
                          const FlacBlockRef& block, const std::size_t maxPicHeaderBytes,
                          ParsedTrackTags& outTags) {
    std::vector<uint8_t> picHeader;
    const std::size_t peekLen = std::min<std::size_t>(block.bodyLen, maxPicHeaderBytes);
    if (!ReadRangeExact(storage, path, block.bodyOffset, peekLen, picHeader)) {
        return;
    }
    uint32_t picType = 0U;
    uint64_t dataOffset = 0U;
    uint32_t dataLen = 0U;
    std::string mime;
    if (ParsePictureHeader(picHeader, block.bodyOffset, block.bodyLen, picType, mime, dataOffset,
                           dataLen)) {
        outTags.has_embedded_art = true;
        outTags.embedded_art_offset = dataOffset;
        outTags.embedded_art_size = dataLen;
    }
}

struct PictureCandidate {
    uint64_t offset = 0U;
    uint32_t length = 0U;
    std::string mime;
    bool isFrontCover = false;
};

void ConsiderPictureBlock(const platform::IRemovableStorage& storage, const std::string& path,
                          const FlacBlockRef& block, const std::size_t maxPicHeaderBytes,
                          const std::size_t maxBytes, PictureCandidate& bestCandidate) {
    std::vector<uint8_t> picHeader;
    const std::size_t peekLen = std::min<std::size_t>(block.bodyLen, maxPicHeaderBytes);
    if (!ReadRangeExact(storage, path, block.bodyOffset, peekLen, picHeader)) {
        return;
    }
    uint32_t picType = 0U;
    uint64_t dataOffset = 0U;
    uint32_t dataLen = 0U;
    std::string mime;
    if (!ParsePictureHeader(picHeader, block.bodyOffset, block.bodyLen, picType, mime, dataOffset,
                            dataLen) ||
        dataLen > maxBytes) {
        return;
    }
    if (picType == 3U || bestCandidate.length == 0U) {
        bestCandidate.offset = dataOffset;
        bestCandidate.length = dataLen;
        bestCandidate.mime = std::move(mime);
        bestCandidate.isFrontCover = (picType == 3U);
    }
}

}  // namespace

bool FlacParser::ParseFile(const platform::IRemovableStorage& storage,
                           const std::string& relativePath, const uint64_t fileSizeBytes,
                           ParsedTrackTags& outTags) {
    outTags = ParsedTrackTags{};
    auto handleBlock = [&](const FlacBlockRef& block) {
        if (block.blockType == 0U && block.bodyLen >= 18U) {
            std::vector<uint8_t> streamInfo;
            if (ReadRangeExact(storage, relativePath, block.bodyOffset,
                               std::min<uint32_t>(block.bodyLen, 34U), streamInfo)) {
                ParseStreamInfo(streamInfo, outTags);
            }
        } else if (block.blockType == 4U && block.bodyLen <= kMaxVorbisBlockBytes) {
            std::vector<uint8_t> vorbisBlock;
            if (ReadRangeExact(storage, relativePath, block.bodyOffset, block.bodyLen,
                               vorbisBlock)) {
                ParseVorbisComment(vorbisBlock, outTags);
            }
        } else if (block.blockType == 6U && !outTags.has_embedded_art) {
            TryRecordEmbeddedArt(storage, relativePath, block, kMaxPictureHeaderBytes, outTags);
        }
        return true;
    };
    VisitFlacMetadataBlocks(storage, relativePath, fileSizeBytes, kMaxMetadataBlocks, handleBlock);

    if (outTags.title.empty()) {
        outTags.title = Id3Parser::ExtractFilenameStem(relativePath);
    }
    if (outTags.artist.empty()) {
        outTags.artist = "Unknown Artist";
    }
    if (outTags.album.empty()) {
        outTags.album = "Unknown Album";
    }
    return true;
}

bool FlacParser::ReadEmbeddedArtwork(const platform::IRemovableStorage& storage,
                                     const std::string& relativePath, const uint64_t fileSizeBytes,
                                     const std::size_t maxBytes, std::vector<uint8_t>& outBytes,
                                     std::string& outMime) {
    outBytes.clear();
    outMime.clear();
    if (maxBytes == 0U) {
        return false;
    }
    PictureCandidate best{};
    auto handleBlock = [&](const FlacBlockRef& block) {
        if (block.blockType == 6U) {
            ConsiderPictureBlock(storage, relativePath, block, kMaxPictureHeaderBytes, maxBytes,
                                 best);
        }
        return !best.isFrontCover;
    };
    VisitFlacMetadataBlocks(storage, relativePath, fileSizeBytes, kMaxMetadataBlocks, handleBlock);

    if (best.length == 0U) {
        return false;
    }
    if (!ReadRangeExact(storage, relativePath, best.offset, best.length, outBytes)) {
        outBytes.clear();
        return false;
    }
    outMime = std::move(best.mime);
    return true;
}

}  // namespace player::core
