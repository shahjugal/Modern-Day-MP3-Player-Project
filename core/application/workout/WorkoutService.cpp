#include "application/workout/WorkoutService.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {

WorkoutService::WorkoutService(WorkoutStore& store, WallClockFn wallClock, SfxCallback onPlaySfx)
    : store_(store), wallClock_(std::move(wallClock)), onPlaySfx_(std::move(onPlaySfx)) {}

WallClockTime WorkoutService::NowUtc() const {
    if (wallClock_) {
        return wallClock_();
    }
    return WallClockTime{false, 0U};
}

std::string WorkoutService::MakeUniqueId(const char* prefix) const {
    const WallClockTime t = NowUtc();
    const uint64_t stamp = t.hasWallClock ? t.epochSecUtc : 1767225600ULL;
    uint32_t salt = idCounter_;
    for (uint32_t attempt = 0U; attempt < 10000U; ++attempt) {
        const uint32_t h = Fnv1a32Str(std::string(prefix) + "|" + std::to_string(stamp) + "|" +
                                      std::to_string(salt + attempt));
        const std::string candidate = std::string(prefix) + "_" + FormatHex8(h);
        bool exists = (hasActive_ && checkpoint_.session.id == candidate);
        for (const auto& r : routines_) {
            if (r.id == candidate) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            for (const auto& e : history_) {
                if (candidate == e.id) {
                    exists = true;
                    break;
                }
            }
        }
        if (!exists) {
            return candidate;
        }
    }
    return std::string(prefix) + "_" + FormatHex8(Fnv1a32Str(std::to_string(salt)));
}

std::string WorkoutService::FormatClockMmSs(uint32_t totalSec) {
    const uint32_t mins = totalSec / 60U;
    const uint32_t secs = totalSec % 60U;
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u:%02u", static_cast<unsigned>(mins),
                  static_cast<unsigned>(secs));
    return buf;
}

