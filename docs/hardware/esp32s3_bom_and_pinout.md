# ESP32-S3 (N16R8) Hardware BOM, Pricing & Conflict-Free Pinout

> **Snapshot date:** `2026-12-29` · Companion to [`esp32s3_bringup_checklist.md`](esp32s3_bringup_checklist.md)  
> **Firmware target:** `ESP32-S3-WROOM-1-N16R8` (**3.3 V**, 16 MB Flash, 8 MB Octal PSRAM) · `platform/esp32s3/board_config.hpp`

---

## 1. Recommended Hardware Shopping List (Modular Pocket Player)

### Main Board
- **`ESP32-S3-DevKitC-1-N16R8`** *(standard **3.3 V** `WROOM-1-N16R8` — **avoid** the `N16R8V` suffix)*
  - Matches `esp32s3/partitions.csv` (16 MB Flash) and `platform::LargeVector` (8 MB Octal PSRAM).
  - Why avoid **`N16R8V`**? It uses `WROOM-2` with **1.8 V** `VDD_SPI` Octal Flash/PSRAM and loses `GPIO35–37`.
  - Prefer a board with **dual USB-C ports** (one UART0 bridge for reliable panic/boot logs, one native USB-JTAG).

### Display (Choose IPS Only — Avoid TN Panels)
- **QVGA (`320×240`, matches current `board_config.hpp` & QEMU):** **2.4" or 2.8" `ST7789` IPS SPI** (`3.3 V`). Supported directly by ESP-IDF v5.4 `esp_lcd`.
- **Standard (`480×320`, sharper UI):** **3.5" `ST7796S` IPS SPI** (`3.3 V`).

### Audio (I2S Stereo)
- **Best for headphones (recommended):** **`PCM5102A`** I2S stereo DAC breakout (no `MCLK` needed, clean SNR, `3.5 mm` line-out). Pair with a small low-noise headphone amp (e.g. `MAX97220` / `PAM8904`) if driving higher-impedance headphones.
- **Speaker-only alternative:** **`MAX98357A`** I2S mono Class-D amp breakout (3 W, no `MCLK`, shutdown pin maps to `kAmpEnablePin`).
- **All-in-one stereo codec alternative:** **`ES8388`** or **`WM8960`** board (needs `kI2sMclkPin` on `GPIO15`).

### Storage, Controls & Power
- **microSD breakout:** plain **3.3 V direct** breakout *(avoid 5 V Arduino shields with slow `LVC125A` level shifters if running SDMMC)* + genuine **32–64 GB A1/U1 microSD** (FAT32).
- **Controls:** 1× **`EC11` rotary encoder** (detented + push knob), 6–7 tactile buttons + **1% metal-film resistor ladder** (Option A on `GPIO5`) or **`MCP23008` / `TCA9554`** I2C expander (Option B), plus 1× tactile/slide **Power** button (`GPIO2`, `EXT1` wake).
- **Battery & charging:** 1S **3.7 V LiPo (1000–2000 mAh)** with protection PCB, **`TP4056`** Type-C charger (or load-sharing/power-path board), `3.3 V` regulator (`TPS63020` buck-boost for full runtime), and **2× `100 kΩ` 1%** resistors for `kBatteryAdcPin` (`GPIO1`, `kBatteryDividerScale = 2.0f`).
- **Bench misc:** breadboard, short silicone jumpers, `100 µF` decoupling caps.

### Optional All-in-One Shortcut (Fastest Bring-Up, Not Final Pocket Player)
- **Waveshare `ESP32-S3-Touch-LCD-3.5`** (`N16R8`, `320×480` `ST7796` IPS, capacitive touch, microSD, `AXP2101` LiPo PMIC, `PCF85063` RTC, `QMI8658` IMU).
  - **Trade-off:** onboard `ES8311` codec is **mono speaker only** (no `3.5 mm` stereo headphone jack) and there is no rotary encoder.

---

## 2. INR Pricing Breakdown (India, GST Included Where Listed)

*Sources checked `2026-12-29`: Robu.in, Quartz Components, Hubtronics, Geekobot, ElectronicsComp (shipping excluded; prices fluctuate with stock batches).*

