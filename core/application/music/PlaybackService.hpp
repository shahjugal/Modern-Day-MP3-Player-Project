#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "application/music/MusicLibraryService.hpp"
#include "domain/music/MusicTypes.hpp"
#include "domain/settings/UserSettings.hpp"
#include "platform/IAudioDecoder.hpp"
#include "platform/IAudioOutput.hpp"
#include "platform/IByteStream.hpp"
#include "platform/IClock.hpp"
#include "platform/IRemovableStorage.hpp"

namespace player::core {

struct PlaybackSnapshot {
    PlaybackState state = PlaybackState::Stopped;
    bool has_track = false;
    Track current_track{};
    uint64_t position_ms = 0;
    uint64_t duration_ms = 0;
    uint8_t volume = 65;
    bool shuffle = false;
    RepeatMode repeat_mode = RepeatMode::Off;
    std::size_t queue_index = 0;
    std::size_t queue_size = 0;
    std::string last_error;
};

// Application-level audio playback service independent of UI/screen lifecycle.
// Owns a background worker thread running PumpOnce(), keeping FreeRTOS task porting trivial.
class PlaybackService {
public:
    using VolumeChangedCallback = std::function<void(uint8_t)>;

    static constexpr uint8_t kOutputChannels = 2U;
    static constexpr std::size_t kPumpFrames = 1024U;
    static constexpr uint64_t kPreviousRestartThresholdMs = 3000ULL;

    PlaybackService(platform::IRemovableStorage& sd_storage, MusicLibraryService& library,
                    platform::IAudioDecoder& decoder, platform::IAudioOutput& audio_output,
                    platform::IClock& clock, bool start_worker_thread = true);
    ~PlaybackService();

    PlaybackService(const PlaybackService&) = delete;
    PlaybackService& operator=(const PlaybackService&) = delete;

    // Queue & transport controls.
    bool PlayTrack(uint32_t track_id);
    bool PlayQueue(const std::vector<uint32_t>& track_ids, std::size_t start_index = 0,
                   bool shuffle_now = false);
    bool ShuffleAll();
    bool JumpToQueueIndex(std::size_t index);
    bool RemoveFromQueue(std::size_t index);
    std::vector<uint32_t> GetQueue() const;

    bool Play();
    void Pause();
    void TogglePlayPause();
    void Stop();
    bool Next();
    bool Previous();

    bool SeekToMs(uint64_t position_ms);
    bool SeekRelativeMs(int64_t delta_ms);

    void ToggleShuffle();
    void CycleRepeatMode();
    void SetVolume(uint8_t volume_percent);
    void SetAudioOptions(EqPreset eq_preset, int8_t balance_lr, bool mono_audio,
                         uint8_t crossfade_sec);
    void HandleStorageRemoved();

    void SetVolumeChangedCallback(VolumeChangedCallback cb);

    // Single bounded decode->output pump step (called by worker thread or deterministic tests).
    // Returns true if audio samples were written or playback transitioned tracks.
    bool PumpOnce();

    // Lock-free profiling stats for ESP32-S3 Developer Info (safe to poll from UI task).
    uint32_t AudioPumpMaxUs() const { return max_pump_us_.load(std::memory_order_relaxed); }
    uint32_t AudioPumpCalls() const { return pump_calls_.load(std::memory_order_relaxed); }
    void ResetAudioPumpStats() {
        max_pump_us_.store(0U, std::memory_order_relaxed);
        pump_calls_.store(0U, std::memory_order_relaxed);
    }

    PlaybackSnapshot GetSnapshot() const;

private:
    void WorkerLoop();
    void StopWorker();
    void WakeWorker();

    bool OpenTrackAtLocked(std::size_t index, uint32_t& out_recent_track_id);
    bool AdvanceAfterEofLocked(uint32_t& out_recent_track_id);
    bool AdvanceToNextLocked(bool wrap, uint32_t& out_recent_track_id);
    void HandleStreamErrorLocked(platform::StorageError err);
    void CloseDecoderAndStreamLocked();
    void BuildShuffledOrderLocked(uint32_t pinned_track_id);
    void RestoreOriginalOrderLocked(uint32_t current_track_id);
    void NotifyRecentPlayed(uint32_t track_id);
    void NotifyVolumeChanged(uint8_t volume);
    void ApplyAudioDspLocked(int16_t* pcm, std::size_t frames);
    std::size_t FindIndexOfTrackLocked(const std::vector<uint32_t>& list, uint32_t track_id) const;

    platform::IRemovableStorage& sd_storage_;
    MusicLibraryService& library_;
    platform::IAudioDecoder& decoder_;
    platform::IAudioOutput& audio_output_;
    platform::IClock& clock_;

    mutable std::mutex mutex_;
    std::condition_variable wake_cv_;
    std::thread worker_;
    bool stop_worker_ = false;

    std::unique_ptr<platform::IByteStream> active_stream_;
    std::vector<int16_t> pcm_buffer_;
    std::vector<uint32_t> original_queue_;
    std::vector<uint32_t> queue_;
    std::size_t queue_index_ = 0;

    PlaybackState state_ = PlaybackState::Stopped;
    bool has_track_ = false;
    Track current_track_{};
    uint64_t position_ms_ = 0;
    uint64_t duration_ms_ = 0;
    uint8_t volume_ = 65;
    EqPreset eq_preset_ = EqPreset::Flat;
    int8_t balance_lr_ = 0;
    bool mono_audio_ = false;
    uint8_t crossfade_sec_ = 0;
    int32_t lp_state_[2]{};
    bool shuffle_ = false;
    RepeatMode repeat_mode_ = RepeatMode::Off;
    std::string last_error_;

    VolumeChangedCallback on_volume_changed_;
    std::mt19937 rng_;
    std::atomic<uint32_t> max_pump_us_{0U};
    std::atomic<uint32_t> pump_calls_{0U};
};

}  // namespace player::core
