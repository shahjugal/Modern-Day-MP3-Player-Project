#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutStoreCodecInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
using namespace workout_codec;
namespace {

bool ParseLoggedExerciseObj(JsonPullReader& r, LoggedExercise& out) {
    out = LoggedExercise{};
    std::string key;
    bool end = false;
    while (r.NextObjectKey(key, end)) {
        if (end) {
            if (out.titleSnapshot.empty()) {
                out.titleSnapshot = out.exerciseId;
            }
            return !out.exerciseId.empty() || !out.titleSnapshot.empty();
        }
        JsonToken tok = JsonToken::None;
        if (!r.NextValue(tok)) {
            return false;
        }
        if (key == "exercise_template_id" && tok == JsonToken::String) {
            out.exerciseId = r.StringValue();
        } else if (key == "title" && tok == JsonToken::String) {
            out.titleSnapshot = r.StringValue();
        } else if (key == "exercise_type" && tok == JsonToken::String) {
            ParseExerciseType(r.StringValue(), out.type);
        } else if (key == "superset_id" && tok == JsonToken::Number) {
            out.supersetId = static_cast<int32_t>(r.IntValue());
        } else if (key == "notes" && tok == JsonToken::String) {
            out.notes = r.StringValue();
        } else if (key == "rest_seconds" && tok == JsonToken::Number) {
            out.restSeconds = static_cast<uint16_t>(
                std::clamp<int64_t>(r.IntValue(), 0, WorkoutLimits::kMaxRestSec));
        } else if (key == "sets" && tok == JsonToken::ArrayStart) {
            JsonToken st = JsonToken::None;
            while (r.NextValue(st)) {
                if (st == JsonToken::ArrayEnd) break;
                if (st != JsonToken::ObjectStart) return false;
                LoggedSet s{};
                if (!ParseLoggedSetObj(r, s)) return false;
                if (out.sets.size() < WorkoutLimits::kMaxSetsPerExercise) {
                    out.sets.push_back(std::move(s));
                }
            }
        } else if (!r.SkipValue(tok)) {
            return false;
        }
    }
    return false;
}

}  // namespace

void WorkoutStore::SerializeExerciseJson(std::string& out, const ExerciseDef& ex) {
    out.push_back('{');
    AppendKvStr(out, "id", ex.id, false);
    AppendKvStr(out, "title", ex.title, true);
    AppendKvStr(out, "type", ToHevyString(ex.type), true);
    AppendKvStr(out, "primary_muscle_group", ex.primaryMuscle, true);
    out += ",\"secondary_muscle_groups\":[";
    for (std::size_t i = 0; i < ex.secondaryMuscles.size(); ++i) {
        if (i > 0U) out.push_back(',');
        AppendJsonEscapedString(out, ex.secondaryMuscles[i]);
    }
    out.push_back(']');
    AppendKvBool(out, "is_builtin", ex.isBuiltin, true);
    out.push_back('}');
}

bool WorkoutStore::ParseExerciseObject(JsonPullReader& r, ExerciseDef& out) {
    out = ExerciseDef{};
    std::string key;
    bool end = false;
    while (r.NextObjectKey(key, end)) {
        if (end) {
            return !out.id.empty() && !out.title.empty();
        }
        JsonToken tok = JsonToken::None;
        if (!r.NextValue(tok)) {
            return false;
        }
        if (key == "id" && tok == JsonToken::String) {
            out.id = r.StringValue();
        } else if (key == "title" && tok == JsonToken::String) {
            out.title = r.StringValue();
        } else if (key == "type" && tok == JsonToken::String) {
            ParseExerciseType(r.StringValue(), out.type);
        } else if (key == "primary_muscle_group" && tok == JsonToken::String) {
            out.primaryMuscle = r.StringValue();
        } else if (key == "secondary_muscle_groups" && tok == JsonToken::ArrayStart) {
            JsonToken mt = JsonToken::None;
            while (r.NextValue(mt)) {
                if (mt == JsonToken::ArrayEnd) break;
                if (mt == JsonToken::String && out.secondaryMuscles.size() < 8U) {
                    out.secondaryMuscles.push_back(r.StringValue());
                } else if (!r.SkipValue(mt)) {
                    return false;
                }
            }
        } else if (key == "is_builtin" && tok == JsonToken::Bool) {
            out.isBuiltin = r.BoolValue();
        } else if (!r.SkipValue(tok)) {
            return false;
        }
    }
    return false;
}

