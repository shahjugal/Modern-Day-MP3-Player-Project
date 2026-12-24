#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "application/workout/WorkoutDefaults.hpp"
#include "application/workout/WorkoutJson.hpp"
#include "domain/workout/WorkoutTypes.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
namespace {

TEST(WorkoutCoreTest, WeightSteppingIsDriftFreeAndFormatsCleanly) {
    // 10 steps of +5 lb starting from 0 -> exact 50 lb without floating-point drift.
    int32_t g = 0;
    for (int i = 0; i < 10; ++i) {
        g = StepWeightG(g, /*metric=*/false, 50);
    }
    EXPECT_EQ(FormatWeight(g, false, ExerciseType::WeightReps), "50 lb");

    // 2.5 kg steps.
    int32_t kg = 60000;
    kg = StepWeightG(kg, /*metric=*/true, 25);
    EXPECT_EQ(kg, 62500);
    EXPECT_EQ(FormatWeight(kg, true, ExerciseType::WeightReps), "62.5 kg");
    EXPECT_EQ(FormatWeight(60000, true, ExerciseType::WeightReps), "60 kg");

    // Bodyweight, weighted BW, assisted BW (never "-0 kg").
    EXPECT_EQ(FormatWeight(0, true, ExerciseType::BodyweightReps), "BW");
    EXPECT_EQ(FormatWeight(0, true, ExerciseType::WeightedBodyweight), "BW");
    EXPECT_EQ(FormatWeight(0, true, ExerciseType::AssistedBodyweight), "BW");
    EXPECT_EQ(FormatWeight(10000, true, ExerciseType::WeightedBodyweight), "+10 kg");
    EXPECT_EQ(FormatWeight(15000, true, ExerciseType::AssistedBodyweight), "-15 kg");
}

TEST(WorkoutCoreTest, Prs1RmAndAssistedBodyweightEdgeCases) {
    EXPECT_EQ(Estimate1RmG(100000, 0U), 0);
    EXPECT_EQ(Estimate1RmG(0, 10U), 0);
    EXPECT_EQ(Estimate1RmG(100000, 1U), 100000);
    EXPECT_GT(Estimate1RmG(100000, 5U), 115000);

    // Assisted: first set (-1 sentinel) records PR + initial bestReps; lower assist beats higher;
    // 0 g unassisted beats 5 kg assist; volume/1RM stay disabled.
    ExercisePr assisted{};
    assisted.lowestAssistG = -1;
    LoggedSet s1{SetType::Normal, 10000, 8U, true};
    EvaluateSetPrs(ExerciseType::AssistedBodyweight, s1, assisted);
    EXPECT_TRUE(s1.isPrWeight);
    EXPECT_TRUE(s1.isPrReps);
    EXPECT_FALSE(s1.isPr1Rm);
    EXPECT_FALSE(s1.isPrVolume);
    EXPECT_EQ(ComputeWorkingVolumeG(ExerciseType::AssistedBodyweight, s1), 0U);
    ApplySetToPr(ExerciseType::AssistedBodyweight, s1, assisted);
    EXPECT_EQ(assisted.lowestAssistG, 10000);
    EXPECT_EQ(assisted.bestReps, 8U);

    // More assistance (easier) must NOT trigger a PR.
    LoggedSet easier{SetType::Normal, 15000, 12U, true};
    EvaluateSetPrs(ExerciseType::AssistedBodyweight, easier, assisted);
    EXPECT_FALSE(easier.HasAnyPr());

    // 0 g unassisted MUST beat 10 kg assist.
    LoggedSet unassisted{SetType::Normal, 0, 5U, true};
    EvaluateSetPrs(ExerciseType::AssistedBodyweight, unassisted, assisted);
    EXPECT_TRUE(unassisted.isPrWeight);
    ApplySetToPr(ExerciseType::AssistedBodyweight, unassisted, assisted);
    EXPECT_EQ(assisted.lowestAssistG, 0);

    // Warmup excluded; light backoff set suppresses isPrReps spam.
    ExercisePr weighted{};
    LoggedSet warmup{SetType::Warmup, 200000, 10U, true};
    EvaluateSetPrs(ExerciseType::WeightReps, warmup, weighted);
    EXPECT_FALSE(warmup.HasAnyPr());
    EXPECT_EQ(ComputeWorkingVolumeG(ExerciseType::WeightReps, warmup), 0U);

    LoggedSet heavy{SetType::Normal, 100000, 5U, true};
    EvaluateSetPrs(ExerciseType::WeightReps, heavy, weighted);
    EXPECT_TRUE(heavy.isPrWeight);
    ApplySetToPr(ExerciseType::WeightReps, heavy, weighted);

    LoggedSet backoff{SetType::Dropset, 60000, 15U, true};
    EvaluateSetPrs(ExerciseType::WeightReps, backoff, weighted);
    EXPECT_FALSE(backoff.isPrReps);
    EXPECT_TRUE(backoff.isPrVolume);  // 900,000 > 500,000

    // Overflow guard: large weight * reps must stay in uint64_t cleanly.
    LoggedSet huge{SetType::Normal, 1500000, 1000U, true};
    EXPECT_EQ(ComputeWorkingVolumeG(ExerciseType::WeightReps, huge), 1500000000ULL);
}

TEST(WorkoutCoreTest, StreamingJsonPullParserSurrogatesCapsAndDates) {
    const std::string doc =
        R"({"title":"Push \uD83D\uDCAA","n":62.5,"ok":true,"empty":null,"arr":[1,2,{"skip":"x"}]})";
    JsonPullReader r(reinterpret_cast<const uint8_t*>(doc.data()), doc.size());
    JsonToken tok = JsonToken::None;
    ASSERT_TRUE(r.NextValue(tok));
    EXPECT_EQ(tok, JsonToken::ObjectStart);

    std::string key;
    bool end = false;
    int seenKeys = 0;
    while (r.NextObjectKey(key, end) && !end) {
        ASSERT_TRUE(r.NextValue(tok));
        if (key == "title") {
            EXPECT_EQ(tok, JsonToken::String);
            EXPECT_EQ(r.StringValue(), u8"Push \U0001F4AA");
        } else if (key == "n") {
            EXPECT_EQ(tok, JsonToken::Number);
            EXPECT_NEAR(r.DoubleValue(), 62.5, 1e-6);
        } else if (key == "ok") {
            EXPECT_EQ(tok, JsonToken::Bool);
            EXPECT_TRUE(r.BoolValue());
        } else if (key == "empty") {
            EXPECT_EQ(tok, JsonToken::Null);
        } else if (key == "arr") {
            ASSERT_TRUE(r.SkipValue(tok));
        }
        ++seenKeys;
    }
    EXPECT_EQ(seenKeys, 5);
    EXPECT_EQ(r.Error(), JsonError::Ok);

    // Truncated / malformed / too deep rejected cleanly.
    const std::string trunc = R"({"a":"unterminated)";
    JsonPullReader rt(reinterpret_cast<const uint8_t*>(trunc.data()), trunc.size());
    ASSERT_TRUE(rt.NextValue(tok));
    ASSERT_TRUE(rt.NextObjectKey(key, end));
    EXPECT_EQ(key, "a");
    EXPECT_FALSE(rt.NextValue(tok));
    EXPECT_EQ(rt.Error(), JsonError::Truncated);

