#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "domain/workout/WorkoutTypes.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "platform/SfxTypes.hpp"

namespace player::core {

// Pure platform-agnostic Workout orchestrator (zero LVGL/SDL/Win32/exceptions).
// Drives monotonic rest timer, debounced crash-safe checkpoints, PR tracking, and SFX callbacks.
class WorkoutService {
public:
    static constexpr uint32_t kCheckpointDebounceMs = 1500U;

    using SfxCallback = std::function<void(platform::SfxKind)>;

    WorkoutService(WorkoutStore& store, WallClockFn wallClock, SfxCallback onPlaySfx = {});

    void Init();
    void SetPrefs(const WorkoutPrefs& prefs) { prefs_ = prefs; }
    const WorkoutPrefs& Prefs() const { return prefs_; }

    // Catalog queries
    const std::vector<ExerciseDef>& Exercises() const { return exercises_; }
    const ExerciseDef* FindExerciseById(const std::string& id) const;
    std::vector<std::string> PrimaryMuscles() const;
    std::vector<const ExerciseDef*> QueryExercises(bool byMuscle,
                                                   const std::string& primaryFilter) const;
    std::vector<const ExerciseDef*> QueryExercisesByBodyPart(BodyPart bp) const;
    std::size_t CountExercisesByBodyPart(BodyPart bp) const;

    // Routine CRUD (increments version + updatedAtUtc on every edit; rolls back on write fail)
    const std::vector<Routine>& Routines() const { return routines_; }
    const Routine* FindRoutineById(const std::string& id) const;
    std::string SuggestRoutineName(const std::string& tagPrefix) const;
    std::string CreateRoutine(const std::string& tagPrefix);
    std::string SaveNewRoutineDraft(const Routine& draft);
    std::string SaveSessionAsRoutine(const WorkoutSession& session);
    std::string DuplicateRoutine(const std::string& routineId);
    bool DeleteRoutine(const std::string& routineId);
    bool SaveRoutine(const Routine& updated);

    // History, calendar, weekly streak & PR queries
    const std::vector<HistorySummaryEntry>& History() const { return history_; }
    const std::map<std::string, ExercisePr>& PrMap() const { return prs_; }
    const ExercisePr* FindPr(const std::string& exerciseId) const;
    bool LoadSessionDetail(const HistorySummaryEntry& entry, WorkoutSession& out) const;
    bool DeleteSession(const std::string& sessionId);
    std::string LastSessionHint(const std::string& exerciseId) const;
    uint32_t ComputeWeeklyStreak(int16_t tzOffsetMin = 0) const;
    uint32_t CompletedDaysInMonth(int year, unsigned month, int16_t tzOffsetMin = 0) const;
    uint32_t WorkoutsThisWeek(int16_t tzOffsetMin = 0) const;
    WallClockTime CurrentWallClock() const { return NowUtc(); }

    // Session lifecycle
    bool HasActiveSession() const { return hasActive_; }
    bool IsRecoveredSession() const { return isRecovered_; }
    const ActiveSessionCheckpoint& Active() const { return checkpoint_; }
    bool HasUnsavedChanges() const { return hasUnsaved_; }
    bool SaveFailed() const { return saveFailed_; }
    bool IsFlashWarning() const { return flashWarning_; }
    bool IsSessionCountWarning() const {
        return history_.size() >= WorkoutLimits::kWarnStoredSessions;
    }
    bool CorruptCheckpointQuarantined() const { return corruptCheckpointQuarantined_; }
    void DismissCorruptNotice() { corruptCheckpointQuarantined_ = false; }
    void RefreshStorageWarnings();

    bool StartFromRoutine(const std::string& routineId);
    bool StartEmptyWorkout();
    void SetPaused(bool paused);
    void SelectSlot(std::size_t exIdx, std::size_t setIdx);
    // Session-only runtime edits (never mutate source routine template).
    bool AddExerciseToSession(const std::string& exerciseId);
    bool InsertExerciseAfter(std::size_t afterExIdx, const std::string& exerciseId);
    bool RemoveExerciseFromSession(std::size_t exIdx);
    bool AddSet(std::size_t exIdx);
    bool RemoveSet(std::size_t exIdx, std::size_t setIdx);
    bool CycleSetType(std::size_t exIdx, std::size_t setIdx);
    bool StepSetWeight(std::size_t exIdx, std::size_t setIdx, int steps, bool fineMode);
    bool StepSetReps(std::size_t exIdx, std::size_t setIdx, int delta);
    bool ToggleSetComplete(std::size_t exIdx, std::size_t setIdx);

    bool FinishSession(WorkoutSession& outSaved, std::vector<std::string>& outPrSummaries);
    bool DiscardSession();

    // Non-blocking monotonic timer (caller passes dtMs only while device is powered on).
    void Tick(uint64_t dtMs);
    void FlushCheckpoint();

    // Rest timer API & live readouts
    void StartRest(uint32_t seconds);
    void AddRestSeconds(int deltaSec);
    void SkipRest();
    void ToggleRestPaused();
    bool IsRestActive() const { return hasActive_ && checkpoint_.restActive && checkpoint_.restRemainingMs > 0U; }
    bool IsRestPaused() const { return checkpoint_.restPaused; }
    uint32_t RestRemainingMs() const { return checkpoint_.restRemainingMs; }
    uint32_t RestDurationMs() const { return checkpoint_.restDurationMs; }
    std::string RestTimerBarText() const;
    std::string RestCountdownText() const;
    std::string ElapsedClockText() const;
    std::string ElapsedClockHhMmSs() const;

    // Import helper (delegates to WorkoutTransferService using owned live vectors).
    ImportReport ImportBackup(WorkoutTransferService& transfer, const std::string& relPath);

    static std::string FormatClockMmSs(uint32_t totalSec);

private:
    WallClockTime NowUtc() const;
    std::string MakeUniqueId(const char* prefix) const;
    void PrefillSetDefaults(const LoggedExercise& ex, std::size_t setIdx, LoggedSet& out) const;
    void SaveCheckpointNow();
    void MarkCheckpointDebounced();
    void EmitSfx(platform::SfxKind kind);
    void ClampActiveIndices();

    WorkoutStore& store_;
    WallClockFn wallClock_;
    SfxCallback onPlaySfx_;
    WorkoutPrefs prefs_{};

    std::vector<ExerciseDef> exercises_;
    std::vector<Routine> routines_;
    std::vector<HistorySummaryEntry> history_;
    std::map<std::string, ExercisePr> prs_;

    bool hasActive_ = false;
    bool isRecovered_ = false;
    bool corruptCheckpointQuarantined_ = false;
    ActiveSessionCheckpoint checkpoint_{};
    bool hasUnsaved_ = false;
    bool saveFailed_ = false;
    bool debounceDirty_ = false;
    uint32_t debounceLeftMs_ = 0U;
    bool flashWarning_ = false;
    int lastWholeSecFired_ = -1;
    uint32_t idCounter_ = 1U;
};

}  // namespace player::core