void WorkoutStore::SerializeRoutineJson(std::string& out, const Routine& r) {
    out.push_back('{');
    AppendKvStr(out, "id", r.id, false);
    AppendKvStr(out, "title", r.title, true);
    AppendKvUInt(out, "version", r.version, true);
    AppendKvStr(out, "updated_at", r.updatedAtIso, true);
    out += ",\"exercises\":[";
    for (std::size_t i = 0; i < r.exercises.size(); ++i) {
        if (i > 0U) out.push_back(',');
        const RoutineExercise& ex = r.exercises[i];
        out.push_back('{');
        AppendKvStr(out, "exercise_template_id", ex.exerciseId, false);
        AppendKvStr(out, "title", ex.titleSnapshot, true);
        out += ",\"rest_seconds\":";
        out += (ex.restSeconds > 0U) ? std::to_string(ex.restSeconds) : "null";
        out += ",\"sets\":[";
        for (std::size_t s = 0; s < ex.sets.size(); ++s) {
            if (s > 0U) out.push_back(',');
            out.push_back('{');
            AppendKvStr(out, "type", ToHevyString(ex.sets[s].type), false);
            out += ",\"weight_kg\":";
            if (ex.sets[s].targetWeightG > 0) {
                out += FormatDecimalClean(static_cast<double>(ex.sets[s].targetWeightG) / 1000.0, 3);
            } else {
                out += "null";
            }
            out += ",\"reps\":";
            out += (ex.sets[s].targetReps > 0U) ? std::to_string(ex.sets[s].targetReps) : "null";
            out.push_back('}');
        }
        out += "]}";
    }
    out += "]}";
}

bool WorkoutStore::ParseRoutineObject(JsonPullReader& r, Routine& out) {
    out = Routine{};
    out.version = 0U;  // 0 distinguishes omitted version in raw Hevy /v1/routines imports.
    std::string key;
    bool end = false;
    while (r.NextObjectKey(key, end)) {
        if (end) {
            return !out.id.empty() && !out.title.empty();
        }
        JsonToken tok = JsonToken::None;
        if (!r.NextValue(tok)) return false;
        if (key == "id" && tok == JsonToken::String) {
            out.id = r.StringValue();
        } else if (key == "title" && tok == JsonToken::String) {
            out.title = r.StringValue();
        } else if (key == "version" && tok == JsonToken::Number) {
            out.version = static_cast<uint32_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "updated_at" && tok == JsonToken::String) {
            out.updatedAtIso = r.StringValue();
            ParseUtcIso8601(out.updatedAtIso, out.updatedAtEpochSec);
        } else if (key == "exercises" && tok == JsonToken::ArrayStart) {
            JsonToken et = JsonToken::None;
            while (r.NextValue(et)) {
                if (et == JsonToken::ArrayEnd) break;
                if (et != JsonToken::ObjectStart) return false;
                RoutineExercise ex{};
                std::string ek;
                bool eEnd = false;
                while (r.NextObjectKey(ek, eEnd) && !eEnd) {
                    JsonToken ev = JsonToken::None;
                    if (!r.NextValue(ev)) return false;
                    if (ek == "exercise_template_id" && ev == JsonToken::String) {
                        ex.exerciseId = r.StringValue();
                    } else if (ek == "title" && ev == JsonToken::String) {
                        ex.titleSnapshot = r.StringValue();
                    } else if (ek == "rest_seconds" && ev == JsonToken::Number) {
                        ex.restSeconds = static_cast<uint16_t>(
                            std::clamp<int64_t>(r.IntValue(), 0, WorkoutLimits::kMaxRestSec));
                    } else if (ek == "sets" && ev == JsonToken::ArrayStart) {
                        JsonToken st = JsonToken::None;
                        while (r.NextValue(st)) {
                            if (st == JsonToken::ArrayEnd) break;
                            if (st != JsonToken::ObjectStart) return false;
                            RoutineSetTemplate tmpl{};
                            std::string sk;
                            bool sEnd = false;
                            while (r.NextObjectKey(sk, sEnd) && !sEnd) {
                                JsonToken sv = JsonToken::None;
                                if (!r.NextValue(sv)) return false;
                                if (sk == "type" && sv == JsonToken::String) {
                                    ParseSetType(r.StringValue(), tmpl.type);
                                } else if ((sk == "weight_kg" || sk == "target_weight_kg") &&
                                           sv == JsonToken::Number) {
                                    const double absKg = std::fabs(r.DoubleValue());
                                    const long long g = std::llround(absKg * 1000.0);
                                    tmpl.targetWeightG = static_cast<int32_t>(std::clamp<long long>(
                                        g, 0LL, static_cast<long long>(WorkoutLimits::kMaxWeightG)));
                                } else if (sk == "reps" && sv == JsonToken::Number) {
                                    const int64_t rv = std::llround(r.DoubleValue());
                                    tmpl.targetReps = static_cast<uint16_t>(std::clamp<int64_t>(
                                        rv, 0, static_cast<int64_t>(WorkoutLimits::kMaxReps)));
                                } else if (!r.SkipValue(sv)) {
                                    return false;
                                }
                            }
                            if (ex.sets.size() < WorkoutLimits::kMaxSetsPerExercise) {
                                ex.sets.push_back(tmpl);
                            }
                        }
                    } else if (!r.SkipValue(ev)) {
                        return false;
                    }
                }
                if (ex.titleSnapshot.empty()) ex.titleSnapshot = ex.exerciseId;
                if ((!ex.exerciseId.empty() || !ex.titleSnapshot.empty()) &&
                    out.exercises.size() < WorkoutLimits::kMaxExercisesPerSession) {
                    out.exercises.push_back(std::move(ex));
                }
            }
        } else if (!r.SkipValue(tok)) {
            return false;
        }
    }
    return false;
}

