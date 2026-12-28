#include "application/workout/WorkoutService.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {

bool WorkoutService::StartFromRoutine(const std::string& routineId) {
    if (hasActive_) return false;
    const Routine* r = FindRoutineById(routineId);
    if (r == nullptr) return false;
    const WallClockTime t = NowUtc();
    ++idCounter_;
    checkpoint_ = ActiveSessionCheckpoint{};
    checkpoint_.sourceRoutineId = r->id;
    checkpoint_.session.id = MakeUniqueId("w");
    checkpoint_.session.title = r->title;
    checkpoint_.session.startEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
    checkpoint_.session.startTimeIso =
        t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : "";

    for (const RoutineExercise& re : r->exercises) {
        const ExerciseDef* def = FindExerciseById(re.exerciseId);
        LoggedExercise le{};
        le.exerciseId = re.exerciseId;
        le.titleSnapshot = (def != nullptr) ? def->title : re.titleSnapshot;
        le.type = (def != nullptr) ? def->type : ExerciseType::WeightReps;
        le.restSeconds = re.restSeconds;
        for (std::size_t i = 0; i < re.sets.size(); ++i) {
            LoggedSet ls{};
            ls.type = re.sets[i].type;
            ls.reps = re.sets[i].targetReps;
            ls.weightG = std::max<int32_t>(0, re.sets[i].targetWeightG);
            PrefillSetDefaults(le, i, ls);
            le.sets.push_back(ls);
        }
        checkpoint_.session.exercises.push_back(std::move(le));
    }
    hasActive_ = true;
    isRecovered_ = false;
    lastWholeSecFired_ = -1;
    SaveCheckpointNow();
    return true;
}

bool WorkoutService::StartEmptyWorkout() {
    if (hasActive_) return false;
    const WallClockTime t = NowUtc();
    ++idCounter_;
    checkpoint_ = ActiveSessionCheckpoint{};
    checkpoint_.session.id = MakeUniqueId("w");
    checkpoint_.session.title = "Quick Workout";
    checkpoint_.session.startEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
    checkpoint_.session.startTimeIso =
        t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : "";
    hasActive_ = true;
    isRecovered_ = false;
    lastWholeSecFired_ = -1;
    SaveCheckpointNow();
    return true;
}

void WorkoutService::SetPaused(bool paused) {
    if (!hasActive_ || checkpoint_.paused == paused) return;
    checkpoint_.paused = paused;
    SaveCheckpointNow();
}

void WorkoutService::SelectSlot(std::size_t exIdx, std::size_t setIdx) {
    if (!hasActive_) return;
    checkpoint_.activeExerciseIdx = exIdx;
    checkpoint_.activeSetIdx = setIdx;
    ClampActiveIndices();
}

bool WorkoutService::AddExerciseToSession(const std::string& exerciseId) {
    return InsertExerciseAfter(checkpoint_.session.exercises.size(), exerciseId);
}

bool WorkoutService::InsertExerciseAfter(std::size_t afterExIdx, const std::string& exerciseId) {
    if (!hasActive_ ||
        checkpoint_.session.exercises.size() >= WorkoutLimits::kMaxExercisesPerSession) {
        return false;
    }
    const ExerciseDef* def = FindExerciseById(exerciseId);
    if (def == nullptr) return false;
    LoggedExercise le{};
    le.exerciseId = def->id;
    le.titleSnapshot = def->title;
    le.type = def->type;
    LoggedSet ls{};
    PrefillSetDefaults(le, 0U, ls);
    le.sets.push_back(ls);
    const std::size_t insertPos = checkpoint_.session.exercises.empty()
                                      ? 0U
                                      : std::min(afterExIdx + 1U,
                                                 checkpoint_.session.exercises.size());
    checkpoint_.session.exercises.insert(
        checkpoint_.session.exercises.begin() + static_cast<std::ptrdiff_t>(insertPos),
        std::move(le));
    checkpoint_.activeExerciseIdx = insertPos;
    checkpoint_.activeSetIdx = 0U;
    SaveCheckpointNow();
    return true;
}

bool WorkoutService::RemoveExerciseFromSession(std::size_t exIdx) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    checkpoint_.session.exercises.erase(checkpoint_.session.exercises.begin() +
                                        static_cast<std::ptrdiff_t>(exIdx));
    ClampActiveIndices();
    SaveCheckpointNow();
    return true;
}

