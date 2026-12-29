#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

echo "========================================================"
echo " Modern Player ESP32-S3 Flasher (Linux / macOS)"
echo "========================================================"
echo

ESPTOOL_CMD=()
if command -v esptool.py >/dev/null 2>&1; then
    ESPTOOL_CMD=(esptool.py)
elif command -v esptool >/dev/null 2>&1; then
    ESPTOOL_CMD=(esptool)
elif command -v python3 >/dev/null 2>&1 && python3 -m esptool version >/dev/null 2>&1; then
    ESPTOOL_CMD=(python3 -m esptool)
elif command -v python >/dev/null 2>&1 && python -m esptool version >/dev/null 2>&1; then
    ESPTOOL_CMD=(python -m esptool)
else
    echo "[ERROR] esptool was not found."
    echo "Install it once with:  pip3 install esptool"
    echo "Then run ./flash.sh again."
    exit 1
fi

echo "Using: ${ESPTOOL_CMD[*]}"
echo

PORT=""
MODE=""
for arg in "$@"; do
    case "$arg" in
        --full|--app-only)
            MODE="$arg"
            ;;
        -h|--help)
            echo "Usage: ./flash.sh [PORT] [--app-only | --full]"
            echo "  --app-only  Fast update (default; keeps LittleFS settings & workouts)"
            echo "  --full      Write full 16 MB flash_image.bin (wipes settings & data)"
            exit 0
            ;;
        *)
            PORT="$arg"
            ;;
    esac
done

if [[ -z "$MODE" ]]; then
    if [[ -t 0 ]]; then
        echo "Select flash mode:"
        echo "  [1] Firmware update (fast, keeps LittleFS settings & workouts)"
        echo "  [2] Full 16 MB factory flash (flash_image.bin, wipes settings/data)"
        echo
        read -r -p "Enter 1 or 2 [default=1]: " choice
        if [[ "$choice" == "2" ]]; then
            MODE="--full"
        else
            MODE="--app-only"
        fi
    else
        MODE="--app-only"
    fi
fi

if [[ -z "$PORT" && -t 0 ]]; then
    echo
    echo "Detected serial ports:"
    ls -1 /dev/ttyACM* /dev/ttyUSB* /dev/cu.usbmodem* /dev/cu.usbserial* 2>/dev/null || echo "  (none detected)"
    echo
    read -r -p "Enter port (or press Enter for auto-detect): " PORT
fi

PORT_ARGS=()
if [[ -n "$PORT" ]]; then
    PORT_ARGS=(--port "$PORT")
fi

echo
if [[ "$MODE" == "--full" ]]; then
    if [[ ! -f "flash_image.bin" ]]; then
        echo "[ERROR] Missing flash_image.bin in $(pwd)"
        exit 1
    fi
    echo "Flashing full 16 MB image (flash_image.bin @ 0x0)..."
    "${ESPTOOL_CMD[@]}" --chip esp32s3 "${PORT_ARGS[@]}" --baud 460800 \
        --before default_reset --after hard_reset write_flash \
        --flash_mode dio --flash_freq 80m --flash_size 16MB \
        0x0 flash_image.bin
else
    for f in bootloader.bin partition-table.bin ota_data_initial.bin modern_player_esp32s3.bin; do
        if [[ ! -f "$f" ]]; then
            echo "[ERROR] Missing $f in $(pwd)"
            exit 1
        fi
    done
    echo "Flashing bootloader, partition table, OTA data, and app..."
    "${ESPTOOL_CMD[@]}" --chip esp32s3 "${PORT_ARGS[@]}" --baud 460800 \
        --before default_reset --after hard_reset write_flash \
        --flash_mode dio --flash_freq 80m --flash_size 16MB \
        0x0 bootloader.bin \
        0x8000 partition-table.bin \
        0x19000 ota_data_initial.bin \
        0x20000 modern_player_esp32s3.bin
fi

echo
echo "========================================================"
echo " Flash complete! Resetting ESP32-S3..."
echo "========================================================"
