#include "Esp32PowerManager.hpp"

#include <algorithm>

#include "board_config.hpp"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"

namespace player::platform {
namespace {

constexpr const char* kTag = "Esp32Power";

}  // namespace

Esp32PowerManager::Esp32PowerManager(IClock& clock, IDisplay& display)
    : clock_(clock), display_(display), lastActivityMs_(clock.NowMs()) {
    if constexpr (board::kChargeDetectPin >= 0) {
        gpio_config_t cfg{};
        cfg.pin_bit_mask = (1ULL << static_cast<uint32_t>(board::kChargeDetectPin));
        cfg.mode = GPIO_MODE_INPUT;
        cfg.pull_up_en = board::kChargeDetectActiveLow ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
        cfg.pull_down_en =
            board::kChargeDetectActiveLow ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE;
        gpio_config(&cfg);
    }
}

void Esp32PowerManager::ConfigurePowerManagement() {
#if CONFIG_PM_ENABLE && !PLAYER_BOARD_PROFILE_QEMU
    esp_pm_config_t pmCfg{};
    pmCfg.max_freq_mhz = 240;
    pmCfg.min_freq_mhz = 80;
    pmCfg.light_sleep_enable = true;
    const esp_err_t err = esp_pm_configure(&pmCfg);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "esp_pm_configure failed: %s", esp_err_to_name(err));
    }
#endif
}

PowerStatus Esp32PowerManager::Status() const {
    PowerStatus st{};
    if (board::kChargeDetectPin >= 0) {
        const int lvl = gpio_get_level(static_cast<gpio_num_t>(board::kChargeDetectPin));
        st.isCharging = board::kChargeDetectActiveLow ? (lvl == 0) : (lvl != 0);
        st.isExternalPower = st.isCharging;
    } else {
        st.isCharging = cachedCharging_;
    }
    st.batteryPercent = cachedBatteryPct_;
    return st;
}

void Esp32PowerManager::RequestSleep() {
    SetDisplayOn(false);
}

void Esp32PowerManager::RequestShutdown() {
    state_ = PowerState::Off;
    displayOn_ = false;
    display_.SetPower(false);
    display_.SetBacklight(0U);
}

void Esp32PowerManager::EnterDeepSleepNow() {
    ESP_LOGI(kTag, "Entering ESP32-S3 Deep Sleep");
    if constexpr (board::kBtnPowerPin >= 0) {
        const auto wakePin = static_cast<gpio_num_t>(board::kBtnPowerPin);
        if (esp_sleep_is_valid_wakeup_gpio(wakePin)) {
            if (board::kPowerWakeActiveLow) {
                rtc_gpio_pullup_en(wakePin);
                rtc_gpio_pulldown_dis(wakePin);
            } else {
                rtc_gpio_pullup_dis(wakePin);
                rtc_gpio_pulldown_en(wakePin);
            }
            const uint64_t mask = (1ULL << static_cast<uint32_t>(board::kBtnPowerPin));
            const esp_sleep_ext1_wakeup_mode_t mode =
                board::kPowerWakeActiveLow ? ESP_EXT1_WAKEUP_ANY_LOW : ESP_EXT1_WAKEUP_ANY_HIGH;
            esp_sleep_enable_ext1_wakeup(mask, mode);
        } else {
            ESP_LOGW(kTag, "Power wake pin %d is not a valid RTC wakeup GPIO",
                     board::kBtnPowerPin);
        }
    }
#if PLAYER_BOARD_PROFILE_QEMU
    ESP_LOGI(kTag, "QEMU profile: halting power cycle instead of pulling hardware rail");
    RequestShutdown();
#else
    esp_deep_sleep_start();
#endif
}

void Esp32PowerManager::PowerOn() {
    state_ = PowerState::On;
    SetDisplayOn(true);
    NotifyUserActivity();
}

void Esp32PowerManager::SetDisplayOn(bool on) {
    displayOn_ = on;
    state_ = on ? PowerState::On : PowerState::Sleep;
    display_.SetPower(on);
    if (on) {
        display_.SetBacklight(brightness_);
        lastActivityMs_ = clock_.NowMs();
    } else {
        display_.SetBacklight(0U);
    }
}

void Esp32PowerManager::ToggleDisplay() {
    SetDisplayOn(!displayOn_);
}

void Esp32PowerManager::SetBrightness(uint8_t percent) {
    brightness_ = std::clamp<uint8_t>(percent, 10U, 100U);
    if (displayOn_) {
        display_.SetBacklight(brightness_);
    }
}

void Esp32PowerManager::NotifyUserActivity() {
    lastActivityMs_ = clock_.NowMs();
}

void Esp32PowerManager::Tick() {
    if (!displayOn_ || state_ != PowerState::On || sleepTimeoutSeconds_ == 0U) {
        return;
    }
    const uint64_t timeoutMs = static_cast<uint64_t>(sleepTimeoutSeconds_) * 1000ULL;
    if ((clock_.NowMs() - lastActivityMs_) >= timeoutMs) {
        RequestSleep();
    }
}

}  // namespace player::platform
