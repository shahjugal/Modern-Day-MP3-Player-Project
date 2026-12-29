#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

#include "platform/IAudioOutput.hpp"
#include "platform/PcmMixer.hpp"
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
    static constexpr std::size_t kMaxSfxVoices = PcmMixer::kMaxSfxVoices;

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

    bool IsOpen() const {
        std::lock_guard<std::mutex> lock(state_mutex_);
        return device_id_ != 0U;
    }
    uint32_t SampleRateHz() const { return sample_rate_hz_.load(std::memory_order_acquire); }
    uint8_t Channels() const { return channels_.load(std::memory_order_acquire); }

private:
    bool ConfigureLocked(uint32_t sample_rate_hz, uint8_t channels);
    void CloseLocked();
    void SetSfxEnabledLocked(bool enabled);
    static void AudioCallback(void* userdata, uint8_t* stream, int len);
    void FillCallbackBuffer(int16_t* out, std::size_t sample_count);

    // Lock order: state_mutex_ -> SDL_LockAudioDevice. AudioCallback never locks state_mutex_.
    mutable std::mutex state_mutex_;
    SpscRingBuffer<int16_t> ring_;
    PcmMixer mixer_;
    uint32_t device_id_ = 0U;
    std::atomic<uint32_t> sample_rate_hz_{0U};
    std::atomic<uint8_t> channels_{0U};
    bool owns_audio_subsystem_ = false;
    std::atomic<bool> sfx_enabled_{false};
    std::atomic<bool> music_paused_{true};
};

}  // namespace player::platform
