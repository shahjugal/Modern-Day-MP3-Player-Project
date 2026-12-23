#include "workout/WorkoutViewState.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace player::presentation {

WorkoutViewState WorkoutViewState::CreateSeeded() {
    WorkoutViewState state;
    state.history = {
        {"Dec 20", "Upper Body A", 2640, 16, 4820},
        {"Dec 18", "Lower Body", 3120, 18, 6340},
        {"Dec 15", "Push Day", 2280, 14, 3960},
    };
    return state;
}

const std::vector<std::string>& WorkoutViewState::Exercises() {
    static const std::vector<std::string> kExercises{
        "Bench Press",
        "Barbell Row",
        "Overhead Press",
        "Back Squat",
    };
    return kExercises;
}

std::string WorkoutViewState::FormatClock(uint32_t totalSec) {
    const uint32_t mins = totalSec / 60U;
    const uint32_t secs = totalSec % 60U;
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%02u:%02u", static_cast<unsigned>(mins),
                  static_cast<unsigned>(secs));
    return buf;
}

const std::string& WorkoutViewState::CurrentExercise() const {
    const auto& ex = Exercises();
    return ex[session.exerciseIndex % ex.size()];
}

void WorkoutViewState::StartOrResume() {
    if (session.active) {
        return;
    }
    session = ActiveWorkoutState{};
    session.active = true;
}

void WorkoutViewState::AdvanceMs(uint64_t dtMs) {
    if (toastRemainingMs > 0) {
        toastRemainingMs = (dtMs >= toastRemainingMs)
                               ? 0U
                               : static_cast<uint32_t>(toastRemainingMs - dtMs);
        if (toastRemainingMs == 0) {
            toastMessage.clear();
        }
    }

    if (!session.active) {
        return;
    }

    const uint64_t totalMs = static_cast<uint64_t>(session.elapsedRemainderMs) + dtMs;
    const uint32_t addSec = static_cast<uint32_t>(totalMs / 1000U);
    session.elapsedRemainderMs = static_cast<uint32_t>(totalMs % 1000U);
    if (addSec == 0) {
        return;
    }

    session.elapsedSec += addSec;
    if (!session.restActive || session.restRemainingSec == 0) {
        return;
    }

    session.restRemainingSec = (addSec >= session.restRemainingSec)
                                   ? 0U
                                   : static_cast<uint16_t>(session.restRemainingSec - addSec);
    if (session.restRemainingSec == 0) {
        session.restActive = false;
    }
}

void WorkoutViewState::AdjustWeight(int deltaKg) {
    const int next = std::clamp(static_cast<int>(session.weightKg) + deltaKg, 0, 300);
    session.weightKg = static_cast<uint16_t>(next);
}

void WorkoutViewState::AdjustReps(int delta) {
    const int next = std::clamp(static_cast<int>(session.reps) + delta, 1, 50);
    session.reps = static_cast<uint8_t>(next);
}

void WorkoutViewState::LogSet() {
    session.totalVolumeKg += static_cast<uint32_t>(session.weightKg) * session.reps;
    ++session.completedSets;
    if (session.completedSets > session.targetSets) {
        session.completedSets = 1;
        session.exerciseIndex = (session.exerciseIndex + 1) % Exercises().size();
    }
    session.restRemainingSec = defaultRestSec;
    session.restMaxSec = std::max<uint16_t>(1, defaultRestSec);
    session.restActive = (defaultRestSec > 0);
}

void WorkoutViewState::AddRestSeconds(int deltaSec) {
    const int next = std::clamp(static_cast<int>(session.restRemainingSec) + deltaSec, 0, 300);
    session.restRemainingSec = static_cast<uint16_t>(next);
    if (session.restRemainingSec > session.restMaxSec) {
        session.restMaxSec = session.restRemainingSec;
    }
    session.restActive = (session.restRemainingSec > 0);
}

void WorkoutViewState::SkipRest() {
    session.restRemainingSec = 0;
    session.restActive = false;
}

void WorkoutViewState::EndAndSave() {
    if (!session.active) {
        return;
    }
    WorkoutSessionRecord rec;
    rec.dateLabel = "Today";
    rec.title = CurrentExercise() + " Session";
    rec.durationSec = std::max<uint32_t>(60, session.elapsedSec);
    rec.completedSets = std::max<uint16_t>(1, session.completedSets);
    rec.totalVolumeKg = session.totalVolumeKg;
    history.insert(history.begin(), std::move(rec));

    session = ActiveWorkoutState{};
    toastMessage = "Workout saved to history!";
    toastRemainingMs = 2500;
}

std::string WorkoutViewState::FormatMockJsonExport() const {
    std::ostringstream oss;
    oss << "{\n  \"sessions\": " << history.size() << ",\n";
    if (!history.empty()) {
        const auto& latest = history.front();
        const uint32_t vol = useMetricUnits
                                 ? latest.totalVolumeKg
                                 : static_cast<uint32_t>(latest.totalVolumeKg * 2.20462);
        const char* volKey = useMetricUnits ? "volumeKg" : "volumeLb";
        oss << "  \"latest\": {\n"
            << "    \"title\": \"" << latest.title << "\",\n"
            << "    \"sets\": " << latest.completedSets << ",\n"
            << "    \"" << volKey << "\": " << vol << "\n  }\n";
    }
    oss << "}";
    return oss.str();
}

std::string WorkoutViewState::FormatMockCsvExport() const {
    std::ostringstream oss;
    oss << (useMetricUnits ? "date,title,duration_s,sets,volume_kg\n"
                           : "date,title,duration_s,sets,volume_lb\n");
    for (const auto& rec : history) {
        const uint32_t vol = useMetricUnits
                                 ? rec.totalVolumeKg
                                 : static_cast<uint32_t>(rec.totalVolumeKg * 2.20462);
        oss << rec.dateLabel << "," << rec.title << "," << rec.durationSec << ","
            << rec.completedSets << "," << vol << "\n";
    }
    return oss.str();
}

}  // namespace player::presentation
