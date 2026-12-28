#include "application/music/PlaybackService.hpp"

#include <algorithm>
#include <chrono>
#include <random>

namespace player::core {
namespace {

std::string FormatStreamError(platform::StorageError err) {
    if (err == platform::StorageError::NotPresent) {
        return "SD card removed";
    }
    if (err == platform::StorageError::NotFound) {
        return "Track file not found";
    }
    return std::string("Audio read error: ") + platform::ToString(err);
}

uint32_t SeedRng(platform::IClock& clock) {
    const uint64_t ms = clock.NowMs();
    return static_cast<uint32_t>(ms ^ (ms >> 32U) ^ 0x9E3779B9U);
}

}  // namespace

PlaybackService::PlaybackService(platform::IRemovableStorage& sd_storage,
                                 MusicLibraryService& library, platform::IAudioDecoder& decoder,
                                 platform::IAudioOutput& audio_output, platform::IClock& clock,
                                 bool start_worker_thread)
    : sd_storage_(sd_storage),
      library_(library),
      decoder_(decoder),
      audio_output_(audio_output),
      clock_(clock),
      pcm_buffer_(kPumpFrames * kOutputChannels, 0),
      volume_(audio_output.Volume()),
      rng_(SeedRng(clock)) {
    if (start_worker_thread) {
        worker_ = std::thread([this]() { WorkerLoop(); });
    }
}

PlaybackService::~PlaybackService() {
    StopWorker();
    std::lock_guard<std::mutex> lock(mutex_);
    CloseDecoderAndStreamLocked();
    audio_output_.Stop();
}

void PlaybackService::StopWorker() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_worker_ = true;
    }
    wake_cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void PlaybackService::WakeWorker() {
    wake_cv_.notify_all();
}

void PlaybackService::WorkerLoop() {
    while (true) {
        bool should_pump = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (stop_worker_) {
                return;
            }
            if (state_ != PlaybackState::Playing) {
                wake_cv_.wait(lock, [this]() {
                    return stop_worker_ || state_ == PlaybackState::Playing;
                });
                continue;
            }
            should_pump = true;
        }
        if (should_pump) {
#if defined(__cpp_exceptions)
            try {
                if (!PumpOnce()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            } catch (const std::exception& ex) {
                std::lock_guard<std::mutex> lock(mutex_);
                CloseDecoderAndStreamLocked();
                audio_output_.Stop();
                audio_output_.ClearBuffer();
                state_ = PlaybackState::Stopped;
                last_error_ = std::string("Audio fault: ") + ex.what();
            } catch (...) {
                std::lock_guard<std::mutex> lock(mutex_);
                CloseDecoderAndStreamLocked();
                audio_output_.Stop();
                audio_output_.ClearBuffer();
                state_ = PlaybackState::Stopped;
                last_error_ = "Audio fault: unknown error";
            }
#else
            if (!PumpOnce()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
#endif
        }
    }
}

bool PlaybackService::PlayTrack(uint32_t track_id) {
    return PlayQueue({track_id}, 0, false);
}

bool PlaybackService::PlayQueue(const std::vector<uint32_t>& track_ids, std::size_t start_index,
                                bool shuffle_now) {
    if (track_ids.empty()) {
        return false;
    }
    uint32_t recent_id = 0;
    bool opened = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        original_queue_ = track_ids;
        const std::size_t clamped_start = std::min(start_index, track_ids.size() - 1);
        const uint32_t target_id = original_queue_[clamped_start];
        shuffle_ = shuffle_now;
        if (shuffle_) {
            BuildShuffledOrderLocked(target_id);
            queue_index_ = 0;
        } else {
            queue_ = original_queue_;
            queue_index_ = clamped_start;
        }
        opened = OpenTrackAtLocked(queue_index_, recent_id);
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return opened;
}

bool PlaybackService::ShuffleAll() {
    std::vector<uint32_t> ids;
    if (library_.IsUsingPagedIndex()) {
        const uint32_t total = library_.GetIndexedTrackCount();
        if (total == 0U) {
            std::lock_guard<std::mutex> lock(mutex_);
            last_error_ = "No tracks in library";
            return false;
        }
        const uint32_t pick = std::min<uint32_t>(total, 500U);
        ids.reserve(pick);
        for (uint32_t i = 0; i < pick; ++i) {
            const uint32_t idx = static_cast<uint32_t>(rng_() % total);
            Track t{};
            if (library_.ReadIndexedTrackAt(idx, t) &&
                std::find(ids.begin(), ids.end(), t.id) == ids.end()) {
                ids.push_back(t.id);
            }
        }
        if (ids.empty()) {
            return false;
        }
        return PlayQueue(ids, 0U, true);
    }
    const auto& songs = library_.ListAllSongs();
    if (songs.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = "No tracks in library";
        return false;
    }
    ids.reserve(songs.size());
    for (const Track& t : songs) {
        ids.push_back(t.id);
    }
    const std::size_t start = static_cast<std::size_t>(rng_() % ids.size());
    return PlayQueue(ids, start, true);
}

bool PlaybackService::JumpToQueueIndex(std::size_t index) {
    uint32_t recent_id = 0;
    bool opened = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (index >= queue_.size()) {
            return false;
        }
        opened = OpenTrackAtLocked(index, recent_id);
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return opened;
}

bool PlaybackService::RemoveFromQueue(std::size_t index) {
    uint32_t recent_id = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (index >= queue_.size()) {
            return false;
        }
        const uint32_t removed_id = queue_[index];
        queue_.erase(queue_.begin() + static_cast<std::ptrdiff_t>(index));
        const auto orig_it = std::find(original_queue_.begin(), original_queue_.end(), removed_id);
        if (orig_it != original_queue_.end()) {
            original_queue_.erase(orig_it);
        }

        if (queue_.empty()) {
            CloseDecoderAndStreamLocked();
            audio_output_.Stop();
            queue_index_ = 0;
            has_track_ = false;
            current_track_ = Track{};
            state_ = PlaybackState::Stopped;
            position_ms_ = 0;
            duration_ms_ = 0;
            return true;
        }

        if (index < queue_index_) {
            --queue_index_;
            return true;
        }
        if (index > queue_index_) {
            return true;
        }

        queue_index_ = std::min(index, queue_.size() - 1);
        if (state_ == PlaybackState::Playing) {
            OpenTrackAtLocked(queue_index_, recent_id);
        } else {
            CloseDecoderAndStreamLocked();
            audio_output_.Stop();
            state_ = PlaybackState::Stopped;
            Track next_track{};
            const bool found_next = library_.FindTrackCopy(queue_[queue_index_], next_track);
            has_track_ = found_next;
            current_track_ = found_next ? next_track : Track{};
            position_ms_ = 0;
            duration_ms_ = found_next ? next_track.duration_ms : 0;
        }
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return true;
}

std::vector<uint32_t> PlaybackService::GetQueue() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_;
}

