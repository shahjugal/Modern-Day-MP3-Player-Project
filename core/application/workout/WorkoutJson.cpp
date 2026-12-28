#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace player::core {
namespace {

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

}  // namespace player::core
