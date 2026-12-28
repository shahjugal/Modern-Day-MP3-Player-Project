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

constexpr std::array<uint8_t, 4> kIndexMagic = {'W', 'I', 'D', 'X'};
constexpr uint32_t kIndexVersion = 1U;
constexpr std::size_t kIndexHeaderBytes = 16U;
constexpr std::size_t kIndexRowBytes =
    HistorySummaryEntry::kIdCapacity + HistorySummaryEntry::kTitleCapacity +
    HistorySummaryEntry::kFileCapacity + 4U + 8U + 4U + 2U + 2U + 8U + 1U;

void PutLe16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
}

void PutLe32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
}

void PutLe64(std::vector<uint8_t>& buf, uint64_t v) {
    for (unsigned s = 0U; s < 64U; s += 8U) {
        buf.push_back(static_cast<uint8_t>((v >> s) & 0xFFU));
    }
}

uint16_t GetLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(static_cast<uint16_t>(p[1]) << 8U);
}

uint32_t GetLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

uint64_t GetLe64(const uint8_t* p) {
    uint64_t v = 0U;
    for (unsigned i = 0U; i < 8U; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8U);
    }
    return v;
}

bool EndsWithCi(const std::string& name, const char* suffixLower) {
    const std::string low = ToLowerAsciiWorkout(name);
    const std::size_t n = std::strlen(suffixLower);
    return low.size() > n && low.compare(low.size() - n, n, suffixLower) == 0;
}

std::string MakeFileNameOnly(const WorkoutSession& s) {
    const uint64_t stampEpoch = (s.startEpochSec > 0U) ? s.startEpochSec : 1767225600ULL;
    const std::string hash = FormatHex8(Fnv1a32Str(s.id + "|" + s.title));
    return FormatCompactStamp(stampEpoch) + "_" + hash + ".json";
}

}  // namespace

WorkoutStore::WorkoutStore(platform::IInternalStorage& internal) : internal_(internal) {
    internal_.EnsureDirectory(kBaseDir);
    internal_.EnsureDirectory(kSessionsDir);
}

void WorkoutStore::QuarantineBestEffort(const std::string& relPath) {
    const std::string corruptPath = relPath + ".corrupt";
    internal_.RenameFile(relPath, corruptPath);
}

platform::StorageError WorkoutStore::WriteStringAtomic(const std::string& relPath,
                                                       const std::string& text) {
    std::vector<uint8_t> bytes(text.begin(), text.end());
    return internal_.WriteFileAtomic(relPath, bytes);
}

