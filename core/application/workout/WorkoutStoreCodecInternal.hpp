#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutTypes.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core::workout_codec {

inline void AppendKvStr(std::string& out, const char* key, const std::string& val, bool comma) {
    if (comma) out.push_back(',');
    AppendJsonEscapedString(out, key);
    out.push_back(':');
    AppendJsonEscapedString(out, val);
}

inline void AppendKvInt(std::string& out, const char* key, int64_t val, bool comma) {
    if (comma) out.push_back(',');
    AppendJsonEscapedString(out, key);
    out.push_back(':');
    out += std::to_string(val);
}

inline void AppendKvUInt(std::string& out, const char* key, uint64_t val, bool comma) {
    if (comma) out.push_back(',');
    AppendJsonEscapedString(out, key);
    out.push_back(':');
    out += std::to_string(val);
}

inline void AppendKvBool(std::string& out, const char* key, bool val, bool comma) {
    if (comma) out.push_back(',');
    AppendJsonEscapedString(out, key);
    out += val ? ":true" : ":false";
}

inline void SerializeLoggedSetJson(std::string& out, std::size_t idx, const LoggedSet& s) {
    out.push_back('{');
    AppendKvUInt(out, "index", static_cast<uint64_t>(idx), false);
    AppendKvStr(out, "type", ToHevyString(s.type), true);
    out += ",\"weight_kg\":";
    out += FormatDecimalClean(static_cast<double>(std::max<int32_t>(0, s.weightG)) / 1000.0, 3);
    AppendKvUInt(out, "reps", s.reps, true);
    out += ",\"distance_meters\":null,\"duration_seconds\":null,\"rpe\":";
    if (s.rpeX10 > 0U) {
        out += FormatDecimalClean(static_cast<double>(s.rpeX10) / 10.0, 1);
    } else {
        out += "null";
    }
    AppendKvBool(out, "completed", s.completed, true);
    AppendKvUInt(out, "completed_at_epoch", s.completedAtEpochSec, true);
    AppendKvBool(out, "pr_weight", s.isPrWeight, true);
    AppendKvBool(out, "pr_1rm", s.isPr1Rm, true);
    AppendKvBool(out, "pr_volume", s.isPrVolume, true);
    AppendKvBool(out, "pr_reps", s.isPrReps, true);
    out.push_back('}');
}

inline bool ParseLoggedSetObj(JsonPullReader& r, LoggedSet& out) {
    out = LoggedSet{};
    out.completed = true;  // External Hevy exports omit "completed" (all exported sets are done).
    std::string key;
    bool end = false;
    while (r.NextObjectKey(key, end)) {
        if (end) {
            return true;
        }
        JsonToken tok = JsonToken::None;
        if (!r.NextValue(tok)) {
            return false;
        }
        if (key == "type" && tok == JsonToken::String) {
            ParseSetType(r.StringValue(), out.type);
        } else if (key == "weight_kg" && tok == JsonToken::Number) {
            // Take abs() so negative Hevy assisted_bodyweight values normalize safely.
            const double absKg = std::fabs(r.DoubleValue());
            const long long g = std::llround(absKg * 1000.0);
            out.weightG = static_cast<int32_t>(
                std::clamp<long long>(g, 0LL, static_cast<long long>(WorkoutLimits::kMaxWeightG)));
        } else if (key == "reps" && tok == JsonToken::Number) {
            const int64_t rv = std::llround(r.DoubleValue());
            out.reps = static_cast<uint16_t>(
                std::clamp<int64_t>(rv, 0, static_cast<int64_t>(WorkoutLimits::kMaxReps)));
        } else if (key == "rpe" && tok == JsonToken::Number) {
            const int32_t x10 = static_cast<int32_t>(std::llround(r.DoubleValue() * 10.0));
            out.rpeX10 = ValidateRpeX10(x10) ? static_cast<uint8_t>(x10) : 0U;
        } else if (key == "completed" && tok == JsonToken::Bool) {
            out.completed = r.BoolValue();
        } else if (key == "completed_at_epoch" && tok == JsonToken::Number) {
            out.completedAtEpochSec = static_cast<uint64_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "pr_weight" && tok == JsonToken::Bool) {
            out.isPrWeight = r.BoolValue();
        } else if (key == "pr_1rm" && tok == JsonToken::Bool) {
            out.isPr1Rm = r.BoolValue();
        } else if (key == "pr_volume" && tok == JsonToken::Bool) {
            out.isPrVolume = r.BoolValue();
        } else if (key == "pr_reps" && tok == JsonToken::Bool) {
            out.isPrReps = r.BoolValue();
        } else if (!r.SkipValue(tok)) {
            return false;
        }
    }
    return false;
}

}  // namespace player::core::workout_codec
