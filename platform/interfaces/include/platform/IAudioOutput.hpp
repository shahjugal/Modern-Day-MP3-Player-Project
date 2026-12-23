#pragma once

#include <cstddef>
#include <cstdint>

#include "platform/SfxTypes.hpp"

namespace player::platform {

// Lean contract for PCM audio output and hardware/mock volume control.
class IAudioOutput {
public:
    virtual ~IAudioOutput() = default;

    virtual bool Configure(uint32_t sample_rate_hz, uint8_t channels) = 0;
    virtual void Start() = 0;
    virtual void Pause() = 0;
    virtual void Resume() = 0;
    virtual void Stop() = 0;
    virtual void ClearBuffer() = 0;
    virtual void Close() = 0;

    // Writes interleaved 16-bit signed PCM samples (frames * channels). Returns samples accepted.
    virtual std::size_t WriteSamples(const int16_t* samples, std::size_t sample_count) = 0;
    virtual std::size_t GetWritableSamples() const = 0;

    // Volume percentage (0..100).
    virtual void SetVolume(uint8_t volume_percent) = 0;
    virtual uint8_t Volume() const = 0;

    virtual void SetMuted(bool muted) = 0;
    virtual bool IsMuted() const = 0;

    // Optional lock-free app/UI SFX trigger (clicks, workout beeps, completion chimes).
    virtual void PlaySfx(SfxKind kind) { (void)kind; }
    // Optional lock-free short UI click feedback (intensity: 0=off, 1=subtle, 2=loud).
    virtual void PlayKeyClick(uint8_t intensity) {
        if (intensity == 0U) {
            return;
        }
        PlaySfx(intensity >= 2U ? SfxKind::KeyClickLoud : SfxKind::KeyClickSubtle);
    }
};

}  // namespace player::platform
