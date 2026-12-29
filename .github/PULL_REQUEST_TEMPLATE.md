## Summary
- What changed and why?

## Affected Layers
- [ ] `platform/interfaces` (OS/LVGL/core-agnostic contracts)
- [ ] `core` (platform- and UI-agnostic domain/application logic)
- [ ] `presentation` (LVGL UI / view models — no OS/ESP-IDF/SDL headers)
- [ ] `platform/windows` / `simulator/desktop`
- [ ] `platform/esp32s3` / `esp32s3`
- [ ] `tests` / `scripts` / `docs` / `.github`

## Verification Checklist
- [ ] `python3 scripts/check_architecture.py` passes
- [ ] Windows Release build & CTest pass (151/151 or updated count; 140/140 with `-DPLAYER_APP_WORKOUT=OFF`)
- [ ] ESP32-S3 firmware builds cleanly and meets `check_firmware_budget.py --min-free-pct 35.0`
- [ ] If ESP32-S3 runtime behavior changed: QEMU ITs run via `.\scripts\run_qemu_tests.ps1`
- [ ] If UI appearance changed: visual golden screenshots reviewed (`build/screenshots/`)
- [ ] No unintended edits to `platform/esp32s3/board_config.hpp` hardware pin placeholders (`-1`)
- [ ] C++17 & `-fno-exceptions -fno-rtti` compatibility preserved

## Firmware / Memory Impact (if applicable)
- Flash `app0` used / free:
- Internal SRAM `.bss` / heap impact:
