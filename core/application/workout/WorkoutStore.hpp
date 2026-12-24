#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutTypes.hpp"
#include "platform/IInternalStorage.hpp"

namespace player::core {

// Two-tier internal-flash store (strictly uses IInternalStorage + atomic writes + RenameFile).
// Owns catalog/routine seeding, corrupt-file quarantine, LE + FNV-1a history index, and PR cache.
class WorkoutStore {
public:
    static constexpr const char* kBaseDir = "app_data/workout";
    static constexpr const char* kExercisesPath = "app_data/workout/exercises.json";
    static constexpr const char* kRoutinesPath = "app_data/workout/routines.json";
    static constexpr const char* kCheckpointPath = "app_data/workout/active_session.json";
    static constexpr const char* kSessionsDir = "app_data/workout/sessions";
    static constexpr const char* kHistoryIndexPath = "app_data/workout/history_index.bin";
    static constexpr const char* kPrCachePath = "app_data/workout/pr_cache.json";

    explicit WorkoutStore(platform::IInternalStorage& internal);

    platform::StorageError LoadOrSeedExercises(std::vector<ExerciseDef>& out);
    platform::StorageError SaveExercises(const std::vector<ExerciseDef>& exercises);

    platform::StorageError LoadOrSeedRoutines(std::vector<Routine>& out);
    platform::StorageError SaveRoutines(const std::vector<Routine>& routines);

    // Returns Ok (outHasCheckpoint=true/false) or IoError/TooLarge on unreadable file.
    platform::StorageError LoadCheckpoint(ActiveSessionCheckpoint& out, bool& outHasCheckpoint,
                                          bool& outQuarantinedCorrupt);
    platform::StorageError SaveCheckpoint(const ActiveSessionCheckpoint& cp);
    platform::StorageError ClearCheckpoint();

    std::string MakeSessionRelativePath(const WorkoutSession& session) const;
    platform::StorageError SaveSessionFile(const WorkoutSession& session, std::string& outFileName);
    platform::StorageError LoadSessionByFileName(const std::string& fileName,
                                                 WorkoutSession& out) const;
    // Validates filename strictly (no traversal, .json only) before deleting session file.
    platform::StorageError DeleteSessionFile(const std::string& fileName);
    void InvalidateDerivedCachesBestEffort();
    static bool IsValidSessionFileName(const std::string& fileName);

    platform::StorageError LoadHistoryIndex(std::vector<HistorySummaryEntry>& out,
                                            bool& outRebuilt);
    platform::StorageError SaveHistoryIndex(const std::vector<HistorySummaryEntry>& entries);

    platform::StorageError LoadPrCache(std::map<std::string, ExercisePr>& out, bool& outRebuilt,
                                       const std::vector<HistorySummaryEntry>& index);
    platform::StorageError SavePrCache(const std::map<std::string, ExercisePr>& prs);

    // Scans sessions/*.json strictly (ignoring *.tmp, *.corrupt, dotfiles), prunes stale *.tmp,
    // and rebuilds both history_index.bin and pr_cache.json from healthy sessions.
    platform::StorageError RebuildIndexAndPrs(std::vector<HistorySummaryEntry>& outIndex,
                                              std::map<std::string, ExercisePr>& outPrs);

    bool IsFlashNearFull(uint64_t& outUsedBytes, uint64_t& outTotalBytes) const;

    // Shared JSON codec helpers reused by WorkoutTransferService (zero duplication).
    static void SerializeExerciseJson(std::string& out, const ExerciseDef& ex);
    static void SerializeRoutineJson(std::string& out, const Routine& r);
    static void SerializeWorkoutJson(std::string& out, const WorkoutSession& s);
    static bool ParseExerciseObject(JsonPullReader& r, ExerciseDef& out);
    static bool ParseRoutineObject(JsonPullReader& r, Routine& out);
    static bool ParseWorkoutObject(JsonPullReader& r, WorkoutSession& out);
    static HistorySummaryEntry SummarizeSession(const WorkoutSession& s,
                                                const std::string& fileName);
    static void ApplySessionToPrMap(const WorkoutSession& s,
                                    std::map<std::string, ExercisePr>& prs);

private:
    void QuarantineBestEffort(const std::string& relPath);
    platform::StorageError WriteStringAtomic(const std::string& relPath, const std::string& text);

    platform::IInternalStorage& internal_;
};

}  // namespace player::core
