Modern Player - ESP32-S3 (N16R8, 16 MB Flash / 8 MB PSRAM) Flash Kit
=======================================================================

Prerequisite (one-time):
  pip install esptool    (or pip3 install esptool on Linux/macOS)

Quick Flash:
  - Windows:     Double-click flash.bat
                 (or run: flash.bat COM3 --app-only  |  flash.bat COM3 --full)
  - Linux/macOS: chmod +x flash.sh && ./flash.sh
                 (or run: ./flash.sh /dev/ttyACM0 --app-only | --full)

Flash Modes:
  1. Firmware update (default, fast):
     Writes bootloader.bin (0x0), partition-table.bin (0x8000),
     ota_data_initial.bin (0x19000), and modern_player_esp32s3.bin (0x20000).
     Keeps existing LittleFS /internal settings, logs, and workout data.

  2. Full 16 MB factory flash (--full):
     Writes flash_image.bin at 0x0 (blank/fresh board setup; wipes /internal).

Contents:
  - flash.bat / flash.sh         One-click / one-command flashers
  - flash_image.bin              Merged 16 MB flash image (offset 0x0)
  - bootloader.bin               Stage-2 bootloader (offset 0x0)
  - partition-table.bin          16 MB dual-OTA partition table (offset 0x8000)
  - ota_data_initial.bin         Initial OTA slot selector (offset 0x19000)
  - modern_player_esp32s3.bin    Application firmware (offset 0x20000)
  - modern_player_esp32s3.elf    Debug symbols (for addr2line / crash decoding)
  - partitions.csv               Partition layout reference

Troubleshooting:
  - If esptool fails to connect, hold BOOT, tap RESET, release BOOT, and retry.
  - Note: Prebuilt release images use PLAYER_BOARD_PROFILE_QEMU=1 until physical
    GPIO pins are populated in platform/esp32s3/board_config.hpp (Phase 7b).
