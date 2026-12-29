#include "Esp32Input.hpp"

#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"
#include "board_config.hpp"
#include "driver/gpio.h"
#include "esp_timer.h"

#if !PLAYER_BOARD_PROFILE_QEMU
#include "driver/pulse_cnt.h"
#endif

namespace player::platform {
namespace {

constexpr std::size_t kQueueDepth = 32U;
constexpr std::size_t kRawQueueDepth = 32U;

bool ReadPinActive(int gpio, bool activeLow) {
    if (gpio < 0) {
        return false;
    }
    const int lvl = gpio_get_level(static_cast<gpio_num_t>(gpio));
    return activeLow ? (lvl == 0) : (lvl != 0);
}

}  // namespace

Esp32Input::Esp32Input()
    : queue_(xQueueCreate(kQueueDepth, sizeof(InputEvent))),
      rawQueue_(xQueueCreate(kRawQueueDepth, sizeof(core::events::RawHwEvent))) {}

Esp32Input::~Esp32Input() {
    for (const IsrPinBinding& b : isrPins_) {
        if (b.gpio >= 0 && b.owner != nullptr) {
            gpio_isr_handler_remove(static_cast<gpio_num_t>(b.gpio));
        }
    }
#if !PLAYER_BOARD_PROFILE_QEMU
    if (pcntUnit_ != nullptr) {
        pcnt_unit_stop(static_cast<pcnt_unit_handle_t>(pcntUnit_));
        pcnt_unit_disable(static_cast<pcnt_unit_handle_t>(pcntUnit_));
        if (pcntChan_ != nullptr) {
            pcnt_del_channel(static_cast<pcnt_channel_handle_t>(pcntChan_));
            pcntChan_ = nullptr;
        }
        pcnt_del_unit(static_cast<pcnt_unit_handle_t>(pcntUnit_));
        pcntUnit_ = nullptr;
    }
#endif
    if (rawQueue_ != nullptr) {
        vQueueDelete(rawQueue_);
        rawQueue_ = nullptr;
    }
    if (queue_ != nullptr) {
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
}

// Installed via gpio_install_isr_service(0) (non-IRAM flag); omit IRAM_ATTR because
// gpio_get_level() is only IRAM-safe when CONFIG_GPIO_CTRL_FUNC_IN_IRAM is enabled.
void Esp32Input::GpioIsrTrampoline(void* arg) {
    auto* binding = static_cast<IsrPinBinding*>(arg);
    if (binding == nullptr || binding->owner == nullptr ||
        binding->owner->rawQueue_ == nullptr || binding->gpio < 0) {
        return;
    }
    const int lvl = gpio_get_level(static_cast<gpio_num_t>(binding->gpio));
    core::events::RawHwEvent raw{};
    raw.source = binding->source;
    raw.value = (binding->activeLow ? (lvl == 0) : (lvl != 0)) ? 1 : 0;
    raw.timestampMs = static_cast<uint64_t>(esp_timer_get_time() / 1000LL);
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(binding->owner->rawQueue_, &raw, &woken);
    if (woken == pdTRUE) {
        portYIELD_FROM_ISR(woken);
    }
}

void Esp32Input::AttachPinIsr(int gpio, core::events::RawHwSource source, bool activeLow,
                              std::size_t slot) {
    if (gpio < 0 || slot >= (sizeof(isrPins_) / sizeof(isrPins_[0]))) {
        return;
    }
    gpio_config_t cfg{};
    cfg.pin_bit_mask = (1ULL << static_cast<uint32_t>(gpio));
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = activeLow ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = activeLow ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE;
    cfg.intr_type = GPIO_INTR_ANYEDGE;
    gpio_config(&cfg);

    if (!isrServiceInstalled_) {
        const esp_err_t err = gpio_install_isr_service(0);
        isrServiceInstalled_ = (err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    }
    if (isrServiceInstalled_) {
        isrPins_[slot] = IsrPinBinding{gpio, source, activeLow, this};
        gpio_isr_handler_add(static_cast<gpio_num_t>(gpio), &Esp32Input::GpioIsrTrampoline,
                             &isrPins_[slot]);
    }
}

bool Esp32Input::Initialize() {
    using core::events::RawHwSource;
    AttachPinIsr(board::kBtnSelectPin, RawHwSource::BtnSelect, true, 0U);
    AttachPinIsr(board::kBtnBackPin, RawHwSource::BtnBack, true, 1U);
    AttachPinIsr(board::kBtnPlayPausePin, RawHwSource::BtnPlayPause, true, 2U);
    AttachPinIsr(board::kBtnNextPin, RawHwSource::BtnNext, true, 3U);
    AttachPinIsr(board::kBtnPrevPin, RawHwSource::BtnPrev, true, 4U);
    AttachPinIsr(board::kBtnVolUpPin, RawHwSource::BtnVolUp, true, 5U);
    AttachPinIsr(board::kBtnVolDownPin, RawHwSource::BtnVolDown, true, 6U);
    AttachPinIsr(board::kBtnPowerPin, RawHwSource::BtnPower, true, 7U);
    AttachPinIsr(board::kHeadphoneDetectPin, RawHwSource::HeadphoneDetect,
                 board::kHeadphoneDetectActiveLow, 8U);
    AttachPinIsr(board::kChargeDetectPin, RawHwSource::ChargeDetect,
                 board::kChargeDetectActiveLow, 9U);
    AttachPinIsr(board::kSdCardDetectPin, RawHwSource::SdCardDetect,
                 board::kSdCardDetectActiveLow, 10U);
    headphonesConnected_.store(ReadInitialHeadphones(), std::memory_order_release);

#if !PLAYER_BOARD_PROFILE_QEMU
    if (board::kEncAPin >= 0 && board::kEncBPin >= 0) {
        pcnt_unit_config_t ucfg{};
        ucfg.low_limit = -1000;
        ucfg.high_limit = 1000;
        ucfg.flags.accum_count = 1;
        pcnt_unit_handle_t unit = nullptr;
        if (pcnt_new_unit(&ucfg, &unit) == ESP_OK) {
            pcnt_glitch_filter_config_t filter{};
            filter.max_glitch_ns = 1000;
            pcnt_unit_set_glitch_filter(unit, &filter);
            pcnt_chan_config_t ca{};
            ca.edge_gpio_num = board::kEncAPin;
            ca.level_gpio_num = board::kEncBPin;
            pcnt_channel_handle_t chA = nullptr;
            if (pcnt_new_channel(unit, &ca, &chA) == ESP_OK) {
                pcnt_channel_set_edge_action(chA, PCNT_CHANNEL_EDGE_ACTION_DECREASE,
                                             PCNT_CHANNEL_EDGE_ACTION_INCREASE);
                pcnt_channel_set_level_action(chA, PCNT_CHANNEL_LEVEL_ACTION_KEEP,
                                              PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
                pcntChan_ = chA;
            }
            pcnt_unit_add_watch_point(unit, ucfg.low_limit);
            pcnt_unit_add_watch_point(unit, ucfg.high_limit);
            pcnt_unit_enable(unit);
            pcnt_unit_clear_count(unit);
            pcnt_unit_start(unit);
            pcntUnit_ = unit;
        }
    }
#endif
    return queue_ != nullptr && rawQueue_ != nullptr;
}

bool Esp32Input::ReadInitialPowerHeld() const {
    return ReadPinActive(board::kBtnPowerPin, true);
}

bool Esp32Input::ReadInitialHeadphones() const {
    return ReadPinActive(board::kHeadphoneDetectPin, board::kHeadphoneDetectActiveLow);
}

bool Esp32Input::ReadInitialChargeDetect() const {
    return ReadPinActive(board::kChargeDetectPin, board::kChargeDetectActiveLow);
}

bool Esp32Input::ReadInitialSdDetect() const {
    return ReadPinActive(board::kSdCardDetectPin, board::kSdCardDetectActiveLow);
}

bool Esp32Input::PushRawEvent(const core::events::RawHwEvent& raw) {
    if (rawQueue_ == nullptr) {
        return false;
    }
    return xQueueSend(rawQueue_, &raw, 0) == pdTRUE;
}

bool Esp32Input::PushEvent(InputEvent ev) {
    if (queue_ == nullptr) {
        return false;
    }
    return xQueueSend(queue_, &ev, 0) == pdTRUE;
}

void Esp32Input::PollHardware(uint64_t nowMs, core::events::HardwareEventTranslator& translator,
                              core::events::SystemBus& bus) {
    if (rawQueue_ != nullptr) {
        core::events::RawHwEvent raw{};
        while (xQueueReceive(rawQueue_, &raw, 0) == pdTRUE) {
            translator.Ingest(raw, bus);
        }
    }
#if !PLAYER_BOARD_PROFILE_QEMU
    if (pcntUnit_ != nullptr) {
        int count = 0;
        if (pcnt_unit_get_count(static_cast<pcnt_unit_handle_t>(pcntUnit_), &count) == ESP_OK &&
            count != lastPcnt_) {
            core::events::RawHwEvent rot{};
            rot.source = core::events::RawHwSource::RotaryDelta;
            rot.value = count - lastPcnt_;
            rot.timestampMs = nowMs;
            lastPcnt_ = count;
            translator.Ingest(rot, bus);
        }
    }
#endif
    translator.Tick(nowMs, bus);
}

bool Esp32Input::PollEvent(InputEvent& out) {
    if (queue_ == nullptr) {
        return false;
    }
    return xQueueReceive(queue_, &out, 0) == pdTRUE;
}

}  // namespace player::platform
