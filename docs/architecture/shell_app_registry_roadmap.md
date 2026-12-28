# Shell Decoupling, App Registry & Future Scope Notes

> **Status:** Parked reference document — **do NOT start the shell/OS refactor until the user reviews the codebase and approves a final LLD.**
> **Last Updated:** 2026-12-23
> **Current Git Checkpoint:** `28dfaf7` (`108/108` Debug & Release tests passing, `0` warnings)

This document preserves architectural decisions, user goals, future extensibility ideas, and known parked items so nothing is lost across context compactions or new sessions.

---

## 1. Decision: Full Rewrite vs Targeted Shell Decoupling

- **Full rewrite from scratch?** **No.**
  - The lower layers are solid, modular, and backed by 108 automated tests with hard-won edge-case fixes: `platform/interfaces/`, `core/` (`LibraryIndexStore`, `MultiCodecDecoder`, `FlacParser`, `PlaybackService`, `SettingsManager`, `LogCapture`), crash-isolation boundaries, Unicode/emoji Windows storage handling, Read-Only/Full SD handling, 100k `.ord`/`.grp` disk indexing, power state machine, and always-on key clicks.
- **Targeted Shell / "OS" decoupling refactor?** **Yes.**
  - Feature growth made the shell glue thick (`simulator/desktop/main.cpp`, `WorkbenchHomeScreen`, `WorkbenchMusicListScreens`, `UiScreenFactory`), where themes, Music, Workout, and Settings are wired directly into the shell.
- **Sequencing:**
  - Do the targeted shell decoupling **before** building the full **Workout** app and **before** ESP32-S3 Phase 5/6 hardware bring-up.
  - That way Workout becomes the **first app built against the new OS contracts**, validating them before hardware bring-up rather than adding more hardcoded glue to undo later.

---

## 2. User's Future Scope & Extensibility Vision (Not Final LLD Yet)

### A. Static C++17 App Registry (Plug-and-Play Apps)
- Dynamic `.so`/DLL plugins are unnecessary on ESP32; use a **static C++17 registry** (`IAppModule`-style contract) where each app lives in its own module folder and registers:
  - App identity (`id`, display name, icon).
  - Root screen factory (Modern and Classic views, or graceful fallback).
  - Optional per-app Settings section (keeping per-app settings decoupled from device settings).
  - Optional Home screen widget provider(s).
  - Optional active media/control session handler.
- Example future apps to keep the design flexible for: **Music**, **Workout**, **VLC / Video player**, **Weather**, **Doom / games**.

### B. Display-Preset-Aware Home Screen Widgets (`IWidgetProvider`)
- Today `WorkbenchHomeScreen` hardcodes the Music "Now Playing" card.
- Target concept: the shell defines **widget slots based on display preset** (e.g., QVGA `320×240` = 1 widget box; larger presets like Standard `480×320`, Compact `320×480`, and Wide `800×480` can host more or differently sized widget boxes).
- Apps register widget providers that can render into supported slot sizes.
- Placement policy should support both **user-chosen widgets** and/or **"active app first"** (e.g., showing Workout live timer/metrics or Weather instead of always forcing Music).

### C. Universal Media & Control Routing (`IMediaSession` / Active-App-First)
- Today global `PlayPause` (Spacebar / hardware button), `Next`, and `Prev` in `main.cpp` talk directly to `MusicPresenter`.
- Target concept (matching iOS `MPNowPlayingInfoCenter` / Android `MediaSession`):
  - Track an **active session owner** (or priority stack).
  - If an app that handles media/controls is active or claimed the session (e.g., VLC, Podcast, or a game), `PlayPause` / `Next` / `Prev` route to that app.
  - If no other app holds the session, buttons fall back to the default **Music** session.
  - Keep volume / power / sleep / pocket-key-lock owned by the OS shell.

### D. Multi-Voice Overlapping Audio & SFX Mixing
- Today `WindowsAudio` already keeps SDL audio open at `44.1 kHz` stereo when `Key Click Sound` is enabled (`SetSfxEnabled`, `music_paused_`), outputting silence while music is paused/stopped and **additively mixing** a single lock-free ~6 ms key-click voice on top of music PCM with zero mutex locks or heap allocations in the audio callback.
- Future need (e.g., **Workout** interval beeps, chimes, key clicks overlapping music):
  - Expand the single click slot into a small **lock-free multi-voice SFX mixer** (2–4 pre-allocated voices: click / beep / tone) summed into the same output callback with optional light music ducking.
  - Mirrors cleanly onto ESP32 I2S (with on-demand power gating when SFX are off / device sleeps).

