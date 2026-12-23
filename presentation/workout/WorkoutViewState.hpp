#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace player::presentation {

struct WorkoutSessionRecord {
    std::string dateLabel;
    std::string title;
    uint32_t durationSec = 0;
    uint16_t completedSets = 0;
    uint32_t totalVolumeKg = 0;
};

struct ActiveWorkoutState {
    bool active = false;
    uint32_t elapsedSec = 0;
    uint32_t elapsedRemainderMs = 0;
    std::size_t exerciseIndex = 0;
    uint16_t weightKg = 60;
    uint8_t reps = 8;
    uint8_t completedSets = 1;
    uint8_t targetSets = 4;
    uint16_t restRemainingSec = 60;
    uint16_t restMaxSec = 90;
    bool restActive = true;
    uint32_t totalVolumeKg = 480;
};

// Pure non-LVGL dummy workout state shared across Workout screens.
struct WorkoutViewState {
    ActiveWorkoutState session;
    std::vector<WorkoutSessionRecord> history;
    std::string toastMessage;
    uint32_t toastRemainingMs = 0;
    uint16_t defaultRestSec = 60;
    bool useMetricUnits = true;
    bool preferCsvExport = false;

    static WorkoutViewState CreateSeeded();
    static const std::vector<std::string>& Exercises();
    static std::string FormatClock(uint32_t totalSec);

    const std::string& CurrentExercise() const;
    void StartOrResume();
    void AdvanceMs(uint64_t dtMs);
    void AdjustWeight(int deltaKg);
    void AdjustReps(int delta);
    void LogSet();
    void AddRestSeconds(int deltaSec);
    void SkipRest();
    void EndAndSave();

    std::string FormatMockJsonExport() const;
    std::string FormatMockCsvExport() const;
};

}  // namespace player::presentation
