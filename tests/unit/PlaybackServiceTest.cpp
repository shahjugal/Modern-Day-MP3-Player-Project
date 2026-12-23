#include "application/music/PlaybackService.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace player::core {
namespace {

using platform::AudioFormat;
using platform::IByteStream;
using platform::SeekOrigin;
using platform::StorageEntry;
using platform::StorageError;
using platform::StorageInfo;

class FakeClock final : public platform::IClock {
public:
    uint64_t now_ms = 123456;
    uint64_t NowMs() const override { return now_ms; }
    void SleepMs(uint32_t ms) override { now_ms += ms; }
};

class FakeInternalStorage final : public platform::IInternalStorage {
public:
    std::unordered_map<std::string, std::vector<uint8_t>> files;

    StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                          std::size_t max_bytes) const override {
        out.clear();
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (it->second.size() > max_bytes) return StorageError::TooLarge;
        out = it->second;
        return StorageError::Ok;
    }

    StorageError WriteFileAtomic(const std::string& path,
                                 const std::vector<uint8_t>& data) override {
        files[path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& path) const override { return files.count(path) > 0; }
    StorageError RemoveFile(const std::string& path) override {
        return files.erase(path) > 0 ? StorageError::Ok : StorageError::NotFound;
    }
    StorageError ListDirectory(const std::string&, std::vector<StorageEntry>& out) const override {
        out.clear();
        return StorageError::Ok;
    }
    StorageError EnsureDirectory(const std::string&) override { return StorageError::Ok; }
    StorageInfo GetInfo() const override {
        return StorageInfo{true, false, false, 16 * 1024 * 1024, 0};
    }
};

class FakeByteStream final : public IByteStream {
public:
    explicit FakeByteStream(std::string id, uint64_t duration_bytes)
        : track_id_tag(std::move(id)), size_(duration_bytes) {}

    std::string track_id_tag;

    StorageError Read(uint8_t*, std::size_t, std::size_t& out_read) override {
        out_read = 0;
        return StorageError::Ok;
    }
    StorageError Seek(int64_t offset, SeekOrigin origin, uint64_t& out_pos) override {
        int64_t base = (origin == SeekOrigin::Current) ? static_cast<int64_t>(pos_)
                       : (origin == SeekOrigin::End)   ? static_cast<int64_t>(size_)
                                                       : 0;
        pos_ = static_cast<uint64_t>(std::max<int64_t>(0, base + offset));
        out_pos = pos_;
        return StorageError::Ok;
    }
    uint64_t Tell() const override { return pos_; }
    uint64_t Size() const override { return size_; }

private:
    uint64_t size_ = 0;
    uint64_t pos_ = 0;
};

class FakeRemovableStorage final : public platform::IRemovableStorage {
public:
    bool mounted = true;
    std::unordered_map<std::string, std::vector<uint8_t>> files;

    StorageError ReadFile(const std::string& path, std::vector<uint8_t>& out,
                          std::size_t max_bytes) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (it->second.size() > max_bytes) return StorageError::TooLarge;
        out = it->second;
        return StorageError::Ok;
    }

