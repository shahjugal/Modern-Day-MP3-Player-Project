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

bool WorkoutService::ToggleSetComplete(std::size_t exIdx, std::size_t setIdx) {
    if (!hasActive_ || exIdx >= checkpoint_.session.exercises.size()) return false;
    LoggedExercise& ex = checkpoint_.session.exercises[exIdx];
    if (setIdx >= ex.sets.size()) return false;
    LoggedSet& st = ex.sets[setIdx];
    st.completed = !st.completed;
    if (st.completed) {
        const WallClockTime t = NowUtc();
        st.completedAtEpochSec = t.hasWallClock ? t.epochSecUtc : 0U;
        // Evaluate against prior historical PRs + earlier completed sets in THIS session.
        ExercisePr running{};
        if (const ExercisePr* hist = FindPr(ex.exerciseId)) {
            running = *hist;
        }
        for (std::size_t i = 0; i < ex.sets.size(); ++i) {
            if (i != setIdx && ex.sets[i].completed) {
                ApplySetToPr(ex.type, ex.sets[i], running);
            }
        }
        EvaluateSetPrs(ex.type, st, running);
        // Advance selection to next incomplete set if one exists.
        if (setIdx + 1U < ex.sets.size() && !ex.sets[setIdx + 1U].completed) {
            checkpoint_.activeSetIdx = setIdx + 1U;
        }
        if (prefs_.autoStartRest) {
            const uint32_t restSec =
                (ex.restSeconds > 0U) ? ex.restSeconds : prefs_.defaultRestSec;
            if (restSec > 0U) StartRest(restSec);
        }
    } else {
        st.isPrWeight = st.isPr1Rm = st.isPrVolume = st.isPrReps = false;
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

    const WallClockTime t = NowUtc();
    WorkoutSession done = checkpoint_.session;
    done.durationSec = static_cast<uint32_t>(checkpoint_.elapsedAccumMs / 1000ULL);
    if (t.hasWallClock) {
        done.endEpochSec = t.epochSecUtc;
        done.endTimeIso = FormatUtcIso8601(t.epochSecUtc);
        if (done.startEpochSec == 0U) {
            done.startEpochSec =
                (t.epochSecUtc > done.durationSec) ? (t.epochSecUtc - done.durationSec) : 0U;
            done.startTimeIso = FormatUtcIso8601(done.startEpochSec);
        }
    } else if (done.endEpochSec == 0U) {
        done.endEpochSec = done.startEpochSec + done.durationSec;
        done.endTimeIso = FormatUtcIso8601(done.endEpochSec);
    }

    for (const auto& ex : done.exercises) {
        bool anyPr = false;
        for (const auto& st : ex.sets) {
            if (st.completed && st.type != SetType::Warmup && st.HasAnyPr()) {
                anyPr = true;
                break;
            }
        }
        if (anyPr) outPrSummaries.push_back(ex.titleSnapshot);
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
