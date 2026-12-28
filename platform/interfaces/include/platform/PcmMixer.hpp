#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "platform/SfxTypes.hpp"
#include "platform/SpscRingBuffer.hpp"

namespace player::platform {

// Shared lock-free, zero-allocation 4-voice SFX + music ducking + smooth gain-ramp mixer.
// Used identically by WindowsAudio (SDL2 callback) and Esp32I2sAudio (Core-0 I2S feeder task).
class PcmMixer {
public:
    static constexpr std::size_t kMaxSfxVoices = 4U;
    static constexpr int32_t kGainScaleQ15 = 32767;
    static constexpr int32_t kGainStepPerSample = 16;
    static constexpr int32_t kDuckTargetQ15 = 22937;  // ~70% (-3.1 dB) music bed during chimes.
    static constexpr int32_t kDuckAttackPerFrame = 16;
    static constexpr int32_t kDuckReleasePerFrame = 2;

    static int32_t ComputeTargetGainQ15(uint8_t volume_percent, bool muted) {
        if (muted || volume_percent == 0U) {
            return 0;
        }
        return (static_cast<int32_t>(volume_percent) * kGainScaleQ15) / 100;
    }

    static bool IsKeyClickKind(uint8_t raw) {
        return raw == static_cast<uint8_t>(SfxKind::KeyClickSubtle) ||
               raw == static_cast<uint8_t>(SfxKind::KeyClickLoud);
    }

    static bool ShouldDuckMusic(uint8_t raw) {
        return raw == static_cast<uint8_t>(SfxKind::BeepDouble) ||
               raw == static_cast<uint8_t>(SfxKind::ChimeComplete);
    }

    static uint32_t ComputeDurationFrames(SfxKind kind, uint32_t sr) {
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

    void SetVolume(uint8_t volume_percent) {
        volume_percent_.store(std::min<uint8_t>(volume_percent, 100U), std::memory_order_relaxed);
    }

    uint8_t Volume() const { return volume_percent_.load(std::memory_order_relaxed); }

    void SetMuted(bool muted) { muted_.store(muted, std::memory_order_relaxed); }
    bool IsMuted() const { return muted_.load(std::memory_order_relaxed); }

    void SyncCurrentGainImmediate() {
        current_gain_q15_ =
            ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                                 muted_.load(std::memory_order_relaxed));
    }

    // Call only when consumer is quiescent (locked or paused/closed).
    void ResetVoicesUnsafe() {
        for (SfxVoice& v : voices_) {
            v.pendingKind.store(0U, std::memory_order_release);
            v.activeKind.store(0U, std::memory_order_release);
            v.framesLeft = 0U;
            v.totalFrames = 0U;
            v.phaseAcc = 0U;
        }
        duck_gain_q15_ = kGainScaleQ15;
    }

    // Lock-free trigger with priority: idle voice > active key-click > queued key-click.
    bool TriggerSfx(SfxKind kind) {
        if (kind == SfxKind::None) {
            return false;
        }
        const uint8_t raw = static_cast<uint8_t>(kind);
        const std::size_t start =
            next_voice_.fetch_add(1U, std::memory_order_relaxed) % kMaxSfxVoices;

        if (TryClaimIdleVoice(start, raw)) {
            return true;
        }
        if (TryClaimVoiceOverClick(start, raw, /*matchPending=*/false)) {
            return true;
        }
        if (!IsKeyClickKind(raw)) {
            return TryClaimVoiceOverClick(start, raw, /*matchPending=*/true);
        }
        return false;
    }

    bool HasActiveOrPendingSfx() const {
        for (const SfxVoice& v : voices_) {
            if (v.pendingKind.load(std::memory_order_acquire) != 0U ||
                v.activeKind.load(std::memory_order_acquire) != 0U) {
                return true;
            }
        }
        return false;
    }

    // Renders `sample_count` interleaved int16 samples from `ring` (or silence if paused)
    // with smooth volume ramp, chime ducking, and additive 4-voice SFX mix.
    // Returns true if a music buffer underrun occurred while unpaused.
    bool Render(int16_t* out, std::size_t sample_count, SpscRingBuffer<int16_t>& ring,
                uint32_t sample_rate_hz, uint8_t channels, bool music_paused) {
        if (out == nullptr || sample_count == 0U) {
            return false;
        }
        const uint32_t sr = (sample_rate_hz > 0U) ? sample_rate_hz : 44100U;
        const std::size_t ch = std::max<std::size_t>(1U, channels);
        const std::size_t frame_count = sample_count / ch;
        const bool want_duck = ConsumePendingAndCheckDuck(sr);
        bool underrun = false;

        const std::size_t aligned_samples = frame_count * ch;
        if (music_paused) {
            std::fill(out, out + sample_count, int16_t{0});
            if (!want_duck && duck_gain_q15_ < kGainScaleQ15) {
                const int64_t recovered =
                    static_cast<int64_t>(duck_gain_q15_) +
                    static_cast<int64_t>(frame_count) * kDuckReleasePerFrame;
                duck_gain_q15_ =
                    static_cast<int32_t>(std::min<int64_t>(kGainScaleQ15, recovered));
            }
        } else {
            const std::size_t read_count = ring.Read(out, aligned_samples);
            if (read_count < sample_count) {
                std::fill(out + read_count, out + sample_count, int16_t{0});
                if (read_count < aligned_samples) {
                    underrun = true;
                }
            }
            ApplyGainAndDuckInPlace(out, frame_count, ch, want_duck);
        }

        const int32_t master_gain_q15 =
            ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                                 muted_.load(std::memory_order_relaxed));
        MixSfxVoicesInPlace(out, frame_count, ch, sr, master_gain_q15);
        return underrun;
    }

