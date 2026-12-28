#!/usr/bin/env python3
"""Hardware-in-the-loop QEMU 9.2.2 integration tests for Modern Player ESP32-S3 firmware.

Runs inside WSL2 Ubuntu against isolated copies of esp32s3/build/flash_image.bin and an
optional pure-Python FAT16 microSD image (attached via QEMU dwc_sdmmc):
  - Real Xtensa dual-core ESP32-S3 binary + FreeRTOS + LittleFS + FatFs/SDMMC + LVGL v9.6.1
  - SDL_VIDEODRIVER=dummy with esp_lcd_qemu_rgb (320x240 RGB565) for real framebuffer dumps
  - Live UART0 key injection + QEMU monitor TCP screendump pixel diff assertions
  - Real MP3 playback, SD card detection/hot-plug, Workout checkpoint recovery, and JSON/CSV export

Usage:
  python3 -m unittest -v tests/qemu/test_esp32s3_qemu.py
"""

from __future__ import annotations

import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path
from typing import Optional, Tuple

THIS_DIR = Path(__file__).resolve().parent
if str(THIS_DIR) not in sys.path:
    sys.path.insert(0, str(THIS_DIR))

from fat16_image import create_fat16_image, read_fat16_files  # noqa: E402

REPO_ROOT = THIS_DIR.parents[1]
DEFAULT_FLASH_IMAGE = REPO_ROOT / "esp32s3" / "build" / "flash_image.bin"
DEFAULT_QEMU_BIN = Path.home() / ".espressif/tools/qemu-xtensa-9.2.2/qemu/bin/qemu-system-xtensa"
MP3_FIXTURE = REPO_ROOT / "tests" / "fixtures" / "test_tone.mp3"

FATAL_PATTERNS = (
    "***ERROR***",
    "Guru Meditation Error",
    "Task watchdog got triggered",
    "stack overflow",
    "abort() was called",
    "assert failed:",
)

STAT_RE = re.compile(
    r"(?:STAT|HB) \| Reset=(?P<reset>\S+) \| SRAM=(?P<sram_used>\d+)/(?P<sram_total>\d+)KB \| "
    r"PSRAM=(?P<psram_used>\d+)/(?P<psram_total>\d+)KB \| CPU=(?P<cpu>\d+)% \| "
    r"Underruns=(?P<underruns>\d+)(?: \| PumpMax=\d+us)? \| "
    r"StackFree UI=(?P<stk_ui>\d+)B Aud=(?P<stk_aud>\d+)B IO=(?P<stk_io>\d+)B"
)
FREE_SRAM_RE = re.compile(r"UiTask loop started \| FreeSRAM=(?P<free>\d+)B")


def pick_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def parse_ppm(path: Path) -> Tuple[int, int, bytes]:
    data = path.read_bytes()
    tokens = []
    pos = 0
    while len(tokens) < 4:
        while pos < len(data) and data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            nl = data.find(b"\n", pos)
            pos = len(data) if nl < 0 else nl + 1
            continue
        start = pos
        while pos < len(data) and not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos].decode("ascii"))
    if tokens[0] != "P6":
        raise ValueError(f"Expected P6 PPM, got {tokens[0]!r}")
    width, height, maxval = int(tokens[1]), int(tokens[2]), int(tokens[3])
    if maxval != 255:
        raise ValueError(f"Expected maxval 255, got {maxval}")
    pixels = data[pos + 1:]
    expected = width * height * 3
    if len(pixels) < expected:
        raise ValueError(f"Truncated PPM pixels: {len(pixels)} < {expected}")
    return width, height, pixels[:expected]


def diff_ratio(px_a: bytes, px_b: bytes) -> float:
    if len(px_a) != len(px_b):
        raise ValueError("Frame sizes differ")
    total_px = len(px_a) // 3
    changed = 0
    for i in range(0, len(px_a), 3):
        if px_a[i] != px_b[i] or px_a[i + 1] != px_b[i + 1] or px_a[i + 2] != px_b[i + 2]:
            changed += 1
    return changed / float(total_px) if total_px else 0.0


def distinct_colors(px: bytes, cap: int = 64) -> int:
    seen = set()
    for i in range(0, len(px), 12):
        seen.add(px[i:i + 3])
        if len(seen) >= cap:
            return cap
    return len(seen)


