#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "WindowsInternalStorage.hpp"
#include "WindowsRemovableStorage.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
namespace {

namespace fs = std::filesystem;

class TempDirGuard {
public:
    TempDirGuard() {
        static uint64_t seq = 0U;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("mp_wk_svc_test_" + std::to_string(stamp) + "_" + std::to_string(++seq));
        fs::create_directories(path_);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    const fs::path& Path() const { return path_; }

private:
    fs::path path_;
};

std::vector<uint8_t> ToBytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

std::string FromBytes(const std::vector<uint8_t>& b) {
    return std::string(b.begin(), b.end());
}

TEST(WorkoutServiceTest, FirstBootSeedCorruptQuarantineAndRoutineVersioning) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    uint64_t epoch = 1798000000ULL;
    WallClockFn clk = [&]() { return WallClockTime{true, epoch}; };

    WorkoutStore store(internal);
    WorkoutService svc(store, clk);
    svc.Init();
    EXPECT_GE(svc.Exercises().size(), 25U);
    EXPECT_EQ(svc.Routines().size(), 3U);
    EXPECT_TRUE(internal.Exists(WorkoutStore::kExercisesPath));
    EXPECT_TRUE(internal.Exists(WorkoutStore::kRoutinesPath));

    // Create, edit (version bump), duplicate, delete.
    const std::string newId = svc.CreateRoutine("Push");
    ASSERT_FALSE(newId.empty());
    Routine copy = *svc.FindRoutineById(newId);
    EXPECT_EQ(copy.version, 1U);
    copy.title = "Push Heavy";
    ASSERT_TRUE(svc.SaveRoutine(copy));
    EXPECT_EQ(svc.FindRoutineById(newId)->version, 2U);
    const std::string dupId = svc.DuplicateRoutine(newId);
    ASSERT_FALSE(dupId.empty());
    EXPECT_TRUE(svc.DeleteRoutine(dupId));

    // Corrupt routines.json must be quarantined (never silently overwritten).
    ASSERT_EQ(internal.WriteFileAtomic(WorkoutStore::kRoutinesPath, ToBytes("{corrupt")),
              platform::StorageError::Ok);
    WorkoutService svc2(store, clk);
    svc2.Init();
    EXPECT_TRUE(internal.Exists(std::string(WorkoutStore::kRoutinesPath) + ".corrupt"));
    EXPECT_EQ(svc2.Routines().size(), 3U);  // ROM defaults in memory.
}

TEST(WorkoutServiceTest, ActiveLoggingPrefillDebounceCrashRecoveryAndIndexRebuild) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    uint64_t epoch = 1798000000ULL;
    WallClockFn clk = [&]() { return WallClockTime{true, epoch}; };
    std::vector<platform::SfxKind> sfxLog;

    WorkoutStore store(internal);
    WorkoutService svc(store, clk, [&](platform::SfxKind k) { sfxLog.push_back(k); });
    svc.Init();

    ASSERT_TRUE(svc.StartFromRoutine("r_push"));
    EXPECT_TRUE(svc.HasActiveSession());
    // Session-only runtime add/remove must NOT alter Push routine template.
    const std::size_t origExCount = svc.FindRoutineById("r_push")->exercises.size();
    ASSERT_TRUE(svc.AddExerciseToSession("cable_crunch"));
    EXPECT_EQ(svc.Active().session.exercises.size(), origExCount + 1U);
    EXPECT_EQ(svc.FindRoutineById("r_push")->exercises.size(), origExCount);
    ASSERT_TRUE(svc.RemoveExerciseFromSession(origExCount));

    // Step weight (debounced!) -> UNSAVED until 1500 ms Tick or FlushCheckpoint().
    ASSERT_TRUE(svc.StepSetWeight(0U, 0U, 24, false));  // 0 -> 60 kg (24 * 2.5)
    EXPECT_TRUE(svc.HasUnsavedChanges());
    svc.Tick(500U);
    EXPECT_TRUE(svc.HasUnsavedChanges());
    svc.Tick(1100U);
    EXPECT_FALSE(svc.HasUnsavedChanges());

