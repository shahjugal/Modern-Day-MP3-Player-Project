#include "application/workout/WorkoutStore.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#include "application/workout/WorkoutDefaults.hpp"
#include "application/workout/WorkoutStoreCodecInternal.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
using namespace workout_codec;
namespace {

bool EndsWithCi(const std::string& name, const char* suffixLower) {
    const std::string lowered = ToLowerAsciiWorkout(name);
    const std::size_t suffixLen = std::strlen(suffixLower);
    return lowered.size() > suffixLen &&
           lowered.compare(lowered.size() - suffixLen, suffixLen, suffixLower) == 0;
}

std::string MakeFileNameOnly(const WorkoutSession& session) {
    const uint64_t stampEpoch =
        (session.startEpochSec > 0U) ? session.startEpochSec : 1767225600ULL;
    const std::string hash = FormatHex8(Fnv1a32Str(session.id + "|" + session.title));
    return FormatCompactStamp(stampEpoch) + "_" + hash + ".json";
}

bool ParseExerciseArray(JsonPullReader& reader, std::vector<ExerciseDef>& outExercises) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken) && elementToken != JsonToken::ArrayEnd) {
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        ExerciseDef parsedDef{};
        if (!WorkoutStore::ParseExerciseObject(reader, parsedDef)) {
            return false;
        }
        if (outExercises.size() < WorkoutLimits::kMaxExercises) {
            outExercises.push_back(std::move(parsedDef));
        }
    }
    return elementToken == JsonToken::ArrayEnd;
}

bool ParseRoutineArray(JsonPullReader& reader, std::vector<Routine>& outRoutines) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken) && elementToken != JsonToken::ArrayEnd) {
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        Routine parsedRoutine{};
        if (!WorkoutStore::ParseRoutineObject(reader, parsedRoutine)) {
            return false;
        }
        if (parsedRoutine.version == 0U) {
            parsedRoutine.version = 1U;
        }
        if (outRoutines.size() < WorkoutLimits::kMaxRoutines) {
            outRoutines.push_back(std::move(parsedRoutine));
        }
    }
    return elementToken == JsonToken::ArrayEnd;
}

bool ApplyCheckpointField(JsonPullReader& reader, const std::string& fieldKey,
                          const JsonToken token, ActiveSessionCheckpoint& outCheckpoint,
                          bool& outSawSession) {
    if (fieldKey == "session" && token == JsonToken::ObjectStart) {
        outSawSession = WorkoutStore::ParseWorkoutObject(reader, outCheckpoint.session);
        return outSawSession;
    }
    if (fieldKey == "elapsed_accum_ms" && token == JsonToken::Number) {
        outCheckpoint.elapsedAccumMs = static_cast<uint64_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "paused" && token == JsonToken::Bool) {
        outCheckpoint.paused = reader.BoolValue();
        return true;
    }
    if (fieldKey == "active_ex" && token == JsonToken::Number) {
        outCheckpoint.activeExerciseIdx =
            static_cast<std::size_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "active_set" && token == JsonToken::Number) {
        outCheckpoint.activeSetIdx =
            static_cast<std::size_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "rest_active" && token == JsonToken::Bool) {
        outCheckpoint.restActive = reader.BoolValue();
        return true;
    }
    if (fieldKey == "rest_paused" && token == JsonToken::Bool) {
        outCheckpoint.restPaused = reader.BoolValue();
        return true;
    }
    if (fieldKey == "rest_remaining_ms" && token == JsonToken::Number) {
        outCheckpoint.restRemainingMs =
            static_cast<uint32_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "rest_duration_ms" && token == JsonToken::Number) {
        outCheckpoint.restDurationMs =
            static_cast<uint32_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "source_routine_id" && token == JsonToken::String) {
        outCheckpoint.sourceRoutineId = reader.StringValue();
        return true;
    }
    return reader.SkipValue(token);
}

void AccumulateExerciseSummary(const LoggedExercise& exercise, HistorySummaryEntry& outEntry) {
    for (const LoggedSet& loggedSet : exercise.sets) {
        if (!loggedSet.completed) {
            continue;
        }
        ++outEntry.totalSets;
        if (loggedSet.type == SetType::Warmup) {
            continue;
        }
        ++outEntry.workingSets;
        outEntry.workingVolumeG += ComputeWorkingVolumeG(exercise.type, loggedSet);
        if (loggedSet.HasAnyPr() && outEntry.prCount < 255U) {
            ++outEntry.prCount;
        }
    }
}