bool WorkoutService::AddSet(std::size_t exIdx) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    LoggedExercise& ex = checkpoint_.session.exercises[exIdx];
    if (ex.sets.size() >= WorkoutLimits::kMaxSetsPerExercise) return false;
    LoggedSet ls{};
    PrefillSetDefaults(ex, ex.sets.size(), ls);
    ex.sets.push_back(ls);
    checkpoint_.activeExerciseIdx = exIdx;
    checkpoint_.activeSetIdx = ex.sets.size() - 1U;
    SaveCheckpointNow();
    return true;
}

bool WorkoutService::RemoveSet(std::size_t exIdx, std::size_t setIdx) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    auto& sets = checkpoint_.session.exercises[exIdx].sets;
    if (setIdx >= sets.size()) return false;
    sets.erase(sets.begin() + static_cast<std::ptrdiff_t>(setIdx));
    ClampActiveIndices();
    SaveCheckpointNow();
    return true;
}

bool WorkoutService::CycleSetType(std::size_t exIdx, std::size_t setIdx) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    auto& sets = checkpoint_.session.exercises[exIdx].sets;
    if (setIdx >= sets.size() || sets[setIdx].completed) return false;
    sets[setIdx].type =
        static_cast<SetType>((static_cast<uint8_t>(sets[setIdx].type) + 1U) % 4U);
    MarkCheckpointDebounced();
    return true;
}

bool WorkoutService::StepSetWeight(std::size_t exIdx, std::size_t setIdx, int steps,
                                   bool fineMode) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    auto& sets = checkpoint_.session.exercises[exIdx].sets;
    if (setIdx >= sets.size() || sets[setIdx].completed) return false;
    const int baseStepX10 =
        prefs_.useMetricUnits ? static_cast<int>(prefs_.weightStepKgX10)
                              : static_cast<int>(prefs_.weightStepLbX10);
    const int effStepX10 =
        fineMode ? std::max(5, baseStepX10 / 2) : (baseStepX10 * 1);
    sets[setIdx].weightG =
        StepWeightG(sets[setIdx].weightG, prefs_.useMetricUnits, steps * effStepX10);
    MarkCheckpointDebounced();
    return true;
}

bool WorkoutService::StepSetReps(std::size_t exIdx, std::size_t setIdx, int delta) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    auto& sets = checkpoint_.session.exercises[exIdx].sets;
    if (setIdx >= sets.size() || sets[setIdx].completed) return false;
    const int next = std::clamp<int>(static_cast<int>(sets[setIdx].reps) + delta, 0,
                                     static_cast<int>(WorkoutLimits::kMaxReps));
    sets[setIdx].reps = static_cast<uint16_t>(next);
    MarkCheckpointDebounced();
    return true;
}

namespace {

bool ExerciseHasCompletedPr(const LoggedExercise& exercise) {
    return std::any_of(exercise.sets.begin(), exercise.sets.end(), [](const LoggedSet& loggedSet) {
        return loggedSet.completed && loggedSet.type != SetType::Warmup && loggedSet.HasAnyPr();
    });
}

void FinalizeCompletedTimestamps(const WallClockTime& now, WorkoutSession& session) {
    if (now.hasWallClock) {
        session.endEpochSec = now.epochSecUtc;
        session.endTimeIso = FormatUtcIso8601(now.epochSecUtc);
        if (session.startEpochSec == 0U) {
            session.startEpochSec = (now.epochSecUtc > session.durationSec)
                                        ? (now.epochSecUtc - session.durationSec)
                                        : 0U;
            session.startTimeIso = FormatUtcIso8601(session.startEpochSec);
        }
        return;
    }
    if (session.endEpochSec == 0U) {
        session.endEpochSec = session.startEpochSec + session.durationSec;
        session.endTimeIso = FormatUtcIso8601(session.endEpochSec);
    }
}

void EvaluateCompletedSetPrs(const ExercisePr* historicalPr, LoggedExercise& exercise,
                             const std::size_t setIndex, LoggedSet& outSet) {
    ExercisePr running{};
    if (historicalPr != nullptr) {
        running = *historicalPr;
    }
    for (std::size_t otherIndex = 0U; otherIndex < exercise.sets.size(); ++otherIndex) {
        if (otherIndex != setIndex && exercise.sets[otherIndex].completed) {
            ApplySetToPr(exercise.type, exercise.sets[otherIndex], running);
        }
    }
    EvaluateSetPrs(exercise.type, outSet, running);
}

}  // namespace

