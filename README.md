# Modern Player

[![CI](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/actions/workflows/ci.yml/badge.svg)](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/actions/workflows/ci.yml)
[![CodeQL](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/actions/workflows/github-code-scanning/codeql/badge.svg)](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/security/code-scanning)
[![Release](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/actions/workflows/release.yml/badge.svg)](https://github.com/shahjugal/Modern-Day-MP3-Player-Project/actions/workflows/release.yml)

Offline portable **music & workout player** written in **C++17** with **LVGL v9.6.1**, targeting **ESP32-S3 (N16R8, 16 MB Flash / 8 MB Octal PSRAM)** with a full **Windows SDL2 simulator** and **QEMU 9.2.2** hardware-in-the-loop test harness.

---

## Highlights

- **Decoupled OS shell & plug-and-play apps:** static `AppRegistry` + `IAppHost` (`NavigatorAppHost`) + `MediaSessionRouter` (`IMediaSession` audio-route & storage lifecycle hooks); each app owns its routing and compiles into its own CMake library (`player_app_music`, `player_app_settings`, optional `player_app_workout` via `-DPLAYER_APP_WORKOUT=OFF`).
- **Event-driven runtime (`SystemBus` + `HardwareEventTranslator`):** hardware events are translated, debounced/coalesced, retained (`SdState`, `PowerState`, `HeadphoneState`, `ClockState`), and dispatched in strict `Safety -> Service -> Ui` order — including two-phase SD removal (`SdRemoving` -> `Unmount()` -> `SdRemoved`).
- **Display-preset Home widgets:** `Qvga`/`Compact`/`Standard` mount 1 `PillWide` slot; `Wide (800×480)` mounts 2 `PillSmall` + `WidgetLarge` + `WidgetMedium` slots (`HomeSlotPlan`).
- **Dual UI styles:** `Classic` and `Modern` themes (with `Solid`, `Glass`, and `Gaussian` backdrop modes), eased list-window scrolling & clamped launch zoom, and safe-mode fallback after 3 consecutive abnormal resets (`TaskWDT`/`Panic`).
- **Music & audio pipeline:** MP3 (`dr_mp3`) and FLAC playback, multi-voice PCM/SFX mixing, playlists, 100k-track disk indexing, artwork policy (`1.5 MiB` desktop / `1 MiB` ESP32-S3 cover cap), and auto-gated amp enable.
- **Workout tracker:** routines, active session timers & chimes, crash-safe checkpoints on internal LittleFS, history, and JSON/CSV export to microSD.
- **Embedded-ready C++17:** `-fno-exceptions -fno-rtti` compatibility, PSRAM-first `platform::LargeVector` buffers, thread-safe services/stats, and strict compile-time layer/app isolation enforced in CI.
- **Dual-core FreeRTOS topology:** Core 0 handles Audio/IO; Core 1 runs LVGL UI (`esp32s3/main/FirmwareUiTask.cpp`).

---

## Screenshots

### Wide Dashboard (800×480 — Alpine Glass & Frosted Blur)

| Glass Mode (Sharp Alpine Wallpaper) | Gaussian Blur Mode (Frosted Cards) |
| :---: | :---: |
| ![Wide Home Glass](docs/images/wide/wide_home_glass.png) | ![Wide Home Gaussian](docs/images/wide/wide_home_gaussian.png) |

### Widget & Pill Selectors (Animated)

| Wide Hero Widget Carousel (800×480) | QVGA Pill Selector (320×240) |
| :---: | :---: |
| ![Hero Widget Picker](docs/images/wide/wide_picker_hero.gif) | ![QVGA Pill Picker](docs/images/qvga/modern_picker_pill.gif) |

### QVGA (320×240) — Modern Theme (Dark & Light)

| Now Playing (Animated GIF Backdrop) | Albums (Cover Art Thumbnails) | All Songs |
| :---: | :---: | :---: |
| ![Modern Now Playing GIF](docs/images/qvga/modern_now_playing_gif.gif) | ![Albums](docs/images/qvga/modern_albums_list.png) | ![All Songs](docs/images/qvga/modern_song_list.png) |

| Home (Live Rest Pill) | Workout Hub | Active Workout (Dark) |
| :---: | :---: | :---: |
| ![Modern Home](docs/images/qvga/modern_home_live_pill.png) | ![Workout Hub](docs/images/qvga/modern_workout_hub.png) | ![Active Workout Dark](docs/images/qvga/modern_workout_active.png) |

| Active Workout (Light) | Exercise Library | Session Detail |
| :---: | :---: | :---: |
| ![Active Workout Light](docs/images/qvga/modern_workout_active_light.png) | ![Exercise Library](docs/images/qvga/modern_bodyparts.png) | ![Session Detail](docs/images/qvga/modern_history_detail.png) |

### QVGA (320×240) — Classic Theme (Low-Power Fallback)

| Home | Now Playing | Active Session | Settings |
| :---: | :---: | :---: | :---: |
| ![Classic Home](docs/images/qvga/classic_home.png) | ![Classic Now Playing](docs/images/qvga/classic_now_playing.png) | ![Classic Active Session](docs/images/qvga/classic_workout_active.png) | ![Classic Settings](docs/images/qvga/classic_settings.png) |

---

## Architecture

```mermaid
flowchart TB
    subgraph Targets["Entrypoints & Hosts"]
        SIM["simulator/desktop (SDL2 Windows)"]
        FW["esp32s3 (FreeRTOS / ESP-IDF v5.4)"]
    end

    subgraph PlatformImpl["Platform Adapters"]
        WIN["platform/windows"]
        ESP["platform/esp32s3"]
    end

    subgraph Apps["Per-App Static Libraries"]
        MUSIC["player_app_music"]
        SETTINGS["player_app_settings"]
        WORKOUT["player_app_workout (optional)"]
    end

    SHELL["player_os_shell (IAppHost, AppRegistry, ShellHostController)"]
    PRES["player_presentation (LVGL v9.6.1 UI base & View Models)"]
    CORE["player_core (Domain, Services, SystemBus, Codecs)"]
    IFACE["platform/interfaces (OS/UI-agnostic contracts)"]

    SIM --> WIN
    SIM --> Apps
    SIM --> PRES
    SIM --> CORE
    FW --> ESP
    FW --> Apps
    FW --> PRES
    FW --> CORE
    Apps --> PRES
    PRES --> SHELL
    PRES --> CORE
    SHELL --> CORE
    WIN --> IFACE
    ESP --> IFACE
    CORE --> IFACE
```

Layer boundaries, app isolation, all 7 `cmake/PlayerSources.cmake` lists, and `-fno-exceptions -fno-rtti` guards are enforced automatically by [`scripts/check_architecture.py`](scripts/check_architecture.py):

| Layer | Allowed / Forbidden |
| :--- | :--- |
| `platform/interfaces/` | No OS, LVGL, `core/`, or `presentation/` headers |
| `core/` | No LVGL, FreeRTOS, ESP-IDF, Windows, or SDL headers |
| `presentation/` | No FreeRTOS, ESP-IDF, Windows, or SDL headers |
| `presentation/shell/` | No concrete apps, Home, or `workbench/` headers (only allowlisted `SystemSlotProviders.*`) |
| `presentation/apps/` | Apps cannot include sibling apps; `*AppModule.hpp` cannot include `workbench/` |
| `simulator/desktop/`, `esp32s3/main/` | Hosts launch apps via `IAppHost` / `AppRegistry` (no `workbench/workout/` includes) |

---

## Repository Layout

| Path | Contents |
| :--- | :--- |
| `core/` | Domain models, `SystemBus`, `HardwareEventTranslator`, music/workout/settings services, codecs |
| `presentation/` | `shell/` (`IAppHost`, `AppRegistry`, `ShellHostController`), `apps/` (`Music`/`Workout`/`Settings` modules), shared LVGL v9.6.1 base, themes, split screen factories (`UiScreenFactory`, `MusicScreenFactory`, `SettingsScreenFactory`), view models |
| `platform/interfaces/` | Platform-neutral storage, audio, display, input, clock, power, and `LargeBuffer` interfaces |
| `platform/windows/` | SDL2 audio/display/input and local directory storage backends |
| `platform/esp32s3/` | ESP-IDF adapters and `board_config.hpp` pin map (all hardware GPIOs currently `-1` until bring-up) |
| `simulator/desktop/` | Windows simulator executable (`modern_player_sim`) |
| `esp32s3/` | ESP-IDF v5.4 project (`CMakeLists.txt`, `partitions.csv`, `sdkconfig.defaults`, `resolve_deps.cmake`) |
| `config/` | Shared `lv_conf.h` consumed by both desktop and ESP32-S3 builds |
| `assets/` | Built-in icons and wallpapers (`.inc`) |
| `cmake/` | `Dependencies.cmake` (single source of truth for pinned deps) and `PlayerSources.cmake` |
| `tests/` | GoogleTest unit, storage, audio pipeline, visual golden regression, integration flows, and QEMU ITs |
| `scripts/` | Architecture check, firmware budget check, pinned dep fetcher, QEMU launcher/bridge |
| `docs/` | Hardware bring-up checklist, shell roadmap, and C++23 migration assessment |

### ESP32-S3 Flash Layout (`esp32s3/partitions.csv` — 16 MB)

| Partition | Type / SubType | Offset | Size | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `nvs` | `data/nvs` | `0x9000` | 64 KB | Non-volatile key-value store |
| `otadata` | `data/ota` | `0x19000` | 8 KB | Active OTA slot metadata |
| `phy_init` | `data/phy` | `0x1B000` | 4 KB | RF calibration data (radios disabled) |
| `app0` / `app1` | `app/ota_0` & `ota_1` | `0x20000` / `0x420000` | 4 MB each | Dual OTA firmware slots (budget check requires >= 35% free) |
| `internal` | `data/spiffs` (LittleFS) | `0x820000` | 4 MB | Persistent settings, workout checkpoints, logs |
| `coredump` | `data/coredump` | `0xC20000` | 64 KB | ELF crash dumps for post-mortem debugging |

---

## Quick Start

### Prerequisites

- **Windows simulator & tests:** CMake >= 3.21, Ninja (or Visual Studio 2022), Git
- **ESP32-S3 firmware:** WSL2 Ubuntu with ESP-IDF v5.4 LTS at `~/esp/esp-idf`
- **Live QEMU UI & ITs:** Espressif QEMU 9.2.2 (`~/.espressif/tools/qemu-xtensa-9.2.2/qemu/bin/qemu-system-xtensa`) — see [`docs/hardware/esp32s3_bringup_checklist.md`](docs/hardware/esp32s3_bringup_checklist.md)
- **Python 3.10+** for repo checks and QEMU harness

### 1. Windows Simulator & CTest Suite

```powershell
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release

# Launch the desktop simulator
.\build\windows-release\simulator\desktop\modern_player_sim.exe
```

CTest runs **unit**, **storage**, **audio pipeline** (headless SDL dummy driver), **visual regression**, and **integration flow** tests (152 tests total; 141 when built with `-DPLAYER_APP_WORKOUT=OFF`).

```powershell
# Optional: build OS + Music + Settings with Workout physically excluded
cmake -S . -B build/windows-no-workout -G Ninja -DCMAKE_BUILD_TYPE=Debug -DPLAYER_APP_WORKOUT=OFF
cmake --build build/windows-no-workout -j
ctest --test-dir build/windows-no-workout --output-on-failure
```

### 2. Architecture & Dependency Pin Checks

```powershell
python scripts/check_architecture.py
python scripts/fetch_esp32_deps.py --check-only
```

### 3. ESP32-S3 Firmware Build & Budget (WSL2)

```bash
. ~/esp/esp-idf/export.sh
python3 scripts/fetch_esp32_deps.py   # optional if build/windows-*/_deps already exists
cd esp32s3
idf.py set-target esp32s3
idf.py build
idf.py merge-bin -o flash_image.bin --fill-flash-size 16MB
cd ..
python3 scripts/check_firmware_budget.py --min-free-pct 35.0
```

For real hardware once pins are filled in `platform/esp32s3/board_config.hpp`, build with `-DPLAYER_BOARD_PROFILE_QEMU=OFF`.

### 4. Interactive QEMU 9.2.2 & Automated QEMU ITs (PowerShell)

```powershell
# Interactive 320x240 SDL window (WSLg) + virtual 8 MB FAT16 SD card + PC clock/audio bridge
.\scripts\run_qemu_esp32s3.ps1

# Headless boot (no SDL window, no host audio)
.\scripts\run_qemu_esp32s3.ps1 -Headless

# Full 16-test hardware-in-the-loop QEMU integration suite
.\scripts\run_qemu_tests.ps1
```

Click the **PowerShell console window** (not the SDL window) to inject UART keys:

| Keys | Action |
| :--- | :--- |
| Arrows / `j` / `k` / `w` / `s` | Scroll |
| `e` / `Enter` | Select (`E` = long select) |
| `b` / `q` / `Esc` / `Backspace` | Back (`B` = long back / Home) |
| `Space` / `[` / `]` / `{` / `}` | Play/Pause, Prev/Next, Seek-/+ |
| `-` / `=` / `+` / `_` | Volume down/up, long volume down |
| `p` / `P` | Sleep/Wake, Power off |
| `h` / `c` / `v` / `d` / `r` | Headphones, Charging, Battery %, SD hot-plug, Stats |

---

## CI/CD & Closed-Loop GitHub Setup

Every push and pull request runs automated verification so architecture drift, desktop regressions, firmware breaks, and flash bloat are caught automatically.

| Mechanism | File / Feature | What It Enforces |
| :--- | :--- | :--- |
| **CI workflow** | [`.github/workflows/ci.yml`](.github/workflows/ci.yml) | Runs `architecture-checks` (`check_architecture.py` + `fetch_esp32_deps.py --check-only`), `windows-build-and-test` (Release + CTest + JUnit/screenshot diagnostics on failure), and `esp32s3-firmware-build` (`espressif/idf:v5.4`, `merge-bin`, `check_firmware_budget.py`, `idf.py size` step summary, firmware artifact upload). |
| **Release workflow** | [`.github/workflows/release.yml`](.github/workflows/release.yml) | On `v*` tag push (or manual dry-run): re-verifies architecture, packages `modern-player-windows-x64.zip`, `ModernPlayer-Setup.msi` ([`scripts/build_windows_msi.py`](scripts/build_windows_msi.py)), and `modern-player-esp32s3.zip` (all binaries + one-click `flash.bat` / `flash.sh` from [`esp32s3/flash_kit/`](esp32s3/flash_kit/)), generates `SHA256SUMS.txt`, and publishes a GitHub Release automatically. |
| **Single-source deps** | [`scripts/fetch_esp32_deps.py`](scripts/fetch_esp32_deps.py) | Parses `lvgl` and `dr_libs` pins directly from [`cmake/Dependencies.cmake`](cmake/Dependencies.cmake) so desktop CMake, CI, and releases never drift. |
| **CodeQL scanning** | GitHub Default Setup | Active static analysis for C/C++, Python, and GitHub Actions (`Analyze (c-cpp)`, `Analyze (python)`, `Analyze (actions)`). |
| **Dependabot** | [`.github/dependabot.yml`](.github/dependabot.yml) | Weekly grouped PRs keeping GitHub Actions versions up to date. |
| **PR & Issue templates** | [`.github/PULL_REQUEST_TEMPLATE.md`](.github/PULL_REQUEST_TEMPLATE.md), [`.github/ISSUE_TEMPLATE/`](.github/ISSUE_TEMPLATE/) | Standardized layer checklists, firmware/SRAM impact fields, and structured bug/feature forms. |
| **Code ownership** | [`.github/CODEOWNERS`](.github/CODEOWNERS) | Assigns `@shahjugal` for automatic reviewer assignment under branch rulesets. |
| **Contributor guide** | [`.github/CONTRIBUTING.md`](.github/CONTRIBUTING.md) | Layer rules, `.clang-format` convention, and pre-push verification commands. |

> [!NOTE]
> **Configured GitHub repository protections (`protect-master` ruleset):**
> - Blocks branch deletion and force pushes; requires PRs with resolved review threads and squash/rebase-only merges (with **Repository Admin** bypass for owner direct pushes).
> - Requires all 6 GitHub Actions checks up to date with `master`: `architecture-checks`, `windows-build-and-test`, `esp32s3-firmware-build`, `Analyze (c-cpp)`, `Analyze (python)`, and `Analyze (actions)`.
> - Copilot code review (`review_on_push`, drafts), CodeQL (`medium_or_higher` security / `errors`), Code Quality (`errors`), auto-delete head branches, Dependabot alerts & security updates, Secret scanning, and Push protection are enabled (`0` open CodeQL alerts).
> - *(Optional later: `LICENSE` file, SSH commit signing if re-enabling `required_signatures`, and `secret_scanning_validity_checks` if enabled on the repo plan.)*

---

## Documentation

- [`docs/hardware/esp32s3_bom_and_pinout.md`](docs/hardware/esp32s3_bom_and_pinout.md) — Recommended N16R8 hardware BOM, INR pricing breakdown, conflict-free pinout (Options A/B/C), `PLAYER_BOARD_PROFILE_QEMU=OFF` baseline, and Phase 7b checklist
- [`docs/hardware/esp32s3_bringup_checklist.md`](docs/hardware/esp32s3_bringup_checklist.md) — WSL2 build, QEMU 9.2.2 setup, physical pin-mapping template, profiling matrix, and fault-injection checklist
- [`docs/architecture/shell_app_registry_roadmap.md`](docs/architecture/shell_app_registry_roadmap.md) — Shell and app registry architecture roadmap
- [`docs/architecture/phase8_cpp23_assessment.md`](docs/architecture/phase8_cpp23_assessment.md) — C++23 compiler matrix and incremental migration plan

## Current Status

- OS/app decoupling, per-app CMake targets (`PLAYER_APP_WORKOUT` toggle), Wide `WidgetMedium` slot, Windows Debug/Release simulator & test suites (`152/152`), architecture/isolation checks, and ESP32-S3 QEMU 9.2.2 firmware (`0` warnings, `51.9%` flash free, `16/16` HITL ITs) are complete.
- **Phase 7b (real PCB bring-up):** `-DPLAYER_BOARD_PROFILE_QEMU=OFF` compiles cleanly (`52.2%` flash free, `0` platform/main warnings); `platform/esp32s3/board_config.hpp` keeps physical GPIO pins at `-1` until parts are chosen and wired (see BOM & pinout guide above).
- **Phase 8 (C++23 migration):** deferred until the Windows toolchain is upgraded past VS2022 17.4 (see assessment above).
