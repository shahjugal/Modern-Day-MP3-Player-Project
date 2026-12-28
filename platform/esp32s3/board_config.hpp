#pragma once

#include <cstdint>

namespace player::platform::board {

// Compile-time board profile isolating all ESP32-S3 GPIO, bus, and peripheral wiring.
// Defaults to BOARD_PROFILE_QEMU (virtual software target: no physical SPI/I2S/PCNT pins required)
// until real hardware schematics are finalized.
#ifndef PLAYER_BOARD_PROFILE_QEMU
    #define PLAYER_BOARD_PROFILE_QEMU 1
#endif

constexpr uint16_t kDisplayWidth = 320U;
constexpr uint16_t kDisplayHeight = 240U;
// Smaller partial draw buffers in QEMU (no emulated PSRAM; 336 KB internal SRAM total).
constexpr uint16_t kDisplayBufferLines = PLAYER_BOARD_PROFILE_QEMU ? 16U : 40U;

// I2S DAC (PCM5102A / MAX98357A / ES8311) — -1 disables pin (e.g. MCLK optional or QEMU).
constexpr int kI2sBclkPin = -1;
constexpr int kI2sWsPin = -1;
constexpr int kI2sDoutPin = -1;
constexpr int kI2sMclkPin = -1;
constexpr int kAmpEnablePin = -1;
constexpr bool kAmpEnableActiveHigh = true;

// Display SPI / Backlight LEDC PWM.
constexpr int kLcdSclkPin = -1;
constexpr int kLcdMosiPin = -1;
constexpr int kLcdCsPin = -1;
constexpr int kLcdDcPin = -1;
constexpr int kLcdRstPin = -1;
constexpr int kLcdBacklightPin = -1;

// microSD bus selection (0 = SDSPI, 1 = SDMMC 1-bit, 4 = SDMMC 4-bit).
constexpr int kSdMode = 1;
constexpr int kSdClkPin = -1;
constexpr int kSdCmdPin = -1;
constexpr int kSdD0Pin = -1;
constexpr int kSdCardDetectPin = -1;
constexpr bool kSdCardDetectActiveLow = true;

// Rotary encoder (PCNT hardware quadrature) + discrete active-low buttons.
constexpr int kEncAPin = -1;
constexpr int kEncBPin = -1;
constexpr int kBtnSelectPin = -1;
constexpr int kBtnBackPin = -1;
constexpr int kBtnPlayPausePin = -1;
constexpr int kBtnNextPin = -1;
constexpr int kBtnPrevPin = -1;
constexpr int kBtnVolUpPin = -1;
constexpr int kBtnVolDownPin = -1;
constexpr int kBtnPowerPin = -1;
constexpr bool kPowerWakeActiveLow = true;

// Power telemetry (ADC battery divider + charging/headphone detect).
constexpr int kBatteryAdcPin = -1;
constexpr float kBatteryDividerScale = 2.0f;  // e.g. 100k / 100k divider
constexpr int kChargeDetectPin = -1;
constexpr bool kChargeDetectActiveLow = true;
constexpr int kHeadphoneDetectPin = -1;
constexpr bool kHeadphoneDetectActiveLow = true;

// Storage mount paths and partitions.
constexpr const char* kInternalMountPoint = "/internal";
constexpr const char* kInternalPartitionLabel = "internal";
constexpr const char* kSdMountPoint = "/sdcard";

// FreeRTOS dual-core task topology (ESP32-S3: Core 0 = Audio/IO, Core 1 = LVGL UI).
constexpr int kAudioCoreId = 0;
constexpr int kIoCoreId = 0;
constexpr int kUiCoreId = 1;
constexpr uint32_t kAudioTaskPriority = 6U;
constexpr uint32_t kUiTaskPriority = 4U;
constexpr uint32_t kIoTaskPriority = 2U;
constexpr uint32_t kAudioTaskStackBytes = PLAYER_BOARD_PROFILE_QEMU ? 10240U : 12288U;
constexpr uint32_t kUiTaskStackBytes = PLAYER_BOARD_PROFILE_QEMU ? 20480U : 24576U;
constexpr uint32_t kIoTaskStackBytes = PLAYER_BOARD_PROFILE_QEMU ? 10240U : 12288U;
constexpr uint32_t kTaskWatchdogTimeoutSec = 5U;

}  // namespace player::platform::board
