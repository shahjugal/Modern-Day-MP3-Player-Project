#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "platform/IAudioOutput.hpp"
#include "platform/PcmMixer.hpp"
#include "platform/SpscRingBuffer.hpp"

namespace player::platform {

// ESP32-S3 I2S DMA audio backend implementing IAudioOutput using the shared lock-free PcmMixer.
// On real hardware uses ESP-IDF v5 driver/i2s_std.h with dynamic sample-rate switching and amp
// shutdown gating; under PLAYER_BOARD_PROFILE_QEMU runs a silent timed sink exercising the mixer.
class Esp32I2sAudio final : public IAudioOutput {
public:
    static constexpr std::size_t kDefaultRingSamples = 96000U;  // ~1s stereo @ 48 kHz (PSRAM)
    static constexpr std::size_t kDrainFrames = 512U;
    static constexpr uint32_t kDefaultSampleRateHz = 44100U;
    static constexpr uint8_t kDefaultChannels = 2U;

    explicit Esp32I2sAudio(std::size_t ringCapacitySamples = kDefaultRingSamples);
    ~Esp32I2sAudio() override;

    Esp32I2sAudio(const Esp32I2sAudio&) = delete;
    Esp32I2sAudio& operator=(const Esp32I2sAudio&) = delete;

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

    // Called continuously from Core-0 AudioPumpTask (non-blocking in QEMU; DMA-paced on I2S).
    void PumpDmaChunk();
    void PowerDownForSleep();

    uint32_t UnderrunCount() const { return underruns_.load(std::memory_order_relaxed); }
    void ResetUnderrunCount() { underruns_.store(0U, std::memory_order_relaxed); }
    bool IsConfigured() const { return configured_.load(std::memory_order_acquire); }
    uint32_t SampleRateHz() const { return sampleRateHz_.load(std::memory_order_acquire); }
#if PLAYER_BOARD_PROFILE_QEMU
    void SetQemuPcmStreamEnabled(bool enabled) {
        qemuPcmStreamEnabled_.store(enabled, std::memory_order_release);
    }
    bool IsQemuPcmStreamEnabled() const {
        return qemuPcmStreamEnabled_.load(std::memory_order_acquire);
    }
#endif

private:
    void SetAmpEnabledLocked(bool enabled);
    void ResetRingLocked();

    // Lock order: stateMutex_ -> ringMutex_. ringMutex_ is held only for fast ring ops.
    SpscRingBuffer<int16_t> ring_;
    PcmMixer mixer_;
    int16_t dmaScratch_[kDrainFrames * 2U]{};
    SemaphoreHandle_t stateMutex_ = nullptr;
    mutable SemaphoreHandle_t ringMutex_ = nullptr;
    void* txHandle_ = nullptr;
    std::atomic<bool> configured_{false};
    bool ampEnabled_ = false;
    std::atomic<bool> ampWakeRequested_{false};
    std::atomic<uint32_t> sampleRateHz_{kDefaultSampleRateHz};
    std::atomic<uint8_t> channels_{kDefaultChannels};
    uint32_t idleMs_ = 0U;  // Owned solely by AudioPumpTask inside PumpDmaChunk().
    std::atomic<bool> musicPaused_{true};
    std::atomic<uint32_t> underruns_{0U};
#if PLAYER_BOARD_PROFILE_QEMU
    std::atomic<bool> qemuPcmStreamEnabled_{false};
#endif
};

}  // namespace player::platform
