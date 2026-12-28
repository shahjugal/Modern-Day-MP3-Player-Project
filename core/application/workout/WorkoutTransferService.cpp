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

constexpr std::size_t kWriteChunkBytes = 4096U;

bool EndsWithJsonCi(const std::string& name) {
    const std::string low = ToLowerAsciiWorkout(name);
    return low.size() > 5U && low.compare(low.size() - 5U, 5U, ".json") == 0;
}

std::string MakeSlugId(const std::string& title) {
    std::string slug;
    slug.reserve(32U);
    for (char ch : title) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) != 0) {
            slug.push_back(static_cast<char>(std::tolower(u)));
        } else if (!slug.empty() && slug.back() != '_') {
            slug.push_back('_');
        }
        if (slug.size() >= 28U) break;
    }
    while (!slug.empty() && slug.back() == '_') slug.pop_back();
    return slug.empty() ? ("ex_" + FormatHex8(Fnv1a32Str(title))) : slug;
}

bool ValidateJsonStreamPass1(platform::IByteStream& stream, std::string& outErr) {
    uint64_t pos = 0U;
    if (stream.Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        outErr = "Failed rewinding import file";
        return false;
    }
    JsonPullReader r(stream, WorkoutLimits::kMaxBackupImportBytes);
    JsonToken tok = JsonToken::None;
    if (!r.NextValue(tok) || tok != JsonToken::ObjectStart) {
        outErr = (r.Error() == JsonError::TooLarge) ? "Import file exceeds 4 MB cap"
                                                    : "Import JSON must start with '{'";
        return false;
    }
    if (!r.SkipValue(tok) || r.Error() != JsonError::Ok) {
        switch (r.Error()) {
            case JsonError::TooLarge: outErr = "Import file exceeds safety limit"; break;
            case JsonError::TooDeep: outErr = "Import JSON nested too deeply"; break;
            case JsonError::Truncated: outErr = "Import JSON is truncated"; break;
            case JsonError::IoError: outErr = "I/O error reading import file"; break;
            default: outErr = "Malformed JSON syntax in import file"; break;
        }
        return false;
    }
    // Reject trailing garbage after root object.
    if (r.NextValue(tok) && tok != JsonToken::EndOfDoc) {
        outErr = "Unexpected trailing content after JSON root";
        return false;
    }
    if (r.Error() != JsonError::Ok) {
        outErr = "Malformed trailing bytes in import file";
        return false;
    }
    return true;
}

std::string FormatSessionCsvRows(const WorkoutSession& s, bool metric) {
    const std::string startStr = CsvEscapeField(FormatHevyCsvTimestamp(s.startEpochSec));
    const std::string endStr =
        CsvEscapeField(FormatHevyCsvTimestamp(s.endEpochSec >= s.startEpochSec
                                                  ? s.endEpochSec
                                                  : s.startEpochSec + s.durationSec));
    const std::string titleStr = CsvEscapeField(s.title);
    const std::string descStr = CsvEscapeField(s.description);

    std::string out;
    out.reserve(512U);
    for (const LoggedExercise& ex : s.exercises) {
        const std::string exTitle = CsvEscapeField(ex.titleSnapshot);
        const std::string superStr =
            (ex.supersetId >= 0) ? std::to_string(ex.supersetId) : std::string{};
        const std::string notesStr = CsvEscapeField(ex.notes);
        for (std::size_t idx = 0; idx < ex.sets.size(); ++idx) {
            const LoggedSet& st = ex.sets[idx];
            if (!st.completed) continue;
            const double wVal = GramsToDisplay(std::max<int32_t>(0, st.weightG), metric);
            out += titleStr + "," + startStr + "," + endStr + "," + descStr + "," + exTitle + "," +
                   superStr + "," + notesStr + "," + std::to_string(idx) + "," +
                   ToHevyString(st.type) + "," +
                   ((ex.type == ExerciseType::BodyweightReps && st.weightG == 0)
                        ? std::string{}
                        : FormatDecimalClean(wVal, 2)) +
                   "," + std::to_string(st.reps) + ",,," +
                   (st.rpeX10 > 0U ? FormatDecimalClean(static_cast<double>(st.rpeX10) / 10.0, 1)
                                   : std::string{}) +
                   "\n";
        }
    }
    return out;
}

}  // namespace

