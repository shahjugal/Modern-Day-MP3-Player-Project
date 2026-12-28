#include "Esp32I2sAudio.hpp"

#include <algorithm>

#include "board_config.hpp"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if !PLAYER_BOARD_PROFILE_QEMU
#include "driver/i2s_std.h"
#else
#include "driver/uart.h"
#endif

namespace player::platform {
namespace {

constexpr const char* kTag = "Esp32I2S";
constexpr uint32_t kAmpIdleGateMs = 500U;

}  // namespace

Esp32I2sAudio::Esp32I2sAudio(std::size_t ringCapacitySamples)
    : ring_(ringCapacitySamples), stateMutex_(xSemaphoreCreateMutex()) {
    if constexpr (board::kAmpEnablePin >= 0) {
        gpio_config_t cfg{};
        cfg.pin_bit_mask = (1ULL << static_cast<uint32_t>(board::kAmpEnablePin));
        cfg.mode = GPIO_MODE_OUTPUT;
        gpio_config(&cfg);
        SetAmpEnabled(false);
    }
}

Esp32I2sAudio::~Esp32I2sAudio() {
    Close();
    if (stateMutex_ != nullptr) {
        vSemaphoreDelete(stateMutex_);
        stateMutex_ = nullptr;
    }
}

void Esp32I2sAudio::SetAmpEnabled(bool enabled) {
    if (ampEnabled_.exchange(enabled, std::memory_order_acq_rel) == enabled) {
        return;
    }
    if constexpr (board::kAmpEnablePin >= 0) {
        const uint32_t level = (enabled == board::kAmpEnableActiveHigh) ? 1U : 0U;
        gpio_set_level(static_cast<gpio_num_t>(board::kAmpEnablePin), level);
    }
}

bool Esp32I2sAudio::Configure(uint32_t sample_rate_hz, uint8_t channels) {
    if (sample_rate_hz == 0U || channels == 0U || channels > 2U || stateMutex_ == nullptr) {
        return false;
    }
    xSemaphoreTake(stateMutex_, portMAX_DELAY);
    if (configured_.load(std::memory_order_acquire) &&
        sampleRateHz_.load(std::memory_order_relaxed) == sample_rate_hz &&
        channels_.load(std::memory_order_relaxed) == channels) {
        xSemaphoreGive(stateMutex_);
        return true;
    }
#if PLAYER_BOARD_PROFILE_QEMU
    sampleRateHz_.store(sample_rate_hz, std::memory_order_release);
    channels_.store(channels, std::memory_order_release);
    configured_.store(true, std::memory_order_release);
    mixer_.SyncCurrentGainImmediate();
    mixer_.ResetVoicesUnsafe();
    ring_.Reset();
    xSemaphoreGive(stateMutex_);
    return true;
#else
    if (board::kI2sBclkPin < 0 || board::kI2sWsPin < 0 || board::kI2sDoutPin < 0) {
        xSemaphoreGive(stateMutex_);
        ESP_LOGW(kTag, "I2S pins unconfigured in board_config.hpp");
        return false;
    }
    auto handle = static_cast<i2s_chan_handle_t>(txHandle_);
    if (handle == nullptr) {
        i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        chanCfg.dma_desc_num = 6;
        chanCfg.dma_frame_num = kDrainFrames;
        chanCfg.auto_clear = true;
        if (i2s_new_channel(&chanCfg, &handle, nullptr) != ESP_OK) {
            xSemaphoreGive(stateMutex_);
            ESP_LOGE(kTag, "i2s_new_channel failed");
            return false;
        }
        i2s_std_config_t stdCfg{};
        stdCfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz);
        stdCfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                              I2S_SLOT_MODE_STEREO);
        stdCfg.gpio_cfg.mclk = board::kI2sMclkPin >= 0
                                   ? static_cast<gpio_num_t>(board::kI2sMclkPin)
                                   : I2S_GPIO_UNUSED;
        stdCfg.gpio_cfg.bclk = static_cast<gpio_num_t>(board::kI2sBclkPin);
        stdCfg.gpio_cfg.ws = static_cast<gpio_num_t>(board::kI2sWsPin);
        stdCfg.gpio_cfg.dout = static_cast<gpio_num_t>(board::kI2sDoutPin);
        stdCfg.gpio_cfg.din = I2S_GPIO_UNUSED;
        if (i2s_channel_init_std_mode(handle, &stdCfg) != ESP_OK ||
            i2s_channel_enable(handle) != ESP_OK) {
            i2s_del_channel(handle);
            xSemaphoreGive(stateMutex_);
            ESP_LOGE(kTag, "i2s_channel_init_std_mode failed");
            return false;
        }
        txHandle_ = handle;
    } else {
        i2s_channel_disable(handle);
        i2s_std_clk_config_t clkCfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz);
        if (i2s_channel_reconfig_std_clock(handle, &clkCfg) != ESP_OK ||
            i2s_channel_enable(handle) != ESP_OK) {
            i2s_del_channel(handle);
            txHandle_ = nullptr;
            configured_.store(false, std::memory_order_release);
            xSemaphoreGive(stateMutex_);
            ESP_LOGE(kTag, "i2s_channel_reconfig_std_clock failed");
            return false;
        }
    }
    sampleRateHz_.store(sample_rate_hz, std::memory_order_release);
    channels_.store(channels, std::memory_order_release);
    configured_.store(true, std::memory_order_release);
    mixer_.SyncCurrentGainImmediate();
    mixer_.ResetVoicesUnsafe();
    ring_.Reset();
    xSemaphoreGive(stateMutex_);
    ESP_LOGI(kTag, "Configured I2S %u Hz / %u ch", static_cast<unsigned>(sample_rate_hz),
             static_cast<unsigned>(channels));
    return true;
