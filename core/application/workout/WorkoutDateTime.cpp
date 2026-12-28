#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace player::core {
namespace {

constexpr std::array<const char*, 12> kMonthsShort = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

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

}  // namespace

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

void AppendJsonEscapedString(std::string& outJson, const std::string& input) {
    outJson.push_back('"');
    for (const unsigned char ch : input) {
        switch (ch) {
            case '"': outJson += "\\\""; break;
            case '\\': outJson += "\\\\"; break;
            case '\b': outJson += "\\b"; break;
            case '\f': outJson += "\\f"; break;
            case '\n': outJson += "\\n"; break;
            case '\r': outJson += "\\r"; break;
            case '\t': outJson += "\\t"; break;
            default:
                if (ch < 0x20U) {
                    char escapeBuf[7]{};
                    std::snprintf(escapeBuf, sizeof(escapeBuf), "\\u%04x",
                                  static_cast<unsigned>(ch));
                    outJson += escapeBuf;
                } else {
                    outJson.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    outJson.push_back('"');
}

std::string CsvEscapeField(const std::string& field) {
    const bool needsQuote = std::any_of(field.begin(), field.end(), [](const char ch) {
        return ch == ',' || ch == '"' || ch == '\r' || ch == '\n';
    });
    if (!needsQuote) {
        return field;
    }
    std::string escaped;
    escaped.reserve(field.size() + 4U);
    escaped.push_back('"');
    for (const char ch : field) {
        if (ch == '"') {
            escaped += "\"\"";
        } else {
            escaped.push_back(ch);
        }
    }
    escaped.push_back('"');
    return escaped;
}

}  // namespace player::core