### Modular Build (Option A — Stereo Headphones, ADC1 Ladder)
| Part | Store Reference | Est. Price (₹) |
| :--- | :--- | ---: |
| `ESP32-S3-DevKitC-1-N16R8` *(3.3 V, dual Type-C)* | Quartz ₹684 · Robu ₹849 · Hubtronics ₹1,075–₹1,159 | ₹684 – ₹1,159 |
| `2.8"` `ST7789` IPS SPI Display (`240×320`, non-touch) | Robu / ElectronicsComp | ₹450 – ₹700 |
| `PCM5102A` I2S Stereo DAC (`3.5 mm` line-out) | Robu ₹299 *(intermittent stock)* · Geekobot/Probots ~₹695 | ₹299 – ₹695 |
| MicroSD Breakout *(SPI / direct 3.3 V)* | Robu ₹35 · Quartz ₹35 | ₹35 – ₹50 |
| `EC11` Rotary Encoder + Knob | Robu | ₹25 – ₹80 |
| `TP4056` LiPo Charger (Type-C) | Robu / Quartz | ₹20 – ₹45 |
| `3.7 V 1500 mAh` 1S LiPo Battery | Robu ~₹289 · Quartz | ₹250 – ₹300 |
| Misc *(buttons, 1% resistors, jumpers, breadboard, caps — est.)* | Local / Robu / Quartz | ₹150 – ₹300 |
| **Core Electronics Subtotal** | | **₹1,913 – ₹3,329** |

> [!TIP]
> Ordering mostly from Robu + Quartz when `GY-PCM5102` is in stock puts the core electronics around **₹2,000 – ₹2,350** before shipping. Check `PCM5102A` stock before ordering; Robu frequently sells out.

### Optional Swaps & Extras
| Item | Est. Price (₹) | Notes |
| :--- | ---: | :--- |
| `MAX98357A` I2S Mono Amp *(speaker swap)* | ₹350 – ₹550 | Generic (Robu); original Adafruit is ₹750–₹950 |
| `MCP23008-E/P` DIP-18 *(Option B instead of ladder)* | ₹427 | Bare IC on Robu (ready breakout modules are scarce locally) |
| 32 GB microSD card *(est.)* | ₹300 – ₹500 | Required for music library & workout exports |
| Enclosure + buck-boost/power-path + shipping *(est.)* | ₹400 – ₹1,000 | Needed for finished pocket build |

### Build Approach Comparison
| Option | Board / Core Price (₹) | Total w/ Battery + SD (est.) | Trade-off |
| :--- | ---: | ---: | :--- |
| **Modular Build (Option A)** | ₹1,913 – ₹3,329 | **~₹2,400 – ₹3,850** | True stereo audio, `EC11` encoder, full buttons; requires wiring |
| **Waveshare `ESP32-S3-Touch-LCD-3.5`** | **₹3,409** *(Robu / Geekobot; Type B ₹4,919)* | **~₹3,950 – ₹4,200** | Zero wiring + touch + PMIC/IMU/RTC; **mono speaker only**, no encoder |

---

## 3. Conflict-Free N16R8 Pinout

### GPIO Budget Audit
- **Physical GPIOs on ESP32-S3:** `0–21`, `26–48` (**45 total**; `22–25` do not exist).
- **Unavailable / Reserved (20 pins):**
  - `GPIO26–32` (7): internal SPI Flash
  - `GPIO33–37` (5): internal Octal PSRAM (N16R8)
  - `GPIO19, 20` (2): native USB D−/D+ / USB-Serial-JTAG
  - `GPIO43, 44` (2): UART0 TX/RX debug console
  - `GPIO0, 3, 45, 46` (4): strapping pins (`GPIO0` Boot, `GPIO3` JTAG select, `GPIO45` `VDD_SPI`, `GPIO46` ROM log)
- **Clean unrestricted GPIOs:** **25 pins** (**23** when also avoiding DevKitC-1 onboard RGB LED pins `GPIO38` [v1.1] and `GPIO48` [v1.0]).
- **Signals in `board_config.hpp`:** **28 total** (6 LCD + 5 I2S/amp + 4 SD 1-bit + 2 encoder + 8 buttons + 3 telemetry) — **cannot all be wired as direct discrete GPIOs without omitting pins or using Option A/B.**

