#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutStoreCodecInternal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
using namespace workout_codec;
namespace {

bool ParseStringArray(JsonPullReader& reader, std::vector<std::string>& outItems,
                      const std::size_t maxCount) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken)) {
        if (elementToken == JsonToken::ArrayEnd) {
            return true;
        }
        if (elementToken == JsonToken::String) {
            if (outItems.size() >= maxCount) {
                continue;
            }
            outItems.push_back(reader.StringValue());
            continue;
        }
        if (!reader.SkipValue(elementToken)) {
            return false;
        }
    }
    return false;
}

bool ParseLoggedSetArray(JsonPullReader& reader, std::vector<LoggedSet>& outSets) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken)) {
        if (elementToken == JsonToken::ArrayEnd) {
            return true;
        }
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        LoggedSet parsedSet{};
        if (!ParseLoggedSetObj(reader, parsedSet)) {
            return false;
        }
        if (outSets.size() < WorkoutLimits::kMaxSetsPerExercise) {
            outSets.push_back(std::move(parsedSet));
        }
    }
    return false;
}

bool ApplyLoggedExerciseField(JsonPullReader& reader, const std::string& fieldKey,
                              const JsonToken token, LoggedExercise& outExercise) {
    if (fieldKey == "exercise_template_id" && token == JsonToken::String) {
        outExercise.exerciseId = reader.StringValue();
        return true;
    }
    if (fieldKey == "title" && token == JsonToken::String) {
        outExercise.titleSnapshot = reader.StringValue();
        return true;
    }
    if (fieldKey == "exercise_type" && token == JsonToken::String) {
        ParseExerciseType(reader.StringValue(), outExercise.type);
        return true;
    }
    if (fieldKey == "superset_id" && token == JsonToken::Number) {
        outExercise.supersetId = static_cast<int32_t>(reader.IntValue());
        return true;
    }
    if (fieldKey == "notes" && token == JsonToken::String) {
        outExercise.notes = reader.StringValue();
        return true;
    }
    if (fieldKey == "rest_seconds" && token == JsonToken::Number) {
        outExercise.restSeconds = static_cast<uint16_t>(
            std::clamp<int64_t>(reader.IntValue(), 0, WorkoutLimits::kMaxRestSec));
        return true;
    }
    if (fieldKey == "sets" && token == JsonToken::ArrayStart) {
        return ParseLoggedSetArray(reader, outExercise.sets);
    }
    return reader.SkipValue(token);
}

bool ParseLoggedExerciseObj(JsonPullReader& reader, LoggedExercise& outExercise) {
    outExercise = LoggedExercise{};
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyLoggedExerciseField(reader, fieldKey, valueToken, outExercise)) {
            return false;
        }
    }
    if (!reachedEnd) {
        return false;
    }
    if (outExercise.titleSnapshot.empty()) {
        outExercise.titleSnapshot = outExercise.exerciseId;
    }
    return !outExercise.exerciseId.empty() || !outExercise.titleSnapshot.empty();
}

bool ApplyExerciseField(JsonPullReader& reader, const std::string& fieldKey,
                        const JsonToken token, ExerciseDef& outDef) {
    if (fieldKey == "id" && token == JsonToken::String) {
        outDef.id = reader.StringValue();
        return true;
    }
    if (fieldKey == "title" && token == JsonToken::String) {
        outDef.title = reader.StringValue();
        return true;
    }
    if (fieldKey == "type" && token == JsonToken::String) {
        ParseExerciseType(reader.StringValue(), outDef.type);
        return true;
    }
    if (fieldKey == "primary_muscle_group" && token == JsonToken::String) {
        outDef.primaryMuscle = reader.StringValue();
        return true;
    }
    if (fieldKey == "secondary_muscle_groups" && token == JsonToken::ArrayStart) {
        return ParseStringArray(reader, outDef.secondaryMuscles, 8U);
    }
    if (fieldKey == "is_builtin" && token == JsonToken::Bool) {
        outDef.isBuiltin = reader.BoolValue();
        return true;
    }
    return reader.SkipValue(token);
}

void SerializeRoutineSetJson(std::string& outJson, const RoutineSetTemplate& setTemplate) {
    outJson.push_back('{');
    AppendKvStr(outJson, "type", ToHevyString(setTemplate.type), false);
    outJson += ",\"weight_kg\":";
    if (setTemplate.targetWeightG > 0) {
        outJson +=
            FormatDecimalClean(static_cast<double>(setTemplate.targetWeightG) / 1000.0, 3);
    } else {
        outJson += "null";
    }
    outJson += ",\"reps\":";
    outJson += (setTemplate.targetReps > 0U) ? std::to_string(setTemplate.targetReps) : "null";
    outJson.push_back('}');
}