bool PlaybackService::Play() {
    uint32_t recent_id = 0;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == PlaybackState::Playing) {
            return true;
        }
        if (state_ == PlaybackState::Paused && active_stream_ != nullptr) {
            state_ = PlaybackState::Playing;
            last_error_.clear();
            audio_output_.Resume();
            ok = true;
        } else if (!queue_.empty()) {
            ok = OpenTrackAtLocked(std::min(queue_index_, queue_.size() - 1), recent_id);
        }
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return ok;
}

void PlaybackService::Pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != PlaybackState::Playing) {
        return;
    }
    state_ = PlaybackState::Paused;
    audio_output_.Pause();
}

void PlaybackService::TogglePlayPause() {
    PlaybackState current = PlaybackState::Stopped;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        current = state_;
    }
    if (current == PlaybackState::Playing) {
        Pause();
        return;
    }
    Play();
}

void PlaybackService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        CloseDecoderAndStreamLocked();
        audio_output_.Stop();
        state_ = PlaybackState::Stopped;
        position_ms_ = 0;
    }
    WakeWorker();
}

bool PlaybackService::Next() {
    uint32_t recent_id = 0;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ok = AdvanceToNextLocked(repeat_mode_ == RepeatMode::All, recent_id);
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return ok;
}

bool PlaybackService::Previous() {
    uint32_t recent_id = 0;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) {
            return false;
        }
        if (has_track_ && position_ms_ > kPreviousRestartThresholdMs && active_stream_ != nullptr) {
            audio_output_.ClearBuffer();
            ok = decoder_.SeekToMs(0);
            position_ms_ = 0;
        } else if (queue_index_ > 0) {
            ok = OpenTrackAtLocked(queue_index_ - 1, recent_id);
        } else if (repeat_mode_ == RepeatMode::All && queue_.size() > 1) {
            ok = OpenTrackAtLocked(queue_.size() - 1, recent_id);
        } else {
            ok = OpenTrackAtLocked(0, recent_id);
        }
    }
    NotifyRecentPlayed(recent_id);
    WakeWorker();
    return ok;
}

bool PlaybackService::SeekToMs(uint64_t position_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!has_track_ || active_stream_ == nullptr) {
        return false;
    }
    const uint64_t target = (duration_ms_ > 0) ? std::min(position_ms, duration_ms_) : position_ms;
    audio_output_.ClearBuffer();
    if (!decoder_.SeekToMs(target)) {
        const platform::StorageError err = decoder_.LastStreamError();
        if (err != platform::StorageError::Ok) {
            HandleStreamErrorLocked(err);
        }
        return false;
    }
    position_ms_ = target;
    return true;
}

bool PlaybackService::SeekRelativeMs(int64_t delta_ms) {
    uint64_t target = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!has_track_ || active_stream_ == nullptr) {
            return false;
        }
        const int64_t candidate = static_cast<int64_t>(position_ms_) + delta_ms;
        target = (candidate <= 0) ? 0ULL : static_cast<uint64_t>(candidate);
    }
    return SeekToMs(target);
}

void PlaybackService::ToggleShuffle() {
    std::lock_guard<std::mutex> lock(mutex_);
    shuffle_ = !shuffle_;
    if (queue_.empty()) {
        return;
    }
    const uint32_t current_id = queue_[std::min(queue_index_, queue_.size() - 1)];
    if (shuffle_) {
        BuildShuffledOrderLocked(current_id);
        queue_index_ = 0;
        return;
    }
    RestoreOriginalOrderLocked(current_id);
}

void PlaybackService::CycleRepeatMode() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (repeat_mode_ == RepeatMode::Off) {
        repeat_mode_ = RepeatMode::All;
    } else if (repeat_mode_ == RepeatMode::All) {
        repeat_mode_ = RepeatMode::One;
    } else {
        repeat_mode_ = RepeatMode::Off;
    }
}

}  // namespace player::core
