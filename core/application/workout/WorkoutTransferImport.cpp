#include "application/workout/WorkoutTransferService.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
namespace {

std::string MakeSlugId(const std::string& title) {
    std::string slug;
    slug.reserve(32U);
    for (const char ch : title) {
        const auto byteVal = static_cast<unsigned char>(ch);
        if (std::isalnum(byteVal) != 0) {
            slug.push_back(static_cast<char>(std::tolower(byteVal)));
        } else if (!slug.empty() && slug.back() != '_') {
            slug.push_back('_');
        }
        if (slug.size() >= 28U) {
            break;
        }
    }
    while (!slug.empty() && slug.back() == '_') {
        slug.pop_back();
    }
    return slug.empty() ? ("ex_" + FormatHex8(Fnv1a32Str(title))) : slug;
}

std::string DescribeJsonError(const JsonError error) {
    switch (error) {
        case JsonError::TooLarge: return "Import file exceeds safety limit";
        case JsonError::TooDeep: return "Import JSON nested too deeply";
        case JsonError::Truncated: return "Import JSON is truncated";
        case JsonError::IoError: return "I/O error reading import file";
        default: return "Malformed JSON syntax in import file";
    }
}

bool ValidateJsonStreamPass1(platform::IByteStream& stream, std::string& outErr) {
    uint64_t pos = 0U;
    if (stream.Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        outErr = "Failed rewinding import file";
        return false;
    }
    JsonPullReader reader(stream, WorkoutLimits::kMaxBackupImportBytes);
    JsonToken token = JsonToken::None;
    if (!reader.NextValue(token) || token != JsonToken::ObjectStart) {
        outErr = (reader.Error() == JsonError::TooLarge) ? "Import file exceeds 4 MB cap"
                                                         : "Import JSON must start with '{'";
        return false;
    }
    if (!reader.SkipValue(token) || reader.Error() != JsonError::Ok) {
        outErr = DescribeJsonError(reader.Error());
        return false;
    }
    // Reject trailing garbage after root object.
    if (reader.NextValue(token) && token != JsonToken::EndOfDoc) {
        outErr = "Unexpected trailing content after JSON root";
        return false;
    }
    if (reader.Error() != JsonError::Ok) {
        outErr = "Malformed trailing bytes in import file";
        return false;
    }
    return true;
}

uint64_t MakeTitleTimeSignature(const uint32_t titleHash, const uint64_t startEpochSec) {
    return (static_cast<uint64_t>(titleHash) << 32U) ^
           static_cast<uint64_t>(startEpochSec & 0xFFFFFFFFULL);
}

struct ImportCommitContext {
    WorkoutStore& store;
    ImportReport& report;
    std::vector<ExerciseDef>& exercises;
    std::vector<Routine>& routines;
    std::vector<HistorySummaryEntry>& history;
    std::map<std::string, ExercisePr>& prs;

    std::unordered_map<std::string, std::size_t> exerciseById;
    std::unordered_map<std::string, std::size_t> exerciseByTitleLower;
    std::unordered_map<std::string, std::size_t> routineById;
    std::unordered_set<std::string> knownWorkoutIds;
    std::unordered_set<uint64_t> knownTitleTimes;

    bool exercisesDirty = false;
    bool routinesDirty = false;
    bool workoutsDirty = false;
    platform::StorageError internalErr = platform::StorageError::Ok;

    void SeedIndexes() {
        for (std::size_t index = 0U; index < exercises.size(); ++index) {
            exerciseById[exercises[index].id] = index;
            exerciseByTitleLower[ToLowerAsciiWorkout(exercises[index].title)] = index;
        }
        for (std::size_t index = 0U; index < routines.size(); ++index) {
            routineById[routines[index].id] = index;
        }
        for (const HistorySummaryEntry& entry : history) {
            knownWorkoutIds.insert(entry.id);
            knownTitleTimes.insert(MakeTitleTimeSignature(entry.titleHash, entry.startEpochSec));
        }
    }

    void CommitExercise(ExerciseDef exercise) {
        if (exerciseById.count(exercise.id) > 0U ||
            exercises.size() >= WorkoutLimits::kMaxExercises) {
            return;
        }
        const std::size_t nextIndex = exercises.size();
        exerciseById[exercise.id] = nextIndex;
        exerciseByTitleLower[ToLowerAsciiWorkout(exercise.title)] = nextIndex;
        exercises.push_back(std::move(exercise));
        ++report.exercisesAdded;
        exercisesDirty = true;
    }

