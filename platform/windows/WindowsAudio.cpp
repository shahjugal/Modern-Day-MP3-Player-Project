#include "WindowsAudio.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdio>

namespace player::platform {
namespace {

constexpr int32_t kGainScaleQ15 = 32767;
constexpr int32_t kGainStepPerSample = 16;
constexpr int32_t kDuckTargetQ15 = 22937;  // ~70% (-3.1 dB) music bed during chimes.
constexpr int32_t kDuckAttackPerFrame = 16;
constexpr int32_t kDuckReleasePerFrame = 2;

int32_t ComputeTargetGainQ15(uint8_t volume_percent, bool muted) {
    if (muted || volume_percent == 0U) {
        return 0;
    }
    return (static_cast<int32_t>(volume_percent) * kGainScaleQ15) / 100;
}

bool IsKeyClickKind(uint8_t raw) {
    return raw == static_cast<uint8_t>(SfxKind::KeyClickSubtle) ||
           raw == static_cast<uint8_t>(SfxKind::KeyClickLoud);
}

bool ShouldDuckMusic(uint8_t raw) {
    return raw == static_cast<uint8_t>(SfxKind::BeepDouble) ||
           raw == static_cast<uint8_t>(SfxKind::ChimeComplete);
}

uint32_t ComputeDurationFrames(SfxKind kind, uint32_t sr) {
    switch (kind) {
        case SfxKind::KeyClickSubtle:
        case SfxKind::KeyClickLoud:
            return std::max<uint32_t>(48U, sr / 160U);  // ~6 ms
        case SfxKind::BeepShort:
            return (sr * 80U) / 1000U;
        case SfxKind::BeepDouble:
            return (sr * 160U) / 1000U;  // 65 ms + 30 ms gap + 65 ms
        case SfxKind::ChimeComplete:
            return (sr * 280U) / 1000U;  // 120 ms + 160 ms
        case SfxKind::None:
            break;
    }
    return 0U;
}

// Smooth zero-table integer triangle wave from full 32-bit phase accumulator.
int32_t TriangleFromPhase(uint32_t phase, int32_t amp) {
    const uint32_t p = phase >> 16U;  // 0..65535
    const int32_t tri = (p < 32768U) ? (static_cast<int32_t>(p) - 16384)
                                     : (49152 - static_cast<int32_t>(p));
    return (tri * amp) / 16384;
}

// Computes attack/release envelope (0..256) inside a tone segment of length seg_frames.
int32_t SegmentEnvelopeQ8(uint32_t pos, uint32_t seg_frames, uint32_t ramp_frames) {
    const uint32_t ramp = std::max<uint32_t>(1U, std::min(ramp_frames, seg_frames / 2U));
    if (pos < ramp) {
        return static_cast<int32_t>((pos * 256U) / ramp);
    }
    const uint32_t tail = seg_frames - pos;
    if (tail < ramp) {
        return static_cast<int32_t>((tail * 256U) / ramp);
    }
    return 256;
}

int32_t StepVoiceSample(SfxKind kind, uint32_t pos, uint32_t total, uint32_t sr,
                        uint32_t& phase_acc) {
    if (total == 0U || pos >= total || sr == 0U) {
        return 0;
    }
    if (kind == SfxKind::KeyClickSubtle || kind == SfxKind::KeyClickLoud) {
        const int32_t base_amp = (kind == SfxKind::KeyClickLoud) ? 4200 : 1800;
        const uint32_t left = total - pos;
        const int32_t env = static_cast<int32_t>(std::min<uint32_t>(left, 200U));
        const int32_t sign = ((pos & 8U) == 0U) ? 1 : -1;
        return (sign * base_amp * env) / 200;
    }

    uint32_t freq_hz = 0U;
    int32_t amp = 0;
    uint32_t seg_pos = pos;
    uint32_t seg_len = total;
    const uint32_t ramp = std::max<uint32_t>(1U, (sr * 4U) / 1000U);  // 4 ms anti-pop

    if (kind == SfxKind::BeepShort) {
        freq_hz = 880U;
        amp = 7000;
    } else if (kind == SfxKind::BeepDouble) {
        const uint32_t b1 = (sr * 65U) / 1000U;
        const uint32_t gap = (sr * 30U) / 1000U;
        if (pos < b1) {
            freq_hz = 880U;
            amp = 8500;
            seg_len = b1;
        } else if (pos < b1 + gap) {
            return 0;
        } else {
            freq_hz = 1175U;
            amp = 8500;
            seg_pos = pos - (b1 + gap);
            seg_len = total - (b1 + gap);
        }
    } else if (kind == SfxKind::ChimeComplete) {
        const uint32_t c1 = (sr * 120U) / 1000U;
        if (pos < c1) {
            freq_hz = 660U;
            amp = 9000;
            seg_len = c1;
        } else {
            freq_hz = 990U;
            amp = 9000;
            seg_pos = pos - c1;
            seg_len = total - c1;
        }
    } else {
        return 0;
    }

    const uint32_t phase_inc = static_cast<uint32_t>((static_cast<uint64_t>(freq_hz) << 32U) / sr);
    phase_acc += phase_inc;
    const int32_t env = SegmentEnvelopeQ8(seg_pos, seg_len, ramp);
    return (TriangleFromPhase(phase_acc, amp) * env) / 256;
}

}  // namespace

WindowsAudio::WindowsAudio(std::size_t ring_capacity_samples) : ring_(ring_capacity_samples) {}

WindowsAudio::~WindowsAudio() {
    Close();
}

void WindowsAudio::ResetVoicesUnsafe() {
    for (SfxVoice& v : voices_) {
        v.pendingKind.store(0U, std::memory_order_release);
        v.activeKind.store(0U, std::memory_order_release);
        v.framesLeft = 0U;
        v.totalFrames = 0U;
        v.phaseAcc = 0U;
    }
    duck_gain_q15_ = kGainScaleQ15;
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
    ResetVoicesUnsafe();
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
    ResetVoicesUnsafe();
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
    if (device_id_ != 0U) {
        const auto id = static_cast<SDL_AudioDeviceID>(device_id_);
        SDL_LockAudioDevice(id);
        ResetVoicesUnsafe();
        SDL_UnlockAudioDevice(id);
        if (music_paused_.load(std::memory_order_acquire)) {
            SDL_PauseAudioDevice(id, 1);
        }
    } else {
        ResetVoicesUnsafe();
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

    const uint8_t raw = static_cast<uint8_t>(kind);
    const std::size_t start = next_voice_.fetch_add(1U, std::memory_order_relaxed) % kMaxSfxVoices;

    // Pass 1: claim an idle voice whose pending and active states are both empty.
    for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
        SfxVoice& v = voices_[(start + i) % kMaxSfxVoices];
        if (v.activeKind.load(std::memory_order_acquire) != 0U) {
            continue;
        }
        uint8_t expected = 0U;
        if (v.pendingKind.compare_exchange_strong(expected, raw, std::memory_order_acq_rel,
                                                  std::memory_order_relaxed)) {
            return;
        }
    }

    // Pass 2: overwrite a KeyClick voice rather than stealing active chimes/beeps.
    for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
        SfxVoice& v = voices_[(start + i) % kMaxSfxVoices];
        if (!IsKeyClickKind(v.activeKind.load(std::memory_order_acquire))) {
            continue;
        }
        uint8_t expected = 0U;
        if (v.pendingKind.compare_exchange_strong(expected, raw, std::memory_order_acq_rel,
                                                  std::memory_order_relaxed)) {
            return;
        }
    }

