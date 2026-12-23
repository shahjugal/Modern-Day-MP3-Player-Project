#include "music/MusicViewState.hpp"

#include <gtest/gtest.h>

namespace player::presentation {
namespace {

TEST(MusicViewStateTest, PlaybackNavigationAndRepeatModes) {
    MusicViewState state = MusicViewState::CreateSeeded();
    ASSERT_FALSE(state.isPlaying);
    state.TogglePlayPause();
    EXPECT_TRUE(state.isPlaying);

    state.NextTrack();
    EXPECT_EQ(state.queueCursor, 1u);
    EXPECT_EQ(state.elapsedSec, 0u);

    state.PrevTrack();
    EXPECT_EQ(state.queueCursor, 0u);

    state.CycleRepeat();
    EXPECT_EQ(state.repeatMode, RepeatMode::All);
    state.CycleRepeat();
    EXPECT_EQ(state.repeatMode, RepeatMode::One);
    state.CycleRepeat();
    EXPECT_EQ(state.repeatMode, RepeatMode::Off);
}

TEST(MusicViewStateTest, ArtworkBgTierFallsBackWhenGifDisabled) {
    MusicViewState state = MusicViewState::CreateSeeded();
    state.SelectTrack(0);  // hasGif = true, hasCoverColor = true
    EXPECT_EQ(state.ActiveBgTier(), ArtworkBgTier::SongGif);

    state.animatedArtworkEnabled = false;
    EXPECT_EQ(state.ActiveBgTier(), ArtworkBgTier::CoverColor);

    state.SelectTrack(2);  // hasGif = false, hasCoverColor = false
    EXPECT_EQ(state.ActiveBgTier(), ArtworkBgTier::Fallback);
}

TEST(MusicViewStateTest, RatingPlaylistsAndShuffleAll) {
    MusicViewState state = MusicViewState::CreateSeeded();
    state.SetCurrentRating(5);
    EXPECT_EQ(state.CurrentTrack().rating, 5u);
    state.SetCurrentRating(9);
    EXPECT_EQ(state.CurrentTrack().rating, 5u);

    const std::size_t before = state.playlists.size();
    const std::string created = state.CreateMockPlaylist();
    EXPECT_EQ(state.playlists.size(), before + 1);
    EXPECT_FALSE(created.empty());

    state.ShuffleAll();
    EXPECT_TRUE(state.shuffleEnabled);
    EXPECT_TRUE(state.isPlaying);
    EXPECT_EQ(state.queue.size(), state.tracks.size());
}

TEST(MusicViewStateTest, FormatsDurationAndFiltersLibraryCategories) {
    EXPECT_EQ(MusicViewState::FormatDuration(74), "1:14");
    EXPECT_EQ(MusicViewState::FormatDuration(222), "3:42");

    const MusicViewState state = MusicViewState::CreateSeeded();
    EXPECT_EQ(state.UniqueAlbums().size(), 3u);
    EXPECT_EQ(state.UniqueArtists().size(), 3u);
    EXPECT_EQ(state.UniqueGenres().size(), 3u);
    EXPECT_EQ(state.TracksMatching(MusicCategory::Albums, "Midnight Echoes").size(), 2u);
}

}  // namespace
}  // namespace player::presentation