void SerializeRoutineExerciseJson(std::string& outJson, const RoutineExercise& exercise) {
    outJson.push_back('{');
    AppendKvStr(outJson, "exercise_template_id", exercise.exerciseId, false);
    AppendKvStr(outJson, "title", exercise.titleSnapshot, true);
    outJson += ",\"rest_seconds\":";
    outJson += (exercise.restSeconds > 0U) ? std::to_string(exercise.restSeconds) : "null";
    outJson += ",\"sets\":[";
    for (std::size_t setIndex = 0U; setIndex < exercise.sets.size(); ++setIndex) {
        if (setIndex > 0U) {
            outJson.push_back(',');
        }
        SerializeRoutineSetJson(outJson, exercise.sets[setIndex]);
    }
    outJson += "]}";
}

bool ApplyRoutineSetField(JsonPullReader& reader, const std::string& fieldKey,
                          const JsonToken token, RoutineSetTemplate& outTemplate) {
    if (fieldKey == "type" && token == JsonToken::String) {
        ParseSetType(reader.StringValue(), outTemplate.type);
        return true;
    }
    if ((fieldKey == "weight_kg" || fieldKey == "target_weight_kg") &&
        token == JsonToken::Number) {
        const double absKg = std::fabs(reader.DoubleValue());
        const long long grams = std::llround(absKg * 1000.0);
        outTemplate.targetWeightG = static_cast<int32_t>(
            std::clamp<long long>(grams, 0LL, static_cast<long long>(WorkoutLimits::kMaxWeightG)));
        return true;
    }
    if (fieldKey == "reps" && token == JsonToken::Number) {
        const int64_t roundedReps = std::llround(reader.DoubleValue());
        outTemplate.targetReps = static_cast<uint16_t>(
            std::clamp<int64_t>(roundedReps, 0, static_cast<int64_t>(WorkoutLimits::kMaxReps)));
        return true;
    }
    return reader.SkipValue(token);
}

bool ParseRoutineSetObject(JsonPullReader& reader, RoutineSetTemplate& outTemplate) {
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyRoutineSetField(reader, fieldKey, valueToken, outTemplate)) {
            return false;
        }
    }
    return reachedEnd;
}

bool ParseRoutineSetArray(JsonPullReader& reader, std::vector<RoutineSetTemplate>& outSets) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken)) {
        if (elementToken == JsonToken::ArrayEnd) {
            return true;
        }
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        RoutineSetTemplate parsedSet{};
        if (!ParseRoutineSetObject(reader, parsedSet)) {
            return false;
        }
        if (outSets.size() < WorkoutLimits::kMaxSetsPerExercise) {
            outSets.push_back(parsedSet);
        }
    }
    return false;
}

bool ApplyRoutineExerciseField(JsonPullReader& reader, const std::string& fieldKey,
                               const JsonToken token, RoutineExercise& outExercise) {
    if (fieldKey == "exercise_template_id" && token == JsonToken::String) {
        outExercise.exerciseId = reader.StringValue();
        return true;
    }
    if (fieldKey == "title" && token == JsonToken::String) {
        outExercise.titleSnapshot = reader.StringValue();
        return true;
    }
    if (fieldKey == "rest_seconds" && token == JsonToken::Number) {
        outExercise.restSeconds = static_cast<uint16_t>(
            std::clamp<int64_t>(reader.IntValue(), 0, WorkoutLimits::kMaxRestSec));
        return true;
    }
    if (fieldKey == "sets" && token == JsonToken::ArrayStart) {
        return ParseRoutineSetArray(reader, outExercise.sets);
    }
    return reader.SkipValue(token);
}

bool ParseRoutineExerciseObject(JsonPullReader& reader, RoutineExercise& outExercise) {
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyRoutineExerciseField(reader, fieldKey, valueToken, outExercise)) {
            return false;
        }
    }
    if (!reachedEnd) {
        return false;
    }
    if (outExercise.titleSnapshot.empty()) {
        outExercise.titleSnapshot = outExercise.exerciseId;
    }
    return true;
}

