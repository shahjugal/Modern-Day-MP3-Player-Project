#include "WindowsAudio.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>

namespace player::platform {
namespace {

constexpr int32_t kGainScaleQ15 = 32767;
constexpr int32_t kGainStepPerSample = 16;

int32_t ComputeTargetGainQ15(uint8_t volume_percent, bool muted) {
    if (muted || volume_percent == 0U) {
        return 0;
    }
    return (static_cast<int32_t>(volume_percent) * kGainScaleQ15) / 100;
}

}  // namespace

WindowsAudio::WindowsAudio(std::size_t ring_capacity_samples) : ring_(ring_capacity_samples) {}

WindowsAudio::~WindowsAudio() {
    Close();
}

bool WindowsAudio::Configure(uint32_t sample_rate_hz, uint8_t channels) {
    if (sample_rate_hz == 0U || channels == 0U || channels > 2U) {
        return false;
    }
    if (device_id_ != 0U && sample_rate_hz_ == sample_rate_hz && channels_ == channels) {
        return true;
    }
    Close();

    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0U) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            std::fprintf(stderr, "[WindowsAudio] SDL_InitSubSystem(AUDIO) failed: %s\n",
                         SDL_GetError());
            return false;
        }
        owns_audio_subsystem_ = true;
    }

    SDL_AudioSpec desired{};
    desired.freq = static_cast<int>(sample_rate_hz);
    desired.format = AUDIO_S16SYS;
    desired.channels = channels;
    desired.samples = kDefaultCallbackFrames;
    desired.callback = &WindowsAudio::AudioCallback;
    desired.userdata = this;

    SDL_AudioSpec obtained{};
    const SDL_AudioDeviceID id = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (id == 0U) {
        std::fprintf(stderr, "[WindowsAudio] SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        return false;
    }

    device_id_ = static_cast<uint32_t>(id);
    sample_rate_hz_ = static_cast<uint32_t>(obtained.freq);
    channels_ = obtained.channels;
    current_gain_q15_ =
        ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                             muted_.load(std::memory_order_relaxed));
    music_paused_.store(true, std::memory_order_release);
    ring_.Reset();
    if (sfx_enabled_.load(std::memory_order_relaxed)) {
        SDL_PauseAudioDevice(id, 0);
    }
    return true;
}

void WindowsAudio::Start() {
    music_paused_.store(false, std::memory_order_release);
    if (device_id_ != 0U) {
        SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 0);
    }
}

void WindowsAudio::Pause() {
    music_paused_.store(true, std::memory_order_release);
    if (device_id_ != 0U && !sfx_enabled_.load(std::memory_order_relaxed)) {
        SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 1);
    }
}

void WindowsAudio::Resume() {
    Start();
}

void WindowsAudio::Stop() {
    Pause();
    ClearBuffer();
}

void WindowsAudio::ClearBuffer() {
    if (device_id_ == 0U) {
        ring_.Reset();
        return;
    }
    const auto id = static_cast<SDL_AudioDeviceID>(device_id_);
    SDL_LockAudioDevice(id);
    ring_.Reset();
    SDL_UnlockAudioDevice(id);
}

void WindowsAudio::Close() {
    music_paused_.store(true, std::memory_order_release);
    if (device_id_ != 0U) {
        SDL_CloseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_));
        device_id_ = 0U;
    }
    sample_rate_hz_ = 0U;
    channels_ = 0U;
    ring_.Reset();
    if (owns_audio_subsystem_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        owns_audio_subsystem_ = false;
    }
}

std::size_t WindowsAudio::WriteSamples(const int16_t* samples, std::size_t sample_count) {
    return ring_.Write(samples, sample_count);
}

std::size_t WindowsAudio::GetWritableSamples() const {
    return ring_.Writable();
}

void WindowsAudio::SetVolume(uint8_t volume_percent) {
    const uint8_t clamped = std::min<uint8_t>(volume_percent, 100U);
    volume_percent_.store(clamped, std::memory_order_relaxed);
}

uint8_t WindowsAudio::Volume() const {
    return volume_percent_.load(std::memory_order_relaxed);
}

void WindowsAudio::SetMuted(bool muted) {
    muted_.store(muted, std::memory_order_relaxed);
}