    StorageError ReadFileRange(const std::string& path, uint64_t offset, std::vector<uint8_t>& out,
                               std::size_t max_bytes) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        if (offset >= it->second.size()) return StorageError::Ok;
        const std::size_t n = static_cast<std::size_t>(
            std::min<uint64_t>(it->second.size() - offset, max_bytes));
        out.assign(it->second.begin() + static_cast<std::ptrdiff_t>(offset),
                   it->second.begin() + static_cast<std::ptrdiff_t>(offset + n));
        return StorageError::Ok;
    }

    StorageError OpenReadStream(const std::string& path,
                                std::unique_ptr<IByteStream>& out) const override {
        out.reset();
        if (!mounted) return StorageError::NotPresent;
        const auto it = files.find(path);
        if (it == files.end()) return StorageError::NotFound;
        out = std::make_unique<FakeByteStream>(path, it->second.size());
        return StorageError::Ok;
    }

    StorageError WriteFileAtomic(const std::string& path,
                                 const std::vector<uint8_t>& data) override {
        if (!mounted) return StorageError::NotPresent;
        files[path] = data;
        return StorageError::Ok;
    }

    bool Exists(const std::string& path) const override { return mounted && files.count(path) > 0; }
    StorageError RemoveFile(const std::string& path) override {
        if (!mounted) return StorageError::NotPresent;
        return files.erase(path) > 0 ? StorageError::Ok : StorageError::NotFound;
    }

    StorageError ListDirectory(const std::string& dir,
                               std::vector<StorageEntry>& out) const override {
        out.clear();
        if (!mounted) return StorageError::NotPresent;
        const std::string prefix = dir.empty() ? "" : (dir + "/");
        bool found = false;
        for (const auto& kv : files) {
            if (kv.first.compare(0, prefix.size(), prefix) != 0) continue;
            found = true;
            const std::string name = kv.first.substr(prefix.size());
            out.push_back(StorageEntry{name, kv.first, false, kv.second.size()});
        }
        std::sort(out.begin(), out.end(),
                  [](const StorageEntry& a, const StorageEntry& b) { return a.name < b.name; });
        return found ? StorageError::Ok : StorageError::NotFound;
    }

    StorageError EnsureDirectory(const std::string&) override {
        return mounted ? StorageError::Ok : StorageError::NotPresent;
    }

    StorageInfo GetInfo() const override {
        return StorageInfo{mounted, false, false, 64ULL * 1024 * 1024 * 1024, 0};
    }
};

class FakeAudioDecoder final : public platform::IAudioDecoder {
public:
    uint64_t duration_ms = 10000;
    uint64_t position_ms = 0;
    uint64_t ms_per_pump = 2500;
    StorageError next_error = StorageError::Ok;
    bool open = false;
    int open_count = 0;

    bool Open(IByteStream&) override {
        open = true;
        position_ms = 0;
        next_error = StorageError::Ok;
        ++open_count;
        return true;
    }

    std::size_t ReadPcmFrames(int16_t* out, std::size_t max_frames) override {
        if (!open || next_error != StorageError::Ok) {
            return 0;
        }
        if (position_ms >= duration_ms) {
            return 0;
        }
        const std::size_t frames = std::min<std::size_t>(max_frames, 256);
        std::fill_n(out, frames * 2, int16_t{100});
        position_ms = std::min(duration_ms, position_ms + ms_per_pump);
        return frames;
    }

    bool SeekToMs(uint64_t pos) override {
        if (!open) return false;
        position_ms = std::min(pos, duration_ms);
        return true;
    }

    AudioFormat GetFormat() const override { return AudioFormat{44100, 2}; }
    uint64_t GetPositionMs() const override { return position_ms; }
    uint64_t GetDurationMs() const override { return duration_ms; }
    StorageError LastStreamError() const override { return next_error; }
    void Close() override { open = false; }
};

class FakeAudioOutput final : public platform::IAudioOutput {
public:
    std::atomic<int> clear_count{0};
    std::atomic<int> stop_count{0};
    std::atomic<int> start_count{0};
    std::atomic<int> pause_count{0};
    std::atomic<std::size_t> samples_written{0};
    std::atomic<uint8_t> volume{65};
    std::atomic<bool> muted{false};
    std::size_t writable = 8192;

    bool Configure(uint32_t, uint8_t) override { return true; }
    void Start() override { ++start_count; }
    void Pause() override { ++pause_count; }
    void Resume() override { ++start_count; }
    void Stop() override { ++stop_count; }
    void ClearBuffer() override { ++clear_count; }
    void Close() override {}
    std::size_t WriteSamples(const int16_t*, std::size_t count) override {
        samples_written += count;
        return count;
    }
    std::size_t GetWritableSamples() const override { return writable; }
    void SetVolume(uint8_t v) override { volume = std::min<uint8_t>(v, 100U); }
    uint8_t Volume() const override { return volume; }
    void SetMuted(bool m) override { muted = m; }
    bool IsMuted() const override { return muted; }
};

struct Harness {
    FakeClock clock;
    FakeInternalStorage internal;
    FakeRemovableStorage sd;
    FakeAudioDecoder decoder;
    FakeAudioOutput output;
    MusicLibraryService library{sd, internal};
    std::vector<uint32_t> track_ids;