    const std::string deep(32U, '[');
    JsonPullReader rd(reinterpret_cast<const uint8_t*>(deep.data()), deep.size());
    bool deepOk = true;
    for (int i = 0; i < 20 && deepOk; ++i) {
        deepOk = rd.NextValue(tok);
    }
    EXPECT_FALSE(deepOk);
    EXPECT_EQ(rd.Error(), JsonError::TooDeep);

    // Oversized string truncates cleanly without failing parse.
    const std::string bigVal(2000U, 'x');
    const std::string bigDoc = R"({"note":")" + bigVal + R"("})";
    JsonPullReader rb(reinterpret_cast<const uint8_t*>(bigDoc.data()), bigDoc.size());
    ASSERT_TRUE(rb.NextValue(tok));
    ASSERT_TRUE(rb.NextObjectKey(key, end));
    ASSERT_TRUE(rb.NextValue(tok));
    EXPECT_EQ(rb.StringValue().size(), WorkoutLimits::kMaxJsonStringBytes);
    EXPECT_EQ(rb.Error(), JsonError::Ok);

    // RFC 4180 CSV escaping + pure UTC ISO/Hevy timestamp round-trip.
    EXPECT_EQ(CsvEscapeField("Bench, \"Heavy\"\nSet"), "\"Bench, \"\"Heavy\"\"\nSet\"");
    EXPECT_EQ(CsvEscapeField("Push"), "Push");

    uint64_t epoch = 0U;
    ASSERT_TRUE(ParseUtcIso8601("2026-12-23T19:45:00Z", epoch));
    EXPECT_EQ(FormatUtcIso8601(epoch), "2026-12-23T19:45:00Z");
    EXPECT_EQ(FormatHevyCsvTimestamp(epoch), "23 Dec 2026, 19:45");
    EXPECT_EQ(FormatCompactStamp(epoch), "20261223_194500");
    EXPECT_EQ(FormatShortDate(epoch), "Dec 23");

    // Timezone offset normalized to UTC.
    uint64_t istEpoch = 0U;
    ASSERT_TRUE(ParseUtcIso8601("2026-12-24T01:15:00+05:30", istEpoch));
    EXPECT_EQ(istEpoch, epoch);

    // UTF-8 safe copy never leaves a split multi-byte tail.
    char buf[8]{};
    Utf8SafeCopy(buf, sizeof(buf), u8"Hi \U0001F4AA!");
    EXPECT_STREQ(buf, u8"Hi \U0001F4AA");
}

