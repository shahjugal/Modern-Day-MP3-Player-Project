#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "domain/workout/WorkoutTypes.hpp"

namespace player::core {

constexpr double kGramsPerLb = 453.59237;

inline uint32_t Fnv1a32(const void* data, std::size_t len, uint32_t seed = 2166136261U) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t h = seed;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint32_t>(bytes[i]);
        h *= 16777619U;
    }
    return h;
}

inline uint32_t Fnv1a32Str(const std::string& s) {
    return Fnv1a32(s.data(), s.size());
}

inline std::string ToLowerAsciiWorkout(const std::string& raw) {
    std::string out = raw;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

// Copies UTF-8 without splitting a multi-byte sequence and always NUL-terminates dst.
inline void Utf8SafeCopy(char* dst, std::size_t dstSize, const std::string& src) {
    if (dst == nullptr || dstSize == 0U) {
        return;
    }
    const std::size_t limit = dstSize - 1U;
    std::size_t copyLen = std::min(src.size(), limit);
    if (copyLen < src.size() && copyLen > 0U) {
        // Back up across any trailing UTF-8 continuation bytes (10xxxxxx).
        while (copyLen > 0U &&
               (static_cast<uint8_t>(src[copyLen]) & 0xC0U) == 0x80U) {
            --copyLen;
        }
    }
    if (copyLen > 0U) {
        std::memcpy(dst, src.data(), copyLen);
    }
    dst[copyLen] = '\0';
}

inline std::string FormatHex8(uint32_t value) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(8U, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[value & 0xFU];
        value >>= 4U;
    }
    return out;
}

inline double GramsToDisplay(int32_t weightG, bool metric) {
    if (metric) {
        return static_cast<double>(weightG) / 1000.0;
    }
    return static_cast<double>(weightG) / kGramsPerLb;
}

inline int32_t DisplayToGrams(double value, bool metric) {
    const double rawG = metric ? (value * 1000.0) : (value * kGramsPerLb);
    const long long rounded = std::llround(rawG);
    return static_cast<int32_t>(
        std::clamp<long long>(rounded, 0LL, static_cast<long long>(WorkoutLimits::kMaxWeightG)));
}

// Steps in the active display unit (x10 tenths) so kg/lb increments never accumulate rounding drift.
inline int32_t StepWeightG(int32_t weightG, bool metric, int stepDeltaX10) {
    const double dispX10 = GramsToDisplay(std::max<int32_t>(0, weightG), metric) * 10.0;
    const long long curX10 = std::llround(dispX10);
    const long long nextX10 = std::max<long long>(0LL, curX10 + stepDeltaX10);
    return DisplayToGrams(static_cast<double>(nextX10) / 10.0, metric);
}

// Locale-independent clean decimal formatter (never emits "62.500000" or locale commas).
inline std::string FormatDecimalClean(double value, int maxDecimals) {
    if (maxDecimals < 0) {
        maxDecimals = 0;
    }
    if (maxDecimals > 3) {
        maxDecimals = 3;
    }
    const bool neg = value < 0.0;
    const double absVal = neg ? -value : value;
    int64_t scale = 1;
    for (int i = 0; i < maxDecimals; ++i) {
        scale *= 10;
    }
    const int64_t scaled = std::llround(absVal * static_cast<double>(scale));
    if (scaled == 0) {
        return "0";
    }
    const int64_t whole = scaled / scale;
    int64_t frac = scaled % scale;
    std::string out = neg ? ("-" + std::to_string(whole)) : std::to_string(whole);
    if (frac == 0 || maxDecimals == 0) {
        return out;
    }
    std::string fracStr = std::to_string(frac);
    while (static_cast<int>(fracStr.size()) < maxDecimals) {
        fracStr.insert(fracStr.begin(), '0');
    }
    while (!fracStr.empty() && fracStr.back() == '0') {
        fracStr.pop_back();
    }
    if (!fracStr.empty()) {
        out.push_back('.');
        out += fracStr;
    }
    return out;
}

inline std::string FormatWeight(int32_t weightG, bool metric, ExerciseType type) {
    const int32_t safeG = std::max<int32_t>(0, weightG);
    if (safeG == 0 && (type == ExerciseType::BodyweightReps ||
                       type == ExerciseType::WeightedBodyweight ||
                       type == ExerciseType::AssistedBodyweight)) {
        return "BW";
    }
    const double val = GramsToDisplay(safeG, metric);
    const std::string num = FormatDecimalClean(val, 1);
    const char* unit = metric ? " kg" : " lb";
    if (type == ExerciseType::WeightedBodyweight) {
        return "+" + num + unit;
    }
    if (type == ExerciseType::AssistedBodyweight) {
        return "-" + num + unit;
    }
    return num + unit;
}