    void SeedTracks(int count) {
        for (int i = 1; i <= count; ++i) {
            const std::string path = "Music/song_" + std::to_string(i) + ".mp3";
            sd.files[path] = std::vector<uint8_t>(128, 0);
        }
        ASSERT_EQ(library.ScanAndRebuildCache(), LibraryStatus::Ok);
        track_ids.clear();
        for (const Track& t : library.ListAllSongs()) {
            track_ids.push_back(t.id);
        }
    }
};

TEST(PlaybackServiceTest, PlayPauseToggleStopAndRecordsRecentlyPlayed) {
    Harness h;
    h.SeedTracks(2);
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    ASSERT_TRUE(svc.PlayTrack(h.track_ids[0]));
    auto snap = svc.GetSnapshot();
    EXPECT_EQ(snap.state, PlaybackState::Playing);
    EXPECT_TRUE(snap.has_track);
    EXPECT_EQ(snap.current_track.id, h.track_ids[0]);
    ASSERT_EQ(h.library.ListRecentlyPlayed().size(), 1u);
    EXPECT_EQ(h.library.ListRecentlyPlayed()[0].id, h.track_ids[0]);

    svc.TogglePlayPause();
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Paused);
    svc.TogglePlayPause();
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Playing);

    svc.Stop();
    snap = svc.GetSnapshot();
    EXPECT_EQ(snap.state, PlaybackState::Stopped);
    EXPECT_EQ(snap.position_ms, 0u);
}

TEST(PlaybackServiceTest, AutoAdvanceAndRepeatModes) {
    Harness h;
    h.SeedTracks(2);
    h.decoder.duration_ms = 5000;
    h.decoder.ms_per_pump = 5000;
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    // Repeat::Off advances 0 -> 1 then stops at EOF.
    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 0, false));
    ASSERT_TRUE(svc.PumpOnce());  // fills track 0 to duration
    ASSERT_TRUE(svc.PumpOnce());  // EOF -> advances to track 1
    EXPECT_EQ(svc.GetSnapshot().queue_index, 1u);
    ASSERT_TRUE(svc.PumpOnce());  // fills track 1 to duration
    EXPECT_FALSE(svc.PumpOnce()); // EOF -> stops
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Stopped);

    // Repeat::All wraps 1 -> 0.
    svc.CycleRepeatMode();
    EXPECT_EQ(svc.GetSnapshot().repeat_mode, RepeatMode::All);
    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 1, false));
    ASSERT_TRUE(svc.PumpOnce());
    ASSERT_TRUE(svc.PumpOnce());
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Playing);
    EXPECT_EQ(svc.GetSnapshot().queue_index, 0u);

    // Repeat::One replays current track at EOF.
    svc.CycleRepeatMode();
    EXPECT_EQ(svc.GetSnapshot().repeat_mode, RepeatMode::One);
    const int before_opens = h.decoder.open_count;
    ASSERT_TRUE(svc.PumpOnce());
    ASSERT_TRUE(svc.PumpOnce());
    EXPECT_EQ(h.decoder.open_count, before_opens + 1);
    EXPECT_EQ(svc.GetSnapshot().queue_index, 0u);
}

TEST(PlaybackServiceTest, PreviousRestartRuleAndSeekClamping) {
    Harness h;
    h.SeedTracks(3);
    h.decoder.duration_ms = 10000;
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 1, false));
    ASSERT_TRUE(svc.SeekToMs(99999));
    EXPECT_EQ(svc.GetSnapshot().position_ms, 10000u);
    ASSERT_TRUE(svc.SeekRelativeMs(-15000));
    EXPECT_EQ(svc.GetSnapshot().position_ms, 0u);
    ASSERT_TRUE(svc.SeekRelativeMs(4000));
    EXPECT_EQ(svc.GetSnapshot().position_ms, 4000u);

    // > 3000ms restarts current track instead of stepping back.
    const int clears_before = h.output.clear_count;
    ASSERT_TRUE(svc.Previous());
    EXPECT_EQ(svc.GetSnapshot().queue_index, 1u);
    EXPECT_EQ(svc.GetSnapshot().position_ms, 0u);
    EXPECT_GT(h.output.clear_count, clears_before);

    // <= 3000ms jumps to previous track.
    ASSERT_TRUE(svc.Previous());
    EXPECT_EQ(svc.GetSnapshot().queue_index, 0u);
}

