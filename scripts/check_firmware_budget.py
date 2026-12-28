#!/usr/bin/env python3
"""Verify ESP32-S3 firmware binary fits within app0/app1 OTA partitions with headroom."""

from __future__ import annotations

import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def parse_partition_size_token(token: str) -> int:
    s = token.strip()
    mult = 1
    if s.endswith(("K", "k")):
        mult = 1024
        s = s[:-1]
    elif s.endswith(("M", "m")):
        mult = 1024 * 1024
        s = s[:-1]
    return int(s, 0) * mult


def parse_partition_size(csv_path: pathlib.Path, target_name: str) -> int:
    for raw in csv_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        cols = [c.strip() for c in line.split(",")]
        if len(cols) >= 5 and cols[0] == target_name:
            return parse_partition_size_token(cols[4])
    raise ValueError(f"Partition '{target_name}' not found in {csv_path}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--bin",
        type=pathlib.Path,
        default=ROOT / "esp32s3" / "build" / "modern_player_esp32s3.bin",
    )
    parser.add_argument(
        "--partitions",
        type=pathlib.Path,
        default=ROOT / "esp32s3" / "partitions.csv",
    )
    parser.add_argument("--partition", default="app0")
    parser.add_argument("--min-free-pct", type=float, default=35.0)
    args = parser.parse_args()

    if not args.bin.is_file():
        print(f"Firmware binary not found: {args.bin}", file=sys.stderr)
        return 1

    part_bytes = parse_partition_size(args.partitions, args.partition)
    if args.partition == "app0":
        try:
            app1_bytes = parse_partition_size(args.partitions, "app1")
            if app1_bytes != part_bytes:
                print(
                    f"FAIL: OTA partition mismatch app0={part_bytes:#x} vs app1={app1_bytes:#x}",
                    file=sys.stderr,
                )
                return 1
        except ValueError:
            pass
    bin_bytes = args.bin.stat().st_size
    free_bytes = part_bytes - bin_bytes
    free_pct = (free_bytes / part_bytes) * 100.0 if part_bytes > 0 else 0.0

    print(
        f"Firmware budget [{args.partition}]: "
        f"{bin_bytes:#x} / {part_bytes:#x} bytes "
        f"({bin_bytes / 1024.0:.1f} KiB used, {free_bytes / 1024.0:.1f} KiB / {free_pct:.1f}% free)"
    )
    if bin_bytes > part_bytes:
        print(f"FAIL: binary exceeds {args.partition} partition!", file=sys.stderr)
        return 1
    if free_pct < args.min_free_pct:
        print(
            f"FAIL: free headroom {free_pct:.1f}% is below threshold {args.min_free_pct:.1f}%",
            file=sys.stderr,
        )
        return 1
    print(f"OK: headroom meets >= {args.min_free_pct:.1f}% target.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
