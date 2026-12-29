# ESP32-S3 (N16R8) Bring-Up & Profiling Checklist

## 1. WSL2 Build & QEMU Smoke Test

```bash
# Inside WSL2 Ubuntu (ESP-IDF v5.4 LTS installed at ~/esp/esp-idf)
. ~/esp/esp-idf/export.sh
cd /mnt/c/Users/Jugal/GeminiProjects/iPod/workspace/esp32s3
idf.py set-target esp32s3
idf.py build
idf.py size-components

# Run in Espressif QEMU 9.2.2 (live 320x240 RGB565 SDL window via WSLg + UART keys)
idf.py merge-bin -o flash_image.bin --fill-flash-size 16MB
# From Windows PowerShell:
.\scripts\run_qemu_esp32s3.ps1
# Or headless:
.\scripts\run_qemu_esp32s3.ps1 -Headless
```

*(Note: ESP-IDF v5.4's bundled QEMU `esp-develop-9.0.0-20240606` lacks `display.esp.rgb` on `esp32s3`; install `esp-develop-9.2.2-20261109` into `~/.espressif/tools/qemu-xtensa-9.2.2/` from `dl.espressif.com/github_assets/espressif/qemu/releases/download/...` for the live RGB window.)*

Expected serial output:
- `Modern Player ESP32-S3 boot | Reset=PowerOn | Streak=0 | SafeMode=0 | DeepWake=0`
- `Esp32IntFS: Mounted LittleFS at /internal`
- `Esp32SdFS: SD mount failed (ESP_ERR_TIMEOUT)` (or `Mounted microSD at /sdcard` when an SD image is attached via `-drive if=sd`)
- `Esp32Display: QEMU RGB virtual LCD ready (320x240 RGB565)`
- `ModernPlayer: UiTask loop started | FreeSRAM=...B | MinSRAM=...B`
- Periodic `HB | Reset=... | SRAM=...KB | PSRAM=...KB | CPU=...% | Underruns=0 | StackFree ...` every 10 s with **zero TaskWDT resets**.

## 2. Physical Hardware Pin Mapping Template (`platform/esp32s3/board_config.hpp`)

> See [`esp32s3_bom_and_pinout.md`](esp32s3_bom_and_pinout.md) for the recommended shopping list, INR pricing breakdown, verified conflict-free N16R8 pinout (Options A/B/C), and pre-7b `PLAYER_BOARD_PROFILE_QEMU=OFF` compile-check baseline (`0x1e9690 / 0x400000` bytes, `52.2%` free, `0` warnings in `platform/esp32s3/` and `esp32s3/main/`).

Pass `-DPLAYER_BOARD_PROFILE_QEMU=OFF` to CMake (`idf.py -DPLAYER_BOARD_PROFILE_QEMU=OFF build`) and populate:

| Subsystem | Config Constant | Notes |
| :--- | :--- | :--- |
| Display SPI | `kLcdSclkPin`, `kLcdMosiPin`, `kLcdCsPin`, `kLcdDcPin`, `kLcdRstPin` | Avoid PSRAM Octal GPIOs (`GPIO33`–`GPIO37`) |
| Backlight PWM | `kLcdBacklightPin` | LEDC 5 kHz 10-bit PWM |
| I2S DAC | `kI2sBclkPin`, `kI2sWsPin`, `kI2sDoutPin`, `kI2sMclkPin` | `MCLK` optional for PCM5102A / MAX98357A |
| Amp Enable | `kAmpEnablePin` | Auto-gated low after 500 ms idle |
| microSD | `kSdMode`, `kSdClkPin`, `kSdCmdPin`, `kSdD0Pin`, `kSdCardDetectPin` | 1-bit or 4-bit SDMMC |
| Rotary Encoder | `kEncAPin`, `kEncBPin` | Hardware PCNT quadrature + glitch filter |
| Buttons | `kBtnSelectPin`..`kBtnPowerPin` | Active-low internal pull-ups; Power wakes EXT1 |
| Telemetry | `kBatteryAdcPin`, `kChargeDetectPin`, `kHeadphoneDetectPin` | 100k/100k divider default |

### Phase 7 Event Pipeline Notes
- All GPIO buttons and detect pins (`kBtn*`, `kHeadphoneDetectPin`, `kChargeDetectPin`, `kSdCardDetectPin`) attach `GPIO_INTR_ANYEDGE` ISRs via `gpio_install_isr_service(0)` (without `IRAM_ATTR`) in `Esp32Input::Initialize()`, pushing POD `RawHwEvent` records via `xQueueSendFromISR()`.
- Shared `HardwareEventTranslator` + `SystemBus` (`core/application/events/`) debounce, coalesce (rotary + battery), retain state (`SdState`, `PowerState`, `HeadphoneState`, `ClockState`), and dispatch in strict `Safety -> Service -> Ui` order on `UiTask` (Core 1).
- SD removal uses two-phase ordering (`SdRemoving` closes FatFs/MP3 streams -> `Unmount()` -> `SdRemoved` notifies library/UI).
- Large blur buffers use `platform::LargeVector` (`platform/interfaces/include/platform/LargeBuffer.hpp`), routing to `MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT` on N16R8 with internal fallback.

## 3. Hardware Verification & Profiling Matrix

| Scenario | SRAM Free / Total | PSRAM Free / Total | LVGL Frag % | CPU % | Frame ms/f | Audio Underruns | Current (mA) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| QEMU 9.2.2 Boot (QVGA Modern, No SD, No PSRAM) | 138 / 345 KB (205 KB used) | 0 / 0 KB | N/A | 2–3% | N/A | 0 | N/A |
| Classic Idle | | | | | | | |
| Modern Solid (No Wallpaper) | | | | | | | |
| Modern Glass (Wallpaper) | | | | | | | |
| Modern Gaussian (Wallpaper) | | | | | | | |
| MP3 44.1 kHz Playback | | | | | | | |
| FLAC 48 kHz + Workout Chime | | | | | | | |
| Display Sleep + Active Audio | | | | | | | |
| Deep Sleep (Idle Off) | N/A | N/A | N/A | N/A | N/A | N/A | |

## 4. Fault Injection Checklist
1. Pull microSD mid-FLAC playback → Music stops cleanly (`SD card removed`); Workout continues saving to LittleFS.
2. Pull microSD during Workout export → `NotPresent` toast; zero partial temp files left on next remount.
3. Verify 3× consecutive abnormal resets (`TaskWDT`/`Panic`) trigger safe-mode fallback (`Classic`, GIFs off, `Solid`).
4. Short-press Power during active FLAC + Workout rest timer → display sleeps, audio continues, rest chime fires once at `0:00`.
5. Long-press Power / idle timeout with Music & Workout stopped → flushes checkpoints, enters Deep Sleep, EXT1 Power button wakes cleanly.
