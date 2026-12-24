#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace player::core {

enum class ExerciseType : uint8_t {
    WeightReps = 0,
    BodyweightReps = 1,
    WeightedBodyweight = 2,
    AssistedBodyweight = 3,
};

enum class SetType : uint8_t {
    Normal = 0,
    Warmup = 1,
    Dropset = 2,
    Failure = 3,
};

inline const char* ToHevyString(ExerciseType type) {
    switch (type) {
        case ExerciseType::WeightReps:
            return "weight_reps";
        case ExerciseType::BodyweightReps:
            return "bodyweight_reps";
        case ExerciseType::WeightedBodyweight:
            return "weighted_bodyweight";
        case ExerciseType::AssistedBodyweight:
            return "assisted_bodyweight";
    }
    return "weight_reps";
}

inline bool ParseExerciseType(const std::string& raw, ExerciseType& out) {
    if (raw == "weight_reps") {
        out = ExerciseType::WeightReps;
        return true;
    }
    if (raw == "bodyweight_reps") {
        out = ExerciseType::BodyweightReps;
        return true;
    }
    if (raw == "weighted_bodyweight") {
        out = ExerciseType::WeightedBodyweight;
        return true;
    }
    if (raw == "assisted_bodyweight") {
        out = ExerciseType::AssistedBodyweight;
        return true;
    }
    return false;
}

inline const char* ExerciseTypeBadge(ExerciseType type) {
    switch (type) {
        case ExerciseType::WeightReps:
            return "";
        case ExerciseType::BodyweightReps:
            return "BW";
        case ExerciseType::WeightedBodyweight:
            return "+BW";
        case ExerciseType::AssistedBodyweight:
            return "Assist";
    }
    return "";
}

inline const char* ToHevyString(SetType type) {
    switch (type) {
        case SetType::Normal:
            return "normal";
        case SetType::Warmup:
            return "warmup";
        case SetType::Dropset:
            return "dropset";
        case SetType::Failure:
            return "failure";
    }
    return "normal";
}

inline bool ParseSetType(const std::string& raw, SetType& out) {
    if (raw == "normal" || raw == "working") {
        out = SetType::Normal;
        return true;
    }
    if (raw == "warmup") {
        out = SetType::Warmup;
        return true;
    }
    if (raw == "dropset" || raw == "drop") {
        out = SetType::Dropset;
        return true;
    }
    if (raw == "failure") {
        out = SetType::Failure;
        return true;
    }
    return false;
}

inline const char* SetTypeShortBadge(SetType type) {
    switch (type) {
        case SetType::Normal:
            return "N";
        case SetType::Warmup:
            return "W";
        case SetType::Dropset:
            return "D";
        case SetType::Failure:
            return "F";
    }
    return "N";
}

inline const char* SetTypeLabel(SetType type) {
    switch (type) {
        case SetType::Normal:
            return "Working";
        case SetType::Warmup:
            return "Warmup";
        case SetType::Dropset:
            return "Drop";
        case SetType::Failure:
            return "Failure";
    }
    return "Working";
}

struct WorkoutLimits {
    static constexpr std::size_t kMaxSingleSessionBytes = 128U * 1024U;
    static constexpr std::size_t kMaxBackupImportBytes = 4U * 1024U * 1024U;
    static constexpr std::size_t kMaxCatalogFileBytes = 256U * 1024U;
    static constexpr std::size_t kMaxJsonDepth = 12U;
    static constexpr std::size_t kMaxJsonStringBytes = 1024U;
    static constexpr std::size_t kMaxJsonArrayItems = 4096U;
    static constexpr std::size_t kMaxExercises = 256U;
    static constexpr std::size_t kMaxRoutines = 64U;
    static constexpr std::size_t kMaxStoredSessionsSoft = 500U;
    static constexpr std::size_t kWarnStoredSessions = 425U;
    static constexpr std::size_t kMaxExercisesPerSession = 40U;
    static constexpr std::size_t kMaxSetsPerExercise = 30U;
    static constexpr int32_t kMaxWeightG = 2000000;  // 2,000 kg import safety cap
    static constexpr uint16_t kMaxReps = 1000U;
    static constexpr uint32_t kMaxRestSec = 600U;
};

struct WallClockTime {
    bool hasWallClock = false;
    uint64_t epochSecUtc = 0U;
};

using WallClockFn = std::function<WallClockTime()>;

struct ExerciseDef {
    std::string id;
    std::string title;
    ExerciseType type = ExerciseType::WeightReps;
    std::string primaryMuscle;
    std::vector<std::string> secondaryMuscles;
    bool isBuiltin = false;
};

