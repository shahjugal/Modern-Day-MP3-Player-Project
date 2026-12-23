#include "application/workout/WorkoutJson.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace player::core {
namespace {

constexpr std::array<const char*, 12> kMonthsShort = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

void AppendUtf8(std::string& out, uint32_t cp, std::size_t maxLen) {
    char tmp[4]{};
    std::size_t n = 0U;
    if (cp <= 0x7FU) {
        tmp[0] = static_cast<char>(cp);
        n = 1U;
    } else if (cp <= 0x7FFU) {
        tmp[0] = static_cast<char>(0xC0U | (cp >> 6U));
        tmp[1] = static_cast<char>(0x80U | (cp & 0x3FU));
        n = 2U;
    } else if (cp <= 0xFFFFU) {
        tmp[0] = static_cast<char>(0xE0U | (cp >> 12U));
        tmp[1] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
        tmp[2] = static_cast<char>(0x80U | (cp & 0x3FU));
        n = 3U;
    } else if (cp <= 0x10FFFFU) {
        tmp[0] = static_cast<char>(0xF0U | (cp >> 18U));
        tmp[1] = static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU));
        tmp[2] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
        tmp[3] = static_cast<char>(0x80U | (cp & 0x3FU));
        n = 4U;
    }
    if (out.size() + n <= maxLen) {
        out.append(tmp, n);
    }
}

int HexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

bool ParseFixedDigits(const std::string& s, std::size_t pos, std::size_t count, int& out) {
    if (pos + count > s.size()) {
        return false;
    }
    int v = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const char c = s[pos + i];
        if (c < '0' || c > '9') {
            return false;
        }
        v = v * 10 + (c - '0');
    }
    out = v;
    return true;
}

// Howard Hinnant civil calendar conversion (zero locale, zero platform dependency).
void CivilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era * 400);
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += (m <= 2);
}

int64_t DaysFromCivil(int y, unsigned m, unsigned d) {
    y -= (m <= 2);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned mp = (m > 2 ? m - 3 : m + 9);
    const unsigned doy = (153 * mp + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

}  // namespace

JsonPullReader::JsonPullReader(const uint8_t* data, std::size_t size, std::size_t maxBytes)
    : memData_(data), memSize_(size), maxBytes_(maxBytes) {
    if (size > maxBytes_) {
        Fail(JsonError::TooLarge);
    }
}

JsonPullReader::JsonPullReader(platform::IByteStream& stream, std::size_t maxBytes)
    : stream_(&stream), maxBytes_(maxBytes) {}

void JsonPullReader::Fail(JsonError err) {
    if (err_ == JsonError::Ok) {
        err_ = err;
    }
}

bool JsonPullReader::PeekChar(char& out) {
    if (err_ != JsonError::Ok) {
        return false;
    }
    if (hasPeek_) {
        out = peekChar_;
        return true;
    }
    char c = '\0';
    if (stream_ != nullptr) {
        if (streamBufPos_ >= streamBufLen_) {
            if (streamEof_) {
                return false;
            }
            std::size_t got = 0U;
            const platform::StorageError rerr = stream_->Read(streamBuf_, sizeof(streamBuf_), got);
            if (rerr != platform::StorageError::Ok) {
                Fail(JsonError::IoError);
                return false;
            }
            if (got == 0U) {
                streamEof_ = true;
                return false;
            }
            streamBufPos_ = 0U;
            streamBufLen_ = got;
        }
        c = static_cast<char>(streamBuf_[streamBufPos_++]);
    } else {
        if (memData_ == nullptr || memPos_ >= memSize_) {
            return false;
        }
        c = static_cast<char>(memData_[memPos_++]);
    }
    ++totalBytesRead_;
    if (totalBytesRead_ > maxBytes_) {
        Fail(JsonError::TooLarge);
        return false;
    }
    peekChar_ = c;
    hasPeek_ = true;
    out = c;
    return true;
}

bool JsonPullReader::NextChar(char& out) {
    if (!PeekChar(out)) {
        return false;
    }
    hasPeek_ = false;
    return true;
}

bool JsonPullReader::SkipWhitespace() {
    char c = '\0';
    while (PeekChar(c)) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            hasPeek_ = false;
            continue;
        }
        return true;
    }
    return err_ == JsonError::Ok;
}

