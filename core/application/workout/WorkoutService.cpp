#include "application/workout/WorkoutService.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
namespace {

bool MatchesExistingId(const std::string& candidate, const bool hasActive,
                       const std::string& activeSessionId, const std::vector<Routine>& routines,
                       const std::vector<HistorySummaryEntry>& history) {
    if (hasActive && activeSessionId == candidate) {
        return true;
    }
    const bool inRoutines = std::any_of(
        routines.begin(), routines.end(),
        [&](const Routine& routine) { return routine.id == candidate; });
    if (inRoutines) {
        return true;
    }
    return std::any_of(history.begin(), history.end(),
                       [&](const HistorySummaryEntry& entry) { return entry.id == candidate; });
}

bool RoutineTitleExists(const std::vector<Routine>& routines, const std::string& titleLower) {
    return std::any_of(routines.begin(), routines.end(), [&](const Routine& routine) {
        return ToLowerAsciiWorkout(routine.title) == titleLower;
    });
}

void AppendCompletedSetsAsTemplate(const LoggedExercise& loggedExercise,
                                   RoutineExercise& outExercise) {
    for (const LoggedSet& loggedSet : loggedExercise.sets) {
        if (!loggedSet.completed || outExercise.sets.size() >= WorkoutLimits::kMaxSetsPerExercise) {
            continue;
        }
        RoutineSetTemplate setTemplate{};
        setTemplate.type = loggedSet.type;
        setTemplate.targetReps = loggedSet.reps;
        setTemplate.targetWeightG = std::max<int32_t>(0, loggedSet.weightG);
        outExercise.sets.push_back(setTemplate);
    }
}

void ClampRoutineLimits(Routine& routine) {
    if (routine.exercises.size() > WorkoutLimits::kMaxExercisesPerSession) {
        routine.exercises.resize(WorkoutLimits::kMaxExercisesPerSession);
    }
    for (RoutineExercise& exercise : routine.exercises) {
        if (exercise.sets.size() > WorkoutLimits::kMaxSetsPerExercise) {
            exercise.sets.resize(WorkoutLimits::kMaxSetsPerExercise);
        }
    }
}

}  // namespace

WorkoutService::WorkoutService(WorkoutStore& store, WallClockFn wallClock, SfxCallback onPlaySfx)
    : store_(store), wallClock_(std::move(wallClock)), onPlaySfx_(std::move(onPlaySfx)) {}

WallClockTime WorkoutService::NowUtc() const {
    if (wallClock_) {
        return wallClock_();
    }
    return WallClockTime{false, 0U};
}

std::string WorkoutService::MakeUniqueId(const char* prefix) const {
    const WallClockTime now = NowUtc();
    const uint64_t stamp = now.hasWallClock ? now.epochSecUtc : 1767225600ULL;
    const uint32_t salt = idCounter_;
    for (uint32_t attempt = 0U; attempt < 10000U; ++attempt) {
        const uint32_t hash = Fnv1a32Str(std::string(prefix) + "|" + std::to_string(stamp) + "|" +
                                         std::to_string(salt + attempt));
        const std::string candidate = std::string(prefix) + "_" + FormatHex8(hash);
        if (!MatchesExistingId(candidate, hasActive_, checkpoint_.session.id, routines_,
                               history_)) {
            return candidate;
        }
    }
    return std::string(prefix) + "_" + FormatHex8(Fnv1a32Str(std::to_string(salt)));
}

std::string WorkoutService::FormatClockMmSs(const uint32_t totalSec) {
    const uint32_t mins = totalSec / 60U;
    const uint32_t secs = totalSec % 60U;
    char buffer[16]{};
    std::snprintf(buffer, sizeof(buffer), "%u:%02u", static_cast<unsigned>(mins),
                  static_cast<unsigned>(secs));
    return buffer;
}

void WorkoutService::Init() {
    store_.LoadOrSeedExercises(exercises_);
    store_.LoadOrSeedRoutines(routines_);
    bool rebuiltIdx = false;
    store_.LoadHistoryIndex(history_, rebuiltIdx);
    bool rebuiltPr = false;
    store_.LoadPrCache(prs_, rebuiltPr, history_);

    bool hasCp = false;
    bool quarantined = false;
    store_.LoadCheckpoint(checkpoint_, hasCp, quarantined);
    corruptCheckpointQuarantined_ = quarantined;
    hasActive_ = hasCp;
    isRecovered_ = hasCp;
    const bool alreadyCommitted =
        hasCp && std::any_of(history_.begin(), history_.end(), [&](const HistorySummaryEntry& item) {
            return checkpoint_.session.id == item.id;
        });
    if (alreadyCommitted) {
        // Auto-clear stale checkpoint whose session was already committed to sessions/*.json.
        store_.ClearCheckpoint();
        checkpoint_ = ActiveSessionCheckpoint{};
        hasActive_ = false;
        isRecovered_ = false;
    }
    if (hasActive_) {
        ClampActiveIndices();
        lastWholeSecFired_ = checkpoint_.restActive
                                 ? static_cast<int>((checkpoint_.restRemainingMs + 999U) / 1000U)
                                 : -1;
    }
    RefreshStorageWarnings();
}

