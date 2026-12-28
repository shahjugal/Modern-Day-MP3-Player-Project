# Launches the real ESP32-S3 Xtensa firmware in QEMU 9.2.2 with a live 320x240 SDL window
# (via WSL2/WSLg) and interactive UART button injection right in this terminal.
#
# Keys: Arrows/j/s/k/w = scroll, e/Enter = Select, E = Long Select, b/q/Esc/Bksp = Back,
#       B = Long Back (Home), Space = Play/Pause, [/] = Prev/Next, {/} = Seek-/+,
#       -/=/+ = Vol-/+, _ = VolDownLong, p = Sleep/Wake, P = Off, d = SD toggle, r = Stats.
param(
    [switch]$Headless
)

$ErrorActionPreference = 'Stop'
$repoWin = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$drive = $repoWin.Substring(0, 1).ToLowerInvariant()
$repoWsl = "/mnt/$drive" + ($repoWin.Substring(2) -replace '\\', '/')
$flashImg = "$repoWsl/esp32s3/build/flash_image.bin"
$qemuBin = '~/.espressif/tools/qemu-xtensa-9.2.2/qemu/bin/qemu-system-xtensa'
$machineArg = if ($Headless) { 'esp32s3,graphics=off' } else { 'esp32s3' }
$displayArg = if ($Headless) { '-nographic' } else { '-display sdl' }

Write-Host 'Starting Modern Player ESP32-S3 in QEMU 9.2.2 (Ctrl-A then X to quit)...'
Write-Host 'Click THIS console window to send keys (not the 320x240 SDL window):'
Write-Host '  Arrows/j/k/w/s=scroll  e/Enter=select  E=long-select  b/q/Esc/Bksp=back  B=home'
Write-Host '  Space=play/pause  [/]=prev/next  {/}=seek-/+  -/=/+=vol  p=sleep  P=off  d=SD  r=stats'
wsl -d Ubuntu -- bash -c "stty -icanon -echo 2>/dev/null; $qemuBin -machine $machineArg -m 8M -drive file=$flashImg,if=mtd,format=raw $displayArg -serial stdio -monitor none; stty sane 2>/dev/null"