### Core Bus & Control Allocation (21 Pins — Zero Conflicts, Avoids `GPIO38` & `GPIO48`)
| Subsystem | Config Constant | GPIO | Notes |
| :--- | :--- | :--- | :--- |
| Battery ADC | `kBatteryAdcPin` | **`GPIO1`** | `ADC1_CH0` (Wi-Fi safe, RTC-capable) |
| Power button | `kBtnPowerPin` | **`GPIO2`** | `RTC_GPIO2` — valid `EXT1` Deep Sleep wake, non-strapping |
| Headphone detect | `kHeadphoneDetectPin` | **`GPIO4`** | Active-low, internal pull-up |
| Keypad / Charge* | *see Options A/B/C* | **`GPIO5`** | `ADC1_CH4` (reserved for Option A ladder) |
| Rotary encoder | `kEncAPin`, `kEncBPin` | **`GPIO6`**, **`GPIO7`** | Hardware `PCNT` quadrature + glitch filter |
| Amp enable | `kAmpEnablePin` | **`GPIO8`** | Output, auto-gated low after 500 ms idle |
| LCD SPI2 (`FSPI`) | `kLcdDcPin` | **`GPIO9`** | Grouped with SPI2 |
| LCD SPI2 (`FSPI`) | `kLcdCsPin` | **`GPIO10`** | Native `FSPICS0` (IO_MUX fast path) |
| LCD SPI2 (`FSPI`) | `kLcdMosiPin` | **`GPIO11`** | Native `FSPID` (IO_MUX fast path) |
| LCD SPI2 (`FSPI`) | `kLcdSclkPin` | **`GPIO12`** | Native `FSPICLK` (IO_MUX fast path) |
| LCD reset | `kLcdRstPin` | **`GPIO14`** | Keeps `GPIO13` (`FSPIQ`/MISO) free |
| Backlight PWM | `kLcdBacklightPin` | **`GPIO21`** | LEDC 5 kHz 10-bit PWM |
| I2S0 DAC / Amp | `kI2sBclkPin`, `kI2sWsPin`, `kI2sDoutPin` | **`GPIO16`**, **`GPIO17`**, **`GPIO18`** | `kI2sMclkPin = -1` (PCM5102A / MAX98357A) or **`GPIO15`** (ES8311/ES8388) |
| microSD (1-bit) | `kSdClkPin`, `kSdCmdPin`, `kSdD0Pin`, `kSdCardDetectPin` | **`GPIO39`**, **`GPIO40`**, **`GPIO41`**, **`GPIO42`** | Away from `ADC1` *(shares external JTAG, not USB-JTAG)* |
| Charge detect* | `kChargeDetectPin` | **`GPIO47`** | Keeps `GPIO5` (`ADC1`) free for Option A |

### Button Strategies for Remaining 7 Buttons (`Select`, `Back`, `PlayPause`, `Next`, `Prev`, `VolUp`, `VolDown`)
| Option | Wiring | Spares Left | Trade-off |
| :--- | :--- | :--- | :--- |
| **A — Recommended (ADC1 Ladder)** | All 7 buttons on **`GPIO5`** (`ADC1_CH4`) with 1% resistor ladder | `GPIO13` (+ `GPIO15` if no `MCLK`) | Zero extra ICs; needs small ADC ladder scanner in `Esp32Input.cpp` |
| **B — Cleanest PCB (I2C Expander)** | `MCP23008` / `TCA9554` on `SDA=GPIO13`, `SCL=GPIO15`, opt. `INT=GPIO47`; move buttons + `HP`/`Charge`/`SD CD` onto expander | Frees `GPIO4`, `GPIO5`, `GPIO42` | Enough free pins for **4-bit SDMMC** (`D1–D3`) + `MCLK` |
| **C — Direct GPIO (Tight)** | Omit `MCLK`, tie `LCD RST` to RC/`EN`, poll SD (no `CD`), reuse **`GPIO38`/`GPIO48`** | **0 spares** (`25/25`) | Verify DevKitC-1 board revision has no RGB LED conflict on `38`/`48` |

---

## 4. `PLAYER_BOARD_PROFILE_QEMU=OFF` Compile-Check Baseline (`2026-12-29`)

Tested in isolated WSL2 build directory (`/tmp/mp_esp32s3_hw`, ESP-IDF v5.4):
- **Status:** **Passed** (`exit 0`, linked `modern_player_esp32s3.elf` + `.bin`)
- **Binary size:** `0x1e9690 / 0x400000` bytes (`1957.6 KiB` used, **`2138.4 KiB` / `52.2%` free** — `14.2 KiB` smaller than QEMU image)
- **`platform/esp32s3/` & `esp32s3/main/` warnings:** **0**
- **Pre-existing non-LVGL warnings (3):**
  - `presentation/workbench/WorkbenchMusicListScreens.cpp:325` — deprecated `lv_obj_has_flag`
  - `presentation/workbench/WorkbenchTheme.cpp:269, 327` — `-Wextra` enum/non-enum ternary