void WorkoutStore::SerializeWorkoutJson(std::string& out, const WorkoutSession& s) {
    out.push_back('{');
    AppendKvStr(out, "id", s.id, false);
    AppendKvStr(out, "title", s.title, true);
    AppendKvStr(out, "description", s.description, true);
    AppendKvStr(out, "start_time", s.startTimeIso, true);
    AppendKvStr(out, "end_time", s.endTimeIso, true);
    AppendKvUInt(out, "duration_seconds", s.durationSec, true);
    out += ",\"exercises\":[";
    for (std::size_t i = 0; i < s.exercises.size(); ++i) {
        if (i > 0U) out.push_back(',');
        const LoggedExercise& ex = s.exercises[i];
        out.push_back('{');
        AppendKvUInt(out, "index", static_cast<uint64_t>(i), false);
        AppendKvStr(out, "title", ex.titleSnapshot, true);
        AppendKvStr(out, "exercise_template_id", ex.exerciseId, true);
        AppendKvStr(out, "exercise_type", ToHevyString(ex.type), true);
        out += ",\"superset_id\":";
        out += (ex.supersetId >= 0) ? std::to_string(ex.supersetId) : "null";
        AppendKvStr(out, "notes", ex.notes, true);
        AppendKvUInt(out, "rest_seconds", ex.restSeconds, true);
        out += ",\"sets\":[";
        for (std::size_t j = 0; j < ex.sets.size(); ++j) {
            if (j > 0U) out.push_back(',');
            SerializeLoggedSetJson(out, j, ex.sets[j]);
        }
        out += "]}";
    }
    out += "]}";
}

bool WorkoutStore::ParseWorkoutObject(JsonPullReader& r, WorkoutSession& out) {
    out = WorkoutSession{};
    std::string key;
    bool end = false;
    while (r.NextObjectKey(key, end)) {
        if (end) {
            if (out.startEpochSec == 0U && !out.startTimeIso.empty()) {
                ParseUtcIso8601(out.startTimeIso, out.startEpochSec);
            }
            if (out.endEpochSec == 0U && !out.endTimeIso.empty()) {
                ParseUtcIso8601(out.endTimeIso, out.endEpochSec);
            }
            if (out.durationSec == 0U && out.endEpochSec > out.startEpochSec) {
                out.durationSec = static_cast<uint32_t>(out.endEpochSec - out.startEpochSec);
            }
            if (out.id.empty() && !out.title.empty()) {
                out.id = "imp_" + FormatHex8(Fnv1a32Str(out.title + "|" + out.startTimeIso));
            }
            return !out.title.empty();
        }
        JsonToken tok = JsonToken::None;
        if (!r.NextValue(tok)) return false;
        if (key == "id" && tok == JsonToken::String) {
            out.id = r.StringValue();
        } else if (key == "title" && tok == JsonToken::String) {
            out.title = r.StringValue();
        } else if (key == "description" && tok == JsonToken::String) {
            out.description = r.StringValue();
        } else if (key == "start_time" && tok == JsonToken::String) {
            out.startTimeIso = r.StringValue();
            ParseUtcIso8601(out.startTimeIso, out.startEpochSec);
        } else if (key == "end_time" && tok == JsonToken::String) {
            out.endTimeIso = r.StringValue();
            ParseUtcIso8601(out.endTimeIso, out.endEpochSec);
        } else if (key == "duration_seconds" && tok == JsonToken::Number) {
            out.durationSec = static_cast<uint32_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "exercises" && tok == JsonToken::ArrayStart) {
            JsonToken et = JsonToken::None;
            while (r.NextValue(et)) {
                if (et == JsonToken::ArrayEnd) break;
                if (et != JsonToken::ObjectStart) return false;
                LoggedExercise ex{};
                if (!ParseLoggedExerciseObj(r, ex)) return false;
                if (out.exercises.size() < WorkoutLimits::kMaxExercisesPerSession) {
                    out.exercises.push_back(std::move(ex));
                }
            }
        } else if (!r.SkipValue(tok)) {
            return false;
        }
    }
    return false;
}

}  // namespace player::core
