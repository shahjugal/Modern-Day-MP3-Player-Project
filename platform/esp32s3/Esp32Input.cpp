#include "Esp32Input.hpp"

#include "board_config.hpp"
#include "driver/gpio.h"

#if !PLAYER_BOARD_PROFILE_QEMU
#include "driver/pulse_cnt.h"
#endif

namespace player::platform {
namespace {

constexpr uint64_t kDebounceMs = 20ULL;
constexpr std::size_t kQueueDepth = 32U;

}  // namespace

Esp32Input::Esp32Input() : queue_(xQueueCreate(kQueueDepth, sizeof(InputEvent))) {
    buttons_[0] = {board::kBtnSelectPin, InputEvent::Select, InputEvent::SelectLong, true};
    buttons_[1] = {board::kBtnBackPin, InputEvent::Back, InputEvent::BackLong, true};
    buttons_[2] = {board::kBtnPlayPausePin, InputEvent::PlayPause, InputEvent::PlayPause, false};
    buttons_[3] = {board::kBtnNextPin, InputEvent::Next, InputEvent::NextLong, true};
    buttons_[4] = {board::kBtnPrevPin, InputEvent::Prev, InputEvent::PrevLong, true};
    buttons_[5] = {board::kBtnVolUpPin, InputEvent::VolUp, InputEvent::VolUpLong, true};
    buttons_[6] = {board::kBtnVolDownPin, InputEvent::VolDown, InputEvent::VolDownLong, true};
    buttons_[7] = {board::kBtnPowerPin, InputEvent::PowerShort, InputEvent::PowerLong, true};
}

Esp32Input::~Esp32Input() {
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
    if (queue_ != nullptr) {
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
}

bool Esp32Input::Initialize() {
    uint64_t mask = 0ULL;
    for (const ButtonState& b : buttons_) {
        if (b.gpio >= 0) {
            mask |= (1ULL << static_cast<uint32_t>(b.gpio));
        }
    }
    if (mask != 0ULL) {
        gpio_config_t cfg{};
        cfg.pin_bit_mask = mask;
        cfg.mode = GPIO_MODE_INPUT;
        cfg.pull_up_en = GPIO_PULLUP_ENABLE;
        gpio_config(&cfg);
    }
    if constexpr (board::kHeadphoneDetectPin >= 0) {
        gpio_config_t hpCfg{};
        hpCfg.pin_bit_mask = (1ULL << static_cast<uint32_t>(board::kHeadphoneDetectPin));
        hpCfg.mode = GPIO_MODE_INPUT;
        hpCfg.pull_up_en = board::kHeadphoneDetectActiveLow ? GPIO_PULLUP_ENABLE
                                                            : GPIO_PULLUP_DISABLE;
        hpCfg.pull_down_en = board::kHeadphoneDetectActiveLow ? GPIO_PULLDOWN_DISABLE
                                                              : GPIO_PULLDOWN_ENABLE;
        gpio_config(&hpCfg);
    }
    // Ignore power button held at boot until user releases it once.
    if (buttons_[7].gpio >= 0) {
        const bool held = (gpio_get_level(static_cast<gpio_num_t>(buttons_[7].gpio)) == 0);
        buttons_[7].ignoreUntilRelease = held;
        buttons_[7].lastRaw = held;
        buttons_[7].lastStable = held;
    }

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
    return queue_ != nullptr;
}

bool Esp32Input::PushEvent(InputEvent ev) {
    if (queue_ == nullptr) {
        return false;
    }
    return xQueueSend(queue_, &ev, 0) == pdTRUE;
}

void Esp32Input::PollHardware(uint64_t nowMs) {
    for (ButtonState& b : buttons_) {
        if (b.gpio < 0) {
            continue;
        }
        const bool raw = (gpio_get_level(static_cast<gpio_num_t>(b.gpio)) == 0);
        if (raw != b.lastRaw) {
            b.lastRaw = raw;
            b.rawChangedMs = nowMs;
        }
        if ((nowMs - b.rawChangedMs) >= kDebounceMs && raw != b.lastStable) {
            b.lastStable = raw;
            if (b.ignoreUntilRelease) {
                if (!raw) {
                    b.ignoreUntilRelease = false;
                }
                continue;
            }
            if (raw) {
                b.pressedMs = nowMs;
                b.longFired = false;
            } else if (!b.longFired) {
                PushEvent(b.shortEv);
            }
        }
        if (!b.ignoreUntilRelease && b.lastStable && b.hasLong && !b.longFired &&
            (nowMs - b.pressedMs) >= static_cast<uint64_t>(longPressMs_)) {
            b.longFired = true;
            PushEvent(b.longEv);
        }
    }
    if (board::kHeadphoneDetectPin >= 0) {
        const int lvl = gpio_get_level(static_cast<gpio_num_t>(board::kHeadphoneDetectPin));
        headphonesConnected_ = board::kHeadphoneDetectActiveLow ? (lvl == 0) : (lvl != 0);
    }
#if !PLAYER_BOARD_PROFILE_QEMU
    if (pcntUnit_ != nullptr) {
        int count = 0;
        if (pcnt_unit_get_count(static_cast<pcnt_unit_handle_t>(pcntUnit_), &count) == ESP_OK) {
            while (count - lastPcnt_ >= 2) {
                PushEvent(InputEvent::RotateCW);
                lastPcnt_ += 2;
            }
            while (lastPcnt_ - count >= 2) {
                PushEvent(InputEvent::RotateCCW);
                lastPcnt_ -= 2;
            }
        }
    }
#endif
}

bool Esp32Input::PollEvent(InputEvent& out) {
    if (queue_ == nullptr) {
        return false;
    }
    return xQueueReceive(queue_, &out, 0) == pdTRUE;
}

}  // namespace player::platform