#endif
}

void Esp32I2sAudio::Start() {
    idleMs_.store(0U, std::memory_order_relaxed);
    ampWakeRequested_.store(true, std::memory_order_release);
    musicPaused_.store(false, std::memory_order_release);
}

void Esp32I2sAudio::Pause() {
    musicPaused_.store(true, std::memory_order_release);
}

void Esp32I2sAudio::Resume() {
    Start();
}

void Esp32I2sAudio::Stop() {
    Pause();
    ClearBuffer();
}

void Esp32I2sAudio::ClearBuffer() {
    if (stateMutex_ != nullptr) {
        xSemaphoreTake(stateMutex_, portMAX_DELAY);
        ring_.Reset();
        xSemaphoreGive(stateMutex_);
    } else {
        ring_.Reset();
    }
}

void Esp32I2sAudio::Close() {
    Pause();
    if (stateMutex_ != nullptr) {
        xSemaphoreTake(stateMutex_, portMAX_DELAY);
    }
    ring_.Reset();
    SetAmpEnabled(false);
#if !PLAYER_BOARD_PROFILE_QEMU
    if (txHandle_ != nullptr) {
        auto handle = static_cast<i2s_chan_handle_t>(txHandle_);
        i2s_channel_disable(handle);
        i2s_del_channel(handle);
        txHandle_ = nullptr;
    }
#endif
    configured_.store(false, std::memory_order_release);
    if (stateMutex_ != nullptr) {
        xSemaphoreGive(stateMutex_);
    }
}

std::size_t Esp32I2sAudio::WriteSamples(const int16_t* samples, std::size_t sample_count) {
    return ring_.Write(samples, sample_count);
}

std::size_t Esp32I2sAudio::GetWritableSamples() const {
    return ring_.Writable();
}

void Esp32I2sAudio::SetVolume(uint8_t volume_percent) {
    mixer_.SetVolume(volume_percent);
}

uint8_t Esp32I2sAudio::Volume() const {
    return mixer_.Volume();
}

void Esp32I2sAudio::SetMuted(bool muted) {
    mixer_.SetMuted(muted);
}

bool Esp32I2sAudio::IsMuted() const {
    return mixer_.IsMuted();
}

void Esp32I2sAudio::PlaySfx(SfxKind kind) {
    if (kind == SfxKind::None) {
        return;
    }
    if (!configured_.load(std::memory_order_acquire)) {
        Configure(kDefaultSampleRateHz, kDefaultChannels);
    }
    idleMs_.store(0U, std::memory_order_relaxed);
    ampWakeRequested_.store(true, std::memory_order_release);
    mixer_.TriggerSfx(kind);
}

