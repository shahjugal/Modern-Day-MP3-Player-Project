#include "application/music/PlaybackService.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "application/music/MusicLibraryService.hpp"

namespace player::core {
namespace {

std::string FormatStreamError(const platform::StorageError err) {
    if (err == platform::StorageError::NotPresent) {
        return "SD card removed";
    }
    if (err == platform::StorageError::NotFound) {
        return "Track file not found";
    }
    return std::string("Audio read error: ") + platform::ToString(err);
}

void ApplyThreeBandEqFrame(int32_t* samples, int32_t* lpState, const int32_t lowGainQ8,
                           const int32_t midGainQ8, const int32_t highGainQ8) {
    for (int channelIdx = 0; channelIdx < 2; ++channelIdx) {
        lpState[channelIdx] += (samples[channelIdx] - lpState[channelIdx]) / 16;
        const int32_t lowBand = lpState[channelIdx];
        const int32_t residual = samples[channelIdx] - lowBand;
        const int32_t highBand = residual / 3;
        const int32_t midBand = residual - highBand;
        samples[channelIdx] =
            (lowBand * lowGainQ8 + midBand * midGainQ8 + highBand * highGainQ8) >> 8;
    }
}

}  // namespace

void PlaybackService::SetVolume(const uint8_t volumePercent) {
    const uint8_t clamped = std::min<uint8_t>(volumePercent, 100U);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        volume_ = clamped;
        audio_output_.SetVolume(clamped);
    }
    NotifyVolumeChanged(clamped);
}

void PlaybackService::SetAudioOptions(const EqPreset eqPreset, const int8_t balanceLr,
                                      const bool monoAudio, const uint8_t crossfadeSec) {
    std::lock_guard<std::mutex> lock(mutex_);
    eq_preset_ = eqPreset;
    balance_lr_ = std::clamp<int8_t>(balanceLr, -100, 100);
    mono_audio_ = monoAudio;
    crossfade_sec_ = std::min<uint8_t>(crossfadeSec, 10U);
}

void PlaybackService::ApplyAudioDspLocked(int16_t* pcm, const std::size_t frames) {
    if (eq_preset_ == EqPreset::Flat && balance_lr_ == 0 && !mono_audio_ && crossfade_sec_ == 0U) {
        return;
    }
    // Lightweight fixed-point 3-band EQ, mono fold, L/R balance & single-decoder fade envelope.
    int32_t lowGainQ8 = 256;
    int32_t midGainQ8 = 256;
    int32_t highGainQ8 = 256;
    switch (eq_preset_) {
        case EqPreset::BassBoost: lowGainQ8 = 360; midGainQ8 = 248; highGainQ8 = 230; break;
        case EqPreset::Vocal:     lowGainQ8 = 200; midGainQ8 = 330; highGainQ8 = 240; break;
        case EqPreset::Rock:      lowGainQ8 = 330; midGainQ8 = 210; highGainQ8 = 320; break;
        case EqPreset::Jazz:      lowGainQ8 = 285; midGainQ8 = 270; highGainQ8 = 290; break;
        case EqPreset::Flat:      break;
    }
    const int32_t gainL = (balance_lr_ > 0) ? (256 - (balance_lr_ * 256) / 100) : 256;
    const int32_t gainR = (balance_lr_ < 0) ? (256 + (balance_lr_ * 256) / 100) : 256;
    int32_t fadeQ8 = 256;
    const uint64_t fadeMs = static_cast<uint64_t>(crossfade_sec_) * 1000ULL;
    if (fadeMs > 0ULL && duration_ms_ > fadeMs * 2ULL) {
        if (position_ms_ < fadeMs) {
            fadeQ8 = static_cast<int32_t>((position_ms_ * 256ULL) / fadeMs);
        } else if (duration_ms_ - position_ms_ < fadeMs) {
            fadeQ8 = static_cast<int32_t>(((duration_ms_ - position_ms_) * 256ULL) / fadeMs);
        }
    }
    for (std::size_t frameIdx = 0U; frameIdx < frames; ++frameIdx) {
        int32_t samples[2] = {pcm[frameIdx * 2U], pcm[frameIdx * 2U + 1U]};
        if (mono_audio_) {
            const int32_t monoSample = (samples[0] + samples[1]) / 2;
            samples[0] = monoSample;
            samples[1] = monoSample;
        }
        if (eq_preset_ != EqPreset::Flat) {
            ApplyThreeBandEqFrame(samples, lp_state_, lowGainQ8, midGainQ8, highGainQ8);
        }
        const int32_t outL = (((samples[0] * gainL) >> 8) * fadeQ8) >> 8;
        const int32_t outR = (((samples[1] * gainR) >> 8) * fadeQ8) >> 8;
        pcm[frameIdx * 2U] = static_cast<int16_t>(std::clamp<int32_t>(outL, -32768, 32767));
        pcm[frameIdx * 2U + 1U] = static_cast<int16_t>(std::clamp<int32_t>(outR, -32768, 32767));
    }
}