bool WorkoutService::ToggleSetComplete(const std::size_t exIndex, const std::size_t setIndex) {
    if (!hasActive_ || exIndex >= checkpoint_.session.exercises.size()) {
        return false;
    }
    LoggedExercise& exercise = checkpoint_.session.exercises[exIndex];
    if (setIndex >= exercise.sets.size()) {
        return false;
    }
    LoggedSet& targetSet = exercise.sets[setIndex];
    targetSet.completed = !targetSet.completed;
    if (!targetSet.completed) {
        targetSet.isPrWeight = targetSet.isPr1Rm = targetSet.isPrVolume = targetSet.isPrReps = false;
        SaveCheckpointNow();
        return true;
    }
    const WallClockTime now = NowUtc();
    targetSet.completedAtEpochSec = now.hasWallClock ? now.epochSecUtc : 0U;
    EvaluateCompletedSetPrs(FindPr(exercise.exerciseId), exercise, setIndex, targetSet);
    if (setIndex + 1U < exercise.sets.size() && !exercise.sets[setIndex + 1U].completed) {
        checkpoint_.activeSetIdx = setIndex + 1U;
    }
    if (prefs_.autoStartRest) {
        const uint32_t restSec =
            (exercise.restSeconds > 0U) ? exercise.restSeconds : prefs_.defaultRestSec;
        if (restSec > 0U) {
            StartRest(restSec);
        }
    }
    SaveCheckpointNow();
    return true;
}

void WorkoutService::StartRest(uint32_t seconds) {
    if (!hasActive_) return;
    const uint32_t clamped = std::min<uint32_t>(seconds, WorkoutLimits::kMaxRestSec);
    checkpoint_.restDurationMs = clamped * 1000U;
    checkpoint_.restRemainingMs = clamped * 1000U;
    checkpoint_.restActive = (clamped > 0U);
    checkpoint_.restPaused = false;
    lastWholeSecFired_ = -1;
    MarkCheckpointDebounced();
}

void WorkoutService::AddRestSeconds(int deltaSec) {
    if (!hasActive_) return;
    const int64_t next =
        static_cast<int64_t>(checkpoint_.restRemainingMs) + static_cast<int64_t>(deltaSec) * 1000LL;
    const uint32_t clamped = static_cast<uint32_t>(
        std::clamp<int64_t>(next, 0LL, static_cast<int64_t>(WorkoutLimits::kMaxRestSec) * 1000LL));
    checkpoint_.restRemainingMs = clamped;
    if (clamped > checkpoint_.restDurationMs) {
        checkpoint_.restDurationMs = clamped;
    }
    checkpoint_.restActive = (clamped > 0U);
    lastWholeSecFired_ = -1;  // Re-arm 3-2-1 countdown ticks cleanly.
    MarkCheckpointDebounced();
}

void WorkoutService::SkipRest() {
    if (!hasActive_) return;
    checkpoint_.restActive = false;
    checkpoint_.restPaused = false;
    checkpoint_.restRemainingMs = 0U;
    lastWholeSecFired_ = -1;
    // Deliberately emits NO completion beep when skipped.
    SaveCheckpointNow();
}

void WorkoutService::ToggleRestPaused() {
    if (!hasActive_ || !checkpoint_.restActive) return;
    checkpoint_.restPaused = !checkpoint_.restPaused;
    SaveCheckpointNow();
}