    // Complete set -> PR + auto-start rest.
    sfxLog.clear();
    ASSERT_TRUE(svc.ToggleSetComplete(0U, 0U));
    EXPECT_TRUE(svc.Active().session.exercises[0].sets[0].isPrWeight);
    EXPECT_TRUE(svc.IsRestActive());
    EXPECT_EQ(svc.RestTimerBarText(), "R 2:00");

    // Rest timer adjust + 3-2-1 BeepShort + exclusive BeepDouble.
    svc.AddRestSeconds(-116);  // 4 seconds left
    svc.Tick(1000U);           // 3s
    svc.Tick(1000U);           // 2s
    svc.Tick(1000U);           // 1s
    svc.Tick(1000U);           // 0s -> BeepDouble
    ASSERT_EQ(sfxLog.size(), 4U);
    EXPECT_EQ(sfxLog[0], platform::SfxKind::BeepShort);
    EXPECT_EQ(sfxLog[1], platform::SfxKind::BeepShort);
    EXPECT_EQ(sfxLog[2], platform::SfxKind::BeepShort);
    EXPECT_EQ(sfxLog[3], platform::SfxKind::BeepDouble);

    // Sleep jump across 3-2-1 -> 0 emits ONLY BeepDouble (never also BeepShort).
    sfxLog.clear();
    svc.StartRest(10U);
    svc.Tick(12000U);
    ASSERT_EQ(sfxLog.size(), 1U);
    EXPECT_EQ(sfxLog[0], platform::SfxKind::BeepDouble);

    // SkipRest emits NO beep.
    sfxLog.clear();
    svc.StartRest(30U);
    svc.SkipRest();
    EXPECT_TRUE(sfxLog.empty());

    // Crash recovery: re-open fresh WorkoutService -> restores exact logged set!
    WorkoutService recovered(store, clk);
    recovered.Init();
    EXPECT_TRUE(recovered.HasActiveSession());
    EXPECT_TRUE(recovered.IsRecoveredSession());
    EXPECT_EQ(recovered.Active().session.exercises[0].sets[0].weightG, 60000);
    EXPECT_TRUE(recovered.Active().session.exercises[0].sets[0].completed);

    // Finish session -> saves immutable file + clears checkpoint + ChimeComplete.
    WorkoutSession saved{};
    std::vector<std::string> prs;
    epoch += 600U;
    ASSERT_TRUE(recovered.FinishSession(saved, prs));
    EXPECT_FALSE(recovered.HasActiveSession());
    EXPECT_FALSE(internal.Exists(WorkoutStore::kCheckpointPath));
    EXPECT_EQ(recovered.History().size(), 1U);
    EXPECT_FALSE(prs.empty());

    // Smart pre-fill on next session uses previous session's 60 kg!
    ASSERT_TRUE(recovered.StartFromRoutine("r_push"));
    EXPECT_EQ(recovered.Active().session.exercises[0].sets[0].weightG, 60000);
    EXPECT_NE(recovered.LastSessionHint("bench_press_barbell").find("60 kg"), std::string::npos);

    // Stale checkpoint whose ID already exists in history auto-clears on Init.
    ActiveSessionCheckpoint stale{};
    stale.session = saved;
    ASSERT_EQ(store.SaveCheckpoint(stale), platform::StorageError::Ok);
    WorkoutService staleCheck(store, clk);
    staleCheck.Init();
    EXPECT_FALSE(staleCheck.HasActiveSession());
    EXPECT_FALSE(internal.Exists(WorkoutStore::kCheckpointPath));

