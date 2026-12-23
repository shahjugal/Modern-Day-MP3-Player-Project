#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/App.hpp"

namespace player::presentation {

struct HomeItemInfo {
    core::ShellEntry entry;
    const char* title;
    const char* subtitle;
};

struct HomeViewState {
    static constexpr std::size_t kEntryCount = 3;

    std::size_t focusedIndex = 0;
    std::string nowPlayingTitle = "No track playing";
    std::string nowPlayingArtist = "Press Space to play";
    bool isPlaying = false;
    uint8_t volumePercent = 65;

    static const std::array<HomeItemInfo, kEntryCount>& Entries() {
        static const std::array<HomeItemInfo, kEntryCount> kEntries{{
            {core::ShellEntry::Music, "Music", "Library & queue"},
            {core::ShellEntry::Workout, "Workout", "Sessions & timer"},
            {core::ShellEntry::Settings, "Settings", "Display & theme"},
        }};
        return kEntries;
    }
};

}  // namespace player::presentation