    // Pass 3: non-click SFX may overwrite a queued KeyClick even if pending slot is busy.
    if (!IsKeyClickKind(raw)) {
        for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
            SfxVoice& v = voices_[(start + i) % kMaxSfxVoices];
            const uint8_t pend = v.pendingKind.load(std::memory_order_acquire);
            if (IsKeyClickKind(pend)) {
                uint8_t expected = pend;
                if (v.pendingKind.compare_exchange_strong(expected, raw, std::memory_order_acq_rel,
                                                          std::memory_order_relaxed)) {
                    return;
                }
            }
        }
    }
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
    const std::size_t ch = std::max<std::size_t>(1U, channels_);
    const std::size_t frame_count = sample_count / ch;

    // Consume pending triggers unconditionally at the top of each voice pass.
    bool want_duck = false;
    for (SfxVoice& v : voices_) {
        const uint8_t trig = v.pendingKind.exchange(0U, std::memory_order_acq_rel);
        if (trig != 0U) {
            const auto kind = static_cast<SfxKind>(trig);
            v.activeKind.store(trig, std::memory_order_release);
            v.totalFrames = ComputeDurationFrames(kind, sr);
            v.framesLeft = v.totalFrames;
            v.phaseAcc = 0U;
        }
        const uint8_t active = v.activeKind.load(std::memory_order_relaxed);
        if (active != 0U && v.framesLeft > 0U && ShouldDuckMusic(active)) {
            want_duck = true;
        }
    }

    if (music_paused_.load(std::memory_order_acquire)) {
        std::fill(out, out + sample_count, int16_t{0});
        // Keep ramping duck gain back to unity while paused so resumed music never starts quieter.
        if (!want_duck && duck_gain_q15_ < kGainScaleQ15) {
            const int64_t recovered =
                static_cast<int64_t>(duck_gain_q15_) +
                static_cast<int64_t>(frame_count) * kDuckReleasePerFrame;
            duck_gain_q15_ = static_cast<int32_t>(std::min<int64_t>(kGainScaleQ15, recovered));
        }
    } else {
        const std::size_t read_count = ring_.Read(out, sample_count);
        if (read_count < sample_count) {
            std::fill(out + read_count, out + sample_count, int16_t{0});
        }
        ApplyGainAndDuckInPlace(out, frame_count, ch, want_duck);
    }

    const int32_t master_gain_q15 =
        ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                             muted_.load(std::memory_order_relaxed));
    MixSfxVoicesInPlace(out, frame_count, ch, sr, master_gain_q15);
}