    // Corrupt history_index.bin + stray *.tmp file -> quarantined & rebuilt strictly from *.json!
    ASSERT_EQ(internal.WriteFileAtomic(WorkoutStore::kHistoryIndexPath, ToBytes("WIDXBAD")),
              platform::StorageError::Ok);
    ASSERT_EQ(internal.WriteFileAtomic(std::string(WorkoutStore::kSessionsDir) + "/orphan.tmp",
                                       ToBytes("{partial")),
              platform::StorageError::Ok);
    WorkoutService rebuilt(store, clk);
    rebuilt.Init();
    EXPECT_TRUE(internal.Exists(std::string(WorkoutStore::kHistoryIndexPath) + ".corrupt"));
    EXPECT_FALSE(internal.Exists(std::string(WorkoutStore::kSessionsDir) + "/orphan.tmp"));
    EXPECT_EQ(rebuilt.History().size(), 1U);
}

TEST(WorkoutServiceTest, StorageFaultsUnsavedStateAndCorruptCheckpointQuarantine) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal(tmp.Path() / "internal");
    platform::WindowsRemovableStorage sd(tmp.Path() / "sdcard");
    uint64_t epoch = 1798000000ULL;
    WallClockFn clk = [&]() { return WallClockTime{true, epoch}; };

    WorkoutStore store(internal);
    WorkoutTransferService transfer(store, sd);
    WorkoutService svc(store, clk);
    svc.Init();

    ASSERT_TRUE(svc.StartEmptyWorkout());
    ASSERT_TRUE(svc.AddExerciseToSession("bench_press_barbell"));

    // Internal storage full -> keeps live session in memory and latches UNSAVED.
    internal.SetSimulatedFull(true);
    ASSERT_TRUE(svc.ToggleSetComplete(0U, 0U));
    EXPECT_TRUE(svc.HasUnsavedChanges());
    EXPECT_TRUE(svc.HasActiveSession());
    WorkoutSession failSave{};
    std::vector<std::string> prs;
    EXPECT_FALSE(svc.FinishSession(failSave, prs));
    EXPECT_TRUE(svc.HasActiveSession());
    internal.SetSimulatedFull(false);

    // F5 (SD removed) mid-workout: Finish still succeeds on internal flash; export reports missing.
    sd.SetMounted(false);
    ASSERT_TRUE(svc.FinishSession(failSave, prs));
    auto expF5 = transfer.ExportJsonSync(epoch, svc.Exercises(), svc.Routines(), svc.History());
    EXPECT_FALSE(expF5.ok);
    EXPECT_EQ(expF5.error, platform::StorageError::NotPresent);

    // F6 (SD read-only): export fails, import succeeds.
    sd.SetMounted(true);
    ASSERT_EQ(sd.WriteFileAtomic("Workouts/Imports/ro_test.json",
                                 ToBytes(R"({"workouts":[{"title":"Imported","start_time":"2026-12-01T10:00:00Z","end_time":"2026-12-01T10:45:00Z","exercises":[]}]})")),
              platform::StorageError::Ok);
    sd.SetReadOnly(true);
    auto expF6 = transfer.ExportCsvSync(epoch, true, svc.History());
    EXPECT_FALSE(expF6.ok);
    EXPECT_EQ(expF6.error, platform::StorageError::ReadOnly);
    auto impF6 = svc.ImportBackup(transfer, "Workouts/Imports/ro_test.json");
    EXPECT_TRUE(impF6.ok);
    EXPECT_EQ(impF6.workoutsImported, 1U);
    sd.SetReadOnly(false);

    // F7 (SD full): export aborts cleanly leaving zero files in Exports.
    sd.SetSimulatedFull(true);
    auto expF7 = transfer.ExportJsonSync(epoch, svc.Exercises(), svc.Routines(), svc.History());
    EXPECT_FALSE(expF7.ok);
    EXPECT_EQ(expF7.error, platform::StorageError::StorageFull);
    sd.SetSimulatedFull(false);
    std::vector<platform::StorageEntry> expEntries;
    sd.ListDirectory(WorkoutTransferService::kExportsDir, expEntries);
    EXPECT_TRUE(expEntries.empty());

    // Abort mid-export leaves zero files behind.
    auto job = transfer.BeginExportJson(epoch, svc.Exercises(), svc.Routines(), svc.History());
    ASSERT_FALSE(job.done);
    transfer.AbortExport();
    sd.ListDirectory(WorkoutTransferService::kExportsDir, expEntries);
    EXPECT_TRUE(expEntries.empty());

    // Corrupt checkpoint quarantines cleanly even while internal storage is full.
    ASSERT_EQ(internal.WriteFileAtomic(WorkoutStore::kCheckpointPath, ToBytes("{broken")),
              platform::StorageError::Ok);
    internal.SetSimulatedFull(true);
    WorkoutService afterCorrupt(store, clk);
    afterCorrupt.Init();
    EXPECT_TRUE(afterCorrupt.CorruptCheckpointQuarantined());
    EXPECT_TRUE(internal.Exists(std::string(WorkoutStore::kCheckpointPath) + ".corrupt"));
    internal.SetSimulatedFull(false);
}