void RecordLatestCompletedSets(const LoggedExercise& exercise, const uint64_t sessionEpochSec,
                               const std::string& sessionDateIso, ExercisePr& outPr) {
    if (sessionEpochSec < outPr.lastEpochSec || exercise.sets.empty()) {
        return;
    }
    outPr.lastEpochSec = sessionEpochSec;
    outPr.lastDateIso = sessionDateIso;
    outPr.lastSessionSets.clear();
    for (const LoggedSet& loggedSet : exercise.sets) {
        if (loggedSet.completed) {
            outPr.lastSessionSets.push_back(loggedSet);
        }
    }
}

}  // namespace

WorkoutStore::WorkoutStore(platform::IInternalStorage& internal) : internal_(internal) {}

void WorkoutStore::QuarantineBestEffort(const std::string& relPath) {
    const std::string corruptPath = relPath + ".corrupt";
    internal_.RemoveFile(corruptPath);
    internal_.RenameFile(relPath, corruptPath);
}

platform::StorageError WorkoutStore::WriteStringAtomic(const std::string& relPath,
                                                       const std::string& text) {
    const std::vector<uint8_t> bytes(text.begin(), text.end());
    return internal_.WriteFileAtomic(relPath, bytes);
}

platform::StorageError WorkoutStore::LoadOrSeedExercises(std::vector<ExerciseDef>& outExercises) {
    outExercises.clear();
    std::vector<uint8_t> bytes;
    const platform::StorageError readErr =
        internal_.ReadFile(kExercisesPath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    if (readErr == platform::StorageError::NotFound) {
        outExercises = BuildStarterExercises();
        SaveExercises(outExercises);
        return platform::StorageError::Ok;
    }
    if (readErr != platform::StorageError::Ok) {
        QuarantineBestEffort(kExercisesPath);
        outExercises = BuildStarterExercises();
        return readErr;
    }
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
    JsonToken token = JsonToken::None;
    std::string fieldKey;
    bool reachedEnd = false;
    bool parsedOk = reader.NextValue(token) && token == JsonToken::ObjectStart;
    while (parsedOk && reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            parsedOk = false;
            break;
        }
        parsedOk = (fieldKey == "exercise_templates" && token == JsonToken::ArrayStart)
                       ? ParseExerciseArray(reader, outExercises)
                       : reader.SkipValue(token);
    }
    if (!parsedOk || reader.Error() != JsonError::Ok || outExercises.empty()) {
        QuarantineBestEffort(kExercisesPath);
        outExercises = BuildStarterExercises();
        return platform::StorageError::IoError;
    }
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveExercises(const std::vector<ExerciseDef>& exercises) {
    std::string json = "{\"schema_version\":1,\"exercise_templates\":[";
    for (std::size_t exerciseIndex = 0U; exerciseIndex < exercises.size(); ++exerciseIndex) {
        if (exerciseIndex > 0U) {
            json.push_back(',');
        }
        SerializeExerciseJson(json, exercises[exerciseIndex]);
    }
    json += "]}";
    return WriteStringAtomic(kExercisesPath, json);
}

platform::StorageError WorkoutStore::LoadOrSeedRoutines(std::vector<Routine>& outRoutines) {
    outRoutines.clear();
    std::vector<uint8_t> bytes;
    const platform::StorageError readErr =
        internal_.ReadFile(kRoutinesPath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    if (readErr == platform::StorageError::NotFound) {
        outRoutines = BuildStarterRoutines();
        SaveRoutines(outRoutines);
        return platform::StorageError::Ok;
    }
    if (readErr != platform::StorageError::Ok) {
        // Never overwrite corrupt user routines — quarantine and keep ROM defaults in memory.
        QuarantineBestEffort(kRoutinesPath);
        outRoutines = BuildStarterRoutines();
        return readErr;
    }
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
    JsonToken token = JsonToken::None;
    std::string fieldKey;
    bool reachedEnd = false;
    bool parsedOk = reader.NextValue(token) && token == JsonToken::ObjectStart;
    while (parsedOk && reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            parsedOk = false;
            break;
        }
        parsedOk = (fieldKey == "routines" && token == JsonToken::ArrayStart)
                       ? ParseRoutineArray(reader, outRoutines)
                       : reader.SkipValue(token);
    }
    if (!parsedOk || reader.Error() != JsonError::Ok) {
        QuarantineBestEffort(kRoutinesPath);
        outRoutines = BuildStarterRoutines();
        return platform::StorageError::IoError;
    }
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveRoutines(const std::vector<Routine>& routines) {
    std::string json = "{\"schema_version\":1,\"routines\":[";
    for (std::size_t routineIndex = 0U; routineIndex < routines.size(); ++routineIndex) {
        if (routineIndex > 0U) {
            json.push_back(',');
        }
        SerializeRoutineJson(json, routines[routineIndex]);
    }
    json += "]}";
    return WriteStringAtomic(kRoutinesPath, json);
}

platform::StorageError WorkoutStore::LoadCheckpoint(ActiveSessionCheckpoint& outCheckpoint,
                                                    bool& outHasCheckpoint,
                                                    bool& outQuarantinedCorrupt) {
    outCheckpoint = ActiveSessionCheckpoint{};
    outHasCheckpoint = false;
    outQuarantinedCorrupt = false;
    std::vector<uint8_t> bytes;
    const platform::StorageError readErr =
        internal_.ReadFile(kCheckpointPath, bytes, WorkoutLimits::kMaxSingleSessionBytes);
    if (readErr == platform::StorageError::NotFound) {
        return platform::StorageError::Ok;
    }
    if (readErr != platform::StorageError::Ok) {
        QuarantineBestEffort(kCheckpointPath);
        outQuarantinedCorrupt = true;
        return readErr;
    }
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
    JsonToken token = JsonToken::None;
    std::string fieldKey;
    bool reachedEnd = false;
    bool parsedOk = reader.NextValue(token) && token == JsonToken::ObjectStart;
    bool sawSession = false;
    while (parsedOk && reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            parsedOk = false;
            break;
        }
        parsedOk = ApplyCheckpointField(reader, fieldKey, token, outCheckpoint, sawSession);
    }
    if (!parsedOk || !sawSession || reader.Error() != JsonError::Ok) {
        QuarantineBestEffort(kCheckpointPath);
        outQuarantinedCorrupt = true;
        outCheckpoint = ActiveSessionCheckpoint{};
        return platform::StorageError::IoError;
    }
    outHasCheckpoint = true;
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveCheckpoint(const ActiveSessionCheckpoint& checkpoint) {
    std::string json = "{\"schema_version\":1,\"session\":";
    SerializeWorkoutJson(json, checkpoint.session);
    AppendKvUInt(json, "elapsed_accum_ms", checkpoint.elapsedAccumMs, true);
    AppendKvBool(json, "paused", checkpoint.paused, true);
    AppendKvUInt(json, "active_ex", static_cast<uint64_t>(checkpoint.activeExerciseIdx), true);
    AppendKvUInt(json, "active_set", static_cast<uint64_t>(checkpoint.activeSetIdx), true);
    AppendKvBool(json, "rest_active", checkpoint.restActive, true);
    AppendKvBool(json, "rest_paused", checkpoint.restPaused, true);
    AppendKvUInt(json, "rest_remaining_ms", checkpoint.restRemainingMs, true);
    AppendKvUInt(json, "rest_duration_ms", checkpoint.restDurationMs, true);
    AppendKvStr(json, "source_routine_id", checkpoint.sourceRoutineId, true);
    json.push_back('}');
    return WriteStringAtomic(kCheckpointPath, json);
}

platform::StorageError WorkoutStore::ClearCheckpoint() {
    const platform::StorageError removeErr = internal_.RemoveFile(kCheckpointPath);
    return (removeErr == platform::StorageError::NotFound) ? platform::StorageError::Ok : removeErr;
}

std::string WorkoutStore::MakeSessionRelativePath(const WorkoutSession& session) const {
    return std::string(kSessionsDir) + "/" + MakeFileNameOnly(session);
}

platform::StorageError WorkoutStore::SaveSessionFile(const WorkoutSession& session,
                                                     std::string& outFileName) {
    internal_.EnsureDirectory(kSessionsDir);
    outFileName = MakeFileNameOnly(session);
    const std::string relPath = std::string(kSessionsDir) + "/" + outFileName;
    std::string json = "{\"schema_version\":1,\"workout\":";
    SerializeWorkoutJson(json, session);
    json.push_back('}');
    return WriteStringAtomic(relPath, json);
}

bool WorkoutStore::IsValidSessionFileName(const std::string& fileName) {
    if (fileName.empty() || fileName[0] == '.' || fileName.find("..") != std::string::npos) {
        return false;
    }
    for (const char ch : fileName) {
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '\0') {
            return false;
        }
    }
    return EndsWithCi(fileName, ".json");
}

platform::StorageError WorkoutStore::DeleteSessionFile(const std::string& fileName) {
    if (!IsValidSessionFileName(fileName)) {
        return platform::StorageError::InvalidPath;
    }
    return internal_.RemoveFile(std::string(kSessionsDir) + "/" + fileName);
}

void WorkoutStore::InvalidateDerivedCachesBestEffort() {
    internal_.RemoveFile(kHistoryIndexPath);
    internal_.RemoveFile(kPrCachePath);
}

platform::StorageError WorkoutStore::LoadSessionByFileName(const std::string& fileName,
                                                           WorkoutSession& outSession) const {
    outSession = WorkoutSession{};
    if (!IsValidSessionFileName(fileName)) {
        return platform::StorageError::InvalidPath;
    }
    const std::string relPath = std::string(kSessionsDir) + "/" + fileName;
    std::vector<uint8_t> bytes;
    const platform::StorageError readErr =
        internal_.ReadFile(relPath, bytes, WorkoutLimits::kMaxSingleSessionBytes);
    if (readErr != platform::StorageError::Ok) {
        return readErr;
    }
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
    JsonToken token = JsonToken::None;
    std::string fieldKey;
    bool reachedEnd = false;
    bool parsedOk = reader.NextValue(token) && token == JsonToken::ObjectStart;
    bool sawWorkout = false;
    while (parsedOk && reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            parsedOk = false;
            break;
        }
        if (fieldKey == "workout" && token == JsonToken::ObjectStart) {
            sawWorkout = ParseWorkoutObject(reader, outSession);
            parsedOk = sawWorkout;
        } else if (!reader.SkipValue(token)) {
            parsedOk = false;
        }
    }
    return (parsedOk && sawWorkout && reader.Error() == JsonError::Ok)
               ? platform::StorageError::Ok
               : platform::StorageError::IoError;
}

