#include "Esp32Display.hpp"

#include <lvgl.h>

#include <algorithm>

#include "board_config.hpp"
#include "driver/ledc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#if PLAYER_BOARD_PROFILE_QEMU
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_qemu_rgb.h"
#endif

namespace player::platform {
namespace {

constexpr const char* kTag = "Esp32Display";

uint64_t NowMs() {
    return static_cast<uint64_t>(esp_timer_get_time() / 1000LL);
}

#if PLAYER_BOARD_PROFILE_QEMU
esp_lcd_panel_handle_t g_qemuPanelHandle = nullptr;
#endif

void FlushAdapter(lv_display_t* disp, const lv_area_t* area, uint8_t* pxMap) {
#if PLAYER_BOARD_PROFILE_QEMU
    if (g_qemuPanelHandle != nullptr && area != nullptr && pxMap != nullptr) {
        esp_lcd_panel_draw_bitmap(g_qemuPanelHandle, area->x1, area->y1, area->x2 + 1, area->y2 + 1,
                                  pxMap);
    }
#else
    (void)area;
    (void)pxMap;
#endif
    // On physical SPI/RGB panels, trigger esp_lcd_panel_draw_bitmap() here and call
    // lv_display_flush_ready(disp) from on_color_trans_done ISR.
    lv_display_flush_ready(disp);
}

}  // namespace

Esp32Display::Esp32Display(uint16_t width, uint16_t height) : width_(width), height_(height) {}

Esp32Display::~Esp32Display() {
    Shutdown();
}

bool Esp32Display::Initialize() {
    if (disp_ != nullptr) {
        return true;
    }
    if (!lv_is_initialized()) {
        lv_init();
    }
    const std::size_t bufBytes =
        static_cast<std::size_t>(width_) * board::kDisplayBufferLines * sizeof(uint16_t);
    buf1_ = static_cast<uint8_t*>(
        heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
    buf2_ = static_cast<uint8_t*>(
        heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
#if PLAYER_BOARD_PROFILE_QEMU
    if (buf1_ == nullptr) {
        buf1_ = static_cast<uint8_t*>(heap_caps_malloc(bufBytes, MALLOC_CAP_8BIT));
    }
#endif
    if (buf1_ == nullptr) {
        if (buf2_ != nullptr) {
            heap_caps_free(buf2_);
            buf2_ = nullptr;
        }
        ESP_LOGE(kTag, "Failed to allocate LVGL draw buffer (%u B)",
                 static_cast<unsigned>(bufBytes));
        return false;
    }

    disp_ = lv_display_create(width_, height_);
    if (disp_ == nullptr) {
        ESP_LOGE(kTag, "lv_display_create failed");
        Shutdown();
        return false;
    }
    bufBytes_ = bufBytes;
    lv_display_set_color_format(disp_, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp_, buf1_, buf2_, static_cast<uint32_t>(bufBytes),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp_, &FlushAdapter);
    lv_display_set_user_data(disp_, this);

    if (board::kLcdBacklightPin >= 0) {
        ledc_timer_config_t tcfg{};
        tcfg.speed_mode = LEDC_LOW_SPEED_MODE;
        tcfg.timer_num = LEDC_TIMER_0;
        tcfg.duty_resolution = LEDC_TIMER_10_BIT;
        tcfg.freq_hz = 5000;
        tcfg.clk_cfg = LEDC_AUTO_CLK;
        ledc_timer_config(&tcfg);

        ledc_channel_config_t ccfg{};
        ccfg.speed_mode = LEDC_LOW_SPEED_MODE;
        ccfg.channel = LEDC_CHANNEL_0;
        ccfg.timer_sel = LEDC_TIMER_0;
        ccfg.gpio_num = board::kLcdBacklightPin;
        ccfg.duty = 0;
        ledc_channel_config(&ccfg);
    }

#if PLAYER_BOARD_PROFILE_QEMU
    esp_lcd_rgb_qemu_config_t panelCfg{};
    panelCfg.width = width_;
    panelCfg.height = height_;
    panelCfg.bpp = RGB_QEMU_BPP_16;
    esp_lcd_panel_handle_t panel = nullptr;
    const esp_err_t qErr = esp_lcd_new_rgb_qemu(&panelCfg, &panel);
    if (qErr == ESP_OK && panel != nullptr) {
        if (esp_lcd_panel_reset(panel) == ESP_OK && esp_lcd_panel_init(panel) == ESP_OK) {
            qemuPanel_ = panel;
            g_qemuPanelHandle = panel;
            ESP_LOGI(kTag, "QEMU RGB virtual LCD ready (%ux%u RGB565)",
                     static_cast<unsigned>(width_), static_cast<unsigned>(height_));
        } else {
            esp_lcd_panel_del(panel);
            ESP_LOGW(kTag, "QEMU RGB panel init failed; running headless");
        }
    } else {
        ESP_LOGW(kTag, "QEMU RGB panel unavailable (%s); running headless", esp_err_to_name(qErr));
    }
#endif

    lastTickMs_ = NowMs();
    SetBacklight(backlightPct_);
    ESP_LOGI(kTag, "Initialized LVGL display %ux%u (%s)", static_cast<unsigned>(width_),
             static_cast<unsigned>(height_), qemuPanel_ != nullptr ? "QEMU-LCD" : "HEADLESS");
    return true;
}

void Esp32Display::Shutdown() {
    SetBacklight(0U);
    sleepCurtain_ = nullptr;
    pendingSleepBlank_ = false;
    pendingWakeRedraw_ = false;
    if (disp_ != nullptr && lv_is_initialized()) {
        lv_display_delete(disp_);
    }
    disp_ = nullptr;
#if PLAYER_BOARD_PROFILE_QEMU
    if (qemuPanel_ != nullptr) {
        esp_lcd_panel_del(static_cast<esp_lcd_panel_handle_t>(qemuPanel_));
        qemuPanel_ = nullptr;
        g_qemuPanelHandle = nullptr;
    }
#endif
    if (buf1_ != nullptr) {
        heap_caps_free(buf1_);
        buf1_ = nullptr;
    }
    if (buf2_ != nullptr) {
        heap_caps_free(buf2_);
        buf2_ = nullptr;
    }
}

void Esp32Display::SetDimensions(uint16_t width, uint16_t height) {
    if (width == 0U || height == 0U || (width == width_ && height == height_)) {
        return;
    }
    if (bufBytes_ > 0U && bufBytes_ < static_cast<std::size_t>(width) * sizeof(uint16_t)) {
        ESP_LOGW(kTag, "Ignoring resize to %ux%u (exceeds draw buffer)",
                 static_cast<unsigned>(width), static_cast<unsigned>(height));
        return;
    }
    width_ = width;
    height_ = height;
    if (disp_ != nullptr) {
        lv_display_set_resolution(disp_, width_, height_);
    }
}

void Esp32Display::SetBacklight(uint8_t levelPercent) {
    backlightPct_ = std::min<uint8_t>(levelPercent, 100U);
    if (board::kLcdBacklightPin < 0) {
        return;
    }
    const uint32_t eff = poweredOn_ ? backlightPct_ : 0U;
    const uint32_t duty = (eff * 1023U) / 100U;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void Esp32Display::SetPower(bool on) {
    const bool changed = (poweredOn_ != on);
    poweredOn_ = on;
    SetBacklight(backlightPct_);
    if (!changed) {
        return;
    }
    if (!on) {
        pendingSleepBlank_ = true;
        pendingWakeRedraw_ = false;
    } else {
        pendingWakeRedraw_ = true;
        pendingSleepBlank_ = false;
    }
}

void Esp32Display::RenderTick() {
    (void)RenderTickMs();
}

uint32_t Esp32Display::RenderTickMs() {
    const uint64_t now = NowMs();
    const uint32_t dt = (now >= lastTickMs_) ? static_cast<uint32_t>(now - lastTickMs_) : 0U;
    lastTickMs_ = now;
    if (dt > 0U) {
        lv_tick_inc(dt);
    }
    auto applyPendingSleepBlank = [&]() {
        pendingSleepBlank_ = false;
        lv_obj_t* topLayer = lv_layer_top();
        if (topLayer == nullptr) {
            return;
        }
        if (sleepCurtain_ == nullptr) {
            sleepCurtain_ = lv_obj_create(topLayer);
            lv_obj_set_scrollable(sleepCurtain_, false);
            lv_obj_set_clickable(sleepCurtain_, false);
            lv_obj_set_style_bg_color(sleepCurtain_, lv_color_black(), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(sleepCurtain_, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(sleepCurtain_, 0, LV_PART_MAIN);
            lv_obj_set_style_outline_width(sleepCurtain_, 0, LV_PART_MAIN);
            lv_obj_set_style_radius(sleepCurtain_, 0, LV_PART_MAIN);
            lv_obj_set_style_pad_all(sleepCurtain_, 0, LV_PART_MAIN);
        }
        lv_obj_set_pos(sleepCurtain_, 0, 0);
        lv_obj_set_size(sleepCurtain_, width_, height_);
        lv_obj_set_hidden(sleepCurtain_, false);
        lv_obj_move_foreground(sleepCurtain_);
        lv_refr_now(disp_);
    };
    auto applyPendingWakeRedraw = [&]() {
        pendingWakeRedraw_ = false;
        if (sleepCurtain_ != nullptr) {
            lv_obj_set_hidden(sleepCurtain_, true);
        }
        if (lv_screen_active() != nullptr) {
            lv_obj_invalidate(lv_screen_active());
        }
        if (lv_layer_top() != nullptr) {
            lv_obj_invalidate(lv_layer_top());
        }
    };
    if (disp_ != nullptr && lv_is_initialized()) {
        if (pendingSleepBlank_) {
            applyPendingSleepBlank();
        }
        if (pendingWakeRedraw_) {
            applyPendingWakeRedraw();
        }
    }
    if (!poweredOn_) {
        return 16U;
    }
    const uint32_t nextMs = lv_timer_handler();
    ++flushCount_;
    return (nextMs == LV_NO_TIMER_READY) ? 16U : nextMs;
}

}  // namespace player::platform