WorkoutTransferService::WorkoutTransferService(WorkoutStore& store,
                                               platform::IRemovableStorage& removable)
    : store_(store), removable_(removable) {}

WorkoutTransferService::~WorkoutTransferService() {
    AbortExport();
}

std::string WorkoutTransferService::FormatStorageFault(platform::StorageError err) {
    switch (err) {
        case platform::StorageError::Ok: return "OK";
        case platform::StorageError::NotPresent: return "microSD card is not inserted";
        case platform::StorageError::ReadOnly: return "microSD card is read-only";
        case platform::StorageError::StorageFull: return "microSD card is full";
        case platform::StorageError::TooLarge: return "File exceeds 4 MB safety limit";
        case platform::StorageError::NotFound: return "File not found";
        case platform::StorageError::InvalidPath: return "Invalid storage path";
        case platform::StorageError::IoError: return "Storage I/O error";
    }
    return "Storage error";
}

platform::StorageError WorkoutTransferService::ListImportFiles(
    std::vector<std::string>& outRelPaths) const {
    outRelPaths.clear();
    std::vector<platform::StorageEntry> entries;
    const auto err = removable_.ListDirectory(kImportsDir, entries);
    if (err != platform::StorageError::Ok) {
        return err;
    }
    for (const auto& e : entries) {
        if (e.is_directory || e.name.empty() || e.name[0] == '.') continue;
        if (EndsWithJsonCi(e.name)) {
            outRelPaths.push_back(std::string(kImportsDir) + "/" + e.name);
        }
    }
    std::sort(outRelPaths.begin(), outRelPaths.end());
    return platform::StorageError::Ok;
}

std::string WorkoutTransferService::PickUniqueExportPath(const std::string& baseNoExt,
                                                         const char* ext) const {
    std::string candidate = baseNoExt + ext;
    if (!removable_.Exists(candidate)) {
        return candidate;
    }
    for (int n = 1; n <= 99; ++n) {
        candidate = baseNoExt + "_" + std::to_string(n) + ext;
        if (!removable_.Exists(candidate)) {
            return candidate;
        }
    }
    return baseNoExt + ext;
}

bool WorkoutTransferService::WriteChunk(const std::string& chunk, ExportStepResult& res) {
    if (!exportStream_) {
        res.done = true;
        res.ok = false;
        res.error = platform::StorageError::IoError;
        res.errorMessage = "Export stream not open";
        return false;
    }
    std::size_t off = 0U;
    while (off < chunk.size()) {
        const std::size_t n = std::min(kWriteChunkBytes, chunk.size() - off);
        const auto err = exportStream_->Write(
            reinterpret_cast<const uint8_t*>(chunk.data() + off), n);
        if (err != platform::StorageError::Ok) {
            AbortExport();
            res.done = true;
            res.ok = false;
            res.error = err;
            res.errorMessage = FormatStorageFault(err);
            return false;
        }
        off += n;
    }
    return true;
}

void WorkoutTransferService::AbortExport() {
    if (exportStream_) {
        exportStream_->Abort();
        exportStream_.reset();
    }
    exportKind_ = ExportKind::None;
    exportQueue_.clear();
    exportCursor_ = 0U;
    exportFirstItem_ = true;
    exportPath_.clear();
}