    void CommitRoutine(Routine incoming) {
        const auto existingIt = routineById.find(incoming.id);
        if (existingIt == routineById.end()) {
            if (routines.size() >= WorkoutLimits::kMaxRoutines) {
                ++report.rejectedRows;
                return;
            }
            if (incoming.version == 0U) {
                incoming.version = 1U;
            }
            routineById[incoming.id] = routines.size();
            routines.push_back(std::move(incoming));
            ++report.routinesImported;
            routinesDirty = true;
            return;
        }
        Routine& localRoutine = routines[existingIt->second];
        bool isNewer = false;
        if (incoming.version > 0U) {
            isNewer = (incoming.version > localRoutine.version);
        } else {
            // Raw Hevy /v1/routines omits integer version -> fall back to UTC updated_at epoch.
            isNewer = (incoming.updatedAtEpochSec > localRoutine.updatedAtEpochSec);
            incoming.version = localRoutine.version + (isNewer ? 1U : 0U);
        }
        if (isNewer) {
            localRoutine = std::move(incoming);
            ++report.routinesUpdated;
            routinesDirty = true;
        } else {
            ++report.routinesSkippedOlder;
        }
    }

    void ResolveLoggedExercise(LoggedExercise& logged) {
        const auto byIdIt = exerciseById.find(logged.exerciseId);
        if (byIdIt != exerciseById.end()) {
            logged.type = exercises[byIdIt->second].type;
            if (logged.titleSnapshot.empty()) {
                logged.titleSnapshot = exercises[byIdIt->second].title;
            }
            return;
        }
        const auto byTitleIt = exerciseByTitleLower.find(ToLowerAsciiWorkout(logged.titleSnapshot));
        if (byTitleIt != exerciseByTitleLower.end()) {
            logged.exerciseId = exercises[byTitleIt->second].id;
            logged.type = exercises[byTitleIt->second].type;
            return;
        }
        if (logged.exerciseId.empty()) {
            logged.exerciseId = MakeSlugId(logged.titleSnapshot);
        }
        ExerciseDef synthetic{};
        synthetic.id = logged.exerciseId;
        synthetic.title = logged.titleSnapshot.empty() ? logged.exerciseId : logged.titleSnapshot;
        synthetic.type = logged.type;
        synthetic.primaryMuscle = "other";
        CommitExercise(std::move(synthetic));
    }

    bool CommitWorkout(WorkoutSession session) {
        const uint32_t titleHash = Fnv1a32Str(ToLowerAsciiWorkout(session.title));
        const uint64_t signature = MakeTitleTimeSignature(titleHash, session.startEpochSec);
        const bool isDuplicate = knownWorkoutIds.count(session.id) > 0U ||
                                 (session.startEpochSec > 0U && knownTitleTimes.count(signature) > 0U);
        if (isDuplicate) {
            ++report.workoutsSkippedDup;
            return true;
        }
        for (LoggedExercise& logged : session.exercises) {
            ResolveLoggedExercise(logged);
        }
        std::string savedFileName;
        const platform::StorageError saveErr = store.SaveSessionFile(session, savedFileName);
        if (saveErr != platform::StorageError::Ok) {
            internalErr = saveErr;
            return false;
        }
        history.push_back(WorkoutStore::SummarizeSession(session, savedFileName));
        WorkoutStore::ApplySessionToPrMap(session, prs);
        knownWorkoutIds.insert(session.id);
        if (session.startEpochSec > 0U) {
            knownTitleTimes.insert(signature);
        }
        ++report.workoutsImported;
        workoutsDirty = true;
        return true;
    }

