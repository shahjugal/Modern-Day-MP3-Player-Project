#include "WindowsAudio.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>

namespace player::platform {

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
    mixer_.SyncCurrentGainImmediate();
    mixer_.ResetVoicesUnsafe();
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
    mixer_.ResetVoicesUnsafe();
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
    mixer_.SetVolume(volume_percent);
}

uint8_t WindowsAudio::Volume() const {
    return mixer_.Volume();
}

void WindowsAudio::SetMuted(bool muted) {
    mixer_.SetMuted(muted);
}

bool WindowsAudio::IsMuted() const {
    return mixer_.IsMuted();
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
    if (device_id_ != 0U) {
        const auto id = static_cast<SDL_AudioDeviceID>(device_id_);
        SDL_LockAudioDevice(id);
        mixer_.ResetVoicesUnsafe();
        SDL_UnlockAudioDevice(id);
        if (music_paused_.load(std::memory_order_acquire)) {
            SDL_PauseAudioDevice(id, 1);
        }
    } else {
        mixer_.ResetVoicesUnsafe();
    }
}

bool WindowsAudio::IsSfxEnabled() const {
    return sfx_enabled_.load(std::memory_order_relaxed);
}

void WindowsAudio::PlaySfx(SfxKind kind) {
    if (kind == SfxKind::None) {
        return;
    }
    if (device_id_ == 0U) {
        SetSfxEnabled(true);
    } else {
        sfx_enabled_.store(true, std::memory_order_relaxed);
        if (music_paused_.load(std::memory_order_acquire)) {
            SDL_PauseAudioDevice(static_cast<SDL_AudioDeviceID>(device_id_), 0);
        }
    }
    if (device_id_ == 0U || sample_rate_hz_ == 0U) {
        return;
    }
    mixer_.TriggerSfx(kind);
}

void WindowsAudio::PlayKeyClick(uint8_t intensity) {
    if (intensity == 0U) {
        return;
    }
    PlaySfx(intensity >= 2U ? SfxKind::KeyClickLoud : SfxKind::KeyClickSubtle);
}

void WindowsAudio::RenderMixedSamplesForTest(int16_t* out, std::size_t sample_count) {
    if (out == nullptr || sample_count == 0U) {
        return;
    }
    if (device_id_ != 0U) {
        const auto id = static_cast<SDL_AudioDeviceID>(device_id_);
        SDL_LockAudioDevice(id);
        FillCallbackBuffer(out, sample_count);
        SDL_UnlockAudioDevice(id);
        return;
    }
    FillCallbackBuffer(out, sample_count);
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
    const uint32_t sr = (sample_rate_hz_ > 0U) ? sample_rate_hz_ : kDefaultSfxSampleRateHz;
    mixer_.Render(out, sample_count, ring_, sr, channels_,
                  music_paused_.load(std::memory_order_acquire));
}

}  // namespace player::platform
