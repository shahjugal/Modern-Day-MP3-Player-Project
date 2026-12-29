# Shell Decoupling, App Registry & Roadmap Status

> **Status:** All pre-7b shell decoupling, per-app CMake modularity, Wide `WidgetMedium`, pluralization, scroll/zoom polish, and FLAC cover-cap items are **complete**.
> **Last Updated:** 2026-12-29

---

## 1. Completed Architecture

| Area | Status | Key Files |
| :--- | :--- | :--- |
| **Static C++17 App Registry** | Done | `presentation/shell/AppContracts.hpp`, `AppRegistry.{hpp,cpp}` |
| **OS Capability Interface (`IAppHost`)** | Done | `presentation/shell/AppHost.hpp` (`IAppHost`, `NavigatorAppHost`), `AppRegistry::LaunchApp` |
| **Self-Contained App Routing** | Done | `MusicAppModule` (Now Playing, Library, Playlist Picker, Shuffle, Menu), `WorkoutAppModule` (`WorkoutRoute` Modern & Classic, `OpenTransfer`, `SyncPrefsFromSettings`), `SettingsAppModule` |
| **Decoupled `ShellHostController`** | Done | Zero concrete app includes/pointers; audio-route loss/restore and SD mount/remove flow through `IMediaSession` hooks via `MediaSessionRouter` (wired on both ESP32-S3 and desktop) |
| **Per-App CMake Targets & Factory Split** | Done | `player_os_shell`, `player_presentation`, `player_app_music`, `player_app_settings`, optional `player_app_workout` (`-DPLAYER_APP_WORKOUT=OFF` verified); `UiScreenFactory.cpp` split into `UiScreenFactory.cpp`, `MusicScreenFactory.cpp`, `SettingsScreenFactory.cpp`; `ShellUiContext` / `MusicUiDeps` / `WorkoutUiDeps` / `SettingsUiDeps` views on `UiFactoryContext` |
| **Automated Isolation Rules** | Done | `scripts/check_architecture.py` enforces layer boundaries, all 7 `PlayerSources.cmake` lists, `shell/` exclusion (except allowlisted `SystemSlotProviders.*`), sibling app isolation, zero `workbench/` includes in `*AppModule.hpp`, and zero `workbench/workout/` includes in hosts |
| **Display-Preset Home Widget Slots** | Done | `HomeSlotPlan` (`Qvga`/`Compact`/`Standard` = 1 `PillWide`; `Wide` `800×480` = 2 `PillSmall` + `WidgetLarge` + `WidgetMedium` `108px`) |
| **Pluralization Polish** | Done | Reuses `PluralizeCount` in `MusicAppModule.cpp` and `WorkbenchHomeTiles.cpp` (0/1/2+ tested) |
| **Scroll & Launch Zoom Polish** | Done | Eased vertical slide on virtual list `topRow_` window shifts with teardown cancellation; clamped `StartLaunchZoom` origin bounds in `Navigator.cpp` |
| **Artwork Cover Cap (1.1 MB FLAC)** | Done | `ArtworkPolicy::kMaxCoverBytes` = `1.5 MiB` on desktop (covers `1,100,996 B` real FLAC cover) and `1 MiB` on `ESP_PLATFORM` to protect no-PSRAM targets |
| **Multi-Voice SFX Mixing** | Done | Lock-free multi-voice SFX mixer overlapping Workout beeps/chimes, key clicks, and music PCM |
| **Workout App Module** | Done | Full routines, active session, crash-safe LittleFS checkpoints, history, streaming JSON/CSV export/import, live Home pill |
| **Pooled / Windowed Lists** | Done | Unified `.ord`/`.grp` disk index + bounded widget pools (including `BuildPlaylistPickerOverlay`) + `SentinelRing` |
| **ESP32-S3 QEMU 9.2.2 Bring-Up & EventBus** | Done | `SystemBus` + `HardwareEventTranslator` (`Safety -> Service -> Ui`, two-phase SD removal), PSRAM `LargeVector`, `16/16` QEMU ITs |
| **CI/CD & GitHub Governance** | Done | `README.md`, `ci.yml`, `release.yml`, `fetch_esp32_deps.py`, Dependabot, `CODEOWNERS`, PR/issue templates, `protect-master` ruleset, `0` CodeQL alerts |

*(Previously parked items now resolved: `BuildGroupRows` removed, `BuildPlaylistPickerOverlay` pooled, key-click toggle preview fires immediately in `main.cpp`.)*

---

## 2. Preserved Commitments & Constraints

- **Language / Deps:** C++17 baseline (`-std=gnu++17`, `-fno-exceptions -fno-rtti` on ESP-IDF); zero new external dependencies.
- **Layer boundaries:** enforced by `python3 scripts/check_architecture.py`.
- **Classic theme:** retained intact as low-power fallback (`VisualRegressionTests` green).
- **Audio playback:** single-decoder fade envelope accepted (no dual-decoder crossfade).
- **Library caps:** `kMaxScanTracks = 100,000` (Windows) / `20,000` (`ESP_PLATFORM`); reader supports `100,000` pre-indexed tracks on SD.
- **Defaults:** `experimental_list_thumbnails = false`; `ArtworkPolicy::kMaxCoverBytes = 1.5 MiB` (desktop) / `1 MiB` (`ESP_PLATFORM`).
- **Hardware pins:** `platform/esp32s3/board_config.hpp` keeps physical GPIOs at `-1` until PCB schematics are finalized.
- **Safety:** never mutate user media files or `device_storage/internal/app_data/settings/settings.cfg`, and never kill an open simulator window without asking.

---

## 3. Next Major Phases

1. **Phase 7b — Real ESP32-S3 N16R8 PCB Bring-Up:** populate `platform/esp32s3/board_config.hpp`, build with `-DPLAYER_BOARD_PROFILE_QEMU=OFF`, profile real SRAM/PSRAM/CPU/current draw against `docs/hardware/esp32s3_bringup_checklist.md`.
2. **Phase 8 — C++23 Migration Evaluation:** revisit once Windows MSVC is upgraded from VS2022 17.4 to 17.13+ (see `docs/architecture/phase8_cpp23_assessment.md`).