void WorkoutService::RefreshStorageWarnings() {
    uint64_t usedBytes = 0U;
    uint64_t totalBytes = 0U;
    flashWarning_ = store_.IsFlashNearFull(usedBytes, totalBytes);
}

const ExerciseDef* WorkoutService::FindExerciseById(const std::string& id) const {
    for (const ExerciseDef& exercise : exercises_) {
        if (exercise.id == id) {
            return &exercise;
        }
    }
    return nullptr;
}

std::vector<std::string> WorkoutService::PrimaryMuscles() const {
    std::set<std::string> uniqueMuscles;
    for (const ExerciseDef& exercise : exercises_) {
        if (!exercise.primaryMuscle.empty()) {
            uniqueMuscles.insert(exercise.primaryMuscle);
        }
    }
    return std::vector<std::string>(uniqueMuscles.begin(), uniqueMuscles.end());
}

std::vector<const ExerciseDef*> WorkoutService::QueryExercises(
    const bool byMuscle, const std::string& primaryFilter) const {
    std::vector<const ExerciseDef*> matching;
    for (const ExerciseDef& exercise : exercises_) {
        if (!primaryFilter.empty() && exercise.primaryMuscle != primaryFilter) {
            continue;
        }
        matching.push_back(&exercise);
    }
    std::sort(matching.begin(), matching.end(),
              [byMuscle](const ExerciseDef* left, const ExerciseDef* right) {
                  if (byMuscle && left->primaryMuscle != right->primaryMuscle) {
                      return left->primaryMuscle < right->primaryMuscle;
                  }
                  return ToLowerAsciiWorkout(left->title) < ToLowerAsciiWorkout(right->title);
              });
    return matching;
}

std::vector<const ExerciseDef*> WorkoutService::QueryExercisesByBodyPart(
    const BodyPart bodyPart) const {
    std::vector<const ExerciseDef*> matching;
    for (const ExerciseDef& exercise : exercises_) {
        if (MapMuscleToBodyPart(exercise.primaryMuscle) == bodyPart) {
            matching.push_back(&exercise);
        }
    }
    std::sort(matching.begin(), matching.end(),
              [](const ExerciseDef* left, const ExerciseDef* right) {
                  if (left->primaryMuscle != right->primaryMuscle) {
                      return left->primaryMuscle < right->primaryMuscle;
                  }
                  return ToLowerAsciiWorkout(left->title) < ToLowerAsciiWorkout(right->title);
              });
    return matching;
}

std::size_t WorkoutService::CountExercisesByBodyPart(const BodyPart bodyPart) const {
    return static_cast<std::size_t>(std::count_if(
        exercises_.begin(), exercises_.end(), [&](const ExerciseDef& exercise) {
            return MapMuscleToBodyPart(exercise.primaryMuscle) == bodyPart;
        }));
}

const Routine* WorkoutService::FindRoutineById(const std::string& id) const {
    for (const Routine& routine : routines_) {
        if (routine.id == id) {
            return &routine;
        }
    }
    return nullptr;
}

std::string WorkoutService::SuggestRoutineName(const std::string& tagPrefix) const {
    const std::string baseName = tagPrefix.empty() ? "Routine" : tagPrefix;
    for (int number = 1; number < 1000; ++number) {
        const std::string title = baseName + " " + std::to_string(number);
        if (!RoutineTitleExists(routines_, ToLowerAsciiWorkout(title))) {
            return title;
        }
    }
    return baseName;
}

std::string WorkoutService::CreateRoutine(const std::string& tagPrefix) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime now = NowUtc();
    ++idCounter_;
    Routine created{};
    created.id = MakeUniqueId("r");
    created.title = SuggestRoutineName(tagPrefix);
    created.version = 1U;
    created.updatedAtEpochSec = now.hasWallClock ? now.epochSecUtc : 0U;
    created.updatedAtIso = now.hasWallClock ? FormatUtcIso8601(now.epochSecUtc) : "";
    std::vector<Routine> nextRoutines = routines_;
    nextRoutines.push_back(created);
    if (store_.SaveRoutines(nextRoutines) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(nextRoutines);
    return created.id;
}