void WorkoutService::Init() {
    store_.LoadOrSeedExercises(exercises_);
    store_.LoadOrSeedRoutines(routines_);
    bool rebuiltIdx = false;
    store_.LoadHistoryIndex(history_, rebuiltIdx);
    bool rebuiltPr = false;
    store_.LoadPrCache(prs_, rebuiltPr, history_);

    bool hasCp = false;
    bool quar = false;
    store_.LoadCheckpoint(checkpoint_, hasCp, quar);
    corruptCheckpointQuarantined_ = quar;
    hasActive_ = hasCp;
    isRecovered_ = hasCp;
    if (hasCp) {
        // Auto-clear stale checkpoint whose session was already committed to sessions/*.json.
        for (const auto& h : history_) {
            if (checkpoint_.session.id == h.id) {
                store_.ClearCheckpoint();
                checkpoint_ = ActiveSessionCheckpoint{};
                hasActive_ = false;
                isRecovered_ = false;
                break;
            }
        }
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
    uint64_t used = 0U, total = 0U;
    flashWarning_ = store_.IsFlashNearFull(used, total);
}

const ExerciseDef* WorkoutService::FindExerciseById(const std::string& id) const {
    for (const auto& ex : exercises_) {
        if (ex.id == id) return &ex;
    }
    return nullptr;
}

std::vector<std::string> WorkoutService::PrimaryMuscles() const {
    std::set<std::string> uniq;
    for (const auto& ex : exercises_) {
        if (!ex.primaryMuscle.empty()) uniq.insert(ex.primaryMuscle);
    }
    return std::vector<std::string>(uniq.begin(), uniq.end());
}

std::vector<const ExerciseDef*> WorkoutService::QueryExercises(
    bool byMuscle, const std::string& primaryFilter) const {
    std::vector<const ExerciseDef*> list;
    for (const auto& ex : exercises_) {
        if (!primaryFilter.empty() && ex.primaryMuscle != primaryFilter) continue;
        list.push_back(&ex);
    }
    std::sort(list.begin(), list.end(), [byMuscle](const ExerciseDef* a, const ExerciseDef* b) {
        if (byMuscle && a->primaryMuscle != b->primaryMuscle) {
            return a->primaryMuscle < b->primaryMuscle;
        }
        return ToLowerAsciiWorkout(a->title) < ToLowerAsciiWorkout(b->title);
    });
    return list;
}

std::vector<const ExerciseDef*> WorkoutService::QueryExercisesByBodyPart(BodyPart bp) const {
    std::vector<const ExerciseDef*> list;
    for (const auto& ex : exercises_) {
        if (MapMuscleToBodyPart(ex.primaryMuscle) == bp) {
            list.push_back(&ex);
        }
    }
    std::sort(list.begin(), list.end(), [](const ExerciseDef* a, const ExerciseDef* b) {
        if (a->primaryMuscle != b->primaryMuscle) {
            return a->primaryMuscle < b->primaryMuscle;
        }
        return ToLowerAsciiWorkout(a->title) < ToLowerAsciiWorkout(b->title);
    });
    return list;
}

std::size_t WorkoutService::CountExercisesByBodyPart(BodyPart bp) const {
    std::size_t count = 0U;
    for (const auto& ex : exercises_) {
        if (MapMuscleToBodyPart(ex.primaryMuscle) == bp) {
            ++count;
        }
    }
    return count;
}

const Routine* WorkoutService::FindRoutineById(const std::string& id) const {
    for (const auto& r : routines_) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

std::string WorkoutService::SuggestRoutineName(const std::string& tagPrefix) const {
    const std::string base = tagPrefix.empty() ? "Routine" : tagPrefix;
    for (int num = 1; num < 1000; ++num) {
        const std::string title = base + " " + std::to_string(num);
        bool exists = false;
        for (const auto& r : routines_) {
            if (ToLowerAsciiWorkout(r.title) == ToLowerAsciiWorkout(title)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            return title;
        }
    }
    return base;
}

std::string WorkoutService::CreateRoutine(const std::string& tagPrefix) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime t = NowUtc();
    ++idCounter_;
    Routine r{};
    r.id = MakeUniqueId("r");
    r.title = SuggestRoutineName(tagPrefix);
    r.version = 1U;
    r.updatedAtEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
    r.updatedAtIso = t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : "";
    auto next = routines_;
    next.push_back(r);
    if (store_.SaveRoutines(next) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(next);
    return r.id;
}

std::string WorkoutService::SaveNewRoutineDraft(const Routine& draft) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime t = NowUtc();
    ++idCounter_;
    Routine r = draft;
    r.id = MakeUniqueId("r");
    if (r.title.empty()) {
        r.title = SuggestRoutineName("Routine");
    }
    r.version = 1U;
    r.updatedAtEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
    r.updatedAtIso = t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : "";
    if (r.exercises.size() > WorkoutLimits::kMaxExercisesPerSession) {
        r.exercises.resize(WorkoutLimits::kMaxExercisesPerSession);
    }
    for (auto& ex : r.exercises) {
        if (ex.sets.size() > WorkoutLimits::kMaxSetsPerExercise) {
            ex.sets.resize(WorkoutLimits::kMaxSetsPerExercise);
        }
    }
    auto next = routines_;
    next.push_back(r);
    if (store_.SaveRoutines(next) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(next);
    return r.id;
}

std::string WorkoutService::SaveSessionAsRoutine(const WorkoutSession& session) {
    if (routines_.size() >= WorkoutLimits::kMaxRoutines || session.exercises.empty()) {
        return {};
    }
    Routine draft{};
    const std::string baseTitle = session.title.empty() ? "Routine" : session.title;
    bool exactTaken = false;
    for (const auto& r : routines_) {
        if (ToLowerAsciiWorkout(r.title) == ToLowerAsciiWorkout(baseTitle)) {
            exactTaken = true;
            break;
        }
    }
    draft.title = exactTaken ? SuggestRoutineName(baseTitle) : baseTitle;
    for (const auto& le : session.exercises) {
        if (draft.exercises.size() >= WorkoutLimits::kMaxExercisesPerSession) {
            break;
        }
        RoutineExercise re{};
        re.exerciseId = le.exerciseId;
        re.titleSnapshot = le.titleSnapshot;
        re.restSeconds = le.restSeconds;
        for (const auto& ls : le.sets) {
            if (!ls.completed || re.sets.size() >= WorkoutLimits::kMaxSetsPerExercise) {
                continue;
            }
            RoutineSetTemplate tmpl{};
            tmpl.type = ls.type;
            tmpl.targetReps = ls.reps;
            tmpl.targetWeightG = std::max<int32_t>(0, ls.weightG);
            re.sets.push_back(tmpl);
        }
        if (!re.sets.empty()) {
            draft.exercises.push_back(std::move(re));
        }
    }
    if (draft.exercises.empty()) {
        return {};
    }
    return SaveNewRoutineDraft(draft);
}

std::string WorkoutService::DuplicateRoutine(const std::string& routineId) {
    const Routine* src = FindRoutineById(routineId);
    if (src == nullptr || routines_.size() >= WorkoutLimits::kMaxRoutines) {
        return {};
    }
    const WallClockTime t = NowUtc();
    ++idCounter_;
    Routine copy = *src;
    copy.id = MakeUniqueId("r");
    copy.title = SuggestRoutineName(src->title + " Copy");
    copy.version = 1U;
    copy.updatedAtEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
    copy.updatedAtIso = t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : "";
    auto next = routines_;
    next.push_back(copy);
    if (store_.SaveRoutines(next) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return {};
    }
    saveFailed_ = false;
    routines_ = std::move(next);
    return copy.id;
}

bool WorkoutService::DeleteRoutine(const std::string& routineId) {
    auto next = routines_;
    const auto it = std::find_if(next.begin(), next.end(),
                                 [&](const Routine& r) { return r.id == routineId; });
    if (it == next.end()) return false;
    next.erase(it);
    if (store_.SaveRoutines(next) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return false;
    }
    saveFailed_ = false;
    routines_ = std::move(next);
    return true;
}

bool WorkoutService::SaveRoutine(const Routine& updated) {
    auto next = routines_;
    auto it = std::find_if(next.begin(), next.end(),
                           [&](const Routine& r) { return r.id == updated.id; });
    if (it == next.end()) return false;
    const WallClockTime t = NowUtc();
    const uint32_t nextVer = it->version + 1U;
    *it = updated;
    it->version = nextVer;
    it->updatedAtEpochSec = t.hasWallClock ? t.epochSecUtc : it->updatedAtEpochSec;
    it->updatedAtIso =
        t.hasWallClock ? FormatUtcIso8601(t.epochSecUtc) : it->updatedAtIso;
    if (store_.SaveRoutines(next) != platform::StorageError::Ok) {
        saveFailed_ = true;
        return false;
    }
    saveFailed_ = false;
    routines_ = std::move(next);
    return true;
}

const ExercisePr* WorkoutService::FindPr(const std::string& exerciseId) const {
    const auto it = prs_.find(exerciseId);
    return (it == prs_.end()) ? nullptr : &it->second;
}

bool WorkoutService::LoadSessionDetail(const HistorySummaryEntry& entry,
                                       WorkoutSession& out) const {
    return store_.LoadSessionByFileName(entry.fileName, out) == platform::StorageError::Ok;
}

bool WorkoutService::DeleteSession(const std::string& sessionId) {
    auto it = std::find_if(history_.begin(), history_.end(),
                           [&](const HistorySummaryEntry& e) { return sessionId == e.id; });
    if (it == history_.end()) {
        return false;
    }
    const std::string fileName = it->fileName;
    const auto rmErr = store_.DeleteSessionFile(fileName);
    if (rmErr != platform::StorageError::Ok && rmErr != platform::StorageError::NotFound) {
        saveFailed_ = true;
        return false;
    }
    if (hasActive_ && checkpoint_.session.id == sessionId) {
        DiscardSession();
    }
    std::vector<HistorySummaryEntry> nextIdx;
    std::map<std::string, ExercisePr> nextPrs;
    const auto rbErr = store_.RebuildIndexAndPrs(nextIdx, nextPrs);
    if (rbErr == platform::StorageError::Ok) {
        history_ = std::move(nextIdx);
        prs_ = std::move(nextPrs);
        saveFailed_ = false;
    } else {
        // Disk caches were invalidated inside RebuildIndexAndPrs so deleted data cannot resurrect.
        // Update live memory safely when the file is already gone, and latch saveFailed_.
        history_.erase(it);
        prs_.clear();
        std::vector<HistorySummaryEntry> chron = history_;
        std::sort(chron.begin(), chron.end(), [](const auto& a, const auto& b) {
            return a.startEpochSec < b.startEpochSec;
        });
        for (const auto& entry : chron) {
            WorkoutSession s{};
            if (store_.LoadSessionByFileName(entry.fileName, s) == platform::StorageError::Ok) {
                WorkoutStore::ApplySessionToPrMap(s, prs_);
            }
        }
        saveFailed_ = true;
    }
    RefreshStorageWarnings();
    return true;
}

uint32_t WorkoutService::ComputeWeeklyStreak(int16_t tzOffsetMin) const {
    const WallClockTime now = NowUtc();
    if (!now.hasWallClock || now.epochSecUtc == 0U) {
        return 0U;
    }
    const int64_t curWeekMon = IsoMondayEpochDay(LocalEpochDay(now.epochSecUtc, tzOffsetMin));
    std::set<int64_t> activeWeeks;
    for (const auto& e : history_) {
        if (e.startEpochSec == 0U) {
            continue;
        }
        const int64_t wk = IsoMondayEpochDay(LocalEpochDay(e.startEpochSec, tzOffsetMin));
        if (wk <= curWeekMon) {
            activeWeeks.insert(wk);
        }
    }
    if (activeWeeks.empty()) {
        return 0U;
    }
    int64_t probe = curWeekMon;
    // Hevy behavior: if current week has 0 workouts yet, preserve streak ending last week.
    if (activeWeeks.find(probe) == activeWeeks.end()) {
        probe -= 7LL;
    }
    uint32_t streak = 0U;
    while (activeWeeks.find(probe) != activeWeeks.end()) {
        ++streak;
        probe -= 7LL;
    }
    return streak;
}

uint32_t WorkoutService::CompletedDaysInMonth(int year, unsigned month, int16_t tzOffsetMin) const {
    if (month < 1U || month > 12U) {
        return 0U;
    }
    uint32_t mask = 0U;
    for (const auto& e : history_) {
        if (e.startEpochSec == 0U) {
            continue;
        }
        const int64_t localDay = LocalEpochDay(e.startEpochSec, tzOffsetMin);
        int y = 0;
        unsigned m = 0U, d = 0U;
        CivilFromDays(localDay, y, m, d);
        if (y == year && m == month && d >= 1U && d <= 31U) {
            mask |= (1U << (d - 1U));
        }
    }
    return mask;
}

uint32_t WorkoutService::WorkoutsThisWeek(int16_t tzOffsetMin) const {
    const WallClockTime now = NowUtc();
    if (!now.hasWallClock || now.epochSecUtc == 0U) {
        return 0U;
    }
    const int64_t curWeekMon = IsoMondayEpochDay(LocalEpochDay(now.epochSecUtc, tzOffsetMin));
    uint32_t count = 0U;
    for (const auto& e : history_) {
        if (e.startEpochSec == 0U) {
            continue;
        }
        if (IsoMondayEpochDay(LocalEpochDay(e.startEpochSec, tzOffsetMin)) == curWeekMon) {
            ++count;
        }
    }
    return count;
}

std::string WorkoutService::LastSessionHint(const std::string& exerciseId) const {
    const ExerciseDef* def = FindExerciseById(exerciseId);
    const ExercisePr* pr = FindPr(exerciseId);
    if (pr == nullptr || pr->lastSessionSets.empty()) {
        return "Last: No prior data";
    }
    const LoggedSet* best = &pr->lastSessionSets.back();
    for (const auto& s : pr->lastSessionSets) {
        if (s.type != SetType::Warmup) best = &s;
    }
    const ExerciseType type = (def != nullptr) ? def->type : ExerciseType::WeightReps;
    return "Last: " + FormatWeight(best->weightG, prefs_.useMetricUnits, type) + " x " +
           std::to_string(best->reps);
}

void WorkoutService::PrefillSetDefaults(const LoggedExercise& ex, std::size_t setIdx,
                                        LoggedSet& out) const {
    // Preserve explicit template targets (weightG > 0 or reps > 0) instead of clobbering them.
    const bool needWeight = (out.weightG <= 0);
    const bool needReps = (out.reps == 0U);
    if (!needWeight && !needReps) {
        return;
    }
    // Priority 1: previous set of same exercise in the active session.
    if (setIdx > 0U && setIdx <= ex.sets.size()) {
        const LoggedSet& prev = ex.sets[setIdx - 1U];
        if (needWeight) out.weightG = prev.weightG;
        if (needReps) out.reps = prev.reps;
        return;
    }
    // Priority 2: matching set index (or last working set) from most recent completed session.
    const ExercisePr* pr = FindPr(ex.exerciseId);
    if (pr != nullptr && !pr->lastSessionSets.empty()) {
        const std::size_t idx = std::min(setIdx, pr->lastSessionSets.size() - 1U);
        if (needWeight) out.weightG = pr->lastSessionSets[idx].weightG;
        if (needReps) out.reps = pr->lastSessionSets[idx].reps;
        return;
    }
    // Priority 3: sensible default 8 reps when unconstrained.
    if (out.reps == 0U) {
        out.reps = 8U;
    }
}

void WorkoutService::SaveCheckpointNow() {
    if (!hasActive_) return;
    debounceDirty_ = false;
    debounceLeftMs_ = 0U;
    const auto err = store_.SaveCheckpoint(checkpoint_);
    saveFailed_ = (err != platform::StorageError::Ok);
    hasUnsaved_ = saveFailed_;
}

void WorkoutService::MarkCheckpointDebounced() {
    if (!hasActive_) return;
    hasUnsaved_ = true;
    debounceDirty_ = true;
    debounceLeftMs_ = kCheckpointDebounceMs;
}

void WorkoutService::FlushCheckpoint() {
    if (hasActive_ && (debounceDirty_ || hasUnsaved_)) {
        SaveCheckpointNow();
    }
}

void WorkoutService::EmitSfx(platform::SfxKind kind) {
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
    const auto& sets = checkpoint_.session.exercises[checkpoint_.activeExerciseIdx].sets;
    checkpoint_.activeSetIdx =
        sets.empty() ? 0U : std::min(checkpoint_.activeSetIdx, sets.size() - 1U);
}

}  // namespace player::core
