#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "platform/IAudioOutput.hpp"
#include "platform/SpscRingBuffer.hpp"

namespace player::platform {

// SDL2 PCM audio output backed by a fixed-capacity lock-free SPSC ring buffer.
// Zero mutex locks and zero heap allocations occur inside the SDL audio callback.
class WindowsAudio final : public IAudioOutput {
public:
    static constexpr std::size_t kDefaultRingSamples = 96000U;  // ~1s stereo @ 48 kHz
    static constexpr uint16_t kDefaultCallbackFrames = 1024U;
    static constexpr uint32_t kDefaultSfxSampleRateHz = 44100U;
    static constexpr uint8_t kDefaultSfxChannels = 2U;
    static constexpr std::size_t kMaxSfxVoices = 4U;

    explicit WindowsAudio(std::size_t ring_capacity_samples = kDefaultRingSamples);
    ~WindowsAudio() override;

    WindowsAudio(const WindowsAudio&) = delete;
    WindowsAudio& operator=(const WindowsAudio&) = delete;

    bool Configure(uint32_t sample_rate_hz, uint8_t channels) override;
    void Start() override;
    void Pause() override;
    void Resume() override;
    void Stop() override;
    void ClearBuffer() override;
    void Close() override;

    std::size_t WriteSamples(const int16_t* samples, std::size_t sample_count) override;
    std::size_t GetWritableSamples() const override;

    void SetVolume(uint8_t volume_percent) override;
    uint8_t Volume() const override;

    void SetMuted(bool muted) override;
    bool IsMuted() const override;
    void PlaySfx(SfxKind kind) override;
    void PlayKeyClick(uint8_t intensity) override;

    // Keeps the SDL audio callback running silently while music is paused/stopped
    // so UI key clicks and app SFX play regardless of playback state.
    void SetSfxEnabled(bool enabled);
    bool IsSfxEnabled() const;
    // Deterministic helper for unit tests verifying mixing/volume/ducking without hardware timing.
    void RenderMixedSamplesForTest(int16_t* out, std::size_t sample_count);

    bool IsOpen() const { return device_id_ != 0U; }
    uint32_t SampleRateHz() const { return sample_rate_hz_; }
    uint8_t Channels() const { return channels_; }

private:
    struct SfxVoice {
        std::atomic<uint8_t> pendingKind{0U};  // Caller -> callback via CAS / exchange(0, acq_rel).
        std::atomic<uint8_t> activeKind{0U};   // Written by callback (release), read by caller.
        uint32_t framesLeft = 0U;              // Callback-only.
        uint32_t totalFrames = 0U;             // Callback-only.
        uint32_t phaseAcc = 0U;                // Callback-only.
    };

    static void AudioCallback(void* userdata, uint8_t* stream, int len);
    void ResetVoicesUnsafe();
    void FillCallbackBuffer(int16_t* out, std::size_t sample_count);
    void ApplyGainAndDuckInPlace(int16_t* out, std::size_t frame_count, std::size_t ch,
                                 bool want_duck);
    void MixSfxVoicesInPlace(int16_t* out, std::size_t frame_count, std::size_t ch,
                             uint32_t sr, int32_t master_gain_q15);

    SpscRingBuffer<int16_t> ring_;
    uint32_t device_id_ = 0U;
    uint32_t sample_rate_hz_ = 0U;
    uint8_t channels_ = 0U;
    bool owns_audio_subsystem_ = false;
    std::atomic<uint8_t> volume_percent_{65U};
    std::atomic<bool> muted_{false};
    std::atomic<bool> sfx_enabled_{false};
    std::atomic<bool> music_paused_{true};
    std::atomic<uint8_t> next_voice_{0U};
    SfxVoice voices_[kMaxSfxVoices]{};
    int32_t current_gain_q15_ = 0;      // Accessed exclusively inside audio callback / closed state.
    int32_t duck_gain_q15_ = 32767;     // Unity when no chime/double-beep ducks music.
};

}  // namespace player::platform
