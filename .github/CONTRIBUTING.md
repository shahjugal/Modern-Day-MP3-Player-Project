# Contributing to Modern Player

## Architectural Rules

1. **Strict layer boundaries** (enforced by `python3 scripts/check_architecture.py`):
   - `platform/interfaces` must not include OS, LVGL, `core/`, or `presentation/` headers.
   - `core` must remain platform- and UI-agnostic (no LVGL, FreeRTOS, ESP-IDF, Windows, or SDL headers).
   - `presentation` must not include FreeRTOS, ESP-IDF, Windows, or SDL headers.
2. **Embedded constraints:**
   - C++17 baseline (`-std=gnu++17` on ESP-IDF; see `docs/architecture/phase8_cpp23_assessment.md` for C++23 readiness).
   - No RTTI (`-fno-rtti`) and no unguarded exceptions (`#if defined(__cpp_exceptions)` required).
   - Keep `cmake/PlayerSources.cmake` in sync when adding or removing `.cpp` files under `core/` or `presentation/`.
3. **Single source of truth for dependencies:**
   - Update `lvgl` and `dr_libs` pins only in `cmake/Dependencies.cmake`. CI and release workflows fetch those exact pins via `scripts/fetch_esp32_deps.py`.
4. **Formatting:**
   - Match `.clang-format` (Google-based, 4-space indent, 100-column limit, left-aligned pointers).
   - Note: `clang-format` is documented as a convention rather than a CI blocker until a repo-wide formatting pass lands.

## Local Verification Before Pushing

```powershell
# 1. Layer boundaries, manifest completeness, and no-exceptions/RTTI checks
python scripts/check_architecture.py
python scripts/fetch_esp32_deps.py --check-only

# 2. Windows Release build + CTest suite
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release

# 3. ESP32-S3 firmware build & budget (inside WSL2 Ubuntu with ESP-IDF v5.4)
# . ~/esp/esp-idf/export.sh && cd esp32s3 && idf.py set-target esp32s3 && idf.py build
# idf.py merge-bin -o flash_image.bin --fill-flash-size 16MB
python scripts/check_firmware_budget.py --min-free-pct 35.0

# 4. QEMU 9.2.2 hardware-in-the-loop integration tests (from Windows PowerShell)
.\scripts\run_qemu_tests.ps1
```

## Pull Request & Branch Flow

- Open PRs against `master`; keep changes scoped and include verification output in the PR template.
- Tag releases with `v*` (for example `v0.3.0`) to trigger `.github/workflows/release.yml`, which verifies architecture, runs Windows CTest, builds ESP32-S3 firmware, generates `SHA256SUMS.txt`, and publishes a GitHub Release automatically.