ExportStepResult WorkoutTransferService::BeginExportJson(
    uint64_t nowEpochUtc, const std::vector<ExerciseDef>& exercises,
    const std::vector<Routine>& routines, const std::vector<HistorySummaryEntry>& history) {
    AbortExport();
    ExportStepResult res{};
    const auto ensureErr = removable_.EnsureDirectory(kExportsDir);
    if (ensureErr != platform::StorageError::Ok) {
        res.done = true;
        res.ok = false;
        res.error = ensureErr;
        res.errorMessage = FormatStorageFault(ensureErr);
        return res;
    }
    const std::string base =
        std::string(kExportsDir) + "/workout_backup_" + FormatCompactStamp(nowEpochUtc);
    exportPath_ = PickUniqueExportPath(base, ".json");
    const auto openErr = removable_.OpenAtomicWriteStream(exportPath_, exportStream_);
    if (openErr != platform::StorageError::Ok) {
        exportPath_.clear();
        res.done = true;
        res.ok = false;
        res.error = openErr;
        res.errorMessage = FormatStorageFault(openErr);
        return res;
    }
    exportKind_ = ExportKind::Json;
    exportQueue_ = history;
    // Export chronologically oldest-first so external readers see natural history order.
    std::sort(exportQueue_.begin(), exportQueue_.end(), [](const auto& a, const auto& b) {
        return a.startEpochSec < b.startEpochSec;
    });
    exportCursor_ = 0U;
    exportFirstItem_ = true;

    std::string hdr = "{\"schema_version\":1,\"exported_at\":";
    AppendJsonEscapedString(hdr, FormatUtcIso8601(nowEpochUtc));
    hdr += ",\"exercise_templates\":[";
    if (!WriteChunk(hdr, res)) return res;

    for (std::size_t i = 0; i < exercises.size(); ++i) {
        std::string row;
        if (i > 0U) row.push_back(',');
        WorkoutStore::SerializeExerciseJson(row, exercises[i]);
        if (!WriteChunk(row, res)) return res;
    }
    if (!WriteChunk("],\"routines\":[", res)) return res;
    for (std::size_t i = 0; i < routines.size(); ++i) {
        std::string row;
        if (i > 0U) row.push_back(',');
        WorkoutStore::SerializeRoutineJson(row, routines[i]);
        if (!WriteChunk(row, res)) return res;
    }
    if (!WriteChunk("],\"workouts\":[", res)) return res;

    res.outputPath = exportPath_;
    res.percent = exportQueue_.empty() ? 90U : 10U;
    return res;
}

ExportStepResult WorkoutTransferService::BeginExportCsv(
    uint64_t nowEpochUtc, bool metric, const std::vector<HistorySummaryEntry>& history) {
    AbortExport();
    ExportStepResult res{};
    const auto ensureErr = removable_.EnsureDirectory(kExportsDir);
    if (ensureErr != platform::StorageError::Ok) {
        res.done = true;
        res.ok = false;
        res.error = ensureErr;
        res.errorMessage = FormatStorageFault(ensureErr);
        return res;
    }
    const std::string base =
        std::string(kExportsDir) + "/workout_log_" + FormatCompactStamp(nowEpochUtc);
    exportPath_ = PickUniqueExportPath(base, ".csv");
    const auto openErr = removable_.OpenAtomicWriteStream(exportPath_, exportStream_);
    if (openErr != platform::StorageError::Ok) {
        exportPath_.clear();
        res.done = true;
        res.ok = false;
        res.error = openErr;
        res.errorMessage = FormatStorageFault(openErr);
        return res;
    }
    exportKind_ = ExportKind::Csv;
    exportMetric_ = metric;
    exportQueue_ = history;
    std::sort(exportQueue_.begin(), exportQueue_.end(), [](const auto& a, const auto& b) {
        return a.startEpochSec < b.startEpochSec;
    });
    exportCursor_ = 0U;

    const std::string header =
        metric ? "title,start_time,end_time,description,exercise_title,superset_id,exercise_notes,"
                 "set_index,set_type,weight_kg,reps,distance_km,duration_seconds,rpe\n"
               : "title,start_time,end_time,description,exercise_title,superset_id,exercise_notes,"
                 "set_index,set_type,weight_lbs,reps,distance_miles,duration_seconds,rpe\n";
    if (!WriteChunk(header, res)) return res;

    res.outputPath = exportPath_;
    res.percent = exportQueue_.empty() ? 90U : 10U;
    return res;
}