### Hardware-Bringup Driver Gaps to Implement When Parts Arrive
1. `platform/esp32s3/Esp32Display.cpp`: `#else` (`PLAYER_BOARD_PROFILE_QEMU == 0`) leaves `FlushAdapter` as a no-op with no SPI LCD driver init (`esp_lcd_new_panel_io_spi` + `ST7789`/`ST7796`/`ILI9341` + `on_color_trans_done` flush-ready ISR).
2. `platform/esp32s3/Esp32Input.cpp`: currently attaches discrete `GPIO_INTR_ANYEDGE` ISRs (`AttachPinIsr`); add an ADC1 ladder scanner (Option A) or I2C expander reader (Option B) feeding `RawHwEvent` into `HardwareEventTranslator` (`SystemBus` and upper layers need no changes).
3. `platform/esp32s3/Esp32RemovableStorage.cpp`: `kSdMode == 4` sets 4-bit width, but `board_config.hpp` does not yet define `kSdD1Pin`–`kSdD3Pin` (needed only if upgrading from 1-bit to 4-bit SDMMC).

*(Already implemented and compiling cleanly: `Esp32I2sAudio.cpp` (`i2s_std`), `Esp32Input.cpp` (`pulse_cnt` quadrature + edge ISRs), and `Esp32PowerManager.cpp` (`esp_pm_configure` + `EXT1` Deep Sleep wake).)*

---

## 5. Master Hardware & Bring-Up Checklist

### A. Pre-Purchase Decisions
- [ ] Confirm **standard 3.3 V `ESP32-S3-DevKitC-1-N16R8`** (NOT `N16R8V`)
- [ ] Choose display preset: **2.4"/2.8" `ST7789` (`320×240`)** vs **3.5" `ST7796S` (`480×320`)**
- [ ] Choose audio module: **`PCM5102A`** (stereo line-out / headphones) vs **`MAX98357A`** (mono speaker) vs **`ES8388`/`WM8960`** (codec + `MCLK`)
- [ ] Choose button strategy: **Option A** (ADC1 ladder on `GPIO5`), **Option B** (`MCP23008`/`TCA9554`), or **Option C** (direct 25/25)
- [ ] Check live `GY-PCM5102` stock before ordering; order 32–64 GB A1/U1 microSD + 1S LiPo + `100 kΩ` 1% divider resistors

### B. Firmware Prep (Before or Upon Arrival)
- [ ] Populate chosen pins in `platform/esp32s3/board_config.hpp` (keeping `-DPLAYER_BOARD_PROFILE_QEMU=ON` passing in CI)
- [ ] Implement SPI LCD panel init + DMA `on_color_trans_done` callback in `platform/esp32s3/Esp32Display.cpp`
- [ ] Add Option A ADC1 ladder scanner (or Option B I2C expander reader) in `platform/esp32s3/Esp32Input.cpp`
- [ ] *(Optional)* Add `kSdD1Pin`–`kSdD3Pin` to `board_config.hpp` if wiring 4-bit SDMMC
- [ ] *(Optional)* Fix the 3 minor warnings in `WorkbenchMusicListScreens.cpp:325` and `WorkbenchTheme.cpp:269,327`
- [ ] Verify clean build: `idf.py -DPLAYER_BOARD_PROFILE_QEMU=OFF build` + `check_firmware_budget.py --min-free-pct 35.0`

### C. Bench Bring-Up & Verification
- [ ] Verify `3.3 V` rail stability, polarity, and no shorts on `GPIO33–37` before connecting USB
- [ ] Flash over UART0 USB-C and confirm LittleFS mount, display backlight PWM, and live LVGL frame
- [ ] Verify `EC11` direction/detents, all buttons (short + long press), and `kBtnPowerPin` `EXT1` Deep Sleep wake
- [ ] Verify microSD mount/hot-plug, MP3/FLAC playback, zero `Underruns`, and `kAmpEnablePin` auto-gating
- [ ] Complete profiling matrix and fault-injection checklist in [`esp32s3_bringup_checklist.md`](esp32s3_bringup_checklist.md)
