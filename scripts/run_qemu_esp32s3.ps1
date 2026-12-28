# Launches the real ESP32-S3 Xtensa firmware in QEMU 9.2.2 with a live 320x240 SDL window
# (via WSL2/WSLg) and interactive UART button injection right in this terminal.
#
# Keys: Arrows/j/s/k/w = scroll, e/Enter = Select, E = Long Select, b/q/Esc/Bksp = Back,
#       B = Long Back (Home), Space = Play/Pause, [/] = Prev/Next, {/} = Seek-/+,
#       -/=/+ = Vol-/+, _ = VolDownLong, p = Sleep/Wake, P = Off, d = SD toggle, r = Stats.
param(
    [switch]$Headless,
    [switch]$NoSd,
    [switch]$RebuildSd,
    [switch]$NoAudio
)

$ErrorActionPreference = 'Stop'
$repoWin = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$drive = $repoWin.Substring(0, 1).ToLowerInvariant()
$repoWsl = "/mnt/$drive" + ($repoWin.Substring(2) -replace '\\', '/')
$flashImg = "$repoWsl/esp32s3/build/flash_image.bin"
$sdImgWin = Join-Path $repoWin 'esp32s3\build\qemu_sdcard.img'
$sdImgWsl = "$repoWsl/esp32s3/build/qemu_sdcard.img"
$mp3FixtureWsl = "$repoWsl/tests/fixtures/test_tone.mp3"
$fat16ToolWsl = "$repoWsl/tests/qemu/fat16_image.py"
$bridgeScript = Join-Path $PSScriptRoot 'qemu_host_bridge.ps1'
$qemuBin = '~/.espressif/tools/qemu-xtensa-9.2.2/qemu/bin/qemu-system-xtensa'
$machineArg = if ($Headless) { 'esp32s3,graphics=off' } else { 'esp32s3' }
$displayArg = if ($Headless) { '-nographic' } else { '-display sdl' }

$sdDriveArg = ''
if (-not $NoSd) {
    if ($RebuildSd -or -not (Test-Path $sdImgWin)) {
        Write-Host 'Creating virtual 8 MB FAT16 microSD image (qemu_sdcard.img)...'
        wsl -d Ubuntu -- python3 $fat16ToolWsl --out $sdImgWsl "Music/test_tone_1.mp3=$mp3FixtureWsl" "Music/test_tone_2.mp3=$mp3FixtureWsl"
        if ($LASTEXITCODE -ne 0) { throw 'Failed to create virtual SD image.' }
    }
    $sdDriveArg = "-drive file=$sdImgWsl,if=sd,format=raw"
}

$listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
$listener.Start()
$bridgePort = $listener.LocalEndpoint.Port
$listener.Stop()
$useAudio = (-not $NoAudio) -and (-not $Headless)
$bridgeArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$bridgeScript`"", '-Port', "$bridgePort")
if (-not $useAudio) { $bridgeArgs += '-NoAudio' }
$bridgeProc = Start-Process -FilePath 'powershell.exe' -WindowStyle Hidden -PassThru -ArgumentList $bridgeArgs

Write-Host 'Starting Modern Player ESP32-S3 in QEMU 9.2.2 (Ctrl-A then X to quit)...'
if (-not $NoSd) {
    Write-Host 'Virtual SD card attached: esp32s3/build/qemu_sdcard.img (2 sample MP3s; press d to hot-plug)'
}
Write-Host ("Host bridge (UART1 port {0}): clock synced to PC local time; audio={1}" -f $bridgePort, ($(if ($useAudio) { 'Windows winmm PCM' } else { 'OFF' })))
Write-Host 'Click THIS console window to send keys (not the 320x240 SDL window):'
Write-Host '  Arrows/j/k/w/s=scroll  e/Enter=select  E=long-select  b/q/Esc/Bksp=back  B=home'
Write-Host '  Space=play/pause  [/]=prev/next  {/}=seek-/+  -/=/+=vol  p=sleep  P=off'
Write-Host '  h=headphones  c=charging  v=battery%  d=SD hot-plug  r=stats'
try {
    wsl -d Ubuntu -- bash -c "stty -icanon -echo 2>/dev/null; $qemuBin -machine $machineArg -m 8M -drive file=$flashImg,if=mtd,format=raw $sdDriveArg $displayArg -serial stdio -serial tcp:127.0.0.1:$bridgePort,server,nowait -monitor none; stty sane 2>/dev/null"
} finally {
    if ($bridgeProc -and -not $bridgeProc.HasExited) {
        Stop-Process -Id $bridgeProc.Id -Force -ErrorAction SilentlyContinue
    }
}