ExportStepResult WorkoutTransferService::StepExport() {
    ExportStepResult res{};
    res.outputPath = exportPath_;
    if (!exportStream_) {
        res.done = true;
        res.ok = false;
        res.error = platform::StorageError::IoError;
        res.errorMessage = "No active export job";
        return res;
    }

    if (exportCursor_ < exportQueue_.size()) {
        WorkoutSession s{};
        if (store_.LoadSessionByFileName(exportQueue_[exportCursor_].fileName, s) ==
            platform::StorageError::Ok) {
            std::string chunk;
            if (exportKind_ == ExportKind::Json) {
                if (!exportFirstItem_) chunk.push_back(',');
                exportFirstItem_ = false;
                WorkoutStore::SerializeWorkoutJson(chunk, s);
            } else {
                chunk = FormatSessionCsvRows(s, exportMetric_);
            }
            if (!WriteChunk(chunk, res)) return res;
        }
        ++exportCursor_;
        const uint32_t pct =
            10U + static_cast<uint32_t>((exportCursor_ * 85ULL) /
                                        std::max<std::size_t>(1U, exportQueue_.size()));
        res.percent = static_cast<uint8_t>(std::min<uint32_t>(95U, pct));
        return res;
    }

    if (exportKind_ == ExportKind::Json) {
        if (!WriteChunk("]}", res)) return res;
    }
    const auto commitErr = exportStream_->Commit();
    exportStream_.reset();
    const std::string donePath = exportPath_;
    exportKind_ = ExportKind::None;
    exportQueue_.clear();
    exportCursor_ = 0U;
    exportPath_.clear();

    res.done = true;
    res.outputPath = donePath;
    if (commitErr != platform::StorageError::Ok) {
        res.ok = false;
        res.error = commitErr;
        res.errorMessage = FormatStorageFault(commitErr);
        return res;
    }
    res.ok = true;
    res.percent = 100U;
    return res;
}

ExportStepResult WorkoutTransferService::ExportJsonSync(
    uint64_t nowEpochUtc, const std::vector<ExerciseDef>& exercises,
    const std::vector<Routine>& routines, const std::vector<HistorySummaryEntry>& history) {
    ExportStepResult res = BeginExportJson(nowEpochUtc, exercises, routines, history);
    while (!res.done) {
        res = StepExport();
    }
    return res;
}

ExportStepResult WorkoutTransferService::ExportCsvSync(
    uint64_t nowEpochUtc, bool metric, const std::vector<HistorySummaryEntry>& history) {
    ExportStepResult res = BeginExportCsv(nowEpochUtc, metric, history);
    while (!res.done) {
        res = StepExport();
    }
    return res;
}

