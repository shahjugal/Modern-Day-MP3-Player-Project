#include "workout/WorkoutViewState.hpp"

#include <gtest/gtest.h>

namespace player::presentation {
namespace {

TEST(WorkoutViewStateTest, StartsLogsSetAdvancesRestAndSavesToHistory) {
    WorkoutViewState state = WorkoutViewState::CreateSeeded();
    const std::size_t initialHistory = state.history.size();

    state.StartOrResume();
    EXPECT_TRUE(state.session.active);

    state.AdjustWeight(5);
    EXPECT_EQ(state.session.weightKg, 65u);

    state.AdjustReps(2);
    EXPECT_EQ(state.session.reps, 10u);

    state.LogSet();
    EXPECT_EQ(state.session.completedSets, 2u);
    EXPECT_TRUE(state.session.restActive);

    state.AddRestSeconds(15);
    EXPECT_EQ(state.session.restRemainingSec, 75u);

    state.SkipRest();
    EXPECT_EQ(state.session.restRemainingSec, 0u);
    EXPECT_FALSE(state.session.restActive);

    state.EndAndSave();
    EXPECT_FALSE(state.session.active);
    EXPECT_EQ(state.history.size(), initialHistory + 1);
    EXPECT_FALSE(state.toastMessage.empty());
}

TEST(WorkoutViewStateTest, FormatsClockAndMockExports) {
    const WorkoutViewState state = WorkoutViewState::CreateSeeded();
    EXPECT_EQ(WorkoutViewState::FormatClock(65), "01:05");
    EXPECT_NE(state.FormatMockJsonExport().find("\"sessions\":"), std::string::npos);
    EXPECT_NE(state.FormatMockCsvExport().find("date,title,duration_s"), std::string::npos);
}

}  // namespace
}  // namespace player::presentation