std::string WorkoutService::SaveNewRoutineDraft(const Routine& draft) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime now = NowUtc();
    ++idCounter_;
    Routine created = draft;
    created.id = MakeUniqueId("r");
    if (created.title.empty()) {
        created.title = SuggestRoutineName("Routine");
    }
    created.version = 1U;
    created.updatedAtEpochSec = now.hasWallClock ? now.epochSecUtc : 0U;
    created.updatedAtIso = now.hasWallClock ? FormatUtcIso8601(now.epochSecUtc) : "";
    ClampRoutineLimits(created);
    std::vector<Routine> nextRoutines = routines_;
    nextRoutines.push_back(created);
    if (store_.SaveRoutines(nextRoutines) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(nextRoutines);
    return created.id;
}

std::string WorkoutService::SaveSessionAsRoutine(const WorkoutSession& session) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines || session.exercises.empty()) {
        return {};
    }
    Routine draft{};
    const std::string baseTitle = session.title.empty() ? "Routine" : session.title;
    const bool exactTaken = RoutineTitleExists(routines_, ToLowerAsciiWorkout(baseTitle));
    draft.title = exactTaken ? SuggestRoutineName(baseTitle) : baseTitle;
    for (const LoggedExercise& loggedExercise : session.exercises) {
        if (draft.exercises.size() >= WorkoutLimits::kMaxExercisesPerSession) {
            break;
        }
        RoutineExercise routineExercise{};
        routineExercise.exerciseId = loggedExercise.exerciseId;
        routineExercise.titleSnapshot = loggedExercise.titleSnapshot;
        routineExercise.restSeconds = loggedExercise.restSeconds;
        AppendCompletedSetsAsTemplate(loggedExercise, routineExercise);
        if (!routineExercise.sets.empty()) {
            draft.exercises.push_back(std::move(routineExercise));
        }
    }
    if (draft.exercises.empty()) {
        return {};
    }
    return SaveNewRoutineDraft(draft);
}

