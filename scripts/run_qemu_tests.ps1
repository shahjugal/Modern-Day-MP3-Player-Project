# Runs the ESP32-S3 QEMU 9.2.2 integration test suite headlessly inside WSL2 (SDL_VIDEODRIVER=dummy).
$ErrorActionPreference = 'Stop'
$repoWin = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$drive = $repoWin.Substring(0, 1).ToLowerInvariant()
$repoRoot = "/mnt/$drive" + ($repoWin.Substring(2) -replace '\\', '/')
wsl -d Ubuntu -- bash -c "cd $repoRoot && python3 -m unittest -v tests/qemu/test_esp32s3_qemu.py"
exit $LASTEXITCODE
