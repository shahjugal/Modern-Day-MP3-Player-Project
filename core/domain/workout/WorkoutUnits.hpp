#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
    const double dispX10 = GramsToDisplay(std::max(0, weightG), metric) * 10.0;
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
    const int32_t safeG = std::max(0, weightG);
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
    const uint64_t wg = static_cast<uint64_t>(std::max(0, set.weightG));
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
        const int32_t assistG = std::max(0, set.weightG);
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
    const int32_t wg = std::max(0, set.weightG);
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
        const int32_t assistG = std::max(0, set.weightG);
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
    const int32_t wg = std::max(0, set.weightG);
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

}  // namespace player::core