inline bool ValidateRpeX10(int32_t rpeX10) {
    if (rpeX10 == 0) {
        return true;
    }
    return rpeX10 >= 60 && rpeX10 <= 100 && (rpeX10 % 5) == 0;
}

inline uint64_t ComputeWorkingVolumeG(ExerciseType type, const LoggedSet& set) {
    if (!set.completed || set.type == SetType::Warmup || set.reps == 0U) {
        return 0U;
    }
    if (type == ExerciseType::AssistedBodyweight) {
        return 0U;
    }
    if (type == ExerciseType::BodyweightReps && set.weightG <= 0) {
        return 0U;
    }
    const uint64_t wg = static_cast<uint64_t>(std::max<int32_t>(0, set.weightG));
    return wg * static_cast<uint64_t>(set.reps);
}

inline int32_t Estimate1RmG(int32_t weightG, uint16_t reps) {
    if (reps == 0U || weightG <= 0) {
        return 0;
    }
    if (reps == 1U) {
        return weightG;
    }
    const uint16_t effReps = std::min<uint16_t>(reps, 12U);
    const double epley = static_cast<double>(weightG) * (1.0 + static_cast<double>(effReps) / 30.0);
    return static_cast<int32_t>(std::clamp<long long>(
        std::llround(epley), 0LL, static_cast<long long>(WorkoutLimits::kMaxWeightG)));
}

inline void EvaluateSetPrs(ExerciseType type, LoggedSet& set, const ExercisePr& pr) {
    set.isPrWeight = false;
    set.isPr1Rm = false;
    set.isPrVolume = false;
    set.isPrReps = false;
    if (!set.completed || set.type == SetType::Warmup || set.reps == 0U) {
        return;
    }
    if (type == ExerciseType::AssistedBodyweight) {
        const int32_t assistG = std::max<int32_t>(0, set.weightG);
        if (pr.lowestAssistG < 0) {
            set.isPrWeight = true;
            set.isPrReps = (set.reps > pr.bestReps);
            return;
        }
        if (assistG < pr.lowestAssistG) {
            set.isPrWeight = true;
        }
        if (assistG <= pr.lowestAssistG && set.reps > pr.bestReps) {
            set.isPrReps = true;
        }
        return;
    }
    if (type == ExerciseType::BodyweightReps && set.weightG <= 0) {
        set.isPrReps = (set.reps > pr.bestReps);
        return;
    }
    const int32_t wg = std::max<int32_t>(0, set.weightG);
    const int32_t est1Rm = Estimate1RmG(wg, set.reps);
    const uint64_t vol = ComputeWorkingVolumeG(type, set);
    if (wg > pr.bestWeightG) {
        set.isPrWeight = true;
    }
    if (est1Rm > pr.best1RmG) {
        set.isPr1Rm = true;
    }
    if (vol > pr.bestSetVolumeG) {
        set.isPrVolume = true;
    }
    // Suppress rep-PR spam on light backoff sets.
    if (wg >= pr.bestWeightG && set.reps > pr.bestReps) {
        set.isPrReps = true;
    }
}

inline void ApplySetToPr(ExerciseType type, const LoggedSet& set, ExercisePr& pr) {
    if (!set.completed || set.type == SetType::Warmup || set.reps == 0U) {
        return;
    }
    if (type == ExerciseType::AssistedBodyweight) {
        const int32_t assistG = std::max<int32_t>(0, set.weightG);
        if (pr.lowestAssistG < 0 || assistG < pr.lowestAssistG) {
            pr.lowestAssistG = assistG;
            pr.bestReps = std::max(pr.bestReps, set.reps);
        } else if (assistG == pr.lowestAssistG) {
            pr.bestReps = std::max(pr.bestReps, set.reps);
        }
        return;
    }
    if (type == ExerciseType::BodyweightReps && set.weightG <= 0) {
        pr.bestReps = std::max(pr.bestReps, set.reps);
        return;
    }
    const int32_t wg = std::max<int32_t>(0, set.weightG);
    const int32_t est1Rm = Estimate1RmG(wg, set.reps);
    const uint64_t vol = ComputeWorkingVolumeG(type, set);
    if (wg >= pr.bestWeightG && set.reps > pr.bestReps) {
        pr.bestReps = set.reps;
    }
    if (wg > pr.bestWeightG) {
        pr.bestWeightG = wg;
    }
    if (est1Rm > pr.best1RmG) {
        pr.best1RmG = est1Rm;
    }
    if (vol > pr.bestSetVolumeG) {
        pr.bestSetVolumeG = vol;
    }
}