ImportReport WorkoutTransferService::ImportFromFile(const std::string& relPath,
                                                    std::vector<ExerciseDef>& ioExercises,
                                                    std::vector<Routine>& ioRoutines,
                                                    std::vector<HistorySummaryEntry>& ioHistory,
                                                    std::map<std::string, ExercisePr>& ioPrs) {
    ImportReport report{};
    std::unique_ptr<platform::IByteStream> stream;
    const auto openErr = removable_.OpenReadStream(relPath, stream);
    if (openErr != platform::StorageError::Ok || !stream) {
        report.errorMessage = FormatStorageFault(openErr);
        return report;
    }
    if (stream->Size() > WorkoutLimits::kMaxBackupImportBytes) {
        report.errorMessage = FormatStorageFault(platform::StorageError::TooLarge);
        return report;
    }

    // Pass 1: validate entire file syntax/limits with zero DOM buffering and zero live mutations.
    if (!ValidateJsonStreamPass1(*stream, report.errorMessage)) {
        return report;
    }

    // Rewind for Pass 2: stream-commit one object at a time using a compact dedupe index.
    uint64_t pos = 0U;
    if (stream->Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        report.errorMessage = "Failed rewinding validated import file";
        return report;
    }

    std::unordered_map<std::string, std::size_t> exById;
    std::unordered_map<std::string, std::size_t> exByTitleLower;
    for (std::size_t i = 0; i < ioExercises.size(); ++i) {
        exById[ioExercises[i].id] = i;
        exByTitleLower[ToLowerAsciiWorkout(ioExercises[i].title)] = i;
    }
    std::unordered_map<std::string, std::size_t> routineById;
    for (std::size_t i = 0; i < ioRoutines.size(); ++i) {
        routineById[ioRoutines[i].id] = i;
    }
    std::unordered_set<std::string> knownIds;
    std::unordered_set<uint64_t> knownTitleTime;
    for (const auto& h : ioHistory) {
        knownIds.insert(h.id);
        const uint64_t sig = (static_cast<uint64_t>(h.titleHash) << 32U) ^
                             static_cast<uint64_t>(h.startEpochSec & 0xFFFFFFFFULL);
        knownTitleTime.insert(sig);
    }

    bool exercisesDirty = false;
    bool routinesDirty = false;
    bool workoutsDirty = false;
    platform::StorageError internalErr = platform::StorageError::Ok;

    auto commitExercise = [&](ExerciseDef ex) {
        if (exById.count(ex.id) > 0U || ioExercises.size() >= WorkoutLimits::kMaxExercises) {
            return;
        }
        const std::size_t idx = ioExercises.size();
        exById[ex.id] = idx;
        exByTitleLower[ToLowerAsciiWorkout(ex.title)] = idx;
        ioExercises.push_back(std::move(ex));
        ++report.exercisesAdded;
        exercisesDirty = true;
    };

    auto commitRoutine = [&](Routine rt) {
        const auto it = routineById.find(rt.id);
        if (it == routineById.end()) {
            if (ioRoutines.size() >= WorkoutLimits::kMaxRoutines) {
                ++report.rejectedRows;
                return;
            }
            if (rt.version == 0U) rt.version = 1U;
            routineById[rt.id] = ioRoutines.size();
            ioRoutines.push_back(std::move(rt));
            ++report.routinesImported;
            routinesDirty = true;
            return;
        }
        Routine& local = ioRoutines[it->second];
        bool newer = false;
        if (rt.version > 0U) {
            newer = (rt.version > local.version);
        } else {
            // Raw Hevy /v1/routines omits integer version -> fall back to UTC updated_at epoch.
            newer = (rt.updatedAtEpochSec > local.updatedAtEpochSec);
            rt.version = local.version + (newer ? 1U : 0U);
        }
        if (newer) {
            local = std::move(rt);
            ++report.routinesUpdated;
            routinesDirty = true;
        } else {
            ++report.routinesSkippedOlder;
        }
    };

    auto commitWorkout = [&](WorkoutSession w) -> bool {
        const uint32_t th = Fnv1a32Str(ToLowerAsciiWorkout(w.title));
        const uint64_t sig = (static_cast<uint64_t>(th) << 32U) ^
                             static_cast<uint64_t>(w.startEpochSec & 0xFFFFFFFFULL);
        if (knownIds.count(w.id) > 0U || (w.startEpochSec > 0U && knownTitleTime.count(sig) > 0U)) {
            ++report.workoutsSkippedDup;
            return true;
        }
        // Resolve exercise_template_id by ID -> case-insensitive title -> synthesize minimal def.
        for (LoggedExercise& ex : w.exercises) {
            auto idIt = exById.find(ex.exerciseId);
            if (idIt != exById.end()) {
                ex.type = ioExercises[idIt->second].type;
                if (ex.titleSnapshot.empty()) ex.titleSnapshot = ioExercises[idIt->second].title;
                continue;
            }
            const auto tIt = exByTitleLower.find(ToLowerAsciiWorkout(ex.titleSnapshot));
            if (tIt != exByTitleLower.end()) {
                ex.exerciseId = ioExercises[tIt->second].id;
                ex.type = ioExercises[tIt->second].type;
                continue;
            }
            if (ex.exerciseId.empty()) ex.exerciseId = MakeSlugId(ex.titleSnapshot);
            ExerciseDef synth{};
            synth.id = ex.exerciseId;
            synth.title = ex.titleSnapshot.empty() ? ex.exerciseId : ex.titleSnapshot;
            synth.type = ex.type;
            synth.primaryMuscle = "other";
            commitExercise(std::move(synth));
        }

        std::string savedFileName;
        const auto serr = store_.SaveSessionFile(w, savedFileName);
        if (serr != platform::StorageError::Ok) {
            internalErr = serr;
            return false;
        }
        ioHistory.push_back(WorkoutStore::SummarizeSession(w, savedFileName));
        WorkoutStore::ApplySessionToPrMap(w, ioPrs);
        knownIds.insert(w.id);
        if (w.startEpochSec > 0U) knownTitleTime.insert(sig);
        ++report.workoutsImported;
        workoutsDirty = true;
        return true;
    };

    JsonPullReader r(*stream, WorkoutLimits::kMaxBackupImportBytes);
    JsonToken tok = JsonToken::None;
    std::string key;
    bool end = false;
    bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
    while (ok && internalErr == platform::StorageError::Ok && r.NextObjectKey(key, end) && !end) {
        if (!r.NextValue(tok)) { ok = false; break; }
        if (key == "exercise_templates" && tok == JsonToken::ArrayStart) {
            while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                ExerciseDef ex{};
                if (tok == JsonToken::ObjectStart && WorkoutStore::ParseExerciseObject(r, ex)) {
                    commitExercise(std::move(ex));
                } else {
                    ++report.rejectedRows;
                    if (!r.SkipValue(tok)) { ok = false; break; }
                }
            }
        } else if (key == "routines" && tok == JsonToken::ArrayStart) {
            while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                Routine rt{};
                if (tok == JsonToken::ObjectStart && WorkoutStore::ParseRoutineObject(r, rt)) {
                    commitRoutine(std::move(rt));
                } else {
                    ++report.rejectedRows;
                    if (!r.SkipValue(tok)) { ok = false; break; }
                }
            }
        } else if (key == "routine" && tok == JsonToken::ObjectStart) {
            Routine rt{};
            if (WorkoutStore::ParseRoutineObject(r, rt)) {
                commitRoutine(std::move(rt));
            } else {
                ++report.rejectedRows;
            }
        } else if (key == "workouts" && tok == JsonToken::ArrayStart) {
            while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                WorkoutSession w{};
                if (tok == JsonToken::ObjectStart && WorkoutStore::ParseWorkoutObject(r, w)) {
                    if (!commitWorkout(std::move(w))) break;
                } else {
                    ++report.rejectedRows;
                    if (!r.SkipValue(tok)) { ok = false; break; }
                }
            }
        } else if (key == "workout" && tok == JsonToken::ObjectStart) {
            WorkoutSession w{};
            if (WorkoutStore::ParseWorkoutObject(r, w)) {
                commitWorkout(std::move(w));
            } else {
                ++report.rejectedRows;
            }
        } else if (!r.SkipValue(tok)) {
            ok = false;
        }
    }

    // Flush updated stores even on partial internal StorageFull so committed sessions aren't orphaned.
    if (exercisesDirty) store_.SaveExercises(ioExercises);
    if (routinesDirty) store_.SaveRoutines(ioRoutines);
    if (workoutsDirty) {
        std::sort(ioHistory.begin(), ioHistory.end(), [](const auto& a, const auto& b) {
            return a.startEpochSec > b.startEpochSec;
        });
        store_.SaveHistoryIndex(ioHistory);
        store_.SavePrCache(ioPrs);
    }

    if (internalErr != platform::StorageError::Ok) {
        report.ok = false;
        report.errorMessage =
            "Internal storage error mid-import (" + FormatStorageFault(internalErr) +
            "); committed sessions were indexed.";
        return report;
    }
    if (!ok || r.Error() != JsonError::Ok) {
        report.ok = false;
        report.errorMessage = "Import interrupted during commit pass";
        return report;
    }
    report.ok = true;
    return report;
}

}  // namespace player::core