platform::StorageError WorkoutStore::LoadOrSeedExercises(std::vector<ExerciseDef>& out) {
    out.clear();
    std::vector<uint8_t> bytes;
    const auto err = internal_.ReadFile(kExercisesPath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    if (err == platform::StorageError::NotFound) {
        out = BuildStarterExercises();
        SaveExercises(out);
        return platform::StorageError::Ok;
    }
    if (err != platform::StorageError::Ok) {
        QuarantineBestEffort(kExercisesPath);
        out = BuildStarterExercises();
        return err;
    }
    JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
    JsonToken tok = JsonToken::None;
    std::string key;
    bool end = false;
    bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
    while (ok && r.NextObjectKey(key, end) && !end) {
        if (!r.NextValue(tok)) { ok = false; break; }
        if (key == "exercise_templates" && tok == JsonToken::ArrayStart) {
            while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                if (tok != JsonToken::ObjectStart) { ok = false; break; }
                ExerciseDef ex{};
                if (!ParseExerciseObject(r, ex)) { ok = false; break; }
                if (out.size() < WorkoutLimits::kMaxExercises) {
                    out.push_back(std::move(ex));
                }
            }
        } else if (!r.SkipValue(tok)) {
            ok = false;
        }
    }
    if (!ok || r.Error() != JsonError::Ok || out.empty()) {
        QuarantineBestEffort(kExercisesPath);
        out = BuildStarterExercises();
        return platform::StorageError::IoError;
    }
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveExercises(const std::vector<ExerciseDef>& exercises) {
    std::string json = "{\"schema_version\":1,\"exercise_templates\":[";
    for (std::size_t i = 0; i < exercises.size(); ++i) {
        if (i > 0U) json.push_back(',');
        SerializeExerciseJson(json, exercises[i]);
    }
    json += "]}";
    return WriteStringAtomic(kExercisesPath, json);
}

platform::StorageError WorkoutStore::LoadOrSeedRoutines(std::vector<Routine>& out) {
    out.clear();
    std::vector<uint8_t> bytes;
    const auto err = internal_.ReadFile(kRoutinesPath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    if (err == platform::StorageError::NotFound) {
        out = BuildStarterRoutines();
        SaveRoutines(out);
        return platform::StorageError::Ok;
    }
    if (err != platform::StorageError::Ok) {
        // Never overwrite corrupt user routines — quarantine and keep ROM defaults in memory.
        QuarantineBestEffort(kRoutinesPath);
        out = BuildStarterRoutines();
        return err;
    }
    JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
    JsonToken tok = JsonToken::None;
    std::string key;
    bool end = false;
    bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
    while (ok && r.NextObjectKey(key, end) && !end) {
        if (!r.NextValue(tok)) { ok = false; break; }
        if (key == "routines" && tok == JsonToken::ArrayStart) {
            while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                if (tok != JsonToken::ObjectStart) { ok = false; break; }
                Routine rt{};
                if (!ParseRoutineObject(r, rt)) { ok = false; break; }
                if (rt.version == 0U) rt.version = 1U;
                if (out.size() < WorkoutLimits::kMaxRoutines) {
                    out.push_back(std::move(rt));
                }
            }
        } else if (!r.SkipValue(tok)) {
            ok = false;
        }
    }
    if (!ok || r.Error() != JsonError::Ok) {
        QuarantineBestEffort(kRoutinesPath);
        out = BuildStarterRoutines();
        return platform::StorageError::IoError;
    }
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveRoutines(const std::vector<Routine>& routines) {
    std::string json = "{\"schema_version\":1,\"routines\":[";
    for (std::size_t i = 0; i < routines.size(); ++i) {
        if (i > 0U) json.push_back(',');
        SerializeRoutineJson(json, routines[i]);
    }
    json += "]}";
    return WriteStringAtomic(kRoutinesPath, json);
}

platform::StorageError WorkoutStore::LoadCheckpoint(ActiveSessionCheckpoint& out,
                                                    bool& outHasCheckpoint,
                                                    bool& outQuarantinedCorrupt) {
    out = ActiveSessionCheckpoint{};
    outHasCheckpoint = false;
    outQuarantinedCorrupt = false;
    std::vector<uint8_t> bytes;
    const auto err = internal_.ReadFile(kCheckpointPath, bytes, WorkoutLimits::kMaxSingleSessionBytes);
    if (err == platform::StorageError::NotFound) {
        return platform::StorageError::Ok;
    }
    if (err != platform::StorageError::Ok) {
        QuarantineBestEffort(kCheckpointPath);
        outQuarantinedCorrupt = true;
        return err;
    }
    JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
    JsonToken tok = JsonToken::None;
    std::string key;
    bool end = false;
    bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
    bool sawSession = false;
    while (ok && r.NextObjectKey(key, end) && !end) {
        if (!r.NextValue(tok)) { ok = false; break; }
        if (key == "session" && tok == JsonToken::ObjectStart) {
            sawSession = ParseWorkoutObject(r, out.session);
            ok = sawSession;
        } else if (key == "elapsed_accum_ms" && tok == JsonToken::Number) {
            out.elapsedAccumMs = static_cast<uint64_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "paused" && tok == JsonToken::Bool) {
            out.paused = r.BoolValue();
        } else if (key == "active_ex" && tok == JsonToken::Number) {
            out.activeExerciseIdx = static_cast<std::size_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "active_set" && tok == JsonToken::Number) {
            out.activeSetIdx = static_cast<std::size_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "rest_active" && tok == JsonToken::Bool) {
            out.restActive = r.BoolValue();
        } else if (key == "rest_paused" && tok == JsonToken::Bool) {
            out.restPaused = r.BoolValue();
        } else if (key == "rest_remaining_ms" && tok == JsonToken::Number) {
            out.restRemainingMs = static_cast<uint32_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "rest_duration_ms" && tok == JsonToken::Number) {
            out.restDurationMs = static_cast<uint32_t>(std::max<int64_t>(0, r.IntValue()));
        } else if (key == "source_routine_id" && tok == JsonToken::String) {
            out.sourceRoutineId = r.StringValue();
        } else if (!r.SkipValue(tok)) {
            ok = false;
        }
    }
    if (!ok || !sawSession || r.Error() != JsonError::Ok) {
        QuarantineBestEffort(kCheckpointPath);
        outQuarantinedCorrupt = true;
        out = ActiveSessionCheckpoint{};
        return platform::StorageError::IoError;
    }
    outHasCheckpoint = true;
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::SaveCheckpoint(const ActiveSessionCheckpoint& cp) {
    std::string json = "{\"schema_version\":1,\"session\":";
    SerializeWorkoutJson(json, cp.session);
    AppendKvUInt(json, "elapsed_accum_ms", cp.elapsedAccumMs, true);
    AppendKvBool(json, "paused", cp.paused, true);
    AppendKvUInt(json, "active_ex", static_cast<uint64_t>(cp.activeExerciseIdx), true);
    AppendKvUInt(json, "active_set", static_cast<uint64_t>(cp.activeSetIdx), true);
    AppendKvBool(json, "rest_active", cp.restActive, true);
    AppendKvBool(json, "rest_paused", cp.restPaused, true);
    AppendKvUInt(json, "rest_remaining_ms", cp.restRemainingMs, true);
    AppendKvUInt(json, "rest_duration_ms", cp.restDurationMs, true);
    AppendKvStr(json, "source_routine_id", cp.sourceRoutineId, true);
    json.push_back('}');
    return WriteStringAtomic(kCheckpointPath, json);
}

platform::StorageError WorkoutStore::ClearCheckpoint() {
    const auto err = internal_.RemoveFile(kCheckpointPath);
    return (err == platform::StorageError::NotFound) ? platform::StorageError::Ok : err;
}

std::string WorkoutStore::MakeSessionRelativePath(const WorkoutSession& session) const {
    return std::string(kSessionsDir) + "/" + MakeFileNameOnly(session);
}

platform::StorageError WorkoutStore::SaveSessionFile(const WorkoutSession& session,
                                                     std::string& outFileName) {
    internal_.EnsureDirectory(kSessionsDir);
    outFileName = MakeFileNameOnly(session);
    const std::string rel = std::string(kSessionsDir) + "/" + outFileName;
    std::string json = "{\"schema_version\":1,\"workout\":";
    SerializeWorkoutJson(json, session);
    json.push_back('}');
    return WriteStringAtomic(rel, json);
}

bool WorkoutStore::IsValidSessionFileName(const std::string& fileName) {
    if (fileName.empty() || fileName[0] == '.' || fileName.find("..") != std::string::npos) {
        return false;
    }
    for (char c : fileName) {
        if (c == '/' || c == '\\' || c == ':' || c == '\0') {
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
                                                           WorkoutSession& out) const {
    out = WorkoutSession{};
    if (!IsValidSessionFileName(fileName)) {
        return platform::StorageError::InvalidPath;
    }
    const std::string rel = std::string(kSessionsDir) + "/" + fileName;
    std::vector<uint8_t> bytes;
    const auto err = internal_.ReadFile(rel, bytes, WorkoutLimits::kMaxSingleSessionBytes);
    if (err != platform::StorageError::Ok) {
        return err;
    }
    JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
    JsonToken tok = JsonToken::None;
    std::string key;
    bool end = false;
    bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
    bool saw = false;
    while (ok && r.NextObjectKey(key, end) && !end) {
        if (!r.NextValue(tok)) { ok = false; break; }
        if (key == "workout" && tok == JsonToken::ObjectStart) {
            saw = ParseWorkoutObject(r, out);
            ok = saw;
        } else if (!r.SkipValue(tok)) {
            ok = false;
        }
    }
    return (ok && saw && r.Error() == JsonError::Ok) ? platform::StorageError::Ok
                                                     : platform::StorageError::IoError;
}

HistorySummaryEntry WorkoutStore::SummarizeSession(const WorkoutSession& s,
                                                   const std::string& fileName) {
    HistorySummaryEntry e{};
    Utf8SafeCopy(e.id, sizeof(e.id), s.id);
    Utf8SafeCopy(e.title, sizeof(e.title), s.title);
    Utf8SafeCopy(e.fileName, sizeof(e.fileName), fileName);
    e.titleHash = Fnv1a32Str(ToLowerAsciiWorkout(s.title));
    e.startEpochSec = s.startEpochSec;
    e.durationSec = s.durationSec;
    for (const LoggedExercise& ex : s.exercises) {
        for (const LoggedSet& st : ex.sets) {
            if (!st.completed) continue;
            ++e.totalSets;
            if (st.type != SetType::Warmup) {
                ++e.workingSets;
                e.workingVolumeG += ComputeWorkingVolumeG(ex.type, st);
                if (st.HasAnyPr() && e.prCount < 255U) {
                    ++e.prCount;
                }
            }
        }
    }
    return e;
}

void WorkoutStore::ApplySessionToPrMap(const WorkoutSession& s,
                                       std::map<std::string, ExercisePr>& prs) {
    for (const LoggedExercise& ex : s.exercises) {
        if (ex.exerciseId.empty()) continue;
        ExercisePr& pr = prs[ex.exerciseId];
        pr.exerciseId = ex.exerciseId;
        for (const LoggedSet& st : ex.sets) {
            ApplySetToPr(ex.type, st, pr);
        }
        if (s.startEpochSec >= pr.lastEpochSec && !ex.sets.empty()) {
            pr.lastEpochSec = s.startEpochSec;
            pr.lastDateIso = s.startTimeIso;
            pr.lastSessionSets.clear();
            for (const LoggedSet& st : ex.sets) {
                if (st.completed) {
                    pr.lastSessionSets.push_back(st);
                }
            }
        }
    }
}

}  // namespace player::core
