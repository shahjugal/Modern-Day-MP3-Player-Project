# Phase 8 Assessment: C++23 Migration Readiness

**Date:** 2026-12-28  
**Current Baseline:** C++17 (`cxx_std_17`, `-std=gnu++17`, `-fno-exceptions -fno-rtti` under `ESP_PLATFORM`)  
**Decision:** **Keep C++17 as the enforced baseline for now**; the codebase is already cleanly C++23-syntax-compatible once the Windows host compiler is upgraded from VS2022 17.4 to 17.13+.

## 1. Tested Compiler Matrix

| Target | Toolchain | C++23 Flag | Result |
| --- | --- | --- | --- |
| ESP32-S3 (Xtensa) | `xtensa-esp-elf-g++` 14.2.0 (`crosstool-NG esp-14.2.0_20241119`, ESP-IDF v5.4) | `-std=gnu++2b -fno-exceptions -fno-rtti` | Supported |
| Windows Simulator | MSVC `19.34.31937` (VS2022 17.4, x64) | `/std:c++23` | **Rejected (`D9002: ignoring unknown option '/std:c++23'`)** |
| Windows Simulator | MSVC `19.34.31937` (VS2022 17.4, x64) | `/std:c++latest` | Partial C++23 preview |

## 2. Standard Library Header Probe

| Header | ESP-IDF GCC 14.2 (`-std=gnu++2b -fno-exceptions -fno-rtti`) | MSVC 19.34 (`/std:c++latest`) |
| --- | --- | --- |
| `<expected>` | OK | OK |
| `<span>` | OK | OK |
| `<bit>` | OK | OK |
| `<ranges>` | OK | OK |
| `<source_location>` | OK | OK |
| `<format>` | OK | OK |
| `<print>` | OK | **MISSING** |
| `<stacktrace>` | OK | OK |
| `<mdspan>` | **MISSING** | **MISSING** |
| `<flat_map>` | **MISSING** | **MISSING** |

## 3. Core Translation Unit Probe

All 7 representative `core/` translation units syntax-checked with **zero errors and zero warnings** under both `-std=gnu++2b -fno-exceptions -fno-rtti -Wall -Wextra` (Xtensa GCC 14.2) and `/std:c++latest /W4` (MSVC 19.34):

- `core/application/events/SystemBus.cpp`
- `core/application/music/LibraryIndexStore.cpp`
- `core/application/music/LibraryIndexWriter.cpp`
- `core/application/workout/WorkoutStore.cpp`
- `core/application/workout/WorkoutStoreCodec.cpp`
- `core/application/music/PlaybackService.cpp`
- `core/application/settings/SettingsManager.cpp`

## 4. Recommended Migration Path (When Ready)

1. Upgrade Windows build environment to **VS2022 17.13+** (which adds `/std:c++23preview` / `/std:c++23`) and verify CMake `>= 3.28` emits the proper flag for `cxx_std_23`.
2. Flip `core`, `presentation`, `platform/*`, `simulator`, `tests` to `cxx_std_23` and `esp32s3/main/CMakeLists.txt` to `-std=gnu++2b` in a dedicated commit.
3. Verify full **Windows Debug/Release tests**, **firmware budget** (baseline `0x1e9f80` B / **52.2% free** in 4 MB `app0`), and **16 / 16 QEMU ITs** — paying particular attention to flash growth if `<format>` or `<ranges>` are introduced (prefer `snprintf` / hand-rolled loops in hot paths and flash-sensitive code).
4. Adopt high-ROI zero-overhead features incrementally: `<span>` for buffer views (`Decode*`, `Write*`, `Read*`), `<bit>` for endianness/popcount helpers (`PutLe*`/`GetLe*`), and `std::expected<T, E>` (under `-fno-exceptions`) for clearer error propagation where `StorageError` out-params currently clutter signatures. Avoid `<mdspan>`, `<flat_map>`, and `<print>` until both toolchains ship them.