// Howard Hinnant civil calendar conversions (zero locale, zero <ctime> dependency).
inline void CivilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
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

inline int64_t DaysFromCivil(int y, unsigned m, unsigned d) {
    y -= (m <= 2);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned mp = (m > 2 ? m - 3 : m + 9);
    const unsigned doy = (153 * mp + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

inline int64_t FloorDiv86400(int64_t sec) {
    return (sec >= 0) ? (sec / 86400LL) : ((sec - 86399LL) / 86400LL);
}

inline int64_t LocalEpochDay(uint64_t epochSecUtc, int16_t tzOffsetMin) {
    const int64_t shifted =
        static_cast<int64_t>(epochSecUtc) + static_cast<int64_t>(tzOffsetMin) * 60LL;
    return FloorDiv86400(shifted);
}

// ISO weekday where 0 = Monday .. 6 = Sunday (1970-01-01 was Thursday = 3).
inline uint8_t IsoWeekdayFromEpochDay(int64_t epochDay) {
    return static_cast<uint8_t>((((epochDay + 3LL) % 7LL) + 7LL) % 7LL);
}

inline int64_t IsoMondayEpochDay(int64_t epochDay) {
    return epochDay - static_cast<int64_t>(IsoWeekdayFromEpochDay(epochDay));
}

inline bool IsLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

inline unsigned DaysInMonth(int year, unsigned month) {
    switch (month) {
        case 1: case 3: case 5: case 7: case 8: case 10: case 12: return 31U;
        case 4: case 6: case 9: case 11: return 30U;
        case 2: return IsLeapYear(year) ? 29U : 28U;
        default: return 30U;
    }
}

inline std::string FormatClockHhMmSs(uint32_t totalSec) {
    const uint32_t hrs = totalSec / 3600U;
    const uint32_t mins = (totalSec % 3600U) / 60U;
    const uint32_t secs = totalSec % 60U;
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "%02u:%02u:%02u", static_cast<unsigned>(hrs),
                  static_cast<unsigned>(mins), static_cast<unsigned>(secs));
    return buf;
}

enum class BodyPart : uint8_t {
    Chest = 0,
    Back = 1,
    Legs = 2,
    Shoulders = 3,
    Biceps = 4,
    Triceps = 5,
    Core = 6,
    Other = 7,
    Count = 8,
};

inline const char* BodyPartLabel(BodyPart bp) {
    switch (bp) {
        case BodyPart::Chest: return "Chest";
        case BodyPart::Back: return "Back";
        case BodyPart::Legs: return "Legs";
        case BodyPart::Shoulders: return "Shoulders";
        case BodyPart::Biceps: return "Biceps";
        case BodyPart::Triceps: return "Triceps";
        case BodyPart::Core: return "Core";
        case BodyPart::Other: return "Other";
        case BodyPart::Count: break;
    }
    return "Other";
}

inline BodyPart MapMuscleToBodyPart(const std::string& primaryMuscle) {
    const std::string m = ToLowerAsciiWorkout(primaryMuscle);
    if (m == "chest") {
        return BodyPart::Chest;
    }
    if (m == "lats" || m == "upper_back" || m == "lower_back" || m == "traps") {
        return BodyPart::Back;
    }
    if (m == "quadriceps" || m == "hamstrings" || m == "glutes" || m == "calves" ||
        m == "adductors" || m == "abductors") {
        return BodyPart::Legs;
    }
    if (m == "shoulders") {
        return BodyPart::Shoulders;
    }
    if (m == "biceps") {
        return BodyPart::Biceps;
    }
    if (m == "triceps") {
        return BodyPart::Triceps;
    }
    if (m == "abdominals" || m == "abs" || m == "core") {
        return BodyPart::Core;
    }
    return BodyPart::Other;
}

}  // namespace player::core
