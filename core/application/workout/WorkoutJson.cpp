#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace player::core {
namespace {

void AppendUtf8(std::string& outText, const uint32_t codePoint, const std::size_t maxLen) {
    std::array<char, 4> encoded{};
    std::size_t length = 0U;
    if (codePoint <= 0x7FU) {
        encoded[0] = static_cast<char>(codePoint);
        length = 1U;
    } else if (codePoint <= 0x7FFU) {
        encoded[0] = static_cast<char>(0xC0U | (codePoint >> 6U));
        encoded[1] = static_cast<char>(0x80U | (codePoint & 0x3FU));
        length = 2U;
    } else if (codePoint <= 0xFFFFU) {
        encoded[0] = static_cast<char>(0xE0U | (codePoint >> 12U));
        encoded[1] = static_cast<char>(0x80U | ((codePoint >> 6U) & 0x3FU));
        encoded[2] = static_cast<char>(0x80U | (codePoint & 0x3FU));
        length = 3U;
    } else if (codePoint <= 0x10FFFFU) {
        encoded[0] = static_cast<char>(0xF0U | (codePoint >> 18U));
        encoded[1] = static_cast<char>(0x80U | ((codePoint >> 12U) & 0x3FU));
        encoded[2] = static_cast<char>(0x80U | ((codePoint >> 6U) & 0x3FU));
        encoded[3] = static_cast<char>(0x80U | (codePoint & 0x3FU));
        length = 4U;
    }
    if (outText.size() + length <= maxLen) {
        outText.append(encoded.data(), length);
    }
}

int HexDigitValue(const char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

bool DecodeSimpleEscape(const char escapeChar, char& outDecoded) {
    switch (escapeChar) {
        case '"': outDecoded = '"'; return true;
        case '\\': outDecoded = '\\'; return true;
        case '/': outDecoded = '/'; return true;
        case 'b': outDecoded = '\b'; return true;
        case 'f': outDecoded = '\f'; return true;
        case 'n': outDecoded = '\n'; return true;
        case 'r': outDecoded = '\r'; return true;
        case 't': outDecoded = '\t'; return true;
        default: return false;
    }
}

}  // namespace

JsonPullReader::JsonPullReader(const uint8_t* data, const std::size_t size,
                               const std::size_t maxBytes)
    : memData_(data), memSize_(size), maxBytes_(maxBytes) {
    if (size > maxBytes_) {
        Fail(JsonError::TooLarge);
    }
}

JsonPullReader::JsonPullReader(platform::IByteStream& stream, const std::size_t maxBytes)
    : stream_(&stream), maxBytes_(maxBytes) {}

void JsonPullReader::Fail(const JsonError err) {
    if (err_ == JsonError::Ok) {
        err_ = err;
    }
}

bool JsonPullReader::RefillStreamBuffer() {
    if (streamEof_) {
        return false;
    }
    std::size_t bytesRead = 0U;
    const platform::StorageError readErr =
        stream_->Read(streamBuf_.data(), streamBuf_.size(), bytesRead);
    if (readErr != platform::StorageError::Ok) {
        Fail(JsonError::IoError);
        return false;
    }
    if (bytesRead == 0U) {
        streamEof_ = true;
        return false;
    }
    streamBufPos_ = 0U;
    streamBufLen_ = bytesRead;
    return true;
}

bool JsonPullReader::PeekChar(char& outChar) {
    if (err_ != JsonError::Ok) {
        return false;
    }
    if (hasPeek_) {
        outChar = peekChar_;
        return true;
    }
    char nextCh = '\0';
    if (stream_ != nullptr) {
        if (streamBufPos_ >= streamBufLen_ && !RefillStreamBuffer()) {
            return false;
        }
        nextCh = static_cast<char>(streamBuf_[streamBufPos_++]);
    } else {
        if (memData_ == nullptr || memPos_ >= memSize_) {
            return false;
        }
        nextCh = static_cast<char>(memData_[memPos_++]);
    }
    ++totalBytesRead_;
    if (totalBytesRead_ > maxBytes_) {
        Fail(JsonError::TooLarge);
        return false;
    }
    peekChar_ = nextCh;
    hasPeek_ = true;
    outChar = nextCh;
    return true;
}

bool JsonPullReader::NextChar(char& outChar) {
    if (!PeekChar(outChar)) {
        return false;
    }
    hasPeek_ = false;
    return true;
}

bool JsonPullReader::SkipWhitespace() {
    char currentCh = '\0';
    while (PeekChar(currentCh)) {
        if (currentCh == ' ' || currentCh == '\t' || currentCh == '\r' || currentCh == '\n') {
            hasPeek_ = false;
            continue;
        }
        return true;
    }
    return err_ == JsonError::Ok;
}

bool JsonPullReader::ParseUnicodeEscape(std::string& outText) {
    auto readHex4 = [this](uint16_t& outUnit) {
        outUnit = 0U;
        for (int digitIndex = 0; digitIndex < 4; ++digitIndex) {
            char hexChar = '\0';
            if (!NextChar(hexChar)) {
                Fail(JsonError::Truncated);
                return false;
            }
            const int hexVal = HexDigitValue(hexChar);
            if (hexVal < 0) {
                Fail(JsonError::Malformed);
                return false;
            }
            outUnit = static_cast<uint16_t>((outUnit << 4U) | static_cast<uint16_t>(hexVal));
        }
        return true;
    };

    uint16_t firstUnit = 0U;
    if (!readHex4(firstUnit)) {
        return false;
    }
    if (firstUnit < 0xD800U || firstUnit > 0xDBFFU) {
        const uint32_t codePoint = (firstUnit >= 0xDC00U && firstUnit <= 0xDFFFU) ? 0x3FU : firstUnit;
        AppendUtf8(outText, codePoint, WorkoutLimits::kMaxJsonStringBytes);
        return true;
    }
    char slashChar = '\0';
    char uChar = '\0';
    const bool hasSecondEscape = PeekChar(slashChar) && slashChar == '\\' &&
                                 ((hasPeek_ = false), NextChar(uChar) && uChar == 'u');
    if (!hasSecondEscape) {
        AppendUtf8(outText, 0x3FU, WorkoutLimits::kMaxJsonStringBytes);
        return true;
    }
    uint16_t secondUnit = 0U;
    if (!readHex4(secondUnit)) {
        return false;
    }
    const uint32_t codePoint =
        (secondUnit >= 0xDC00U && secondUnit <= 0xDFFFU)
            ? (0x10000U + ((static_cast<uint32_t>(firstUnit - 0xD800U) << 10U) |
                           static_cast<uint32_t>(secondUnit - 0xDC00U)))
            : 0x3FU;
    AppendUtf8(outText, codePoint, WorkoutLimits::kMaxJsonStringBytes);
    return true;
}

bool JsonPullReader::ParseString() {
    strVal_.clear();
    char currentCh = '\0';
    while (NextChar(currentCh)) {
        if (currentCh == '"') {
            return true;
        }
        if (static_cast<unsigned char>(currentCh) < 0x20U) {
            Fail(JsonError::Malformed);
            return false;
        }
        if (currentCh != '\\') {
            if (strVal_.size() < WorkoutLimits::kMaxJsonStringBytes) {
                strVal_.push_back(currentCh);
            }
            continue;
        }
        char escapeChar = '\0';
        if (!NextChar(escapeChar)) {
            Fail(JsonError::Truncated);
            return false;
        }
        if (escapeChar == 'u') {
            if (!ParseUnicodeEscape(strVal_)) {
                return false;
            }
            continue;
        }
        char decodedChar = '\0';
        if (!DecodeSimpleEscape(escapeChar, decodedChar)) {
            Fail(JsonError::Malformed);
            return false;
        }
        if (strVal_.size() < WorkoutLimits::kMaxJsonStringBytes) {
            strVal_.push_back(decodedChar);
        }
    }
    Fail(JsonError::Truncated);
    return false;
}

bool JsonPullReader::ParseExponent(int& outExponent) {
    outExponent = 0;
    char currentCh = '\0';
    if (!PeekChar(currentCh) || (currentCh != 'e' && currentCh != 'E')) {
        return true;
    }
    hasPeek_ = false;
    bool isNegative = false;
    if (!NextChar(currentCh)) {
        Fail(JsonError::Truncated);
        return false;
    }
    if (currentCh == '+' || currentCh == '-') {
        isNegative = (currentCh == '-');
        if (!NextChar(currentCh)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    if (currentCh < '0' || currentCh > '9') {
        Fail(JsonError::Malformed);
        return false;
    }
    int magnitude = currentCh - '0';
    while (PeekChar(currentCh) && currentCh >= '0' && currentCh <= '9') {
        hasPeek_ = false;
        magnitude = std::min(300, magnitude * 10 + (currentCh - '0'));
    }
    outExponent = isNegative ? -magnitude : magnitude;
    return true;
}

bool JsonPullReader::ParseNumber(const char firstChar) {
    bool isNegative = false;
    std::size_t digitCount = 0U;
    uint64_t intPart = 0U;
    bool intOverflow = false;
    bool hasFraction = false;
    uint64_t fracNum = 0U;
    double fracScale = 1.0;

    char currentCh = firstChar;
    if (currentCh == '-') {
        isNegative = true;
        if (!NextChar(currentCh)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    if (currentCh < '0' || currentCh > '9') {
        Fail(JsonError::Malformed);
        return false;
    }
    auto consumeDigit = [&](const char digitChar) {
        ++digitCount;
        if (intPart > 922337203685477580ULL) {
            intOverflow = true;
            return;
        }
        intPart = intPart * 10U + static_cast<uint64_t>(digitChar - '0');
    };
    consumeDigit(currentCh);
    while (PeekChar(currentCh) && currentCh >= '0' && currentCh <= '9') {
        hasPeek_ = false;
        consumeDigit(currentCh);
    }
    if (PeekChar(currentCh) && currentCh == '.') {
        hasFraction = true;
        hasPeek_ = false;
        if (!NextChar(currentCh) || currentCh < '0' || currentCh > '9') {
            Fail(JsonError::Malformed);
            return false;
        }
        auto addFrac = [&](const char digitChar) {
            if (fracScale < 1e12) {
                fracNum = fracNum * 10U + static_cast<uint64_t>(digitChar - '0');
                fracScale *= 10.0;
            }
        };
        addFrac(currentCh);
        while (PeekChar(currentCh) && currentCh >= '0' && currentCh <= '9') {
            hasPeek_ = false;
            addFrac(currentCh);
        }
    }
    int exponent = 0;
    const bool hadExp = PeekChar(currentCh) && (currentCh == 'e' || currentCh == 'E');
    if (hadExp) {
        hasFraction = true;
        if (!ParseExponent(exponent)) {
            return false;
        }
    }
    if (digitCount == 0U) {
        Fail(JsonError::Malformed);
        return false;
    }
    double numericVal = static_cast<double>(intPart) + (static_cast<double>(fracNum) / fracScale);
    if (exponent != 0) {
        numericVal *= std::pow(10.0, static_cast<double>(exponent));
    }
    if (isNegative) {
        numericVal = -numericVal;
    }
    isInt_ = (!hasFraction && !intOverflow);
    intVal_ = isNegative ? -static_cast<int64_t>(intPart) : static_cast<int64_t>(intPart);
    doubleVal_ = numericVal;
    return err_ == JsonError::Ok;
}

bool JsonPullReader::ParseLiteral(const char* word) {
    for (std::size_t charIndex = 1U; word[charIndex] != '\0'; ++charIndex) {
        char currentCh = '\0';
        if (!NextChar(currentCh)) {
            Fail(JsonError::Truncated);
            return false;
        }
        if (currentCh != word[charIndex]) {
            Fail(JsonError::Malformed);
            return false;
        }
    }
    return true;
}

bool JsonPullReader::ConsumeArrayElementPrefix(char& ioNextChar, bool& outClosedArray) {
    outClosedArray = false;
    Frame& arrayFrame = stack_[depth_ - 1U];
    if (ioNextChar == ']') {
        hasPeek_ = false;
        --depth_;
        outClosedArray = true;
        return true;
    }
    if (arrayFrame.needComma) {
        if (ioNextChar != ',') {
            Fail(JsonError::Malformed);
            return false;
        }
        hasPeek_ = false;
        if (!SkipWhitespace() || !PeekChar(ioNextChar)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    ++arrayFrame.itemCount;
    if (arrayFrame.itemCount > WorkoutLimits::kMaxJsonArrayItems) {
        Fail(JsonError::TooLarge);
        return false;
    }
    arrayFrame.needComma = true;
    return true;
}

bool JsonPullReader::NextValue(JsonToken& outToken) {
    outToken = JsonToken::None;
    if (!SkipWhitespace()) {
        return false;
    }
    char currentCh = '\0';
    if (!PeekChar(currentCh)) {
        outToken = JsonToken::EndOfDoc;
        return depth_ == 0U;
    }
    if (depth_ > 0U && !stack_[depth_ - 1U].isObject) {
        bool closedArray = false;
        if (!ConsumeArrayElementPrefix(currentCh, closedArray)) {
            return false;
        }
        if (closedArray) {
            outToken = JsonToken::ArrayEnd;
            return true;
        }
    }

    hasPeek_ = false;
    if (currentCh == '{' || currentCh == '[') {
        if (depth_ >= WorkoutLimits::kMaxJsonDepth) {
            Fail(JsonError::TooDeep);
            return false;
        }
        const bool isObj = (currentCh == '{');
        stack_[depth_++] = Frame{isObj, false, 0U};
        outToken = isObj ? JsonToken::ObjectStart : JsonToken::ArrayStart;
        return true;
    }
    if (currentCh == '"') {
        if (!ParseString()) return false;
        outToken = JsonToken::String;
        return true;
    }
    if (currentCh == 't' || currentCh == 'f') {
        const bool isTrue = (currentCh == 't');
        if (!ParseLiteral(isTrue ? "true" : "false")) return false;
        boolVal_ = isTrue;
        outToken = JsonToken::Bool;
        return true;
    }
    if (currentCh == 'n') {
        if (!ParseLiteral("null")) return false;
        outToken = JsonToken::Null;
        return true;
    }
    if (currentCh == '-' || (currentCh >= '0' && currentCh <= '9')) {
        if (!ParseNumber(currentCh)) return false;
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
    char currentCh = '\0';
    if (!PeekChar(currentCh)) {
        Fail(JsonError::Truncated);
        return false;
    }
    if (currentCh == '}') {
        hasPeek_ = false;
        --depth_;
        outAtObjectEnd = true;
        return true;
    }
    if (stack_[depth_ - 1U].needComma) {
        if (currentCh != ',') {
            Fail(JsonError::Malformed);
            return false;
        }
        hasPeek_ = false;
        if (!SkipWhitespace() || !PeekChar(currentCh)) {
            Fail(JsonError::Truncated);
            return false;
        }
    }
    if (currentCh != '"') {
        Fail(JsonError::Malformed);
        return false;
    }
    hasPeek_ = false;
    if (!ParseString()) {
        return false;
    }
    outKey = strVal_;
    if (!SkipWhitespace() || !NextChar(currentCh) || currentCh != ':') {
        Fail(err_ == JsonError::Ok ? JsonError::Malformed : err_);
        return false;
    }
    stack_[depth_ - 1U].needComma = true;
    return true;
}

bool JsonPullReader::SkipValue(const JsonToken currentToken) {
    if (currentToken == JsonToken::ObjectStart) {
        std::string fieldKey;
        bool reachedEnd = false;
        while (NextObjectKey(fieldKey, reachedEnd)) {
            if (reachedEnd) return true;
            JsonToken valueToken = JsonToken::None;
            if (!NextValue(valueToken) || !SkipValue(valueToken)) return false;
        }
        return false;
    }
    if (currentToken == JsonToken::ArrayStart) {
        JsonToken elementToken = JsonToken::None;
        while (NextValue(elementToken)) {
            if (elementToken == JsonToken::ArrayEnd) return true;
            if (!SkipValue(elementToken)) return false;
        }
        return false;
    }
    return err_ == JsonError::Ok;
}

}  // namespace player::core
