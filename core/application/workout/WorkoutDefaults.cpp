#include "application/workout/WorkoutDefaults.hpp"

namespace player::core {

std::vector<ExerciseDef> BuildStarterExercises() {
    using T = ExerciseType;
    return {
        {"bench_press_barbell", "Bench Press (Barbell)", T::WeightReps, "chest", {"triceps", "shoulders"}, true},
        {"incline_bench_db", "Incline Bench Press (DB)", T::WeightReps, "chest", {"shoulders", "triceps"}, true},
        {"chest_fly_cable", "Chest Fly (Cable)", T::WeightReps, "chest", {"shoulders"}, true},
        {"push_up_bw", "Push Up", T::BodyweightReps, "chest", {"triceps", "shoulders", "abdominals"}, true},
        {"dip_weighted", "Dip (Weighted)", T::WeightedBodyweight, "chest", {"triceps", "shoulders"}, true},
        {"dip_assisted", "Dip (Assisted)", T::AssistedBodyweight, "chest", {"triceps", "shoulders"}, true},
        {"overhead_press_bb", "Overhead Press (Barbell)", T::WeightReps, "shoulders", {"triceps", "upper_back"}, true},
        {"lateral_raise_db", "Lateral Raise (DB)", T::WeightReps, "shoulders", {}, true},
        {"rear_delt_fly_cable", "Face Pull (Cable)", T::WeightReps, "shoulders", {"upper_back"}, true},
        {"triceps_pushdown", "Triceps Pushdown (Cable)", T::WeightReps, "triceps", {}, true},
        {"overhead_triceps_ext", "Overhead Triceps Ext", T::WeightReps, "triceps", {}, true},
        {"pull_up_bw", "Pull Up", T::BodyweightReps, "lats", {"biceps", "upper_back"}, true},
        {"pull_up_assisted", "Pull Up (Assisted)", T::AssistedBodyweight, "lats", {"biceps", "upper_back"}, true},
        {"lat_pulldown_cable", "Lat Pulldown (Cable)", T::WeightReps, "lats", {"biceps"}, true},
        {"barbell_row", "Barbell Row", T::WeightReps, "upper_back", {"lats", "biceps"}, true},
        {"seated_cable_row", "Seated Cable Row", T::WeightReps, "upper_back", {"lats", "biceps"}, true},
        {"shrug_db", "Shrug (DB)", T::WeightReps, "upper_back", {}, true},
        {"barbell_curl", "Barbell Curl", T::WeightReps, "biceps", {}, true},
        {"hammer_curl_db", "Hammer Curl (DB)", T::WeightReps, "biceps", {}, true},
        {"back_squat_bb", "Back Squat (Barbell)", T::WeightReps, "quadriceps", {"glutes", "hamstrings"}, true},
        {"leg_press", "Leg Press (Machine)", T::WeightReps, "quadriceps", {"glutes"}, true},
        {"leg_extension", "Leg Extension (Machine)", T::WeightReps, "quadriceps", {}, true},
        {"romanian_deadlift_bb", "Romanian Deadlift (BB)", T::WeightReps, "hamstrings", {"glutes", "upper_back"}, true},
        {"leg_curl_machine", "Leg Curl (Machine)", T::WeightReps, "hamstrings", {}, true},
        {"hip_thrust_bb", "Hip Thrust (Barbell)", T::WeightReps, "glutes", {"hamstrings"}, true},
        {"calf_raise_standing", "Standing Calf Raise", T::WeightReps, "calves", {}, true},
        {"hanging_knee_raise", "Hanging Knee Raise", T::BodyweightReps, "abdominals", {}, true},
        {"cable_crunch", "Cable Crunch", T::WeightReps, "abdominals", {}, true},
    };
}

namespace {

RoutineExercise MakeEx(const char* id, const char* title, uint16_t restSec, uint16_t setCount) {
    RoutineExercise ex{};
    ex.exerciseId = id;
    ex.titleSnapshot = title;
    ex.restSeconds = restSec;
    ex.sets.assign(setCount, RoutineSetTemplate{SetType::Normal, 0U});
    return ex;
}

}  // namespace

std::vector<Routine> BuildStarterRoutines() {
    Routine push{};
    push.id = "r_push";
    push.title = "Push";
    push.version = 1U;
    push.updatedAtIso = "2026-01-01T00:00:00Z";
    push.updatedAtEpochSec = 1767225600ULL;
    push.exercises = {
        MakeEx("bench_press_barbell", "Bench Press (Barbell)", 120U, 4U),
        MakeEx("incline_bench_db", "Incline Bench Press (DB)", 90U, 3U),
        MakeEx("overhead_press_bb", "Overhead Press (Barbell)", 90U, 3U),
        MakeEx("lateral_raise_db", "Lateral Raise (DB)", 60U, 3U),
        MakeEx("triceps_pushdown", "Triceps Pushdown (Cable)", 60U, 3U),
        MakeEx("push_up_bw", "Push Up", 60U, 2U),
    };

    Routine pull{};
    pull.id = "r_pull";
    pull.title = "Pull";
    pull.version = 1U;
    pull.updatedAtIso = "2026-01-01T00:00:00Z";
    pull.updatedAtEpochSec = 1767225600ULL;
    pull.exercises = {
        MakeEx("pull_up_bw", "Pull Up", 120U, 3U),
        MakeEx("barbell_row", "Barbell Row", 90U, 4U),
        MakeEx("seated_cable_row", "Seated Cable Row", 90U, 3U),
        MakeEx("rear_delt_fly_cable", "Face Pull (Cable)", 60U, 3U),
        MakeEx("barbell_curl", "Barbell Curl", 60U, 3U),
        MakeEx("hammer_curl_db", "Hammer Curl (DB)", 60U, 2U),
    };

    Routine legs{};
    legs.id = "r_legs";
    legs.title = "Legs";
    legs.version = 1U;
    legs.updatedAtIso = "2026-01-01T00:00:00Z";
    legs.updatedAtEpochSec = 1767225600ULL;
    legs.exercises = {
        MakeEx("back_squat_bb", "Back Squat (Barbell)", 150U, 4U),
        MakeEx("romanian_deadlift_bb", "Romanian Deadlift (BB)", 120U, 3U),
        MakeEx("leg_press", "Leg Press (Machine)", 90U, 3U),
        MakeEx("leg_curl_machine", "Leg Curl (Machine)", 60U, 3U),
        MakeEx("calf_raise_standing", "Standing Calf Raise", 60U, 4U),
        MakeEx("hanging_knee_raise", "Hanging Knee Raise", 60U, 3U),
    };

    return {push, pull, legs};
}

}  // namespace player::core
