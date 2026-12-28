#include "application/music/Id3TagHelpers.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

namespace player::core::id3_helpers {

// Standard ID3v1 genres (indices 0..79) used for both ID3v1 and TCON "(N)" references.
const std::array<const char*, 80> kId3v1Genres = {
    "Blues",       "Classic Rock",      "Country",         "Dance",          "Disco",
    "Funk",        "Grunge",            "Hip-Hop",         "Jazz",           "Metal",
    "New Age",     "Oldies",            "Other",           "Pop",            "R&B",
    "Rap",         "Reggae",            "Rock",            "Techno",         "Industrial",
    "Alternative", "Ska",               "Death Metal",     "Pranks",         "Soundtrack",
    "Euro-Techno", "Ambient",           "Trip-Hop",        "Vocal",          "Jazz+Funk",
    "Fusion",      "Trance",            "Classical",       "Instrumental",   "Acid",
    "House",       "Game",              "Sound Clip",      "Gospel",         "Noise",
    "Alt. Rock",   "Bass",              "Soul",            "Punk",           "Space",
    "Meditative",  "Instrumental Pop",  "Instrumental Rock", "Ethnic",       "Gothic",
    "Darkwave",    "Techno-Industrial", "Electronic",      "Pop-Folk",       "Eurodance",
    "Dream",       "Southern Rock",     "Comedy",          "Cult",           "Gangsta",
    "Top 40",      "Christian Rap",     "Pop/Funk",        "Jungle",         "Native American",
    "Cabaret",     "New Wave",          "Psychedelic",     "Rave",           "Showtunes",
    "Trailer",     "Lo-Fi",             "Tribal",          "Acid Punk",      "Acid Jazz",
    "Polka",       "Retro",             "Musical",         "Rock & Roll",    "Hard Rock",
};

uint32_t ReadBigEndian32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24U) | (static_cast<uint32_t>(p[1]) << 16U) |
           (static_cast<uint32_t>(p[2]) << 8U) | static_cast<uint32_t>(p[3]);
}

bool ReadSynchsafe32(const uint8_t* p, uint32_t& out_value) {
    if (((p[0] | p[1] | p[2] | p[3]) & 0x80U) != 0U) {
        return false;
    }
    out_value = (static_cast<uint32_t>(p[0]) << 21U) | (static_cast<uint32_t>(p[1]) << 14U) |
                (static_cast<uint32_t>(p[2]) << 7U) | static_cast<uint32_t>(p[3]);
    return true;
}

std::string TrimAscii(const std::string& raw) {
    std::size_t start = 0;
    while (start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start])) != 0) {
        ++start;
    }
    std::size_t end = raw.size();
    while (end > start && std::isspace(static_cast<unsigned char>(raw[end - 1])) != 0) {
        --end;
    }
    return raw.substr(start, end - start);
}

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x20U) {
        return;
    }
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
        return;
    }
    if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        return;
    }
    if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        return;
    }
    if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

std::string DecodeLatin1(const uint8_t* data, std::size_t size) {
    std::string out;
    out.reserve(size);
    for (std::size_t i = 0; i < size && data[i] != 0U; ++i) {
        AppendUtf8(out, data[i]);
    }
    return TrimAscii(out);
}

std::string DecodeUtf8(const uint8_t* data, std::size_t size) {
    std::string out;
    out.reserve(size);
    for (std::size_t i = 0; i < size && data[i] != 0U; ++i) {
        if (data[i] >= 0x20U) {
            out.push_back(static_cast<char>(data[i]));
        }
    }
    return TrimAscii(out);
}

uint16_t ReadUtf16Unit(const uint8_t* p, bool big_endian) {
    if (big_endian) {
        return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8U) | p[1]);
    }
    return static_cast<uint16_t>((static_cast<uint16_t>(p[1]) << 8U) | p[0]);
}