void PlaybackService::HandleStorageRemoved() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == PlaybackState::Stopped && active_stream_ == nullptr) {
            return;
        }
        HandleStreamErrorLocked(platform::StorageError::NotPresent);
    }
    WakeWorker();
}

void PlaybackService::SetVolumeChangedCallback(VolumeChangedCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    on_volume_changed_ = std::move(cb);
}

bool PlaybackService::PumpOnce() {
    const auto pumpStart = std::chrono::steady_clock::now();
    uint32_t recent_id = 0;
    bool did_work = false;
    auto recordTiming = [this, pumpStart]() {
        const auto us = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - pumpStart)
                .count());
        pump_calls_.fetch_add(1U, std::memory_order_relaxed);
        uint32_t prev = max_pump_us_.load(std::memory_order_relaxed);
        while (us > prev &&
               !max_pump_us_.compare_exchange_weak(prev, us, std::memory_order_relaxed)) {
        }
    };
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != PlaybackState::Playing || active_stream_ == nullptr) {
            return false;
        }
        const std::size_t writable = audio_output_.GetWritableSamples();
        if (writable < kOutputChannels) {
            return false;
        }
        const std::size_t max_frames = std::min(kPumpFrames, writable / kOutputChannels);
        const std::size_t frames = decoder_.ReadPcmFrames(pcm_buffer_.data(), max_frames);
        if (frames > 0U) {
            const uint64_t pos = decoder_.GetPositionMs();
            position_ms_ = (duration_ms_ > 0ULL) ? std::min(pos, duration_ms_) : pos;
            ApplyAudioDspLocked(pcm_buffer_.data(), frames);
            audio_output_.WriteSamples(pcm_buffer_.data(), frames * kOutputChannels);
            recordTiming();
            return true;
        }
        const platform::StorageError err = decoder_.LastStreamError();
        if (err != platform::StorageError::Ok) {
            HandleStreamErrorLocked(err);
            recordTiming();
            return false;
        }
        did_work = AdvanceAfterEofLocked(recent_id);
    }
    NotifyRecentPlayed(recent_id);
    recordTiming();
    return did_work;
}

PlaybackSnapshot PlaybackService::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    PlaybackSnapshot snap;
    snap.state = state_;
    snap.has_track = has_track_;
    snap.current_track = current_track_;
    snap.position_ms = position_ms_;
    snap.duration_ms = duration_ms_;
    snap.volume = volume_;
    snap.shuffle = shuffle_;
    snap.repeat_mode = repeat_mode_;
    snap.queue_index = queue_index_;
    snap.queue_size = queue_.size();
    snap.last_error = last_error_;
    return snap;
}