void WindowsAudio::ApplyGainAndDuckInPlace(int16_t* out, std::size_t frame_count, std::size_t ch,
                                           bool want_duck) {
    const int32_t target =
        ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                             muted_.load(std::memory_order_relaxed));
    const int32_t duck_target = want_duck ? kDuckTargetQ15 : kGainScaleQ15;

    for (std::size_t f = 0; f < frame_count; ++f) {
        if (duck_gain_q15_ != duck_target) {
            const int32_t d = duck_target - duck_gain_q15_;
            if (d > 0) {
                duck_gain_q15_ += std::min(d, kDuckReleasePerFrame);
            } else {
                duck_gain_q15_ -= std::min(-d, kDuckAttackPerFrame);
            }
        }
        const bool apply_duck = (duck_gain_q15_ != kGainScaleQ15);
        for (std::size_t c = 0; c < ch; ++c) {
            const std::size_t idx = f * ch + c;
            const int32_t delta = target - current_gain_q15_;
            if (delta > 0) {
                current_gain_q15_ += std::min(delta, kGainStepPerSample);
            } else if (delta < 0) {
                current_gain_q15_ -= std::min(-delta, kGainStepPerSample);
            }
            int32_t scaled = (static_cast<int32_t>(out[idx]) * current_gain_q15_) >> 15;
            if (apply_duck) {
                scaled = (scaled * duck_gain_q15_) >> 15;
            }
            out[idx] = static_cast<int16_t>(std::clamp(scaled, -32768, 32767));
        }
    }
}

void WindowsAudio::MixSfxVoicesInPlace(int16_t* out, std::size_t frame_count, std::size_t ch,
                                       uint32_t sr, int32_t master_gain_q15) {
    for (std::size_t f = 0; f < frame_count; ++f) {
        int32_t mix = 0;
        for (SfxVoice& v : voices_) {
            const uint8_t active = v.activeKind.load(std::memory_order_relaxed);
            if (active == 0U || v.framesLeft == 0U) {
                continue;
            }
            const uint32_t pos = v.totalFrames - v.framesLeft;
            mix += StepVoiceSample(static_cast<SfxKind>(active), pos, v.totalFrames, sr,
                                   v.phaseAcc);
            --v.framesLeft;
            if (v.framesLeft == 0U) {
                v.activeKind.store(0U, std::memory_order_release);
            }
        }
        if (mix == 0 || master_gain_q15 == 0) {
            continue;
        }
        const int32_t scaled = (mix * master_gain_q15) >> 15;
        for (std::size_t c = 0; c < ch; ++c) {
            const std::size_t idx = f * ch + c;
            const int32_t summed = static_cast<int32_t>(out[idx]) + scaled;
            out[idx] = static_cast<int16_t>(std::clamp(summed, -32768, 32767));
        }
    }
}

}  // namespace player::platform