std::string WorkoutService::DuplicateRoutine(const std::string& routineId) {
    const Routine* source = FindRoutineById(routineId);
    if (source == nullptr || routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime now = NowUtc();
    ++idCounter_;
    Routine copied = *source;
    copied.id = MakeUniqueId("r");
    copied.title = SuggestRoutineName(source->title + " Copy");
    copied.version = 1U;
    copied.updatedAtEpochSec = now.hasWallClock ? now.epochSecUtc : 0U;
    copied.updatedAtIso = now.hasWallClock ? FormatUtcIso8601(now.epochSecUtc) : "";
    std::vector<Routine> nextRoutines = routines_;
    nextRoutines.push_back(copied);
    if (store_.SaveRoutines(nextRoutines) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(nextRoutines);
    return copied.id;
}

bool WorkoutService::DeleteRoutine(const std::string& routineId) {
    std::vector<Routine> nextRoutines = routines_;
    const auto foundIt =
        std::find_if(nextRoutines.begin(), nextRoutines.end(),
                     [&](const Routine& routine) { return routine.id == routineId; });
    if (foundIt == nextRoutines.end()) {
        return false;
    }
    nextRoutines.erase(foundIt);
    if (store_.SaveRoutines(nextRoutines) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return false;
    }
    saveFailed_ = false;
    routines_ = std::move(nextRoutines);
    return true;
}

bool WorkoutService::SaveRoutine(const Routine& updated) {
    std::vector<Routine> nextRoutines = routines_;
    const auto foundIt =
        std::find_if(nextRoutines.begin(), nextRoutines.end(),
                     [&](const Routine& routine) { return routine.id == updated.id; });
    if (foundIt == nextRoutines.end()) {
        return false;
    }
    const WallClockTime now = NowUtc();
    const uint32_t nextVersion = foundIt->version + 1U;
    *foundIt = updated;
    foundIt->version = nextVersion;
    foundIt->updatedAtEpochSec = now.hasWallClock ? now.epochSecUtc : foundIt->updatedAtEpochSec;
    foundIt->updatedAtIso =
        now.hasWallClock ? FormatUtcIso8601(now.epochSecUtc) : foundIt->updatedAtIso;
    if (store_.SaveRoutines(nextRoutines) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return false;
    }
    saveFailed_ = false;
    routines_ = std::move(nextRoutines);
    return true;
}

const ExercisePr* WorkoutService::FindPr(const std::string& exerciseId) const {
    const auto foundIt = prs_.find(exerciseId);
    return (foundIt == prs_.end()) ? nullptr : &foundIt->second;
}

bool WorkoutService::LoadSessionDetail(const HistorySummaryEntry& entry,
                                       WorkoutSession& outSession) const {
    return store_.LoadSessionByFileName(entry.fileName, outSession) == platform::StorageError::Ok;
}

bool WorkoutService::DeleteSession(const std::string& sessionId) {
    const auto foundIt =
        std::find_if(history_.begin(), history_.end(),
                     [&](const HistorySummaryEntry& entry) { return sessionId == entry.id; });
    if (foundIt == history_.end()) {
        return false;
    }
    const std::string fileName = foundIt->fileName;
    const platform::StorageError removeErr = store_.DeleteSessionFile(fileName);
    if (removeErr != platform::StorageError::Ok && removeErr != platform::StorageError::NotFound) {
        saveFailed_ = true;
        return false;
    }
    if (hasActive_ && checkpoint_.session.id == sessionId) {
        DiscardSession();
    }
    std::vector<HistorySummaryEntry> nextIndex;
    std::map<std::string, ExercisePr> nextPrs;
    const platform::StorageError rebuildErr = store_.RebuildIndexAndPrs(nextIndex, nextPrs);
    if (rebuildErr == platform::StorageError::Ok) {
        history_ = std::move(nextIndex);
        prs_ = std::move(nextPrs);
        saveFailed_ = false;
        RefreshStorageWarnings();
        return true;
    }
    // Disk caches were invalidated inside RebuildIndexAndPrs so deleted data cannot resurrect.
    // Update live memory safely when the file is already gone, and latch saveFailed_.
    history_.erase(foundIt);
    prs_.clear();
    std::vector<HistorySummaryEntry> chronological = history_;
    std::sort(chronological.begin(), chronological.end(),
              [](const HistorySummaryEntry& left, const HistorySummaryEntry& right) {
                  return left.startEpochSec < right.startEpochSec;
              });
    for (const HistorySummaryEntry& entry : chronological) {
        WorkoutSession session{};
        if (store_.LoadSessionByFileName(entry.fileName, session) == platform::StorageError::Ok) {
            WorkoutStore::ApplySessionToPrMap(session, prs_);
        }
    }
    saveFailed_ = true;
    RefreshStorageWarnings();
    return true;
}

uint32_t WorkoutService::ComputeWeeklyStreak(const int16_t tzOffsetMin) const {
    const WallClockTime now = NowUtc();
    if (!now.hasWallClock || now.epochSecUtc == 0U) {
        return 0U;
    }
    const int64_t currentWeekMonday =
        IsoMondayEpochDay(LocalEpochDay(now.epochSecUtc, tzOffsetMin));
    std::set<int64_t> activeWeeks;
    for (const HistorySummaryEntry& entry : history_) {
        if (entry.startEpochSec == 0U) {
            continue;
        }
        const int64_t weekMonday = IsoMondayEpochDay(LocalEpochDay(entry.startEpochSec, tzOffsetMin));
        if (weekMonday <= currentWeekMonday) {
            activeWeeks.insert(weekMonday);
        }
    }
    if (activeWeeks.empty()) {
        return 0U;
    }
    int64_t probeMonday = currentWeekMonday;
    // Hevy behavior: if current week has 0 workouts yet, preserve streak ending last week.
    if (activeWeeks.find(probeMonday) == activeWeeks.end()) {
        probeMonday -= 7LL;
    }
    uint32_t streakWeeks = 0U;
    while (activeWeeks.find(probeMonday) != activeWeeks.end()) {
        ++streakWeeks;
        probeMonday -= 7LL;
    }
    return streakWeeks;
}

uint32_t WorkoutService::CompletedDaysInMonth(const int targetYear, const unsigned targetMonth,
                                              const int16_t tzOffsetMin) const {
    if (targetMonth < 1U || targetMonth > 12U) {
        return 0U;
    }
    uint32_t dayMask = 0U;
    for (const HistorySummaryEntry& entry : history_) {
        if (entry.startEpochSec == 0U) {
            continue;
        }
        const int64_t localDay = LocalEpochDay(entry.startEpochSec, tzOffsetMin);
        int year = 0;
        unsigned month = 0U;
        unsigned day = 0U;
        CivilFromDays(localDay, year, month, day);
        if (year == targetYear && month == targetMonth && day >= 1U && day <= 31U) {
            dayMask |= (1U << (day - 1U));
        }
    }
    return dayMask;
}

uint32_t WorkoutService::WorkoutsThisWeek(const int16_t tzOffsetMin) const {
    const WallClockTime now = NowUtc();
    if (!now.hasWallClock || now.epochSecUtc == 0U) {
        return 0U;
    }
    const int64_t currentWeekMonday =
        IsoMondayEpochDay(LocalEpochDay(now.epochSecUtc, tzOffsetMin));
    uint32_t workoutCount = 0U;
    for (const HistorySummaryEntry& entry : history_) {
        if (entry.startEpochSec == 0U) {
            continue;
        }
        if (IsoMondayEpochDay(LocalEpochDay(entry.startEpochSec, tzOffsetMin)) ==
            currentWeekMonday) {
            ++workoutCount;
        }
    }
    return workoutCount;
}

std::string WorkoutService::LastSessionHint(const std::string& exerciseId) const {
    const ExerciseDef* def = FindExerciseById(exerciseId);
    const ExercisePr* pr = FindPr(exerciseId);
    if (pr == nullptr || pr->lastSessionSets.empty()) {
        return "Last: No prior data";
    }
    const LoggedSet* bestSet = &pr->lastSessionSets.back();
    for (const LoggedSet& loggedSet : pr->lastSessionSets) {
        if (loggedSet.type != SetType::Warmup) {
            bestSet = &loggedSet;
        }
    }
    const ExerciseType exerciseType = (def != nullptr) ? def->type : ExerciseType::WeightReps;
    return "Last: " + FormatWeight(bestSet->weightG, prefs_.useMetricUnits, exerciseType) + " x " +
           std::to_string(bestSet->reps);
}

void WorkoutService::PrefillSetDefaults(const LoggedExercise& exercise, const std::size_t setIndex,
                                        LoggedSet& outSet) const {
    // Preserve explicit template targets (weightG > 0 or reps > 0) instead of clobbering them.
    const bool needWeight = (outSet.weightG <= 0);
    const bool needReps = (outSet.reps == 0U);
    if (!needWeight && !needReps) {
        return;
    }
    // Priority 1: previous set of same exercise in the active session.
    if (setIndex > 0U && setIndex <= exercise.sets.size()) {
        const LoggedSet& prevSet = exercise.sets[setIndex - 1U];
        if (needWeight) {
            outSet.weightG = prevSet.weightG;
        }
        if (needReps) {
            outSet.reps = prevSet.reps;
        }
        return;
    }
    // Priority 2: matching set index (or last working set) from most recent completed session.
    const ExercisePr* pr = FindPr(exercise.exerciseId);
    if (pr != nullptr && !pr->lastSessionSets.empty()) {
        const std::size_t priorIndex = std::min(setIndex, pr->lastSessionSets.size() - 1U);
        if (needWeight) {
            outSet.weightG = pr->lastSessionSets[priorIndex].weightG;
        }
        if (needReps) {
            outSet.reps = pr->lastSessionSets[priorIndex].reps;
        }
        return;
    }
    // Priority 3: sensible default 8 reps when unconstrained.
    if (outSet.reps == 0U) {
        outSet.reps = 8U;
    }
}

void WorkoutService::SaveCheckpointNow() {
    if (!hasActive_) {
        return;
    }
    debounceDirty_ = false;
    debounceLeftMs_ = 0U;
    const platform::StorageError saveErr = store_.SaveCheckpoint(checkpoint_);
    saveFailed_ = (saveErr != platform::StorageError::Ok);
    hasUnsaved_ = saveFailed_;
}

void WorkoutService::MarkCheckpointDebounced() {
    if (!hasActive_) {
        return;
    }
    hasUnsaved_ = true;
    debounceDirty_ = true;
    debounceLeftMs_ = kCheckpointDebounceMs;
}

void WorkoutService::FlushCheckpoint() {
    if (hasActive_ && (debounceDirty_ || hasUnsaved_)) {
        SaveCheckpointNow();
    }
}

void WorkoutService::EmitSfx(const platform::SfxKind kind) {
    if (prefs_.restCuesEnabled && onPlaySfx_) {
        onPlaySfx_(kind);
    }
}

void WorkoutService::ClampActiveIndices() {
    if (checkpoint_.session.exercises.empty()) {
        checkpoint_.activeExerciseIdx = 0U;
        checkpoint_.activeSetIdx = 0U;
        return;
    }
    checkpoint_.activeExerciseIdx =
        std::min(checkpoint_.activeExerciseIdx, checkpoint_.session.exercises.size() - 1U);
    const std::vector<LoggedSet>& sets = checkpoint_.session.exercises[checkpoint_.activeExerciseIdx].sets;
    checkpoint_.activeSetIdx =
        sets.empty() ? 0U : std::min(checkpoint_.activeSetIdx, sets.size() - 1U);
}

}  // namespace player::core