TEST(PlaybackServiceTest, ShufflePinsCurrentTrackSupportsBackHistoryAndRestoresOrder) {
    Harness h;
    h.SeedTracks(6);
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 2, false));
    const uint32_t pinned_id = h.track_ids[2];
    svc.ToggleShuffle();

    auto q = svc.GetQueue();
    ASSERT_EQ(q.size(), 6u);
    EXPECT_EQ(q[0], pinned_id);
    EXPECT_EQ(svc.GetSnapshot().queue_index, 0u);
    EXPECT_TRUE(svc.GetSnapshot().shuffle);

    // Step forward twice, then back twice -> returns to pinned track via shuffle history.
    ASSERT_TRUE(svc.Next());
    const uint32_t second_id = svc.GetSnapshot().current_track.id;
    ASSERT_TRUE(svc.Next());
    ASSERT_TRUE(svc.Previous());
    EXPECT_EQ(svc.GetSnapshot().current_track.id, second_id);
    ASSERT_TRUE(svc.Previous());
    EXPECT_EQ(svc.GetSnapshot().current_track.id, pinned_id);

    svc.ToggleShuffle();
    EXPECT_FALSE(svc.GetSnapshot().shuffle);
    EXPECT_EQ(svc.GetQueue(), h.track_ids);
    EXPECT_EQ(svc.GetSnapshot().queue_index, 2u);
}

TEST(PlaybackServiceTest, MidTrackSdRemovalClearsBufferAndRecoversWhenReinserted) {
    Harness h;
    h.SeedTracks(2);
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 0, false));
    const int clears_before = h.output.clear_count;
    h.decoder.next_error = StorageError::NotPresent;
    h.sd.mounted = false;

    EXPECT_FALSE(svc.PumpOnce());
    auto snap = svc.GetSnapshot();
    EXPECT_EQ(snap.state, PlaybackState::Stopped);
    EXPECT_EQ(snap.last_error, "SD card removed");
    EXPECT_GT(h.output.clear_count, clears_before);

    // Re-insert SD and verify playback resumes cleanly.
    h.sd.mounted = true;
    ASSERT_TRUE(svc.PlayTrack(h.track_ids[1]));
    snap = svc.GetSnapshot();
    EXPECT_EQ(snap.state, PlaybackState::Playing);
    EXPECT_TRUE(snap.last_error.empty());
    EXPECT_EQ(snap.current_track.id, h.track_ids[1]);
}

TEST(PlaybackServiceTest, QueueRemovalAdjustsIndexAndVolumeCallbackFires) {
    Harness h;
    h.SeedTracks(3);
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, false);

    uint8_t observed_vol = 0;
    svc.SetVolumeChangedCallback([&observed_vol](uint8_t v) { observed_vol = v; });
    svc.SetVolume(150);
    EXPECT_EQ(observed_vol, 100u);
    EXPECT_EQ(h.output.Volume(), 100u);

    ASSERT_TRUE(svc.PlayQueue(h.track_ids, 2, false));
    ASSERT_TRUE(svc.RemoveFromQueue(0));
    EXPECT_EQ(svc.GetSnapshot().queue_index, 1u);
    EXPECT_EQ(svc.GetSnapshot().queue_size, 2u);

    // Remove remaining tracks cleanly.
    ASSERT_TRUE(svc.RemoveFromQueue(1));
    ASSERT_TRUE(svc.RemoveFromQueue(0));
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Stopped);
    EXPECT_FALSE(svc.GetSnapshot().has_track);
    EXPECT_EQ(svc.GetSnapshot().queue_size, 0u);
}

TEST(PlaybackServiceTest, WorkerThreadPumpsToCompletionAndJoinsCleanly) {
    Harness h;
    h.SeedTracks(1);
    h.decoder.duration_ms = 5000;
    h.decoder.ms_per_pump = 2500;
    PlaybackService svc(h.sd, h.library, h.decoder, h.output, h.clock, true);

    ASSERT_TRUE(svc.PlayTrack(h.track_ids[0]));
    for (int i = 0; i < 100 && svc.GetSnapshot().state == PlaybackState::Playing; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(svc.GetSnapshot().state, PlaybackState::Stopped);
    EXPECT_GT(h.output.samples_written.load(), 0u);
}

}  // namespace
}  // namespace player::core