bool ParseRoutineExerciseArray(JsonPullReader& reader, std::vector<RoutineExercise>& outExercises) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken)) {
        if (elementToken == JsonToken::ArrayEnd) {
            return true;
        }
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        RoutineExercise exercise{};
        if (!ParseRoutineExerciseObject(reader, exercise)) {
            return false;
        }
        const bool hasIdentity = !exercise.exerciseId.empty() || !exercise.titleSnapshot.empty();
        if (hasIdentity && outExercises.size() < WorkoutLimits::kMaxExercisesPerSession) {
            outExercises.push_back(std::move(exercise));
        }
    }
    return false;
}

bool ApplyRoutineField(JsonPullReader& reader, const std::string& fieldKey, const JsonToken token,
                       Routine& outRoutine) {
    if (fieldKey == "id" && token == JsonToken::String) {
        outRoutine.id = reader.StringValue();
        return true;
    }
    if (fieldKey == "title" && token == JsonToken::String) {
        outRoutine.title = reader.StringValue();
        return true;
    }
    if (fieldKey == "version" && token == JsonToken::Number) {
        outRoutine.version = static_cast<uint32_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "updated_at" && token == JsonToken::String) {
        outRoutine.updatedAtIso = reader.StringValue();
        ParseUtcIso8601(outRoutine.updatedAtIso, outRoutine.updatedAtEpochSec);
        return true;
    }
    if (fieldKey == "exercises" && token == JsonToken::ArrayStart) {
        return ParseRoutineExerciseArray(reader, outRoutine.exercises);
    }
    return reader.SkipValue(token);
}

void FinalizeWorkoutSession(WorkoutSession& session) {
    if (session.startEpochSec == 0U && !session.startTimeIso.empty()) {
        ParseUtcIso8601(session.startTimeIso, session.startEpochSec);
    }
    if (session.endEpochSec == 0U && !session.endTimeIso.empty()) {
        ParseUtcIso8601(session.endTimeIso, session.endEpochSec);
    }
    if (session.durationSec == 0U && session.endEpochSec > session.startEpochSec) {
        session.durationSec = static_cast<uint32_t>(session.endEpochSec - session.startEpochSec);
    }
    if (session.id.empty() && !session.title.empty()) {
        session.id = "imp_" + FormatHex8(Fnv1a32Str(session.title + "|" + session.startTimeIso));
    }
}

bool ParseLoggedExerciseArray(JsonPullReader& reader, std::vector<LoggedExercise>& outExercises) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken)) {
        if (elementToken == JsonToken::ArrayEnd) {
            return true;
        }
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        LoggedExercise exercise{};
        if (!ParseLoggedExerciseObj(reader, exercise)) {
            return false;
        }
        if (outExercises.size() < WorkoutLimits::kMaxExercisesPerSession) {
            outExercises.push_back(std::move(exercise));
        }
    }
    return false;
}

bool ApplyWorkoutField(JsonPullReader& reader, const std::string& fieldKey, const JsonToken token,
                       WorkoutSession& outSession) {
    if (fieldKey == "id" && token == JsonToken::String) {
        outSession.id = reader.StringValue();
        return true;
    }
    if (fieldKey == "title" && token == JsonToken::String) {
        outSession.title = reader.StringValue();
        return true;
    }
    if (fieldKey == "description" && token == JsonToken::String) {
        outSession.description = reader.StringValue();
        return true;
    }
    if (fieldKey == "start_time" && token == JsonToken::String) {
        outSession.startTimeIso = reader.StringValue();
        ParseUtcIso8601(outSession.startTimeIso, outSession.startEpochSec);
        return true;
    }
    if (fieldKey == "end_time" && token == JsonToken::String) {
        outSession.endTimeIso = reader.StringValue();
        ParseUtcIso8601(outSession.endTimeIso, outSession.endEpochSec);
        return true;
    }
    if (fieldKey == "duration_seconds" && token == JsonToken::Number) {
        outSession.durationSec = static_cast<uint32_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "exercises" && token == JsonToken::ArrayStart) {
        return ParseLoggedExerciseArray(reader, outSession.exercises);
    }
    return reader.SkipValue(token);
}

void SerializeLoggedExerciseJson(std::string& outJson, const std::size_t exerciseIndex,
                                 const LoggedExercise& exercise) {
    outJson.push_back('{');
    AppendKvUInt(outJson, "index", static_cast<uint64_t>(exerciseIndex), false);
    AppendKvStr(outJson, "title", exercise.titleSnapshot, true);
    AppendKvStr(outJson, "exercise_template_id", exercise.exerciseId, true);
    AppendKvStr(outJson, "exercise_type", ToHevyString(exercise.type), true);
    outJson += ",\"superset_id\":";
    outJson += (exercise.supersetId >= 0) ? std::to_string(exercise.supersetId) : "null";
    AppendKvStr(outJson, "notes", exercise.notes, true);
    AppendKvUInt(outJson, "rest_seconds", exercise.restSeconds, true);
    outJson += ",\"sets\":[";
    for (std::size_t setIndex = 0U; setIndex < exercise.sets.size(); ++setIndex) {
        if (setIndex > 0U) {
            outJson.push_back(',');
        }
        SerializeLoggedSetJson(outJson, setIndex, exercise.sets[setIndex]);
    }
    outJson += "]}";
}

}  // namespace

