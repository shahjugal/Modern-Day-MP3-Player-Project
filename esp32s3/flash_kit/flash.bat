@echo off
setlocal EnableExtensions EnableDelayedExpansion

cd /d "%~dp0"

echo ========================================================
echo  Modern Player ESP32-S3 Flasher (Windows)
echo ========================================================
echo.

set "ESPTOOL="
where esptool.exe >nul 2>&1
if not errorlevel 1 (
    set "ESPTOOL=esptool.exe"
) else (
    where python >nul 2>&1
    if not errorlevel 1 (
        python -m esptool version >nul 2>&1
        if not errorlevel 1 set "ESPTOOL=python -m esptool"
    )
)
if not defined ESPTOOL (
    where py >nul 2>&1
    if not errorlevel 1 (
        py -m esptool version >nul 2>&1
        if not errorlevel 1 set "ESPTOOL=py -m esptool"
    )
)
if not defined ESPTOOL (
    echo [ERROR] esptool was not found.
    echo Install it once with:  pip install esptool
    echo Then run flash.bat again.
    goto :fail
)

echo Using: %ESPTOOL%
echo.

set "PORT=%~1"
set "MODE=%~2"
if /i "%PORT%"=="--full" (
    set "MODE=--full"
    set "PORT="
)
if /i "%PORT%"=="--app-only" (
    set "MODE=--app-only"
    set "PORT="
)

if not defined MODE (
    echo Select flash mode:
    echo   [1] Firmware update ^(fast, keeps LittleFS settings and workouts^)
    echo   [2] Full 16 MB factory flash ^(flash_image.bin, wipes settings/data^)
    echo.
    set /p "CHOICE=Enter 1 or 2 [default=1]: "
    if "!CHOICE!"=="2" (
        set "MODE=--full"
    ) else (
        set "MODE=--app-only"
    )
)

if not defined PORT (
    echo.
    echo Available serial ports ^(if detectable^):
    powershell -NoProfile -Command "[System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object" 2>nul
    echo.
    set /p "PORT=Enter COM port (e.g. COM3, or press Enter for auto-detect): "
)

set "PORT_ARG="
if defined PORT set "PORT_ARG=--port %PORT%"

echo.
if /i "%MODE%"=="--full" (
    if not exist "flash_image.bin" (
        echo [ERROR] Missing flash_image.bin in %CD%
        goto :fail
    )
    echo Flashing full 16 MB image ^(flash_image.bin @ 0x0^)...
    %ESPTOOL% --chip esp32s3 %PORT_ARG% --baud 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 flash_image.bin
) else (
    for %%F in (bootloader.bin partition-table.bin ota_data_initial.bin modern_player_esp32s3.bin) do (
        if not exist "%%F" (
            echo [ERROR] Missing %%F in %CD%
            goto :fail
        )
    )
    echo Flashing bootloader, partition table, OTA data, and app...
    %ESPTOOL% --chip esp32s3 %PORT_ARG% --baud 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x19000 ota_data_initial.bin 0x20000 modern_player_esp32s3.bin
)

if errorlevel 1 goto :fail

echo.
echo ========================================================
echo  Flash complete! Resetting ESP32-S3...
echo ========================================================
echo.
pause
exit /b 0

:fail
echo.
echo [FAILED] Flash did not complete.
echo Tip: Hold BOOT while tapping RESET, then try again.
echo.
pause
exit /b 1