### E. Windowed Lists, Proportional Prefetch & Future Animations
- Already implemented in `28dfaf7`:
  - Single unified iPod-style disk-backed index path (`.modern_player/index/` `.ord` + `.grp` files) for all library sizes (10 to 100k tracks): **All Songs** Title A–Z, **Albums** A–Z, **Artists** A–Z, **Genres** A–Z.
  - Per-display-preset metadata prefetch radius in `presentation/music/ListWindowMetrics.hpp`:
    - `Qvga (320×240)`: `±5` rows
    - `Standard (480×320)`: `±6` rows
    - `Compact (320×480)`: `±9` rows
    - `Wide (800×480)`: `±10` rows
  - Bounded LVGL widget pools across Modern Library (`All Songs`, `Albums`, `Artists`, `Genres`, `Recently Played`, `Playlists` when large), Modern Flip Queue, Modern Playlist Picker, and Classic `FocusList` (covering Classic Library, Queue & Rate, Playlist Picker, and Workout History).
  - Recycled rows track `boundLogicalRow` / `boundQueuePos`, so unchanged rows keep widget identity and are only rebound when scrolled out and replaced.
- Future animation evolution (when desired):
  - Do **not** allocate 100k LVGL row widgets upfront (would exhaust ESP32 RAM).
  - Use a **sliding pixel-Y viewport** with 1–2 off-screen buffer rows above/below (`UITableView` / `RecyclerView` pattern): translate smoothly per pixel and only recycle/rebind when a row exits the viewport.
  - Supports subtle future animations (e.g., iOS 6-style app-opening zoom from icon position) without sacrificing O(1) RAM.

---

## 3. Existing Commitments & Constraints to Preserve

- **Language / Deps:** Strictly C++17 (no `std::expected`, `std::span`, `std::format`), zero new external dependencies, SOLID/DRY, max 2 indentation levels per method.
- **Layer boundaries:**
  - `player_platform_interfaces`: zero external dependencies.
  - `player_core`: zero LVGL / SDL / Win32.
  - `player_presentation`: zero SDL / Win32 / concrete `Windows*` / `dr_mp3` / `dr_flac` / direct `fopen`.
- **Classic theme:** Retain intact as low-power fallback (`VisualRegressionTests` must keep passing).
- **Audio playback:** Single-decoder fade envelope accepted (no dual-decoder crossfade).
- **Library caps:** `kMaxScanTracks = 100,000` (Windows) / `20,000` (`ESP_PLATFORM`); reader supports `100,000` pre-indexed tracks on SD.
- **Defaults:** `experimental_list_thumbnails` defaults to `false`.
- **Safety:** Never mutate user media files or `device_storage/internal/app_data/settings/settings.cfg`, and never kill an open simulator window without asking.

---

## 4. Minor Parked Cleanup Items

1. **1.1 MB FLAC cover:** 1 of the 302 real `.flac` files in `device_storage/sdcard/Music/` has an embedded cover of `1,100,996 B` (slightly over `ArtworkPolicy::kMaxCoverBytes = 1 MB`). Keep `1 MB` cap unless user asks to raise it.
2. **Unused helper:** `WorkbenchMusicLibraryScreen::BuildGroupRows` in `presentation/workbench/WorkbenchMusicListScreens.cpp` is superseded by the virtualized group pool; safe to delete during shell cleanup.
3. **Grammar polish:** `"1 tracks"` / `"1 songs"` pluralization in list subtitles.
4. **Wide/Classic list polish:** Confirm `BuildPlaylistPickerOverlay` in `WorkbenchNowPlayingScreen.cpp` is also pooled if hundreds of playlists become a use case.
5. **Key-click toggle timing:** Toggling `Key Click Sound` from `Off` → `Subtle` in Settings updates `SetSfxEnabled` on the next input event (syncing right inside the Settings callback or post-dispatch loop makes the very first toggle click audible too).

---

## 5. Planned Next Sequence

1. User reviews codebase and shares feedback/preferences on the decoupled shell contracts.
2. Design and agree the final LLD together (App Registry, Widget Slots, Media Session, Multi-Voice SFX, Theme Presentation lifecycle).
3. Refactor the shell/OS boundaries incrementally while keeping all `108` tests passing (plus new contract tests).
4. Implement the full **Workout** app as the first app registered through the new contracts (with Workout widget + multi-voice beep SFX).
5. Proceed to **Phase 6 (ESP32-S3 N16R8 Bring-Up)**: I2S audio, FreeRTOS task & watchdog isolation, deep-sleep power-off, and live hardware profiling.
6. **Phase 7 (ESP32-S3 Optimization)**: SRAM/PSRAM/IRAM/flash footprint reduction, render latency, DMA/SD tuning, and power-draw optimization against hardware/QEMU benchmarks.
7. **Phase 8 (C++23 / C++26 Migration Evaluation)**: Evaluate migrating from C++17 to C++23 (or C++26 once MSVC/GCC toolchains align) focusing on `<span>`, `<expected>`, designated initializers, and `consteval` tables while gating out flash-heavy features (e.g. `<format>`/`<print>` on ESP32).