TEST(WorkoutServiceTest, Streaming500SessionExportReimportHevySchemasDedupeAndVersionRules) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage srcInternal(tmp.Path() / "src_int", 32ULL * 1024ULL * 1024ULL);
    platform::WindowsRemovableStorage sd(tmp.Path() / "sdcard", 64ULL * 1024ULL * 1024ULL);
    uint64_t epoch = 1767225600ULL;

    WorkoutStore srcStore(srcInternal);
    std::vector<ExerciseDef> exercises;
    std::vector<Routine> routines;
    srcStore.LoadOrSeedExercises(exercises);
    srcStore.LoadOrSeedRoutines(routines);
    std::vector<HistorySummaryEntry> history;
    std::map<std::string, ExercisePr> prs;

    // Seed 500 sessions (exceeds old 512 KB cap — proves streaming 2-pass 4 MB architecture!).
    for (int i = 0; i < 500; ++i) {
        WorkoutSession w{};
        w.id = "w_bulk_" + std::to_string(i);
        w.title = "Session " + std::to_string(i);
        w.startEpochSec = epoch + static_cast<uint64_t>(i) * 86400ULL;
        w.endEpochSec = w.startEpochSec + 2700U;
        w.durationSec = 2700U;
        w.startTimeIso = FormatUtcIso8601(w.startEpochSec);
        w.endTimeIso = FormatUtcIso8601(w.endEpochSec);
        LoggedExercise ex{};
        ex.exerciseId = "bench_press_barbell";
        ex.titleSnapshot = "Bench Press (Barbell)";
        ex.type = ExerciseType::WeightReps;
        for (int s = 0; s < 4; ++s) {
            ex.sets.push_back(LoggedSet{SetType::Normal, 60000 + i * 250, 8U, true});
        }
        w.exercises.push_back(ex);
        std::string fn;
        ASSERT_EQ(srcStore.SaveSessionFile(w, fn), platform::StorageError::Ok);
        history.push_back(WorkoutStore::SummarizeSession(w, fn));
    }
    ASSERT_EQ(srcStore.SaveHistoryIndex(history), platform::StorageError::Ok);

    WorkoutTransferService srcTransfer(srcStore, sd);
    const auto jRes = srcTransfer.ExportJsonSync(epoch + 500ULL * 86400ULL, exercises, routines,
                                                 history);
    ASSERT_TRUE(jRes.ok) << jRes.errorMessage;
    const auto cRes = srcTransfer.ExportCsvSync(epoch + 500ULL * 86400ULL, false, history);
    ASSERT_TRUE(cRes.ok) << cRes.errorMessage;

    // Verify exact 14-column imperial Hevy CSV header.
    std::vector<uint8_t> csvBytes;
    ASSERT_EQ(sd.ReadFile(cRes.outputPath, csvBytes, 4U * 1024U * 1024U),
              platform::StorageError::Ok);
    const std::string csvStr = FromBytes(csvBytes);
    EXPECT_EQ(csvStr.find("title,start_time,end_time,description,exercise_title,superset_id,"
                          "exercise_notes,set_index,set_type,weight_lbs,reps,distance_miles,"
                          "duration_seconds,rpe\n"),
              0U);

    // Import into a brand-new internal store -> all 500 imported; re-import -> 500 skipped dups!
    platform::WindowsInternalStorage dstInternal(tmp.Path() / "dst_int", 32ULL * 1024ULL * 1024ULL);
    WorkoutStore dstStore(dstInternal);
    WorkoutTransferService dstTransfer(dstStore, sd);
    WorkoutService dstSvc(dstStore, [&]() { return WallClockTime{true, epoch}; });
    dstSvc.Init();

    const auto r1 = dstSvc.ImportBackup(dstTransfer, jRes.outputPath);
    ASSERT_TRUE(r1.ok) << r1.errorMessage;
    EXPECT_EQ(r1.workoutsImported, 500U);
    EXPECT_EQ(dstSvc.History().size(), 500U);

    const auto r2 = dstSvc.ImportBackup(dstTransfer, jRes.outputPath);
    ASSERT_TRUE(r2.ok);
    EXPECT_EQ(r2.workoutsImported, 0U);
    EXPECT_EQ(r2.workoutsSkippedDup, 500U);
    EXPECT_EQ(r2.routinesSkippedOlder, 3U);

    // Routine version rules: bump local Push to v2, verify v1 import skips and v3 updates.
    Routine pushLocal = *dstSvc.FindRoutineById("r_push");
    pushLocal.title = "Push Local v2";
    ASSERT_TRUE(dstSvc.SaveRoutine(pushLocal));
    ASSERT_EQ(dstSvc.FindRoutineById("r_push")->version, 2U);

    ASSERT_EQ(sd.WriteFileAtomic("Workouts/Imports/v1.json",
                                 ToBytes(R"({"routines":[{"id":"r_push","title":"Old v1","version":1,"exercises":[]}]})")),
              platform::StorageError::Ok);
    const auto rv1 = dstSvc.ImportBackup(dstTransfer, "Workouts/Imports/v1.json");
    EXPECT_TRUE(rv1.ok);
    EXPECT_EQ(rv1.routinesSkippedOlder, 1U);
    EXPECT_EQ(dstSvc.FindRoutineById("r_push")->title, "Push Local v2");

    ASSERT_EQ(sd.WriteFileAtomic("Workouts/Imports/v3.json",
                                 ToBytes(R"({"routines":[{"id":"r_push","title":"New v3","version":3,"exercises":[]}]})")),
              platform::StorageError::Ok);
    const auto rv3 = dstSvc.ImportBackup(dstTransfer, "Workouts/Imports/v3.json");
    EXPECT_TRUE(rv3.ok);
    EXPECT_EQ(rv3.routinesUpdated, 1U);
    EXPECT_EQ(dstSvc.FindRoutineById("r_push")->title, "New v3");

    // Malformed import commits zero changes; raw Hevy assisted negative weight normalizes via abs().
    ASSERT_EQ(sd.WriteFileAtomic("Workouts/Imports/bad.json", ToBytes("{\"workouts\":[{")),
              platform::StorageError::Ok);
    EXPECT_FALSE(dstSvc.ImportBackup(dstTransfer, "Workouts/Imports/bad.json").ok);

    const std::string hevyRaw =
        R"json({"page":1,"page_count":1,"workouts":[{"id":"hevy-uuid-1234567890-abcdef1234567","title":"Hevy Pull","start_time":"2026-12-20T09:00:00Z","end_time":"2026-12-20T09:40:00Z","exercises":[{"exercise_template_id":"UUID-ASSIST","title":"Pull Up (Assisted)","sets":[{"index":0,"type":"normal","weight_kg":-15.0,"reps":10}]}]}]})json";
    ASSERT_EQ(sd.WriteFileAtomic("Workouts/Imports/hevy_raw.json", ToBytes(hevyRaw)),
              platform::StorageError::Ok);
    const auto rh = dstSvc.ImportBackup(dstTransfer, "Workouts/Imports/hevy_raw.json");
    ASSERT_TRUE(rh.ok) << rh.errorMessage;
    EXPECT_EQ(rh.workoutsImported, 1U);
    const auto& hist = dstSvc.History();
    const auto itHevy = std::find_if(hist.begin(), hist.end(), [](const HistorySummaryEntry& e) {
        return std::string(e.id) == "hevy-uuid-1234567890-abcdef1234567";
    });
    ASSERT_NE(itHevy, hist.end());
    WorkoutSession importedHevy{};
    ASSERT_TRUE(dstSvc.LoadSessionDetail(*itHevy, importedHevy));
    ASSERT_EQ(importedHevy.exercises.size(), 1U);
    EXPECT_EQ(importedHevy.exercises[0].exerciseId, "pull_up_assisted");  // Title fallback match!
    EXPECT_EQ(importedHevy.exercises[0].sets[0].weightG, 15000);          // abs(-15 kg)
}

