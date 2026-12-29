#pragma once

#include <atomic>
#include <cstdint>

#include "application/events/RawHwEvent.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "platform/IInput.hpp"

namespace player::core::events {
class HardwareEventTranslator;
class SystemBus;
}  // namespace player::core::events

namespace player::platform {

// ESP32-S3 PCNT rotary encoder + ISR-ready GPIO buttons & detect pins feeding a bounded
// FreeRTOS RawHwEvent queue into the shared HardwareEventTranslator/SystemBus pipeline.
// Safe to run under PLAYER_BOARD_PROFILE_QEMU with physical pins set to -1.
class Esp32Input final : public IInput {
public:
    Esp32Input();
    ~Esp32Input() override;

    Esp32Input(const Esp32Input&) = delete;
    Esp32Input& operator=(const Esp32Input&) = delete;

    bool Initialize();
    // Drains ISR/hardware RawHwEvents and PCNT counts into the shared translator + bus.
    void PollHardware(uint64_t nowMs, core::events::HardwareEventTranslator& translator,
                      core::events::SystemBus& bus);
    bool PushRawEvent(const core::events::RawHwEvent& raw);
    bool PushEvent(InputEvent ev);
    bool PollEvent(InputEvent& out) override;

    void SetHeadphonesConnected(bool connected) {
        headphonesConnected_.store(connected, std::memory_order_release);
    }
    bool IsHeadphonesConnected() const {
        return headphonesConnected_.load(std::memory_order_acquire);
    }
    bool ReadInitialPowerHeld() const;
    bool ReadInitialHeadphones() const;
    bool ReadInitialChargeDetect() const;
    bool ReadInitialSdDetect() const;

private:
    struct IsrPinBinding {
        int gpio = -1;
        core::events::RawHwSource source = core::events::RawHwSource::BtnSelect;
        bool activeLow = true;
        Esp32Input* owner = nullptr;
    };

    static void GpioIsrTrampoline(void* arg);
    void AttachPinIsr(int gpio, core::events::RawHwSource source, bool activeLow,
                      std::size_t slot);

    QueueHandle_t queue_ = nullptr;     // Translated InputEvents consumed by Navigator
    QueueHandle_t rawQueue_ = nullptr;  // ISR-safe RawHwEvents fed to HardwareEventTranslator
    IsrPinBinding isrPins_[11]{};
    bool isrServiceInstalled_ = false;
    std::atomic<bool> headphonesConnected_{false};
    void* pcntUnit_ = nullptr;
    void* pcntChan_ = nullptr;
    int lastPcnt_ = 0;
};

}  // namespace player::platform