// Optional target weight (0 = Auto: falls back to last session) & reps (0 = unconstrained).
struct RoutineSetTemplate {
    SetType type = SetType::Normal;
    uint16_t targetReps = 0U;
    int32_t targetWeightG = 0;
};

struct RoutineExercise {
    std::string exerciseId;
    std::string titleSnapshot;
    uint16_t restSeconds = 0U;  // 0 = use global default
    std::vector<RoutineSetTemplate> sets;
};

struct Routine {
    std::string id;
    std::string title;
    uint32_t version = 1U;
    std::string updatedAtIso;
    uint64_t updatedAtEpochSec = 0U;
    std::vector<RoutineExercise> exercises;
};

struct LoggedSet {
    SetType type = SetType::Normal;
    // Canonical non-negative integer grams. For AssistedBodyweight, stores assistance magnitude.
    int32_t weightG = 0;
    uint16_t reps = 0U;
    bool completed = false;
    uint64_t completedAtEpochSec = 0U;
    uint8_t rpeX10 = 0U;  // 0 = unset, otherwise 60..100 in steps of 5
    bool isPrWeight = false;
    bool isPr1Rm = false;
    bool isPrVolume = false;
    bool isPrReps = false;

    bool HasAnyPr() const { return isPrWeight || isPr1Rm || isPrVolume || isPrReps; }
};

struct LoggedExercise {
    std::string exerciseId;
    std::string titleSnapshot;
    ExerciseType type = ExerciseType::WeightReps;
    int32_t supersetId = -1;  // -1 = null
    std::string notes;
    uint16_t restSeconds = 0U;  // 0 = use global default
    std::vector<LoggedSet> sets;
};

struct WorkoutSession {
    std::string id;
    std::string title;
    std::string description;
    std::string startTimeIso;
    std::string endTimeIso;
    uint64_t startEpochSec = 0U;
    uint64_t endEpochSec = 0U;
    uint32_t durationSec = 0U;
    std::vector<LoggedExercise> exercises;
};

// Fixed-width logical summary row; ALWAYS serialized via explicit LE helpers + FNV-1a checksum.
struct HistorySummaryEntry {
    static constexpr std::size_t kIdCapacity = 40U;     // Fits 36-char UUIDv4 + NUL.
    static constexpr std::size_t kTitleCapacity = 48U;  // UTF-8-safe truncated display title.
    static constexpr std::size_t kFileCapacity = 48U;   // Short sanitized relative filename.

    char id[kIdCapacity]{};
    char title[kTitleCapacity]{};
    char fileName[kFileCapacity]{};
    uint32_t titleHash = 0U;
    uint64_t startEpochSec = 0U;
    uint32_t durationSec = 0U;
    uint16_t workingSets = 0U;
    uint16_t totalSets = 0U;
    uint64_t workingVolumeG = 0U;
    uint8_t prCount = 0U;
};

struct ExercisePr {
    std::string exerciseId;
    int32_t bestWeightG = 0;
    int32_t best1RmG = 0;
    uint64_t bestSetVolumeG = 0U;
    uint16_t bestReps = 0U;
    // -1 = unset sentinel so unassisted 0 g beats 5 kg assist!
    int32_t lowestAssistG = -1;
    uint64_t lastEpochSec = 0U;
    std::string lastDateIso;
    std::vector<LoggedSet> lastSessionSets;
};

struct ActiveSessionCheckpoint {
    WorkoutSession session;
    uint64_t elapsedAccumMs = 0U;
    bool paused = false;
    std::size_t activeExerciseIdx = 0U;
    std::size_t activeSetIdx = 0U;
    bool restActive = false;
    bool restPaused = false;
    uint32_t restRemainingMs = 0U;
    uint32_t restDurationMs = 0U;
    std::string sourceRoutineId;
};

struct WorkoutPrefs {
    uint16_t defaultRestSec = 60U;
    uint16_t restAdjustStepSec = 5U;
    bool useMetricUnits = true;
    bool preferCsvExport = false;
    bool autoStartRest = true;
    bool restCuesEnabled = true;
    uint16_t weightStepKgX10 = 25U;  // 2.5 kg
    uint16_t weightStepLbX10 = 50U;  // 5 lb
};

struct ImportReport {
    bool ok = false;
    uint32_t workoutsImported = 0U;
    uint32_t workoutsSkippedDup = 0U;
    uint32_t routinesImported = 0U;
    uint32_t routinesUpdated = 0U;
    uint32_t routinesSkippedOlder = 0U;
    uint32_t exercisesAdded = 0U;
    uint32_t rejectedRows = 0U;
    std::string errorMessage;
};

}  // namespace player::core