bool JsonPullReader::ParseUnicodeEscape(std::string& out) {
    auto readHex4 = [this](uint16_t& val) {
        val = 0U;
        for (int i = 0; i < 4; ++i) {
            char c = '\0';
            if (!NextChar(c)) {
                Fail(JsonError::Truncated);
                return false;
            }
            const int d = HexDigit(c);
            if (d < 0) {
                Fail(JsonError::Malformed);
                return false;
            }
            val = static_cast<uint16_t>((val << 4U) | static_cast<uint16_t>(d));
        }
        return true;
    };

    uint16_t u1 = 0U;
    if (!readHex4(u1)) {
        return false;
    }
    if (u1 >= 0xD800U && u1 <= 0xDBFFU) {
        char s1 = '\0', s2 = '\0';
        if (PeekChar(s1) && s1 == '\\') {
            hasPeek_ = false;
            if (NextChar(s2) && s2 == 'u') {
                uint16_t u2 = 0U;
                if (!readHex4(u2)) {
                    return false;
                }
                if (u2 >= 0xDC00U && u2 <= 0xDFFFU) {
                    const uint32_t cp =
                        0x10000U + ((static_cast<uint32_t>(u1 - 0xD800U) << 10U) |
                                    static_cast<uint32_t>(u2 - 0xDC00U));
                    AppendUtf8(out, cp, WorkoutLimits::kMaxJsonStringBytes);
                    return true;
                }
            }
        }
        // Unpaired surrogate: replace cleanly without aborting backup import.
        AppendUtf8(out, 0x3FU, WorkoutLimits::kMaxJsonStringBytes);
        return true;
    }
    if (u1 >= 0xDC00U && u1 <= 0xDFFFU) {
        AppendUtf8(out, 0x3FU, WorkoutLimits::kMaxJsonStringBytes);
        return true;
    }
    AppendUtf8(out, u1, WorkoutLimits::kMaxJsonStringBytes);
    return true;
}

bool JsonPullReader::ParseString() {
    strVal_.clear();
    char c = '\0';
    while (NextChar(c)) {
        if (c == '"') {
            return true;
        }
        if (static_cast<unsigned char>(c) < 0x20U) {
            Fail(JsonError::Malformed);
            return false;
        }
        if (c != '\\') {
            if (strVal_.size() < WorkoutLimits::kMaxJsonStringBytes) {
                strVal_.push_back(c);
            }
            continue;
        }
        char esc = '\0';
        if (!NextChar(esc)) {
            Fail(JsonError::Truncated);
            return false;
        }
        if (esc == 'u') {
            if (!ParseUnicodeEscape(strVal_)) {
                return false;
            }
            continue;
        }
        char decoded = '\0';
        switch (esc) {
            case '"': decoded = '"'; break;
            case '\\': decoded = '\\'; break;
            case '/': decoded = '/'; break;
            case 'b': decoded = '\b'; break;
            case 'f': decoded = '\f'; break;
            case 'n': decoded = '\n'; break;
            case 'r': decoded = '\r'; break;
            case 't': decoded = '\t'; break;
            default:
                Fail(JsonError::Malformed);
                return false;
        }
        if (strVal_.size() < WorkoutLimits::kMaxJsonStringBytes) {
            strVal_.push_back(decoded);
        }
    }
    Fail(JsonError::Truncated);
    return false;
}