class QemuSession:
    def __init__(
        self,
        flash_path: Path,
        qemu_bin: Path,
        tmp_dir: Path,
        sd_path: Optional[Path] = None,
        enable_uart1: bool = False,
    ) -> None:
        self.flash_path = flash_path
        self.qemu_bin = qemu_bin
        self.tmp_dir = tmp_dir
        self.sd_path = sd_path
        self.mon_port = pick_free_port()
        self.uart1_port: Optional[int] = pick_free_port() if enable_uart1 else None
        self.proc: Optional[subprocess.Popen[bytes]] = None
        self._reader: Optional[threading.Thread] = None
        self._lock = threading.Lock()
        self.lines: list[str] = []

    def start(self) -> None:
        env = os.environ.copy()
        env["SDL_VIDEODRIVER"] = "dummy"
        cmd = [
            str(self.qemu_bin),
            "-machine", "esp32s3",
            "-m", "8M",
            "-drive", f"file={self.flash_path},if=mtd,format=raw",
        ]
        if self.sd_path is not None:
            cmd += ["-drive", f"file={self.sd_path},if=sd,format=raw"]
        cmd += [
            "-display", "sdl",
            "-serial", "stdio",
        ]
        if self.uart1_port is not None:
            cmd += ["-serial", f"tcp:127.0.0.1:{self.uart1_port},server,nowait"]
        cmd += ["-monitor", f"tcp:127.0.0.1:{self.mon_port},server,nowait"]
        self.proc = subprocess.Popen(
            cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            env=env,
        )
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()

    def _read_loop(self) -> None:
        assert self.proc is not None and self.proc.stdout is not None
        for raw in iter(self.proc.stdout.readline, b""):
            text = raw.decode("utf-8", errors="replace").rstrip("\r\n")
            with self._lock:
                self.lines.append(text)

    def cursor(self) -> int:
        with self._lock:
            return len(self.lines)

    def snapshot_log(self, start: int = 0) -> str:
        with self._lock:
            return "\n".join(self.lines[start:])

    def wait_for(self, needle: str, timeout: float = 20.0, start: int = 0) -> str:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            with self._lock:
                for line in self.lines[start:]:
                    if needle in line:
                        return line
            if self.proc is not None and self.proc.poll() is not None:
                break
            time.sleep(0.05)
        tail = self.snapshot_log(max(0, self.cursor() - 35))
        raise AssertionError(f"Timed out waiting for {needle!r} after {timeout}s.\nLog tail:\n{tail}")

    def wait_for_regex(
        self, pattern: re.Pattern[str], timeout: float = 20.0, start: int = 0
    ) -> re.Match[str]:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            with self._lock:
                for line in self.lines[start:]:
                    m = pattern.search(line)
                    if m is not None:
                        return m
            if self.proc is not None and self.proc.poll() is not None:
                break
            time.sleep(0.05)
        tail = self.snapshot_log(max(0, self.cursor() - 35))
        raise AssertionError(f"Timed out waiting for /{pattern.pattern}/.\nLog tail:\n{tail}")

    def wait_boot(self, timeout: float = 25.0) -> int:
        self.wait_for("QEMU RGB virtual LCD ready (320x240 RGB565)", timeout=timeout)
        self.wait_for("QEMU UART0 FIFO poller ready", timeout=timeout)
        m = self.wait_for_regex(FREE_SRAM_RE, timeout=timeout)
        free_b = int(m.group("free"))
        time.sleep(1.0)
        return free_b

    def send_bytes(self, data: bytes, settle_sec: float = 0.6) -> None:
        assert self.proc is not None and self.proc.stdin is not None
        self.proc.stdin.write(data)
        self.proc.stdin.flush()
        time.sleep(settle_sec)

    def send_keys(self, keys: str, settle_sec: float = 0.6) -> None:
        self.send_bytes(keys.encode("ascii"), settle_sec=settle_sec)

    def send_sequence(self, keys: str, step_sec: float = 0.25, tail_sec: float = 0.5) -> None:
        for ch in keys:
            self.send_keys(ch, settle_sec=step_sec)
        if tail_sec > 0:
            time.sleep(tail_sec)

    def send_nav(self, keys: str, settle_sec: float = 0.12, tail_sec: float = 0.4,
                 timeout: float = 5.0) -> None:
        evt_map = {
            "j": "RotateCW",
            "k": "RotateCCW",
            "e": "Select",
            "E": "SelectLong",
            "b": "Back",
            "B": "BackLong",
        }
        for ch in keys:
            mark = self.cursor()
            self.send_keys(ch, settle_sec=0.05)
            expected = evt_map.get(ch)
            if expected is not None:
                self.wait_for(f"EVT: {expected}", timeout=timeout, start=mark)
            if settle_sec > 0:
                time.sleep(settle_sec)
        if tail_sec > 0:
            time.sleep(tail_sec)

    def screendump(self, name: str) -> Tuple[int, int, bytes]:
        out_path = self.tmp_dir / f"{name}.ppm"
        if out_path.exists():
            out_path.unlink()
        with socket.create_connection(("127.0.0.1", self.mon_port), timeout=5.0) as sock:
            sock.sendall(f"screendump {out_path}\r\n".encode("ascii"))
            time.sleep(0.35)
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            if out_path.exists() and out_path.stat().st_size >= 320 * 240 * 3:
                return parse_ppm(out_path)
            time.sleep(0.05)
        raise AssertionError(f"QEMU screendump failed to write {out_path}")

    def query_stats(self) -> dict[str, int | str]:
        mark = self.cursor()
        self.send_keys("r", settle_sec=0.4)
        m = self.wait_for_regex(STAT_RE, timeout=6.0, start=mark)
        out: dict[str, int | str] = {"reset": m.group("reset")}
        for k in (
            "sram_used", "sram_total", "psram_used", "psram_total",
            "cpu", "underruns", "stk_ui", "stk_aud", "stk_io",
        ):
            out[k] = int(m.group(k))
        return out

    def assert_no_fatal(self) -> None:
        log = self.snapshot_log()
        for pat in FATAL_PATTERNS:
            if pat in log:
                raise AssertionError(f"Fatal firmware message detected: {pat!r}\n{log[-2500:]}")

    def stop(self) -> None:
        if self.proc is None:
            return
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5.0)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=5.0)
        if self._reader is not None:
            self._reader.join(timeout=2.0)
        if self.proc.stdin is not None:
            self.proc.stdin.close()
        if self.proc.stdout is not None:
            self.proc.stdout.close()