bool PlaybackService::OpenTrackAtLocked(std::size_t index, uint32_t& out_recent_track_id) {
    out_recent_track_id = 0;
    if (index >= queue_.size()) {
        return false;
    }

    Track track_copy{};
    const bool found_track = library_.FindTrackCopy(queue_[index], track_copy);
    CloseDecoderAndStreamLocked();
    audio_output_.Stop();
    queue_index_ = index;

    if (!found_track) {
        has_track_ = false;
        state_ = PlaybackState::Stopped;
        last_error_ = "Track missing from library";
        return false;
    }

    const Track* track = &track_copy;

    current_track_ = *track;
    has_track_ = true;
    position_ms_ = 0;
    duration_ms_ = track->duration_ms;
    lp_state_[0] = 0;
    lp_state_[1] = 0;

    std::unique_ptr<platform::IByteStream> stream;
    const platform::StorageError err = sd_storage_.OpenReadStream(track->relative_path, stream);
    if (err != platform::StorageError::Ok || stream == nullptr) {
        state_ = PlaybackState::Stopped;
        last_error_ = FormatStreamError(err);
        return false;
    }

    if (!decoder_.Open(*stream)) {
        const platform::StorageError dec_err = decoder_.LastStreamError();
        state_ = PlaybackState::Stopped;
        last_error_ = (dec_err != platform::StorageError::Ok) ? FormatStreamError(dec_err)
                                                               : "Unsupported or corrupt MP3";
        return false;
    }

    const platform::AudioFormat fmt = decoder_.GetFormat();
    if (!audio_output_.Configure(fmt.sample_rate_hz, fmt.channels)) {
        decoder_.Close();
        state_ = PlaybackState::Stopped;
        last_error_ = "Audio output unavailable";
        return false;
    }

    active_stream_ = std::move(stream);
    const uint64_t dec_duration = decoder_.GetDurationMs();
    duration_ms_ = (dec_duration > 0ULL) ? dec_duration : track->duration_ms;
    last_error_.clear();
    state_ = PlaybackState::Playing;
    audio_output_.SetVolume(volume_);
    audio_output_.Start();
    out_recent_track_id = track->id;
    return true;
}

bool PlaybackService::AdvanceAfterEofLocked(uint32_t& out_recent_track_id) {
    if (repeat_mode_ == RepeatMode::One) {
        return OpenTrackAtLocked(queue_index_, out_recent_track_id);
    }
    return AdvanceToNextLocked(repeat_mode_ == RepeatMode::All, out_recent_track_id);
}

bool PlaybackService::AdvanceToNextLocked(bool wrap, uint32_t& out_recent_track_id) {
    if (queue_.empty()) {
        return false;
    }
    if (queue_index_ + 1 < queue_.size()) {
        return OpenTrackAtLocked(queue_index_ + 1, out_recent_track_id);
    }
    if (wrap) {
        return OpenTrackAtLocked(0, out_recent_track_id);
    }
    CloseDecoderAndStreamLocked();
    audio_output_.Pause();
    state_ = PlaybackState::Stopped;
    position_ms_ = duration_ms_;
    return false;
}

void PlaybackService::HandleStreamErrorLocked(platform::StorageError err) {
    CloseDecoderAndStreamLocked();
    audio_output_.Stop();
    audio_output_.ClearBuffer();
    state_ = PlaybackState::Stopped;
    last_error_ = FormatStreamError(err);
}

void PlaybackService::CloseDecoderAndStreamLocked() {
    decoder_.Close();
    active_stream_.reset();
}

void PlaybackService::BuildShuffledOrderLocked(uint32_t pinned_track_id) {
    queue_ = original_queue_;
    const std::size_t pinned_idx = FindIndexOfTrackLocked(queue_, pinned_track_id);
    if (pinned_idx < queue_.size() && pinned_idx != 0) {
        std::swap(queue_[0], queue_[pinned_idx]);
    }
    if (queue_.size() <= 2) {
        return;
    }
    for (std::size_t i = queue_.size() - 1; i > 1; --i) {
        const std::size_t j = 1 + static_cast<std::size_t>(rng_() % i);
        std::swap(queue_[i], queue_[j]);
    }
}

void PlaybackService::RestoreOriginalOrderLocked(uint32_t current_track_id) {
    queue_ = original_queue_;
    const std::size_t idx = FindIndexOfTrackLocked(queue_, current_track_id);
    queue_index_ = (idx < queue_.size()) ? idx : 0;
}

std::size_t PlaybackService::FindIndexOfTrackLocked(const std::vector<uint32_t>& list,
                                                    uint32_t track_id) const {
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == track_id) {
            return i;
        }
    }
    return list.size();
}

void PlaybackService::NotifyRecentPlayed(uint32_t track_id) {
    if (track_id != 0U) {
        library_.RecordPlayed(track_id);
    }
}

void PlaybackService::NotifyVolumeChanged(uint8_t volume) {
    VolumeChangedCallback cb;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cb = on_volume_changed_;
    }
    if (cb) {
        cb(volume);
    }
}

}  // namespace player::core