bool JsonPullReader::ParseNumber(char first) {
    bool neg = false;
    std::size_t digits = 0U;
    uint64_t intPart = 0U;
    bool intOverflow = false;
    bool hasFrac = false;
    uint64_t fracNum = 0U;
    double fracScale = 1.0;

    char c = first;
    if (c == '-') {
        neg = true;
        if (!NextChar(c)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    if (c < '0' || c > '9') {
        Fail(JsonError::Malformed);
        return false;
    }
    auto consumeDigit = [&](char d) {
        ++digits;
        const uint64_t dv = static_cast<uint64_t>(d - '0');
        if (intPart > 922337203685477580ULL) {
            intOverflow = true;
        } else {
            intPart = intPart * 10U + dv;
        }
    };
    consumeDigit(c);
    while (PeekChar(c) && c >= '0' && c <= '9') {
        hasPeek_ = false;
        consumeDigit(c);
    }
    if (PeekChar(c) && c == '.') {
        hasFrac = true;
        hasPeek_ = false;
        if (!NextChar(c) || c < '0' || c > '9') {
            Fail(JsonError::Malformed);
            return false;
        }
        auto addFrac = [&](char d) {
            if (fracScale < 1e12) {
                fracNum = fracNum * 10U + static_cast<uint64_t>(d - '0');
                fracScale *= 10.0;
            }
        };
        addFrac(c);
        while (PeekChar(c) && c >= '0' && c <= '9') {
            hasPeek_ = false;
            addFrac(c);
        }
    }
    int expVal = 0;
    if (PeekChar(c) && (c == 'e' || c == 'E')) {
        hasFrac = true;
        hasPeek_ = false;
        bool expNeg = false;
        if (!NextChar(c)) {
            Fail(JsonError::Truncated);
            return false;
        }
        if (c == '+' || c == '-') {
            expNeg = (c == '-');
            if (!NextChar(c)) {
                Fail(JsonError::Truncated);
                return false;
            }
        }
        if (c < '0' || c > '9') {
            Fail(JsonError::Malformed);
            return false;
        }
        int mag = c - '0';
        while (PeekChar(c) && c >= '0' && c <= '9') {
            hasPeek_ = false;
            mag = std::min(300, mag * 10 + (c - '0'));
        }
        expVal = expNeg ? -mag : mag;
    }
    if (digits == 0U) {
        Fail(JsonError::Malformed);
        return false;
    }
    double val = static_cast<double>(intPart) + (static_cast<double>(fracNum) / fracScale);
    if (expVal != 0) {
        val *= std::pow(10.0, static_cast<double>(expVal));
    }
    if (neg) {
        val = -val;
    }
    isInt_ = (!hasFrac && !intOverflow);
    intVal_ = neg ? -static_cast<int64_t>(intPart) : static_cast<int64_t>(intPart);
    doubleVal_ = val;
    return err_ == JsonError::Ok;
}

bool JsonPullReader::ParseLiteral(const char* word) {
    for (std::size_t i = 1U; word[i] != '\0'; ++i) {
        char c = '\0';
        if (!NextChar(c)) {
            Fail(JsonError::Truncated);
            return false;
        }
        if (c != word[i]) {
            Fail(JsonError::Malformed);
            return false;
        }
    }
    return true;
}

bool JsonPullReader::NextValue(JsonToken& outToken) {
    outToken = JsonToken::None;
    if (!SkipWhitespace()) {
        return false;
    }
    char c = '\0';
    if (!PeekChar(c)) {
        outToken = JsonToken::EndOfDoc;
        return depth_ == 0U;
    }
    if (depth_ > 0U && !stack_[depth_ - 1U].isObject) {
        if (c == ']') {
            hasPeek_ = false;
            --depth_;
            outToken = JsonToken::ArrayEnd;
            return true;
        }
        if (stack_[depth_ - 1U].needComma) {
            if (c != ',') {
                Fail(JsonError::Malformed);
                return false;
            }
            hasPeek_ = false;
            if (!SkipWhitespace() || !PeekChar(c)) {
                Fail(JsonError::Truncated);
                return false;
            }
        }
        ++stack_[depth_ - 1U].itemCount;
        if (stack_[depth_ - 1U].itemCount > WorkoutLimits::kMaxJsonArrayItems) {
            Fail(JsonError::TooLarge);
            return false;
        }
        stack_[depth_ - 1U].needComma = true;
    }

    hasPeek_ = false;
    if (c == '{') {
        if (depth_ >= WorkoutLimits::kMaxJsonDepth) {
            Fail(JsonError::TooDeep);
            return false;
        }
        stack_[depth_++] = Frame{true, false, 0U};
        outToken = JsonToken::ObjectStart;
        return true;
    }
    if (c == '[') {
        if (depth_ >= WorkoutLimits::kMaxJsonDepth) {
            Fail(JsonError::TooDeep);
            return false;
        }
        stack_[depth_++] = Frame{false, false, 0U};
        outToken = JsonToken::ArrayStart;
        return true;
    }
    if (c == '"') {
        if (!ParseString()) return false;
        outToken = JsonToken::String;
        return true;
    }
    if (c == 't') {
        if (!ParseLiteral("true")) return false;
        boolVal_ = true;
        outToken = JsonToken::Bool;
        return true;
    }
    if (c == 'f') {
        if (!ParseLiteral("false")) return false;
        boolVal_ = false;
        outToken = JsonToken::Bool;
        return true;
    }
    if (c == 'n') {
        if (!ParseLiteral("null")) return false;
        outToken = JsonToken::Null;
        return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        if (!ParseNumber(c)) return false;
        outToken = JsonToken::Number;
        return true;
    }
    Fail(JsonError::Malformed);
    return false;
}

bool JsonPullReader::NextObjectKey(std::string& outKey, bool& outAtObjectEnd) {
    outKey.clear();
    outAtObjectEnd = false;
    if (depth_ == 0U || !stack_[depth_ - 1U].isObject) {
        Fail(JsonError::Malformed);
        return false;
    }
    if (!SkipWhitespace()) {
        return false;
    }
    char c = '\0';
    if (!PeekChar(c)) {
        Fail(JsonError::Truncated);
        return false;
    }
    if (c == '}') {
        hasPeek_ = false;
        --depth_;
        outAtObjectEnd = true;
        return true;
    }
    if (stack_[depth_ - 1U].needComma) {
        if (c != ',') {
            Fail(JsonError::Malformed);
            return false;
        }
        hasPeek_ = false;
        if (!SkipWhitespace() || !PeekChar(c)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    if (c != '"') {
        Fail(JsonError::Malformed);
        return false;
    }
    hasPeek_ = false;
    if (!ParseString()) {
        return false;
    }
    outKey = strVal_;
    if (!SkipWhitespace() || !NextChar(c) || c != ':') {
        Fail(err_ == JsonError::Ok ? JsonError::Malformed : err_);
        return false;
    }
    stack_[depth_ - 1U].needComma = true;
    return true;
}

bool JsonPullReader::SkipValue(JsonToken currentToken) {
    if (currentToken == JsonToken::ObjectStart) {
        std::string k;
        bool end = false;
        while (NextObjectKey(k, end)) {
            if (end) return true;
            JsonToken t = JsonToken::None;
            if (!NextValue(t) || !SkipValue(t)) return false;
        }
        return false;
    }
    if (currentToken == JsonToken::ArrayStart) {
        JsonToken t = JsonToken::None;
        while (NextValue(t)) {
            if (t == JsonToken::ArrayEnd) return true;
            if (!SkipValue(t)) return false;
        }
        return false;
    }
    return err_ == JsonError::Ok;
}

void AppendJsonEscapedString(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20U) {
                    char u[7]{};
                    std::snprintf(u, sizeof(u), "\\u%04x", static_cast<unsigned>(ch));
                    out += u;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

std::string CsvEscapeField(const std::string& field) {
    bool needsQuote = false;
    for (char ch : field) {
        if (ch == ',' || ch == '"' || ch == '\r' || ch == '\n') {
            needsQuote = true;
            break;
        }
    }
    if (!needsQuote) {
        return field;
    }
    std::string out;
    out.reserve(field.size() + 4U);
    out.push_back('"');
    for (char ch : field) {
        if (ch == '"') {
            out += "\"\"";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

std::string FormatUtcIso8601(uint64_t epochSecUtc) {
    const int64_t days = static_cast<int64_t>(epochSecUtc / 86400ULL);
    const uint64_t sod = epochSecUtc % 86400ULL;
    int y = 1970;
    unsigned m = 1, d = 1;
    CivilFromDays(days, y, m, d);
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02u:%02u:%02uZ", y, m, d,
                  static_cast<unsigned>(sod / 3600ULL),
                  static_cast<unsigned>((sod % 3600ULL) / 60ULL),
                  static_cast<unsigned>(sod % 60ULL));
    return buf;
}

bool ParseUtcIso8601(const std::string& iso, uint64_t& outEpochSecUtc) {
    if (iso.size() < 19U || iso[4] != '-' || iso[7] != '-' ||
        (iso[10] != 'T' && iso[10] != ' ') || iso[13] != ':' || iso[16] != ':') {
        return false;
    }
    int y = 0, mo = 0, d = 0, hh = 0, mm = 0, ss = 0;
    if (!ParseFixedDigits(iso, 0, 4, y) || !ParseFixedDigits(iso, 5, 2, mo) ||
        !ParseFixedDigits(iso, 8, 2, d) || !ParseFixedDigits(iso, 11, 2, hh) ||
        !ParseFixedDigits(iso, 14, 2, mm) || !ParseFixedDigits(iso, 17, 2, ss)) {
        return false;
    }
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || hh > 23 || mm > 59 || ss > 59) {
        return false;
    }
    int64_t epoch = DaysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400LL +
                    static_cast<int64_t>(hh) * 3600LL + static_cast<int64_t>(mm) * 60LL +
                    static_cast<int64_t>(ss);
    std::size_t pos = 19U;
    if (pos < iso.size() && iso[pos] == '.') {
        ++pos;
        while (pos < iso.size() && iso[pos] >= '0' && iso[pos] <= '9') {
            ++pos;
        }
    }
    if (pos < iso.size() && (iso[pos] == '+' || iso[pos] == '-')) {
        const int sign = (iso[pos] == '+') ? 1 : -1;
        int oh = 0, om = 0;
        if (!ParseFixedDigits(iso, pos + 1U, 2, oh)) {
            return false;
        }
        if (pos + 4U < iso.size() && iso[pos + 3U] == ':') {
            if (!ParseFixedDigits(iso, pos + 4U, 2, om)) return false;
        } else if (pos + 5U <= iso.size()) {
            if (!ParseFixedDigits(iso, pos + 3U, 2, om)) return false;
        }
        epoch -= static_cast<int64_t>(sign) * (static_cast<int64_t>(oh) * 3600LL +
                                               static_cast<int64_t>(om) * 60LL);
    }
    if (epoch < 0) {
        return false;
    }
    outEpochSecUtc = static_cast<uint64_t>(epoch);
    return true;
}

std::string FormatHevyCsvTimestamp(uint64_t epochSecUtc) {
    const int64_t days = static_cast<int64_t>(epochSecUtc / 86400ULL);
    const uint64_t sod = epochSecUtc % 86400ULL;
    int y = 1970;
    unsigned m = 1, d = 1;
    CivilFromDays(days, y, m, d);
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%u %s %04d, %02u:%02u", d,
                  kMonthsShort[std::clamp<unsigned>(m, 1U, 12U) - 1U], y,
                  static_cast<unsigned>(sod / 3600ULL),
                  static_cast<unsigned>((sod % 3600ULL) / 60ULL));
    return buf;
}

std::string FormatCompactStamp(uint64_t epochSecUtc) {
    const int64_t days = static_cast<int64_t>(epochSecUtc / 86400ULL);
    const uint64_t sod = epochSecUtc % 86400ULL;
    int y = 1970;
    unsigned m = 1, d = 1;
    CivilFromDays(days, y, m, d);
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%04d%02u%02u_%02u%02u%02u", y, m, d,
                  static_cast<unsigned>(sod / 3600ULL),
                  static_cast<unsigned>((sod % 3600ULL) / 60ULL),
                  static_cast<unsigned>(sod % 60ULL));
    return buf;
}

std::string FormatShortDate(uint64_t epochSecUtc) {
    const int64_t days = static_cast<int64_t>(epochSecUtc / 86400ULL);
    int y = 1970;
    unsigned m = 1, d = 1;
    CivilFromDays(days, y, m, d);
    char buf[20]{};
    std::snprintf(buf, sizeof(buf), "%s %u", kMonthsShort[std::clamp<unsigned>(m, 1U, 12U) - 1U],
                  d);
    return buf;
}

}  // namespace player::core