    int32_t DuckGainQ15() const { return duck_gain_q15_; }

private:
    struct SfxVoice {
        std::atomic<uint8_t> pendingKind{0U};
        std::atomic<uint8_t> activeKind{0U};
        uint32_t framesLeft = 0U;
        uint32_t totalFrames = 0U;
        uint32_t phaseAcc = 0U;
    };

    static int32_t TriangleFromPhase(uint32_t phase, int32_t amp) {
        const uint32_t p = phase >> 16U;
        const int32_t tri = (p < 32768U) ? (static_cast<int32_t>(p) - 16384)
                                         : (49152 - static_cast<int32_t>(p));
        return (tri * amp) / 16384;
    }

    static int32_t SegmentEnvelopeQ8(uint32_t pos, uint32_t seg_frames, uint32_t ramp_frames) {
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

    static int32_t StepVoiceSample(SfxKind kind, uint32_t pos, uint32_t total, uint32_t sr,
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
        const uint32_t ramp = std::max<uint32_t>(1U, (sr * 4U) / 1000U);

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

        const uint32_t phase_inc =
            static_cast<uint32_t>((static_cast<uint64_t>(freq_hz) << 32U) / sr);
        phase_acc += phase_inc;
        const int32_t env = SegmentEnvelopeQ8(seg_pos, seg_len, ramp);
        return (TriangleFromPhase(phase_acc, amp) * env) / 256;
    }

    bool TryClaimIdleVoice(std::size_t start, uint8_t raw) {
        for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
            SfxVoice& v = voices_[(start + i) % kMaxSfxVoices];
            if (v.activeKind.load(std::memory_order_acquire) != 0U) {
                continue;
            }
            uint8_t expected = 0U;
            if (v.pendingKind.compare_exchange_strong(expected, raw, std::memory_order_acq_rel,
                                                      std::memory_order_relaxed)) {
                return true;
            }
        }
        return false;
    }

    bool TryClaimVoiceOverClick(std::size_t start, uint8_t raw, bool matchPending) {
        for (std::size_t i = 0; i < kMaxSfxVoices; ++i) {
            SfxVoice& v = voices_[(start + i) % kMaxSfxVoices];
            const uint8_t state = matchPending ? v.pendingKind.load(std::memory_order_acquire)
                                               : v.activeKind.load(std::memory_order_acquire);
            if (!IsKeyClickKind(state)) {
                continue;
            }
            uint8_t expected = matchPending ? state : 0U;
            if (v.pendingKind.compare_exchange_strong(expected, raw, std::memory_order_acq_rel,
                                                      std::memory_order_relaxed)) {
                return true;
            }
        }
        return false;
    }

    bool ConsumePendingAndCheckDuck(uint32_t sr) {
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
        return want_duck;
    }

    void ApplyGainAndDuckInPlace(int16_t* out, std::size_t frame_count, std::size_t ch,
                                 bool want_duck) {
        const int32_t target =
            ComputeTargetGainQ15(volume_percent_.load(std::memory_order_relaxed),
                                 muted_.load(std::memory_order_relaxed));
        const int32_t duck_target = want_duck ? kDuckTargetQ15 : kGainScaleQ15;

        for (std::size_t f = 0; f < frame_count; ++f) {
            if (duck_gain_q15_ != duck_target) {
                const int32_t d = duck_target - duck_gain_q15_;
                duck_gain_q15_ += (d > 0) ? std::min(d, kDuckReleasePerFrame)
                                          : -std::min(-d, kDuckAttackPerFrame);
            }
            const bool apply_duck = (duck_gain_q15_ != kGainScaleQ15);
            for (std::size_t c = 0; c < ch; ++c) {
                const std::size_t idx = f * ch + c;
                const int32_t delta = target - current_gain_q15_;
                current_gain_q15_ += (delta > 0) ? std::min(delta, kGainStepPerSample)
                                                 : -std::min(-delta, kGainStepPerSample);
                int32_t scaled = (static_cast<int32_t>(out[idx]) * current_gain_q15_) >> 15;
                if (apply_duck) {
                    scaled = (scaled * duck_gain_q15_) >> 15;
                }
                out[idx] = static_cast<int16_t>(std::clamp<int32_t>(scaled, -32768, 32767));
            }
        }
    }

    void MixSfxVoicesInPlace(int16_t* out, std::size_t frame_count, std::size_t ch, uint32_t sr,
                             int32_t master_gain_q15) {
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
                out[idx] = static_cast<int16_t>(std::clamp<int32_t>(summed, -32768, 32767));
            }
        }
    }

    std::atomic<uint8_t> volume_percent_{65U};
    std::atomic<bool> muted_{false};
    std::atomic<uint8_t> next_voice_{0U};
    SfxVoice voices_[kMaxSfxVoices]{};
    int32_t current_gain_q15_ = 0;
    int32_t duck_gain_q15_ = kGainScaleQ15;
};

}  // namespace player::platform