bool WindowsAudio::IsMuted() const {
    return muted_.load(std::memory_order_relaxed);
}

void WindowsAudio::SetSfxEnabled(bool enabled) {
    sfx_enabled_.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        if (device_id_ == 0U) {
            Configure(kDefaultSfxSampleRateHz, kDefaultSfxChannels);
        }
        if (device_id_ != 0U) {
            SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 0);
        }
        return;
    }
    if (device_id_ != 0U && music_paused_.load(std::memory_order_acquire)) {
        SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 1);
    }
}

bool WindowsAudio::IsSfxEnabled() const {
    return sfx_enabled_.load(std::memory_order_relaxed);
}

void WindowsAudio::PlayKeyClick(uint8_t intensity) {
    if (intensity == 0U) {
        return;
    }
    if (device_id_ == 0U) {
        SetSfxEnabled(true);
    } else if (music_paused_.load(std::memory_order_acquire)) {
        sfx_enabled_.store(true, std::memory_order_relaxed);
        SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 0);
    }
    if (device_id_ == 0U || sample_rate_hz_ == 0U) {
        return;
    }
    const uint32_t clickFrames = std::max<uint32_t>(48U, sample_rate_hz_ / 160U);  // ~6 ms tick
    click_intensity_.store(std::min<uint8_t>(intensity, 2U), std::memory_order_relaxed);
    click_samples_left_.store(clickFrames * std::max<uint8_t>(1U, channels_),
                              std::memory_order_release);
}

void WindowsAudio::AudioCallback(void* userdata, uint8_t* stream, int len) {
    if (userdata == nullptr || stream == nullptr || len <= 0) {
        return;
    }
    auto* self = static_cast<WindowsAudio*>(userdata);
    auto* out = reinterpret_cast<int16_t*>(stream);
    const std::size_t sample_count = static_cast<std::size_t>(len) / sizeof(int16_t);
    self->FillCallbackBuffer(out, sample_count);
}

void WindowsAudio::FillCallbackBuffer(int16_t* out, std::size_t sample_count) {
    if (music_paused_.load(std::memory_order_acquire)) {
        std::fill(out, out + sample_count, int16_t{0});
    } else {
        const std::size_t read_count = ring_.Read(out, sample_count);
        if (read_count < sample_count) {
            std::fill(out + read_count, out + sample_count, int16_t{0});
        }
        ApplyGainInPlace(out, read_count);
    }
    uint32_t left = click_samples_left_.load(std::memory_order_acquire);
    if (left == 0U) {
        return;
    }
    const uint8_t intensity = click_intensity_.load(std::memory_order_relaxed);
    const int32_t masterGainQ15 =
        ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                             muted_.load(std::memory_order_relaxed));
    const int32_t baseAmp = (intensity >= 2U) ? 4200 : 1800;
    const int32_t amp = (baseAmp * masterGainQ15) >> 15;
    const std::size_t ch = std::max<std::size_t>(1U, channels_);
    for (std::size_t i = 0; i < sample_count && left > 0U; ++i, --left) {
        if (amp == 0) {
            continue;
        }
        const std::size_t frame = i / ch;
        const int32_t env = static_cast<int32_t>(std::min<uint32_t>(left, 200U));
        const int32_t sign = ((frame & 8U) == 0U) ? 1 : -1;
        const int32_t tick = (sign * amp * env) / 200;
        out[i] = static_cast<int16_t>(std::clamp(static_cast<int32_t>(out[i]) + tick, -32768, 32767));
    }
    click_samples_left_.store(left, std::memory_order_release);
}

void WindowsAudio::ApplyGainInPlace(int16_t* out, std::size_t sample_count) {
    const int32_t target =
        ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                             muted_.load(std::memory_order_relaxed));
    for (std::size_t i = 0; i < sample_count; ++i) {
        const int32_t delta = target - current_gain_q15_;
        if (delta > 0) {
            current_gain_q15_ += std::min(delta, kGainStepPerSample);
        } else if (delta < 0) {
            current_gain_q15_ -= std::min(-delta, kGainStepPerSample);
        }
        const int32_t scaled = (static_cast<int32_t>(out[i]) * current_gain_q15_) >> 15;
        out[i] = static_cast<int16_t>(std::clamp(scaled, -32768, 32767));
    }
}

}  // namespace player::platform