TEST(WorkoutCoreTest, StarterCatalogAndRoutinesAreValidAndSelfConsistent) {
    const auto exercises = BuildStarterExercises();
    const auto routines = BuildStarterRoutines();
    EXPECT_GE(exercises.size(), 25U);
    EXPECT_EQ(routines.size(), 3U);

    for (const Routine& r : routines) {
        EXPECT_GE(r.version, 1U);
        EXPECT_FALSE(r.exercises.empty());
        for (const RoutineExercise& re : r.exercises) {
            bool found = false;
            for (const ExerciseDef& ex : exercises) {
                if (ex.id == re.exerciseId) {
                    found = true;
                    break;
                }
            }
            EXPECT_TRUE(found) << "Missing exerciseId " << re.exerciseId << " in " << r.title;
            EXPECT_FALSE(re.sets.empty());
        }
    }
}

TEST(WorkoutCoreTest, CalendarBodyPartsAndHhMmSsHelpers) {
    // 1970-01-01 was Thursday (ISO weekday 3), Monday was day -3.
    EXPECT_EQ(IsoWeekdayFromEpochDay(0), 3U);
    EXPECT_EQ(IsoMondayEpochDay(0), -3LL);
    EXPECT_EQ(IsoMondayEpochDay(-1LL), -3LL);
    EXPECT_EQ(IsoMondayEpochDay(-4LL), -10LL);
    // Negative offset wraps safely via FloorDiv86400 (00:30 UTC in EST -5:00 -> previous day!).
    EXPECT_EQ(LocalEpochDay(1800ULL, -300), -1LL);
    // IST +5:30 pushes 19:00 UTC to next local day.
    EXPECT_EQ(LocalEpochDay(19ULL * 3600ULL, 330), 1LL);
    // Leap years
    EXPECT_EQ(DaysInMonth(2024, 2U), 29U);
    EXPECT_EQ(DaysInMonth(2026, 2U), 28U);
    EXPECT_EQ(DaysInMonth(2000, 2U), 29U);
    EXPECT_EQ(DaysInMonth(1900, 2U), 28U);
    EXPECT_EQ(FormatClockHhMmSs(3661U), "01:01:01");
    EXPECT_EQ(FormatClockHhMmSs(360000U), "100:00:00");

    // Every starter exercise maps cleanly to a real BodyPart (none fall into Other).
    const auto exercises = BuildStarterExercises();
    for (const auto& ex : exercises) {
        EXPECT_NE(MapMuscleToBodyPart(ex.primaryMuscle), BodyPart::Other) << ex.id;
    }
    EXPECT_EQ(MapMuscleToBodyPart("biceps"), BodyPart::Biceps);
    EXPECT_EQ(MapMuscleToBodyPart("triceps"), BodyPart::Triceps);
    EXPECT_EQ(MapMuscleToBodyPart("custom_cardio"), BodyPart::Other);
}

}  // namespace
}  // namespace player::core