bool TryReadSurrogatePair(const uint8_t* data, std::size_t size, std::size_t& pos,
                          bool big_endian, uint16_t u1, uint32_t& out_cp) {
    if (u1 < 0xD800U || u1 > 0xDBFFU || pos + 1 >= size) {
        return false;
    }
    const uint16_t u2 = ReadUtf16Unit(data + pos, big_endian);
    if (u2 < 0xDC00U || u2 > 0xDFFFU) {
        return false;
    }
    pos += 2;
    out_cp = 0x10000U + ((static_cast<uint32_t>(u1 - 0xD800U) << 10U) | (u2 - 0xDC00U));
    return true;
}

std::string DecodeUtf16(const uint8_t* data, std::size_t size, bool allow_bom, bool big_endian) {
    std::size_t pos = 0;
    if (allow_bom && size >= 2 && data[0] == 0xFFU && data[1] == 0xFEU) {
        big_endian = false;
        pos = 2;
    } else if (allow_bom && size >= 2 && data[0] == 0xFEU && data[1] == 0xFFU) {
        big_endian = true;
        pos = 2;
    }

    std::string out;
    out.reserve(size);
    while (pos + 1 < size) {
        const uint16_t u1 = ReadUtf16Unit(data + pos, big_endian);
        pos += 2;
        if (u1 == 0U) {
            break;
        }
        uint32_t cp = u1;
        TryReadSurrogatePair(data, size, pos, big_endian, u1, cp);
        AppendUtf8(out, cp);
    }
    return TrimAscii(out);
}

std::string DecodeTextFrame(const std::vector<uint8_t>& payload) {
    if (payload.size() <= 1) {
        return {};
    }
    const uint8_t enc = payload[0];
    const uint8_t* text = payload.data() + 1;
    const std::size_t len = payload.size() - 1;
    switch (enc) {
        case 0:
            return DecodeLatin1(text, len);
        case 1:
            return DecodeUtf16(text, len, true, false);
        case 2:
            return DecodeUtf16(text, len, false, true);
        case 3:
            return DecodeUtf8(text, len);
        default:
            return {};
    }
}

std::vector<uint8_t> RemoveUnsync(const uint8_t* data, std::size_t size) {
    std::vector<uint8_t> out;
    out.reserve(size);
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(data[i]);
        if (data[i] == 0xFFU && i + 1 < size && data[i + 1] == 0x00U) {
            ++i;
        }
    }
    return out;
}

uint32_t ParseLeadingUint(const std::string& raw, uint32_t max_value) {
    uint64_t acc = 0;
    bool saw_digit = false;
    for (char ch : raw) {
        if (ch < '0' || ch > '9') {
            break;
        }
        saw_digit = true;
        acc = std::min<uint64_t>(acc * 10U + static_cast<uint64_t>(ch - '0'), max_value);
    }
    return saw_digit ? static_cast<uint32_t>(acc) : 0U;
}

std::string LookupGenreIndex(uint32_t index) {
    if (index < kId3v1Genres.size()) {
        return kId3v1Genres[index];
    }
    return {};
}

std::string NormalizeGenre(const std::string& raw) {
    const std::string trimmed = TrimAscii(raw);
    if (trimmed.empty() || trimmed[0] != '(') {
        return trimmed;
    }
    const std::size_t close = trimmed.find(')');
    if (close == std::string::npos || close <= 1) {
        return trimmed;
    }
    const std::string inside = trimmed.substr(1, close - 1);
    const std::string after = TrimAscii(trimmed.substr(close + 1));
    if (!after.empty()) {
        return after;
    }
    if (inside == "RX") {
        return "Remix";
    }
    if (inside == "CR") {
        return "Cover";
    }
    const bool all_digits = std::all_of(inside.begin(), inside.end(),
                                        [](char c) { return c >= '0' && c <= '9'; });
    if (!all_digits) {
        return trimmed;
    }
    const uint32_t idx = ParseLeadingUint(inside, 255U);
    return LookupGenreIndex(idx);
}


}  // namespace player::core::id3_helpers