void WorkoutService::Tick(uint64_t dtMs) {
    if (!hasActive_ || dtMs == 0U) return;

    if (debounceDirty_) {
        if (dtMs >= debounceLeftMs_) {
            SaveCheckpointNow();
        } else {
            debounceLeftMs_ -= static_cast<uint32_t>(dtMs);
        }
    }

    if (checkpoint_.paused) {
        return;
    }
    checkpoint_.elapsedAccumMs += dtMs;

    if (!checkpoint_.restActive || checkpoint_.restPaused || checkpoint_.restRemainingMs == 0U) {
        return;
    }
    if (dtMs >= checkpoint_.restRemainingMs) {
        checkpoint_.restRemainingMs = 0U;
        checkpoint_.restActive = false;
        checkpoint_.restPaused = false;
        lastWholeSecFired_ = 0;
        // Mutually exclusive: sleep jump across 3-2-1 -> 0 fires ONLY BeepDouble once.
        EmitSfx(platform::SfxKind::BeepDouble);
        SaveCheckpointNow();
        return;
    }
    checkpoint_.restRemainingMs -= static_cast<uint32_t>(dtMs);
    const int wholeSec = static_cast<int>((checkpoint_.restRemainingMs + 999U) / 1000U);
    if (wholeSec >= 1 && wholeSec <= 3 && wholeSec != lastWholeSecFired_) {
        lastWholeSecFired_ = wholeSec;
        EmitSfx(platform::SfxKind::BeepShort);
    }
}

bool WorkoutService::FinishSession(WorkoutSession& outSaved,
                                   std::vector<std::string>& outPrSummaries) {
    outSaved = WorkoutSession{};
    outPrSummaries.clear();
    if (!hasActive_) return false;

    const WallClockTime now = NowUtc();
    WorkoutSession done = checkpoint_.session;
    done.durationSec = static_cast<uint32_t>(checkpoint_.elapsedAccumMs / 1000ULL);
    FinalizeCompletedTimestamps(now, done);

    for (const LoggedExercise& exercise : done.exercises) {
        if (ExerciseHasCompletedPr(exercise)) {
            outPrSummaries.push_back(exercise.titleSnapshot);
        }
    }

    // Strict crash-safe commit order:
    // 1. Write immutable sessions/<short>.json FIRST (abort preserving active checkpoint on fail).
    std::string fileName;
    const auto err = store_.SaveSessionFile(done, fileName);
    if (err != platform::StorageError::Ok) {
        saveFailed_ = true;
        hasUnsaved_ = true;
        return false;
    }
    // 2. Delete active_session.json next.
    store_.ClearCheckpoint();
    // 3. Update history_index.bin & pr_cache.json last (rebuildable on boot if interrupted here).
    history_.insert(history_.begin(), WorkoutStore::SummarizeSession(done, fileName));
    std::sort(history_.begin(), history_.end(), [](const auto& a, const auto& b) {
        return a.startEpochSec > b.startEpochSec;
    });
    WorkoutStore::ApplySessionToPrMap(done, prs_);
    store_.SaveHistoryIndex(history_);
    store_.SavePrCache(prs_);

    outSaved = std::move(done);
    checkpoint_ = ActiveSessionCheckpoint{};
    hasActive_ = false;
    isRecovered_ = false;
    hasUnsaved_ = false;
    saveFailed_ = false;
    debounceDirty_ = false;
    debounceLeftMs_ = 0U;
    lastWholeSecFired_ = -1;
    RefreshStorageWarnings();
    EmitSfx(platform::SfxKind::ChimeComplete);
    return true;
}

bool WorkoutService::DiscardSession() {
    if (!hasActive_) return false;
    store_.ClearCheckpoint();
    checkpoint_ = ActiveSessionCheckpoint{};
    hasActive_ = false;
    isRecovered_ = false;
    hasUnsaved_ = false;
    saveFailed_ = false;
    debounceDirty_ = false;
    debounceLeftMs_ = 0U;
    lastWholeSecFired_ = -1;
    return true;
}

std::string WorkoutService::RestCountdownText() const {
    const uint32_t sec = (checkpoint_.restRemainingMs + 999U) / 1000U;
    return FormatClockMmSs(sec);
}

std::string WorkoutService::RestTimerBarText() const {
    if (!IsRestActive()) {
        return {};
    }
    return "R " + RestCountdownText();
}

std::string WorkoutService::ElapsedClockText() const {
    return FormatClockMmSs(static_cast<uint32_t>(checkpoint_.elapsedAccumMs / 1000ULL));
}

std::string WorkoutService::ElapsedClockHhMmSs() const {
    return FormatClockHhMmSs(static_cast<uint32_t>(checkpoint_.elapsedAccumMs / 1000ULL));
}

ImportReport WorkoutService::ImportBackup(WorkoutTransferService& transfer,
                                          const std::string& relPath) {
    ImportReport report = transfer.ImportFromFile(relPath, exercises_, routines_, history_, prs_);
    RefreshStorageWarnings();
    return report;
}

}  // namespace player::core