void Esp32I2sAudio::PumpDmaChunk() {
    if (!configured_.load(std::memory_order_acquire)) {
        vTaskDelay(pdMS_TO_TICKS(10));
        return;
    }
    if (ampWakeRequested_.exchange(false, std::memory_order_acq_rel)) {
        SetAmpEnabled(true);
    }
    const bool paused = musicPaused_.load(std::memory_order_acquire);
    const bool activeSfx = mixer_.HasActiveOrPendingSfx();
    const uint32_t rate = std::max<uint32_t>(8000U, sampleRateHz_.load(std::memory_order_acquire));
    const uint8_t ch = std::max<uint8_t>(1U, channels_.load(std::memory_order_acquire));
    const uint32_t chunkMs =
        std::max<uint32_t>(1U, (static_cast<uint32_t>(kDrainFrames) * 1000U) / rate);

    if (paused && !activeSfx) {
        const uint32_t curIdle = idleMs_.load(std::memory_order_relaxed);
        const uint32_t nextIdle =
            (curIdle >= kAmpIdleGateMs) ? kAmpIdleGateMs : (curIdle + chunkMs);
        idleMs_.store(nextIdle, std::memory_order_relaxed);
        if (nextIdle >= kAmpIdleGateMs) {
            SetAmpEnabled(false);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
        return;
    }

    idleMs_.store(0U, std::memory_order_relaxed);
    const std::size_t samples = kDrainFrames * ch;
    bool underrun = false;
#if !PLAYER_BOARD_PROFILE_QEMU
    bool writeFailed = false;
#endif
    if (stateMutex_ != nullptr) {
        xSemaphoreTake(stateMutex_, portMAX_DELAY);
        if (!configured_.load(std::memory_order_acquire)) {
            xSemaphoreGive(stateMutex_);
            vTaskDelay(pdMS_TO_TICKS(chunkMs));
            return;
        }
        SetAmpEnabled(true);
        underrun = mixer_.Render(dmaScratch_, samples, ring_, rate, ch, paused);
#if PLAYER_BOARD_PROFILE_QEMU
        if (qemuPcmStreamEnabled_.load(std::memory_order_acquire)) {
            const std::size_t payloadBytes = samples * sizeof(int16_t);
            size_t freeBytes = 0U;
            if (uart_get_tx_buffer_free_size(UART_NUM_1, &freeBytes) == ESP_OK &&
                freeBytes >= 12U + payloadBytes) {
                uint8_t hdr[12]{};
                hdr[0] = 'P';
                hdr[1] = 'C';
                hdr[2] = 'M';
                hdr[3] = '1';
                hdr[4] = static_cast<uint8_t>(rate & 0xFFU);
                hdr[5] = static_cast<uint8_t>((rate >> 8U) & 0xFFU);
                hdr[6] = static_cast<uint8_t>((rate >> 16U) & 0xFFU);
                hdr[7] = static_cast<uint8_t>((rate >> 24U) & 0xFFU);
                hdr[8] = static_cast<uint8_t>(ch & 0xFFU);
                hdr[9] = 0U;
                hdr[10] = static_cast<uint8_t>(payloadBytes & 0xFFU);
                hdr[11] = static_cast<uint8_t>((payloadBytes >> 8U) & 0xFFU);
                uart_write_bytes(UART_NUM_1, reinterpret_cast<const char*>(hdr), sizeof(hdr));
                uart_write_bytes(UART_NUM_1, reinterpret_cast<const char*>(dmaScratch_),
                                 payloadBytes);
            }
        }
#else
        if (txHandle_ != nullptr) {
            size_t bytesWritten = 0U;
            const esp_err_t err = i2s_channel_write(
                static_cast<i2s_chan_handle_t>(txHandle_), dmaScratch_,
                samples * sizeof(int16_t), &bytesWritten, pdMS_TO_TICKS(100));
            writeFailed = (err != ESP_OK);
        } else {
            writeFailed = true;
        }
#endif
        xSemaphoreGive(stateMutex_);
    } else {
        underrun = mixer_.Render(dmaScratch_, samples, ring_, rate, ch, paused);
    }
    if (underrun) {
        underruns_.fetch_add(1U, std::memory_order_relaxed);
    }
#if PLAYER_BOARD_PROFILE_QEMU
    vTaskDelay(pdMS_TO_TICKS(chunkMs));
#else
    if (writeFailed) {
        vTaskDelay(pdMS_TO_TICKS(chunkMs));
    }
#endif
}

void Esp32I2sAudio::PowerDownForSleep() {
    Pause();
    if (stateMutex_ != nullptr) {
        xSemaphoreTake(stateMutex_, portMAX_DELAY);
    }
    ring_.Reset();
    mixer_.ResetVoicesUnsafe();
    SetAmpEnabled(false);
#if !PLAYER_BOARD_PROFILE_QEMU
    if (txHandle_ != nullptr) {
        i2s_channel_disable(static_cast<i2s_chan_handle_t>(txHandle_));
    }
#endif
    if (stateMutex_ != nullptr) {
        xSemaphoreGive(stateMutex_);
    }
}

}  // namespace player::platform
