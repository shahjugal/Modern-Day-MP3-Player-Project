#include "common/navigation/NavigationStack.hpp"

#include <gtest/gtest.h>

#include <string>

namespace player::presentation {
namespace {

TEST(NavigationStackTest, GuardsAgainstPoppingRoot) {
    NavigationStack<std::string> stack;
    stack.Push("Home");

    EXPECT_EQ(stack.Depth(), 1u);
    EXPECT_FALSE(stack.CanPop());

    StackEntry<std::string> removed{};
    EXPECT_FALSE(stack.Pop(removed));
    EXPECT_EQ(stack.Top()->screen, "Home");
}

TEST(NavigationStackTest, SavesAndRestoresFocusIndexAcrossPushAndPop) {
    NavigationStack<std::string> stack;
    stack.Push("Home");

    // Leave Home with Workout (index 1) focused.
    stack.Push("Workout", 1);
    EXPECT_EQ(stack.Depth(), 2u);
    EXPECT_EQ(stack.Top()->screen, "Workout");

    // Leave Workout with item 2 focused.
    stack.Push("ActiveSession", 2);
    EXPECT_EQ(stack.Depth(), 3u);

    StackEntry<std::string> removed{};
    ASSERT_TRUE(stack.Pop(removed));
    EXPECT_EQ(removed.screen, "ActiveSession");
    EXPECT_EQ(stack.Top()->screen, "Workout");
    EXPECT_EQ(stack.Top()->savedFocusIndex, 2u);

    ASSERT_TRUE(stack.Pop(removed));
    EXPECT_EQ(removed.screen, "Workout");
    EXPECT_EQ(stack.Top()->screen, "Home");
    EXPECT_EQ(stack.Top()->savedFocusIndex, 1u);
}

TEST(NavigationStackTest, PopToRootUnwindsMultipleLevelsAndPreservesRootFocus) {
    NavigationStack<std::string> stack;
    stack.Push("Home");
    stack.Push("Music", 2);
    stack.Push("Albums", 3);
    stack.Push("AlbumDetail", 5);

    auto removed = stack.PopToRoot();
    ASSERT_EQ(removed.size(), 3u);
    EXPECT_EQ(removed[0].screen, "AlbumDetail");
    EXPECT_EQ(removed[1].screen, "Albums");
    EXPECT_EQ(removed[2].screen, "Music");

    ASSERT_EQ(stack.Depth(), 1u);
    EXPECT_EQ(stack.Top()->screen, "Home");
    EXPECT_EQ(stack.Top()->savedFocusIndex, 2u);
}

}  // namespace
}  // namespace player::presentation
