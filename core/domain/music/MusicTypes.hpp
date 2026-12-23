#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace player::core {

enum class RepeatMode {
    Off,
    All,
    One,
};

enum class PlaybackState {
    Stopped,
    Playing,
    Paused,
};

inline const char* ToString(RepeatMode mode) {
    switch (mode) {
        case RepeatMode::Off:
            return "Off";
        case RepeatMode::All:
            return "All";
        case RepeatMode::One:
            return "One";
    }
    return "Off";
}

inline const char* ToString(PlaybackState state) {
    switch (state) {
        case PlaybackState::Stopped:
            return "Stopped";
        case PlaybackState::Playing:
            return "Playing";
        case PlaybackState::Paused:
            return "Paused";
    }
    return "Stopped";
}

struct Track {
    uint32_t id = 0;
    std::string relative_path;
    std::string title;
    std::string artist;
    std::string album_artist;
    std::string album;
    std::string genre;
    uint16_t track_number = 0;
    uint16_t year = 0;
    uint32_t duration_ms = 0;
    uint64_t file_size_bytes = 0;
    uint8_t rating = 0;  // 0..5
    std::string cover_path;
    std::string gif_path;
    bool has_embedded_art = false;
};

struct Album {
    std::string name;
    std::string artist;
    std::string cover_path;
    std::string gif_path;
    uint32_t track_count = 0;
    std::vector<uint32_t> track_ids;
};

struct Artist {
    std::string name;
    uint32_t track_count = 0;
    uint32_t album_count = 0;
    std::vector<uint32_t> track_ids;
};

struct Playlist {
    uint32_t id = 0;
    std::string name;
    std::vector<uint32_t> track_ids;
};

// Deterministic FNV-1a 32-bit hash over normalized lowercase relative path.
// Guarantees non-zero track IDs so 0 remains a valid sentinel.
inline uint32_t ComputeTrackId(const std::string& relative_path) {
    uint32_t hash = 2166136261U;
    for (char ch : relative_path) {
        unsigned char c = static_cast<unsigned char>(ch == '\\' ? '/' : ch);
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<unsigned char>(c - 'A' + 'a');
        }
        hash ^= c;
        hash *= 16777619U;
    }
    return (hash == 0U) ? 1U : hash;
}

}  // namespace player::core