void WorkoutStore::SerializeExerciseJson(std::string& outJson, const ExerciseDef& exercise) {
    outJson.push_back('{');
    AppendKvStr(outJson, "id", exercise.id, false);
    AppendKvStr(outJson, "title", exercise.title, true);
    AppendKvStr(outJson, "type", ToHevyString(exercise.type), true);
    AppendKvStr(outJson, "primary_muscle_group", exercise.primaryMuscle, true);
    outJson += ",\"secondary_muscle_groups\":[";
    for (std::size_t muscleIndex = 0U; muscleIndex < exercise.secondaryMuscles.size();
         ++muscleIndex) {
        if (muscleIndex > 0U) {
            outJson.push_back(',');
        }
        AppendJsonEscapedString(outJson, exercise.secondaryMuscles[muscleIndex]);
    }
    outJson.push_back(']');
    AppendKvBool(outJson, "is_builtin", exercise.isBuiltin, true);
    outJson.push_back('}');
}

bool WorkoutStore::ParseExerciseObject(JsonPullReader& reader, ExerciseDef& outDef) {
    outDef = ExerciseDef{};
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd)) {
        if (reachedEnd) {
            return !outDef.id.empty() && !outDef.title.empty();
        }
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyExerciseField(reader, fieldKey, valueToken, outDef)) {
            return false;
        }
    }
    return false;
}

void WorkoutStore::SerializeRoutineJson(std::string& outJson, const Routine& routine) {
    outJson.push_back('{');
    AppendKvStr(outJson, "id", routine.id, false);
    AppendKvStr(outJson, "title", routine.title, true);
    AppendKvUInt(outJson, "version", routine.version, true);
    AppendKvStr(outJson, "updated_at", routine.updatedAtIso, true);
    outJson += ",\"exercises\":[";
    for (std::size_t exerciseIndex = 0U; exerciseIndex < routine.exercises.size();
         ++exerciseIndex) {
        if (exerciseIndex > 0U) {
            outJson.push_back(',');
        }
        SerializeRoutineExerciseJson(outJson, routine.exercises[exerciseIndex]);
    }
    outJson += "]}";
}

bool WorkoutStore::ParseRoutineObject(JsonPullReader& reader, Routine& outRoutine) {
    outRoutine = Routine{};
    outRoutine.version = 0U;  // 0 distinguishes omitted version in raw Hevy /v1/routines imports.
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd)) {
        if (reachedEnd) {
            return !outRoutine.id.empty() && !outRoutine.title.empty();
        }
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyRoutineField(reader, fieldKey, valueToken, outRoutine)) {
            return false;
        }
    }
    return false;
}

void WorkoutStore::SerializeWorkoutJson(std::string& outJson, const WorkoutSession& session) {
    outJson.push_back('{');
    AppendKvStr(outJson, "id", session.id, false);
    AppendKvStr(outJson, "title", session.title, true);
    AppendKvStr(outJson, "description", session.description, true);
    AppendKvStr(outJson, "start_time", session.startTimeIso, true);
    AppendKvStr(outJson, "end_time", session.endTimeIso, true);
    AppendKvUInt(outJson, "duration_seconds", session.durationSec, true);
    outJson += ",\"exercises\":[";
    for (std::size_t exerciseIndex = 0U; exerciseIndex < session.exercises.size();
         ++exerciseIndex) {
        if (exerciseIndex > 0U) {
            outJson.push_back(',');
        }
        SerializeLoggedExerciseJson(outJson, exerciseIndex, session.exercises[exerciseIndex]);
    }
    outJson += "]}";
}

bool WorkoutStore::ParseWorkoutObject(JsonPullReader& reader, WorkoutSession& outSession) {
    outSession = WorkoutSession{};
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd)) {
        if (reachedEnd) {
            FinalizeWorkoutSession(outSession);
            return !outSession.title.empty();
        }
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyWorkoutField(reader, fieldKey, valueToken, outSession)) {
            return false;
        }
    }
    return false;
}

}  // namespace player::core