class Esp32S3QemuIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.flash_src = Path(os.environ.get("QEMU_FLASH_IMAGE", str(DEFAULT_FLASH_IMAGE)))
        cls.qemu_bin = Path(os.environ.get("QEMU_BIN", str(DEFAULT_QEMU_BIN)))
        if not cls.flash_src.exists():
            raise RuntimeError(f"Missing firmware flash image: {cls.flash_src}")
        if not cls.qemu_bin.exists():
            raise RuntimeError(f"Missing QEMU binary: {cls.qemu_bin}")
        if not MP3_FIXTURE.exists():
            raise RuntimeError(f"Missing MP3 test fixture: {MP3_FIXTURE}")
        cls.mp3_bytes = MP3_FIXTURE.read_bytes()

    def _make_flash_copy(self, tmp_dir: Path) -> Path:
        dst = tmp_dir / "flash_copy.bin"
        shutil.copy2(self.flash_src, dst)
        return dst

    def _make_sd_image(self, tmp_dir: Path) -> Path:
        sd = tmp_dir / "sdcard.img"
        create_fat16_image(
            sd,
            {
                "Music/test_tone_1.mp3": self.mp3_bytes,
                "Music/test_tone_2.mp3": self.mp3_bytes,
            },
        )
        return sd

    def test_01_cold_boot_littlefs_format_and_warm_reboot_persistence(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_boot_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)

            s1 = QemuSession(flash, self.qemu_bin, tmp)
            try:
                s1.start()
                free_sram = s1.wait_boot()
                self.assertGreaterEqual(free_sram, 100 * 1024, f"Low FreeSRAM: {free_sram}B")
                log1 = s1.snapshot_log()
                self.assertIn("Reset=PowerOn", log1)
                self.assertIn("Tasks created: audio=1 io=1 ui=1", log1)
                self.assertIn("Mounted LittleFS at /internal", log1)
                self.assertIn("SD_STATE: mounted=0", log1)
                self.assertIn("BOOT_WKOUT: active=0", log1)
                w, h, px = s1.screendump("home_cold")
                self.assertEqual((w, h), (320, 240))
                self.assertGreaterEqual(distinct_colors(px), 10, "Home screen looks blank")
                s1.assert_no_fatal()
            finally:
                s1.stop()

            s2 = QemuSession(flash, self.qemu_bin, tmp)
            try:
                s2.start()
                s2.wait_boot()
                log2 = s2.snapshot_log()
                self.assertIn("Mounted LittleFS at /internal", log2)
                self.assertNotIn("formatting...", log2, "LittleFS lost persistence across reboot")
                s2.assert_no_fatal()
            finally:
                s2.stop()

    def test_02_home_scroll_and_alternate_keys(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_scroll_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                _, _, f0 = s.screendump("home_0")

                mark = s.cursor()
                s.send_keys("j", settle_sec=0.7)
                s.wait_for("EVT: RotateCW", timeout=6.0, start=mark)
                _, _, f1 = s.screendump("home_1")
                self.assertGreater(diff_ratio(f0, f1), 0.002, "j (RotateCW) did not move focus")

                mark = s.cursor()
                s.send_keys("s", settle_sec=0.7)
                s.wait_for("EVT: RotateCW", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("w", settle_sec=0.7)
                s.wait_for("EVT: RotateCCW", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("k", settle_sec=0.7)
                s.wait_for("EVT: RotateCCW", timeout=6.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_03_navigation_back_q_and_backlong_home(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_nav_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                _, _, home_px = s.screendump("nav_home")

                # Music (entry 0): opens cleanly offline, 'q' returns Home.
                mark = s.cursor()
                s.send_keys("e", settle_sec=0.9)
                s.wait_for("NAV: Push -> Music", timeout=6.0, start=mark)
                _, _, music_px = s.screendump("nav_music")
                self.assertGreater(diff_ratio(home_px, music_px), 0.05)
                mark = s.cursor()
                s.send_keys("q", settle_sec=0.9)
                s.wait_for("NAV: Pop -> Home", timeout=6.0, start=mark)

                # Workout (entry 1): opens Hub -> Routines -> BackLong ('B') pops straight to Home.
                s.send_sequence("je", step_sec=0.5, tail_sec=0.6)
                s.wait_for("NAV: Push -> Workout", timeout=6.0)
                mark = s.cursor()
                s.send_keys("e", settle_sec=0.9)  # Start Routine
                s.wait_for("NAV: Push ->", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_keys("B", settle_sec=0.9)  # BackLong -> PopToRoot Home
                s.wait_for("Home", timeout=6.0, start=mark)

                # BackLong restored Home focus to Workout (1), so 1x 'j' moves to Settings (2).
                s.send_sequence("je", step_sec=0.4, tail_sec=0.7)
                s.wait_for("NAV: Push -> Settings", timeout=6.0)
                _, _, set0 = s.screendump("nav_set0")
                s.send_keys("j", settle_sec=0.6)
                _, _, set1 = s.screendump("nav_set1")
                self.assertGreater(diff_ratio(set0, set1), 0.002)
                mark = s.cursor()
                s.send_keys("b", settle_sec=0.8)
                s.wait_for("NAV: Pop -> Home", timeout=6.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_04_workout_start_empty_checkpoint_recovery_across_power_loss(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_wkout_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)

            s1 = QemuSession(flash, self.qemu_bin, tmp)
            try:
                s1.start()
                s1.wait_boot()
                s1.send_sequence("je", step_sec=0.5, tail_sec=0.6)
                _, _, hub_idle_px = s1.screendump("hub_idle")

                mark = s1.cursor()
                s1.send_sequence("jje", step_sec=0.45, tail_sec=1.0)
                s1.wait_for("WKOUT_STATE: active=1", timeout=6.0, start=mark)
                self.assertIn("saveErr=0", s1.snapshot_log(mark))
                _, _, active_px = s1.screendump("wkout_active")
                self.assertGreater(diff_ratio(hub_idle_px, active_px), 0.05)
                s1.assert_no_fatal()
            finally:
                s1.stop()

            s2 = QemuSession(flash, self.qemu_bin, tmp)
            try:
                s2.start()
                s2.wait_boot()
                log2 = s2.snapshot_log()
                self.assertNotIn("formatting...", log2)
                self.assertIn("BOOT_WKOUT: active=1", log2)
                s2.send_sequence("je", step_sec=0.5, tail_sec=0.6)
                _, _, hub_recovered_px = s2.screendump("hub_recovered")
                self.assertGreater(diff_ratio(hub_idle_px, hub_recovered_px), 0.02)
                s2.assert_no_fatal()
            finally:
                s2.stop()

    def test_05_volume_hud_and_display_sleep_wake(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_pwr_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                _, _, f_base = s.screendump("pwr_base")

                mark = s.cursor()
                s.send_keys("=", settle_sec=0.5)
                s.wait_for("VOL: 70%", timeout=6.0, start=mark)
                s.send_keys("+", settle_sec=0.5)
                s.wait_for("VOL: 75%", timeout=6.0, start=mark)
                _, _, f_vol = s.screendump("pwr_vol")
                self.assertGreater(diff_ratio(f_base, f_vol), 0.005)

                mark = s.cursor()
                s.send_keys("-", settle_sec=0.5)
                s.wait_for("VOL: 70%", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("p", settle_sec=0.6)
                s.wait_for("PWR: Display=OFF", timeout=6.0, start=mark)

                swallow_mark = s.cursor()
                _, _, f_asleep0 = s.screendump("pwr_asleep_0")
                self.assertEqual(max(f_asleep0), 0, "Display sleep must blank QEMU LCD to pure black")
                s.send_keys("j", settle_sec=0.6)
                s.wait_for("PWR: Ignored", timeout=6.0, start=swallow_mark)
                _, _, f_asleep1 = s.screendump("pwr_asleep_1")
                self.assertEqual(diff_ratio(f_asleep0, f_asleep1), 0.0)

                mark = s.cursor()
                s.send_keys("p", settle_sec=0.7)
                s.wait_for("PWR: Display=ON", timeout=6.0, start=mark)
                _, _, f_woke = s.screendump("pwr_woke")
                self.assertGreaterEqual(distinct_colors(f_woke), 10, "Display wake did not redraw UI")
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_06_sd_mount_mp3_playback_and_transport_keys(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_media_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)

            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)
                s.wait_for("MUSIC_LIB:", timeout=10.0)
                self.assertNotIn("tracks=0", s.snapshot_log(), "SD MP3 fixtures were not indexed")

                # Open Music -> select Shuffle All / Songs -> play MP3 and test Space / ] / [.
                mark = s.cursor()
                s.send_keys("e", settle_sec=0.9)
                s.wait_for("NAV: Push -> Music", timeout=6.0, start=mark)
                s.send_keys(" ", settle_sec=1.0)  # PlayPause starts playback via MediaSessionRouter
                s.wait_for("MEDIA: state=Playing", timeout=8.0, start=mark)

                mark = s.cursor()
                s.send_keys(" ", settle_sec=0.8)
                s.wait_for("MEDIA: state=Paused", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys(" ", settle_sec=0.8)
                s.wait_for("MEDIA: state=Playing", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("]", settle_sec=0.9)
                s.wait_for("EVT: Next", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("[", settle_sec=0.9)
                s.wait_for("EVT: Prev", timeout=6.0, start=mark)

                stats = s.query_stats()
                self.assertEqual(stats["underruns"], 0, f"Audio underruns during MP3 playback: {stats}")
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_07_sd_hotplug_removal_mid_playback_keeps_workout_alive(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_hotplug_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)

            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)
                s.send_keys(" ", settle_sec=1.0)
                s.wait_for("MEDIA: state=Playing", timeout=8.0)

                # Simulate pulling microSD mid-playback ('d').
                mark = s.cursor()
                s.send_keys("d", settle_sec=1.0)
                s.wait_for("SD_STATE: mounted=0", timeout=6.0, start=mark)
                s.wait_for("MEDIA: state=Stopped", timeout=6.0, start=mark)

                # Workout must continue saving cleanly on internal LittleFS without SD card.
                mark = s.cursor()
                s.send_sequence("jejje", step_sec=0.45, tail_sec=1.0)
                s.wait_for("WKOUT_STATE: active=1", timeout=6.0, start=mark)
                self.assertIn("saveErr=0", s.snapshot_log(mark))

                # Re-insert microSD ('d') -> remounts cleanly.
                mark = s.cursor()
                s.send_keys("d", settle_sec=1.2)
                s.wait_for("SD_STATE: mounted=1", timeout=8.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_08_workout_json_and_csv_export_to_real_sd(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_export_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)

            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)

                # Home -> Settings (2) -> Workout category (7) -> Export JSON (row 8) & CSV (row 9).
                s.send_nav("jje", settle_sec=0.15, tail_sec=0.6)
                s.wait_for("NAV: Push -> Settings", timeout=6.0)
                s.send_nav("jjjjjjje", settle_sec=0.12, tail_sec=0.6)  # Category 7 = Workout
                mark = s.cursor()
                s.send_nav("jjjjjjjje", settle_sec=0.12, tail_sec=1.0)  # Row 8 = Export JSON
                s.wait_for("WKOUT_EXPORT: kind=json err=Ok", timeout=10.0, start=mark)

                mark = s.cursor()
                s.send_nav("je", settle_sec=0.15, tail_sec=1.0)  # Row 9 = Export CSV
                s.wait_for("WKOUT_EXPORT: kind=csv err=Ok", timeout=10.0, start=mark)

                # Orderly power-off flush so SD FAT buffers commit before reading image.
                mark = s.cursor()
                s.send_keys("P", settle_sec=1.5)
                s.wait_for("Entering ESP32-S3 Deep Sleep", timeout=8.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

            sd_files = read_fat16_files(sd)
            json_paths = [p for p in sd_files if p.lower().startswith("workouts/exports/") and p.lower().endswith(".json")]
            csv_paths = [p for p in sd_files if p.lower().startswith("workouts/exports/") and p.lower().endswith(".csv")]
            self.assertTrue(json_paths, f"No JSON export found on SD: {list(sd_files)}")
            self.assertTrue(csv_paths, f"No CSV export found on SD: {list(sd_files)}")

            parsed = json.loads(sd_files[json_paths[0]].decode("utf-8"))
            self.assertIn("exercise_templates", parsed)
            self.assertGreaterEqual(len(parsed["exercise_templates"]), 28)
            self.assertIn("routines", parsed)
            self.assertGreaterEqual(len(parsed["routines"]), 3)
            self.assertIn("workouts", parsed)
            csv_text = sd_files[csv_paths[0]].decode("utf-8")
            self.assertIn("title", csv_text.splitlines()[0].lower())

    def test_09_all_keys_soak_and_orderly_shutdown(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_soak_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                before = s.query_stats()

                mark = s.cursor()
                s.send_keys("E", settle_sec=0.4)
                s.wait_for("EVT: SelectLong", timeout=6.0, start=mark)

                for _ in range(2):
                    s.send_sequence("ebje", step_sec=0.45, tail_sec=0.4)
                    s.send_sequence("bjeb", step_sec=0.45, tail_sec=0.4)
                    s.send_sequence("kk", step_sec=0.3, tail_sec=0.2)

                after = s.query_stats()
                self.assertEqual(after["underruns"], 0, f"Underruns: {after}")
                self.assertGreaterEqual(int(after["stk_ui"]), 2048, f"UI stack tight: {after}")
                self.assertGreaterEqual(int(after["stk_aud"]), 2048, f"Audio stack tight: {after}")
                self.assertGreaterEqual(int(after["stk_io"]), 2048, f"IO stack tight: {after}")
                sram_delta = int(after["sram_used"]) - int(before["sram_used"])
                self.assertLessEqual(sram_delta, 12, f"SRAM grew: {before} -> {after}")

                mark = s.cursor()
                s.send_keys("P", settle_sec=1.0)
                s.wait_for("Entering ESP32-S3 Deep Sleep", timeout=8.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_10_live_ui_style_switch_modern_to_classic_and_back(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_style_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            s = QemuSession(flash, self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                _, _, modern_px = s.screendump("style_modern")

                # Home -> Settings (2) -> Developer (category 8) -> UI Style row (0).
                s.send_nav("jje", settle_sec=0.15, tail_sec=0.6)
                s.wait_for("NAV: Push -> Settings", timeout=6.0)
                s.send_nav("jjjjjjjje", settle_sec=0.12, tail_sec=0.6)
                mark = s.cursor()
                s.send_nav("e", settle_sec=0.15, tail_sec=0.9)
                s.wait_for("UI_STYLE: Classic", timeout=6.0, start=mark)
                _, _, classic_px = s.screendump("style_classic")
                self.assertGreater(diff_ratio(modern_px, classic_px), 0.1)

                # Confirm Classic Home navigation works (Music -> Back).
                mark = s.cursor()
                s.send_nav("e", settle_sec=0.15, tail_sec=0.6)
                s.wait_for("NAV: Push -> Music", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_nav("b", settle_sec=0.15, tail_sec=0.6)
                s.wait_for("NAV: Pop -> Home", timeout=6.0, start=mark)

                # Classic Settings (2) -> Developer (8) keeps sidebar focus; 'j' enters UI Style (0).
                s.send_nav("jje", settle_sec=0.15, tail_sec=0.6)
                s.wait_for("NAV: Push -> Settings", timeout=6.0)
                s.send_nav("jjjjjjjje", settle_sec=0.12, tail_sec=0.5)
                mark = s.cursor()
                s.send_nav("je", settle_sec=0.15, tail_sec=0.9)
                s.wait_for("UI_STYLE: Modern", timeout=6.0, start=mark)
                _, _, back_modern_px = s.screendump("style_back_modern")
                self.assertGreater(diff_ratio(classic_px, back_modern_px), 0.1)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_11_all_console_keys_arrows_enter_esc_backspace_plus(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_keys_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()

                # Arrow keys must scroll and must NOT emit EVT: Prev from ANSI '['.
                mark = s.cursor()
                s.send_bytes(b"\x1b[B", settle_sec=0.5)
                s.wait_for("EVT: RotateCW", timeout=6.0, start=mark)
                s.send_bytes(b"\x1b[C", settle_sec=0.5)
                s.send_bytes(b"\x1b[A", settle_sec=0.5)
                s.wait_for("EVT: RotateCCW", timeout=6.0, start=mark)
                s.send_bytes(b"\x1b[D", settle_sec=0.5)
                self.assertNotIn("EVT: Prev", s.snapshot_log(mark), "Arrow key leaked '[' as Prev")

                # CRLF Enter emits exactly one Select (opens Music without double-push).
                mark = s.cursor()
                s.send_bytes(b"\r\n", settle_sec=0.8)
                s.wait_for("NAV: Push -> Music", timeout=6.0, start=mark)
                self.assertEqual(s.snapshot_log(mark).count("EVT: Select"), 1, "CRLF double-fired Select")

                # Standalone Esc returns Home.
                mark = s.cursor()
                s.send_bytes(b"\x1b", settle_sec=0.8)
                s.wait_for("NAV: Pop -> Home", timeout=6.0, start=mark)

                # Bare '\r' opens Music; Backspace ('\x7f') returns Home.
                mark = s.cursor()
                s.send_bytes(b"\r", settle_sec=0.8)
                s.wait_for("NAV: Push -> Music", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_bytes(b"\x7f", settle_sec=0.8)
                s.wait_for("NAV: Pop -> Home", timeout=6.0, start=mark)

                # '+' and '_' adjust volume cleanly.
                mark = s.cursor()
                s.send_keys("+", settle_sec=0.5)
                s.wait_for("VOL: 70%", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_keys("_", settle_sec=0.5)
                s.wait_for("VOL: 60%", timeout=6.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_12_backlong_from_deep_settings_music_and_active_workout(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_backlong_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)
            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)

                # 1. BackLong from Settings detail pane -> Home.
                s.send_sequence("jje", step_sec=0.35, tail_sec=0.7)
                s.wait_for("NAV: Push -> Settings", timeout=6.0)
                s.send_keys("e", settle_sec=0.5)  # Enter Display detail pane
                mark = s.cursor()
                s.send_keys("B", settle_sec=0.9)
                s.wait_for("NAV: PopToRoot -> Home", timeout=6.0, start=mark)

                # 2. BackLong from Music -> Songs (depth 3) -> Home.
                s.send_sequence("kke", step_sec=0.35, tail_sec=0.7)  # Focus back to Music (0)
                s.wait_for("NAV: Push -> Music", timeout=6.0)
                s.send_keys("e", settle_sec=0.7)
                mark = s.cursor()
                s.send_keys("B", settle_sec=0.9)
                s.wait_for("NAV: PopToRoot -> Home", timeout=6.0, start=mark)

                # 3. BackLong from Workout -> Active Workout (depth 3) -> Home (stays active).
                s.send_sequence("je", step_sec=0.35, tail_sec=0.7)
                s.wait_for("NAV: Push -> Workout", timeout=6.0)
                s.send_sequence("jje", step_sec=0.35, tail_sec=0.9)
                s.wait_for("WKOUT_STATE: active=1", timeout=6.0)
                mark = s.cursor()
                s.send_keys("B", settle_sec=0.9)
                s.wait_for("NAV: PopToRoot -> Home", timeout=6.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_13_selectlong_opens_slot_picker_and_esc_closes(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_sel_long_") as td:
            tmp = Path(td)
            s = QemuSession(self._make_flash_copy(tmp), self.qemu_bin, tmp)
            try:
                s.start()
                s.wait_boot()
                # QVGA Home focusables: 0=Music, 1=Workout, 2=Settings, 3=Bottom Pill slot.
                s.send_sequence("jjj", step_sec=0.35, tail_sec=0.5)
                _, _, home_px = s.screendump("sellong_home")

                mark = s.cursor()
                s.send_keys("E", settle_sec=0.9)
                s.wait_for("EVT: SelectLong", timeout=6.0, start=mark)
                _, _, picker_px = s.screendump("sellong_picker")
                self.assertGreater(diff_ratio(home_px, picker_px), 0.05, "SelectLong did not open Slot Picker")

                mark = s.cursor()
                s.send_bytes(b"\x1b", settle_sec=0.8)
                s.wait_for("EVT: Back", timeout=6.0, start=mark)
                _, _, after_px = s.screendump("sellong_after")
                self.assertGreater(diff_ratio(picker_px, after_px), 0.05, "Esc did not close Slot Picker")
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_14_seek_long_keys_and_sleep_with_active_audio(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_seek_sleep_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)
            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)
                s.send_keys(" ", settle_sec=1.0)
                s.wait_for("MEDIA: state=Playing", timeout=8.0)

                mark = s.cursor()
                s.send_keys("}", settle_sec=0.6)
                s.wait_for("EVT: NextLong", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_keys("{", settle_sec=0.6)
                s.wait_for("EVT: PrevLong", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("p", settle_sec=0.7)
                s.wait_for("PWR: Display=OFF", timeout=6.0, start=mark)
                _, _, asleep_px = s.screendump("seek_asleep")
                self.assertEqual(max(asleep_px), 0, "Screen did not blank during audio sleep")

                mark = s.cursor()
                s.send_keys("p", settle_sec=0.7)
                s.wait_for("PWR: Display=ON", timeout=6.0, start=mark)
                _, _, woke_px = s.screendump("seek_woke")
                self.assertGreaterEqual(distinct_colors(woke_px), 10)
                stats = s.query_stats()
                self.assertEqual(stats["underruns"], 0, f"Underruns during seek/sleep: {stats}")
                s.assert_no_fatal()
            finally:
                s.stop()

    def test_15_uart1_clock_sync_timezone_and_pcm_audio_stream(self) -> None:
        import struct

        with tempfile.TemporaryDirectory(prefix="qemu_it_bridge_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)
            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd, enable_uart1=True)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("QEMU UART1 host bridge ready", timeout=10.0)
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)
                assert s.uart1_port is not None

                with socket.create_connection(("127.0.0.1", s.uart1_port), timeout=5.0) as sock:
                    sock.settimeout(3.0)
                    # 1766910000 UTC = 2025-12-28 08:20:00 UTC -> +05:30 (330 min) = 13:50.
                    mark = s.cursor()
                    sock.sendall(b"TIME=1766910000 TZ=330\nAUD=1\n")
                    s.wait_for("QEMU_CLOCK: epoch=1766910000 tzOffsetMin=330", timeout=6.0, start=mark)
                    s.wait_for("QEMU_CLOCK_TEXT: 13:50", timeout=6.0, start=mark)
                    s.wait_for("QEMU_AUDIO: stream=1", timeout=6.0, start=mark)

                    s.send_keys(" ", settle_sec=0.2)
                    s.wait_for("MEDIA: state=Playing", timeout=8.0)

                    buf = bytearray()
                    deadline = time.monotonic() + 6.0
                    found_hdr = False
                    saw_okt = False
                    saw_oka = False
                    nonzero_samples = 0
                    sample_rate = 0
                    channels = 0
                    while time.monotonic() < deadline and (nonzero_samples < 10 or not saw_okt or not saw_oka):
                        chunk = sock.recv(4096)
                        if not chunk:
                            break
                        buf.extend(chunk)
                        if b"OKT1" in buf:
                            saw_okt = True
                        if b"OKA1" in buf:
                            saw_oka = True
                        while True:
                            idx = buf.find(b"PCM1")
                            if idx < 0:
                                if len(buf) > 3:
                                    del buf[:-3]
                                break
                            if len(buf) - idx < 12:
                                break
                            rate, ch, plen = struct.unpack_from("<IHH", buf, idx + 4)
                            if len(buf) - idx < 12 + plen:
                                break
                            payload = bytes(buf[idx + 12:idx + 12 + plen])
                            del buf[:idx + 12 + plen]
                            if rate in (16000, 22050, 44100, 48000) and ch in (1, 2) and plen >= 4:
                                found_hdr = True
                                sample_rate = rate
                                channels = ch
                                for smp in struct.unpack_from(f"<{len(payload) // 2}h", payload):
                                    if smp != 0:
                                        nonzero_samples += 1

                    self.assertTrue(saw_okt, "Missing OKT1 ack on UART1")
                    self.assertTrue(saw_oka, "Missing OKA1 ack on UART1")
                    self.assertTrue(found_hdr, "No valid PCM1 frame received over UART1")
                    self.assertIn(sample_rate, (16000, 22050, 44100, 48000))
                    self.assertIn(channels, (1, 2))
                    self.assertGreaterEqual(nonzero_samples, 10, "PCM stream contained only silence")

                    mark = s.cursor()
                    sock.sendall(b"AUD=0\n")
                    s.wait_for("QEMU_AUDIO: stream=0", timeout=6.0, start=mark)

                s.assert_no_fatal()
            finally:
                s.stop()

    def test_16_system_bus_sd_hp_charge_battery_events(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qemu_it_sysbus_") as td:
            tmp = Path(td)
            flash = self._make_flash_copy(tmp)
            sd = self._make_sd_image(tmp)
            s = QemuSession(flash, self.qemu_bin, tmp, sd_path=sd)
            try:
                s.start()
                s.wait_boot()
                s.wait_for("SD_STATE: mounted=1", timeout=10.0)

                # Start MP3 playback, plug in headphones ('h'), unplug ('h') -> pauses playback.
                s.send_keys(" ", settle_sec=0.8)
                s.wait_for("MEDIA: state=Playing", timeout=8.0)

                mark = s.cursor()
                s.send_keys("h", settle_sec=0.5)
                s.wait_for("SYS_EVT: HeadphonesInserted", timeout=6.0, start=mark)

                mark = s.cursor()
                s.send_keys("h", settle_sec=0.7)
                s.wait_for("SYS_EVT: HeadphonesRemoved", timeout=6.0, start=mark)
                s.wait_for("MEDIA: state=Paused", timeout=6.0, start=mark)

                # Cycle battery down to 15% ('v' x 3: 84 -> 100 -> 50 -> 15) -> LowBattery fires.
                mark = s.cursor()
                s.send_keys("v", settle_sec=0.35)
                s.wait_for("SYS_EVT: BatteryChanged", timeout=6.0, start=mark)
                s.send_keys("v", settle_sec=0.35)
                s.send_keys("v", settle_sec=0.5)
                s.wait_for("SYS_EVT: LowBattery", timeout=6.0, start=mark)

                # Charging start/stop ('c').
                mark = s.cursor()
                s.send_keys("c", settle_sec=0.5)
                s.wait_for("SYS_EVT: ChargingStarted", timeout=6.0, start=mark)
                mark = s.cursor()
                s.send_keys("c", settle_sec=0.5)
                s.wait_for("SYS_EVT: ChargingStopped", timeout=6.0, start=mark)

                # Two-phase SD removal: SdRemoving -> Unmount -> SdRemoved, then remount.
                mark = s.cursor()
                s.send_keys("d", settle_sec=0.8)
                s.wait_for("SYS_EVT: SdRemoving", timeout=6.0, start=mark)
                s.wait_for("SYS_EVT: SdRemoved", timeout=6.0, start=mark)
                s.wait_for("SD_STATE: mounted=0", timeout=6.0, start=mark)
                log_slice = s.snapshot_log(mark)
                self.assertLess(log_slice.index("SYS_EVT: SdRemoving"),
                                log_slice.index("SYS_EVT: SdRemoved"))

                mark = s.cursor()
                s.send_keys("d", settle_sec=1.0)
                s.wait_for("SYS_EVT: SdInserted", timeout=8.0, start=mark)
                s.wait_for("SD_STATE: mounted=1", timeout=8.0, start=mark)
                s.assert_no_fatal()
            finally:
                s.stop()


if __name__ == "__main__":
    unittest.main(verbosity=2)
