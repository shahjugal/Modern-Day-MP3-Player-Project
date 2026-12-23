#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "domain/workout/WorkoutTypes.hpp"
#include "platform/IByteStream.hpp"

namespace player::core {

enum class JsonError : uint8_t {
    Ok = 0,
    Truncated = 1,
    Malformed = 2,
    TooLarge = 3,
    TooDeep = 4,
    IoError = 5,
};

enum class JsonToken : uint8_t {
    None = 0,
    ObjectStart,
    ObjectEnd,
    ArrayStart,
    ArrayEnd,
    String,
    Number,
    Bool,
    Null,
    EndOfDoc,
};

// Bounded zero-DOM streaming JSON pull reader (zero exceptions, zero locale dependencies).
// Handles either an in-memory buffer or a sequential IByteStream with a small 2 KB read buffer.
class JsonPullReader {
public:
    JsonPullReader(const uint8_t* data, std::size_t size,
                   std::size_t maxBytes = WorkoutLimits::kMaxBackupImportBytes);
    JsonPullReader(platform::IByteStream& stream,
                   std::size_t maxBytes = WorkoutLimits::kMaxBackupImportBytes);

    JsonError Error() const { return err_; }
    std::size_t BytesRead() const { return totalBytesRead_; }

    // Reads the next JSON value token. Handles object ':' and ',' separators automatically.
    bool NextValue(JsonToken& outToken);
    // Inside an object, reads the next key string into outKey, or returns false with outHasEnd=true
    // when '}' is reached.
    bool NextObjectKey(std::string& outKey, bool& outAtObjectEnd);
    // Skips the value matching the token just returned by NextValue() (nesting bounded by kMaxJsonDepth).
    bool SkipValue(JsonToken currentToken);

    const std::string& StringValue() const { return strVal_; }
    int64_t IntValue() const { return intVal_; }
    double DoubleValue() const { return doubleVal_; }
    bool IsInteger() const { return isInt_; }
    bool BoolValue() const { return boolVal_; }

private:
    bool PeekChar(char& out);
    bool NextChar(char& out);
    bool SkipWhitespace();
    bool ParseString();
    bool ParseUnicodeEscape(std::string& out);
    bool ParseNumber(char first);
    bool ParseLiteral(const char* word);
    void Fail(JsonError err);

    const uint8_t* memData_ = nullptr;
    std::size_t memSize_ = 0U;
    std::size_t memPos_ = 0U;
    platform::IByteStream* stream_ = nullptr;
    uint8_t streamBuf_[2048]{};
    std::size_t streamBufPos_ = 0U;
    std::size_t streamBufLen_ = 0U;
    bool streamEof_ = false;
    bool hasPeek_ = false;
    char peekChar_ = '\0';

    std::size_t maxBytes_ = WorkoutLimits::kMaxBackupImportBytes;
    std::size_t totalBytesRead_ = 0U;
    std::size_t depth_ = 0U;
    JsonError err_ = JsonError::Ok;

    // Container tracking for comma/colon expectations.
    struct Frame {
        bool isObject = false;
        bool needComma = false;
        uint32_t itemCount = 0U;
    };
    Frame stack_[WorkoutLimits::kMaxJsonDepth + 1U]{};

    std::string strVal_;
    int64_t intVal_ = 0;
    double doubleVal_ = 0.0;
    bool isInt_ = false;
    bool boolVal_ = false;
};

void AppendJsonEscapedString(std::string& out, const std::string& s);
std::string CsvEscapeField(const std::string& field);

// Pure UTC calendar math (never uses localtime_s or locale-dependent strftime("%b")).
std::string FormatUtcIso8601(uint64_t epochSecUtc);
bool ParseUtcIso8601(const std::string& iso, uint64_t& outEpochSecUtc);
std::string FormatHevyCsvTimestamp(uint64_t epochSecUtc);
std::string FormatCompactStamp(uint64_t epochSecUtc);
std::string FormatShortDate(uint64_t epochSecUtc);

}  // namespace player::core