HistorySummaryEntry WorkoutStore::SummarizeSession(const WorkoutSession& session,
                                                   const std::string& fileName) {
    HistorySummaryEntry entry{};
    Utf8SafeCopy(entry.id, sizeof(entry.id), session.id);
    Utf8SafeCopy(entry.title, sizeof(entry.title), session.title);
    Utf8SafeCopy(entry.fileName, sizeof(entry.fileName), fileName);
    entry.titleHash = Fnv1a32Str(ToLowerAsciiWorkout(session.title));
    entry.startEpochSec = session.startEpochSec;
    entry.durationSec = session.durationSec;
    for (const LoggedExercise& exercise : session.exercises) {
        AccumulateExerciseSummary(exercise, entry);
    }
    return entry;
}

void WorkoutStore::ApplySessionToPrMap(const WorkoutSession& session,
                                       std::map<std::string, ExercisePr>& prs) {
    for (const LoggedExercise& exercise : session.exercises) {
        if (exercise.exerciseId.empty()) {
            continue;
        }
        ExercisePr& pr = prs[exercise.exerciseId];
        pr.exerciseId = exercise.exerciseId;
        for (const LoggedSet& loggedSet : exercise.sets) {
            ApplySetToPr(exercise.type, loggedSet, pr);
        }
        RecordLatestCompletedSets(exercise, session.startEpochSec, session.startTimeIso, pr);
    }
}

}  // namespace player::core