TEST(WorkoutServiceTest, V4StreakCalendarTemplateWeightLockDeleteAndFlashFullSafety) {
    TempDirGuard tmp;
    platform::WindowsInternalStorage internal(tmp.Path() / "internal", 8ULL * 1024ULL * 1024ULL);
    uint64_t nowEpoch = static_cast<uint64_t>(DaysFromCivil(2026, 12U, 24U)) * 86400ULL + 12ULL * 3600ULL;
    auto clk = [&nowEpoch]() { return WallClockTime{true, nowEpoch}; };

    WorkoutStore store(internal);
    WorkoutService svc(store, clk);
    svc.Init();

    // 1. SaveNewRoutineDraft persists weight_kg and honors explicit per-set weights on sets 2+
    Routine draft{};
    draft.title = "Pyramid Test";
    RoutineExercise re{};
    re.exerciseId = "bench_press_barbell";
    re.titleSnapshot = "Bench Press (Barbell)";
    re.restSeconds = 90U;
    re.sets = {
        {SetType::Warmup, 10U, 40000},
        {SetType::Normal, 5U, 80000},
    };
    draft.exercises.push_back(re);
    const std::string rid = svc.SaveNewRoutineDraft(draft);
    ASSERT_FALSE(rid.empty());

    // Reload from disk to verify Hevy "weight_kg" JSON round-trip.
    WorkoutService reloaded(store, clk);
    reloaded.Init();
    const Routine* foundR = reloaded.FindRoutineById(rid);
    ASSERT_NE(foundR, nullptr);
    ASSERT_EQ(foundR->exercises.size(), 1U);
    ASSERT_EQ(foundR->exercises[0].sets.size(), 2U);
    EXPECT_EQ(foundR->exercises[0].sets[0].targetWeightG, 40000);
    EXPECT_EQ(foundR->exercises[0].sets[1].targetWeightG, 80000);
    EXPECT_EQ(foundR->exercises[0].sets[1].targetReps, 5U);

    // 2. StartFromRoutine preserves distinct template targets + overwrite guard blocks 2nd start!
    ASSERT_TRUE(reloaded.StartFromRoutine(rid));
    EXPECT_FALSE(reloaded.StartEmptyWorkout());
    EXPECT_FALSE(reloaded.StartFromRoutine("r_push"));
    EXPECT_EQ(reloaded.Active().session.exercises[0].sets[0].weightG, 40000);
    EXPECT_EQ(reloaded.Active().session.exercises[0].sets[1].weightG, 80000);
    EXPECT_EQ(reloaded.Active().session.exercises[0].sets[1].reps, 5U);

    // 3. InsertExerciseAfter inserts right after index 0
    ASSERT_TRUE(reloaded.InsertExerciseAfter(0U, "barbell_curl"));
    ASSERT_EQ(reloaded.Active().session.exercises.size(), 2U);
    EXPECT_EQ(reloaded.Active().session.exercises[1].exerciseId, "barbell_curl");
    EXPECT_EQ(reloaded.Active().activeExerciseIdx, 1U);

    // 4. Hevy lock guard: completed set rejects edits until unchecked!
    ASSERT_TRUE(reloaded.ToggleSetComplete(0U, 1U));
    EXPECT_FALSE(reloaded.CycleSetType(0U, 1U));
    EXPECT_FALSE(reloaded.StepSetWeight(0U, 1U, 1, false));
    EXPECT_FALSE(reloaded.StepSetReps(0U, 1U, 1));
    ASSERT_TRUE(reloaded.ToggleSetComplete(0U, 1U));  // Uncheck unlocks
    EXPECT_TRUE(reloaded.StepSetWeight(0U, 1U, 1, false));
    ASSERT_TRUE(reloaded.ToggleSetComplete(0U, 1U));

    // Finish session on Thu Dec 24, 2026
    WorkoutSession saved{};
    std::vector<std::string> prs;
    ASSERT_TRUE(reloaded.FinishSession(saved, prs));
    EXPECT_EQ(reloaded.ComputeWeeklyStreak(0), 1U);
    EXPECT_EQ(reloaded.WorkoutsThisWeek(0), 1U);
    EXPECT_NE(reloaded.CompletedDaysInMonth(2026, 12U, 0) & (1U << 23U), 0U);

    // Advancing to next Monday (Dec 28) preserves streak of 1 while current week has 0!
    nowEpoch = static_cast<uint64_t>(DaysFromCivil(2026, 12U, 28U)) * 86400ULL + 12ULL * 3600ULL;
    EXPECT_EQ(reloaded.ComputeWeeklyStreak(0), 1U);
    EXPECT_EQ(reloaded.WorkoutsThisWeek(0), 0U);
    // Missing the entire Dec 28..Jan 3 week resets streak to 0 on Jan 4!
    nowEpoch = static_cast<uint64_t>(DaysFromCivil(2027, 1U, 4U)) * 86400ULL + 12ULL * 3600ULL;
    EXPECT_EQ(reloaded.ComputeWeeklyStreak(0), 0U);

    // 5. SaveSessionAsRoutine copies completed sets & handles unique name
    const std::string savedRid = reloaded.SaveSessionAsRoutine(saved);
    ASSERT_FALSE(savedRid.empty());
    EXPECT_NE(savedRid, rid);

    // 6. Filename traversal rejected
    EXPECT_EQ(store.DeleteSessionFile("../settings.cfg"), platform::StorageError::InvalidPath);
    EXPECT_EQ(store.DeleteSessionFile("a/b.json"), platform::StorageError::InvalidPath);

    // 7. DeleteSession while internal flash is FULL invalidates caches so reboot NEVER resurrects ghost!
    internal.SetSimulatedFull(true);
    ASSERT_TRUE(reloaded.DeleteSession(saved.id));
    EXPECT_TRUE(reloaded.History().empty());
    EXPECT_EQ(reloaded.FindPr("bench_press_barbell"), nullptr);
    EXPECT_TRUE(reloaded.SaveFailed());
    internal.SetSimulatedFull(false);

    WorkoutService afterReboot(store, clk);
    afterReboot.Init();
    EXPECT_TRUE(afterReboot.History().empty());
    EXPECT_EQ(afterReboot.FindPr("bench_press_barbell"), nullptr);
}

}  // namespace
}  // namespace player::core