    void FlushDirtyStores() {
        if (exercisesDirty) {
            store.SaveExercises(exercises);
        }
        if (routinesDirty) {
            store.SaveRoutines(routines);
        }
        if (workoutsDirty) {
            std::sort(history.begin(), history.end(),
                      [](const HistorySummaryEntry& left, const HistorySummaryEntry& right) {
                          return left.startEpochSec > right.startEpochSec;
                      });
            store.SaveHistoryIndex(history);
            store.SavePrCache(prs);
        }
    }
};

bool ImportExercisesArray(JsonPullReader& reader, ImportCommitContext& ctx) {
    JsonToken token = JsonToken::None;
    while (reader.NextValue(token) && token != JsonToken::ArrayEnd) {
        ExerciseDef exercise{};
        if (token == JsonToken::ObjectStart && WorkoutStore::ParseExerciseObject(reader, exercise)) {
            ctx.CommitExercise(std::move(exercise));
            continue;
        }
        ++ctx.report.rejectedRows;
        if (!reader.SkipValue(token)) {
            return false;
        }
    }
    return token == JsonToken::ArrayEnd;
}

bool ImportRoutinesArray(JsonPullReader& reader, ImportCommitContext& ctx) {
    JsonToken token = JsonToken::None;
    while (reader.NextValue(token) && token != JsonToken::ArrayEnd) {
        Routine routine{};
        if (token == JsonToken::ObjectStart && WorkoutStore::ParseRoutineObject(reader, routine)) {
            ctx.CommitRoutine(std::move(routine));
            continue;
        }
        ++ctx.report.rejectedRows;
        if (!reader.SkipValue(token)) {
            return false;
        }
    }
    return token == JsonToken::ArrayEnd;
}

bool ImportWorkoutsArray(JsonPullReader& reader, ImportCommitContext& ctx) {
    JsonToken token = JsonToken::None;
    while (reader.NextValue(token) && token != JsonToken::ArrayEnd) {
        WorkoutSession session{};
        if (token != JsonToken::ObjectStart || !WorkoutStore::ParseWorkoutObject(reader, session)) {
            ++ctx.report.rejectedRows;
            if (!reader.SkipValue(token)) {
                return false;
            }
            continue;
        }
        if (!ctx.CommitWorkout(std::move(session))) {
            return true;  // Stop cleanly on ctx.internalErr.
        }
    }
    return token == JsonToken::ArrayEnd;
}

bool ImportTopLevelSection(JsonPullReader& reader, const std::string& fieldKey,
                           const JsonToken token, ImportCommitContext& ctx) {
    if (fieldKey == "exercise_templates" && token == JsonToken::ArrayStart) {
        return ImportExercisesArray(reader, ctx);
    }
    if (fieldKey == "routines" && token == JsonToken::ArrayStart) {
        return ImportRoutinesArray(reader, ctx);
    }
    if (fieldKey == "routine" && token == JsonToken::ObjectStart) {
        Routine routine{};
        if (WorkoutStore::ParseRoutineObject(reader, routine)) {
            ctx.CommitRoutine(std::move(routine));
        } else {
            ++ctx.report.rejectedRows;
        }
        return true;
    }
    if (fieldKey == "workouts" && token == JsonToken::ArrayStart) {
        return ImportWorkoutsArray(reader, ctx);
    }
    if (fieldKey == "workout" && token == JsonToken::ObjectStart) {
        WorkoutSession session{};
        if (WorkoutStore::ParseWorkoutObject(reader, session)) {
            ctx.CommitWorkout(std::move(session));
        } else {
            ++ctx.report.rejectedRows;
        }
        return true;
    }
    return reader.SkipValue(token);
}

}  // namespace

ImportReport WorkoutTransferService::ImportFromFile(const std::string& relPath,
                                                    std::vector<ExerciseDef>& ioExercises,
                                                    std::vector<Routine>& ioRoutines,
                                                    std::vector<HistorySummaryEntry>& ioHistory,
                                                    std::map<std::string, ExercisePr>& ioPrs) {
    ImportReport report{};
    std::unique_ptr<platform::IByteStream> stream;
    const platform::StorageError openErr = removable_.OpenReadStream(relPath, stream);
    if (openErr != platform::StorageError::Ok || !stream) {
        report.errorMessage = FormatStorageFault(openErr);
        return report;
    }
    if (stream->Size() > WorkoutLimits::kMaxBackupImportBytes) {
        report.errorMessage = FormatStorageFault(platform::StorageError::TooLarge);
        return report;
    }
    if (!ValidateJsonStreamPass1(*stream, report.errorMessage)) {
        return report;
    }
    uint64_t pos = 0U;
    if (stream->Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        report.errorMessage = "Failed rewinding validated import file";
        return report;
    }

    ImportCommitContext ctx{store_, report, ioExercises, ioRoutines, ioHistory, ioPrs};
    ctx.SeedIndexes();

    JsonPullReader reader(*stream, WorkoutLimits::kMaxBackupImportBytes);
    JsonToken token = JsonToken::None;
    std::string fieldKey;
    bool reachedEnd = false;
    bool parsedOk = reader.NextValue(token) && token == JsonToken::ObjectStart;
    while (parsedOk && ctx.internalErr == platform::StorageError::Ok &&
           reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            parsedOk = false;
            break;
        }
        parsedOk = ImportTopLevelSection(reader, fieldKey, token, ctx);
    }

    // Flush updated stores even on partial internal StorageFull so committed sessions stay indexed.
    ctx.FlushDirtyStores();

    if (ctx.internalErr != platform::StorageError::Ok) {
        report.ok = false;
        report.errorMessage =
            "Internal storage error mid-import (" + FormatStorageFault(ctx.internalErr) +
            "); committed sessions were indexed.";
        return report;
    }
    if (!parsedOk || reader.Error() != JsonError::Ok) {
        report.ok = false;
        report.errorMessage = "Import interrupted during commit pass";
        return report;
    }
    report.ok = true;
    return report;
}

}  // namespace player::core
