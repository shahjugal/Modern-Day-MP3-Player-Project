#!/usr/bin/env python3
"""Minimal pure-Python FAT16 superfloppy image builder and reader for QEMU SDMMC tests.

Zero external tools or sudo required. Produces a standard 8 MB FAT16 volume (512 B/sector,
2 sectors/cluster = 1 KB clusters, ~8143 data clusters >= 4085 FAT16 spec minimum) accepted
natively by ESP-IDF FatFs.
"""

from __future__ import annotations

import struct
from pathlib import Path
from typing import Dict, List, Optional, Tuple

SECTOR_SIZE = 512
SECTORS_PER_CLUSTER = 2
RESERVED_SECTORS = 1
NUM_FATS = 2
ROOT_ENTRIES = 512
TOTAL_SECTORS = 16384  # 8 MB
ROOT_DIR_SECTORS = (ROOT_ENTRIES * 32 + SECTOR_SIZE - 1) // SECTOR_SIZE  # 32
FAT_SECTORS = 32  # Covers > 8192 clusters cleanly (16384 entries max)
DATA_START_SECTOR = RESERVED_SECTORS + NUM_FATS * FAT_SECTORS + ROOT_DIR_SECTORS
CLUSTER_BYTES = SECTOR_SIZE * SECTORS_PER_CLUSTER
DATA_CLUSTERS = (TOTAL_SECTORS - DATA_START_SECTOR) // SECTORS_PER_CLUSTER


def _to_83(name: str) -> bytes:
    upper = name.upper()
    if upper in (".", ".."):
        return upper.ljust(11).encode("ascii")
    if "." in upper:
        stem, ext = upper.rsplit(".", 1)
    else:
        stem, ext = upper, ""
    stem = stem[:8].ljust(8)
    ext = ext[:3].ljust(3)
    return (stem + ext).encode("ascii")


def _make_lfn_entries(long_name: str, short_83: bytes) -> bytes:
    if long_name.upper() == (short_83[:8].decode("ascii").rstrip() +
                             ("." + short_83[8:11].decode("ascii").rstrip()
                              if short_83[8:11].strip() else "")):
        return b""
    chksum = 0
    for b in short_83:
        chksum = (((chksum & 1) << 7) + (chksum >> 1) + b) & 0xFF
    utf16 = (long_name + "\x00").encode("utf-16-le")
    chars_per_entry = 13
    num_entries = (len(utf16) // 2 + chars_per_entry - 1) // chars_per_entry
    padded = utf16 + b"\xFF\xFF" * (num_entries * chars_per_entry)
    out = bytearray()
    for seq in range(num_entries, 0, -1):
        ord_val = seq | (0x40 if seq == num_entries else 0)
        off = (seq - 1) * chars_per_entry * 2
        chunk = padded[off:off + chars_per_entry * 2]
        out.extend(struct.pack(
            "<B10sBBB12sH4s",
            ord_val,
            chunk[0:10],
            0x0F,
            0,
            chksum,
            chunk[10:22],
            0,
            chunk[22:26],
        ))
    return bytes(out)


def _dir_entry(short_83: bytes, attr: int, first_cluster: int, size: int) -> bytes:
    return struct.pack(
        "<11sBBBHHHHHHHI",
        short_83,
        attr,
        0,
        0,
        0,
        0x599B,  # 2024-12-27
        0x599B,
        0,
        0,
        0x599B,
        first_cluster,
        size,
    )


def create_fat16_image(out_path: Path, files: Dict[str, bytes]) -> None:
    """Create an 8 MB FAT16 image containing `files` keyed by slash-separated paths."""
    img = bytearray(TOTAL_SECTORS * SECTOR_SIZE)
    # Boot sector / BPB (FAT16 superfloppy, media 0xF8).
    struct.pack_into(
        "<3s8sHBHBHHBHHHIIBBBI11s8s",
        img,
        0,
        b"\xEB\x3C\x90",
        b"MSDOS5.0",
        SECTOR_SIZE,
        SECTORS_PER_CLUSTER,
        RESERVED_SECTORS,
        NUM_FATS,
        ROOT_ENTRIES,
        TOTAL_SECTORS,
        0xF8,
        FAT_SECTORS,
        32,
        64,
        0,
        0,
        0x80,
        0,
        0x29,
        0x12345678,
        b"MODERNSD   ",
        b"FAT16   ",
    )
    img[510] = 0x55
    img[511] = 0xAA

    fat = [0] * (FAT_SECTORS * SECTOR_SIZE // 2)
    fat[0] = 0xFFF8
    fat[1] = 0xFFFF
    next_cluster = 2

    def alloc_chain(data: bytes) -> int:
        nonlocal next_cluster
        if not data:
            return 0
        n = (len(data) + CLUSTER_BYTES - 1) // CLUSTER_BYTES
        first = next_cluster
        if first + n >= len(fat) or first + n - 2 > DATA_CLUSTERS:
            raise ValueError("FAT16 test image out of space")
        for i in range(n):
            c = first + i
            fat[c] = 0xFFFF if i == n - 1 else (c + 1)
            off = (DATA_START_SECTOR + (c - 2) * SECTORS_PER_CLUSTER) * SECTOR_SIZE
            part = data[i * CLUSTER_BYTES:(i + 1) * CLUSTER_BYTES]
            img[off:off + len(part)] = part
        next_cluster += n
        return first

    # Build directory tree (name -> bytes or dict).
    root: dict = {}
    for rel, content in files.items():
        parts = [p for p in rel.strip("/").split("/") if p]
        cur = root
        for part in parts[:-1]:
            cur = cur.setdefault(part, {})
        cur[parts[-1]] = content

    def write_dir(entries_map: dict, parent_cluster: int, is_root: bool) -> int:
        raw = bytearray()
        my_cluster = 0 if is_root else next_cluster
        if not is_root:
            fat[my_cluster] = 0xFFFF
            next_cluster_inc()
            raw.extend(_dir_entry(_to_83("."), 0x10, my_cluster, 0))
            raw.extend(_dir_entry(_to_83(".."), 0x10, parent_cluster, 0))
        for idx, (name, payload) in enumerate(sorted(entries_map.items()), start=1):
            short = _make_unique_short(name, idx)
            raw.extend(_make_lfn_entries(name, short))
            if isinstance(payload, dict):
                sub_c = write_dir(payload, my_cluster, False)
                raw.extend(_dir_entry(short, 0x10, sub_c, 0))
            else:
                fc = alloc_chain(payload)
                raw.extend(_dir_entry(short, 0x20, fc, len(payload)))
        if is_root:
            root_off = (RESERVED_SECTORS + NUM_FATS * FAT_SECTORS) * SECTOR_SIZE
            img[root_off:root_off + len(raw)] = raw
            return 0
        if len(raw) > CLUSTER_BYTES:
            raise ValueError("Subdirectory exceeds one cluster")
        off = (DATA_START_SECTOR + (my_cluster - 2) * SECTORS_PER_CLUSTER) * SECTOR_SIZE
        img[off:off + len(raw)] = raw
        return my_cluster

    def next_cluster_inc() -> None:
        nonlocal next_cluster
        next_cluster += 1

    def _make_unique_short(name: str, idx: int) -> bytes:
        base = name.upper()
        if "." in base:
            stem, ext = base.rsplit(".", 1)
        else:
            stem, ext = base, ""
        stem_clean = "".join(ch for ch in stem if ch.isalnum() or ch in "_-")
        ext_clean = "".join(ch for ch in ext if ch.isalnum())[:3]
        if len(stem_clean) <= 8 and stem_clean == stem and ext_clean == ext:
            return (stem_clean.ljust(8) + ext_clean.ljust(3)).encode("ascii")
        tag = f"~{idx}"
        s = (stem_clean[:8 - len(tag)] + tag).ljust(8)
        return (s + ext_clean.ljust(3)).encode("ascii")

    write_dir(root, 0, True)

    fat_bytes = struct.pack(f"<{len(fat)}H", *fat)
    for fi in range(NUM_FATS):
        off = (RESERVED_SECTORS + fi * FAT_SECTORS) * SECTOR_SIZE
        img[off:off + len(fat_bytes)] = fat_bytes

    out_path.write_bytes(img)


def _decode_lfn_chunk(entry: bytes) -> str:
    raw = entry[1:11] + entry[14:26] + entry[28:32]
    chars = []
    for i in range(0, len(raw), 2):
        code = raw[i] | (raw[i + 1] << 8)
        if code in (0x0000, 0xFFFF):
            break
        chars.append(chr(code))
    return "".join(chars)


def read_fat16_files(img_path: Path) -> Dict[str, bytes]:
    """Read all files from a FAT16 superfloppy image into {rel_path: bytes}."""
    img = img_path.read_bytes()
    bps, spc, rsv, nfats, root_cnt = struct.unpack_from("<HBHBH", img, 11)
    fat_secs = struct.unpack_from("<H", img, 22)[0]
    root_secs = (root_cnt * 32 + bps - 1) // bps
    fat_off = rsv * bps
    data_start = rsv + nfats * fat_secs + root_secs
    cluster_sz = bps * spc

    def next_c(c: int) -> int:
        return struct.unpack_from("<H", img, fat_off + c * 2)[0]

    def read_chain(first: int, size: Optional[int] = None) -> bytes:
        if first < 2:
            return b""
        buf = bytearray()
        c = first
        seen = set()
        while 2 <= c < 0xFFF8 and c not in seen:
            seen.add(c)
            off = (data_start + (c - 2) * spc) * bps
            buf.extend(img[off:off + cluster_sz])
            c = next_c(c)
        return bytes(buf[:size]) if size is not None else bytes(buf)

    out: Dict[str, bytes] = {}

    def walk(dir_bytes: bytes, prefix: str) -> None:
        lfn_parts: List[Tuple[int, str]] = []
        for off in range(0, len(dir_bytes), 32):
            e = dir_bytes[off:off + 32]
            if len(e) < 32 or e[0] == 0x00:
                break
            if e[0] == 0xE5:
                lfn_parts.clear()
                continue
            attr = e[11]
            if attr == 0x0F:
                lfn_parts.append((e[0] & 0x1F, _decode_lfn_chunk(e)))
                continue
            if attr & 0x08:
                lfn_parts.clear()
                continue
            if lfn_parts:
                lfn_parts.sort(key=lambda t: t[0])
                name = "".join(t[1] for t in lfn_parts)
                lfn_parts.clear()
            else:
                stem = e[0:8].decode("ascii", errors="replace").rstrip()
                ext = e[8:11].decode("ascii", errors="replace").rstrip()
                name = f"{stem}.{ext}" if ext else stem
            if name in (".", ".."):
                continue
            fc = struct.unpack_from("<H", e, 26)[0]
            fsize = struct.unpack_from("<I", e, 28)[0]
            rel = f"{prefix}/{name}" if prefix else name
            if attr & 0x10:
                walk(read_chain(fc), rel)
            else:
                out[rel] = read_chain(fc, fsize)

    root_off = (rsv + nfats * fat_secs) * bps
    walk(img[root_off:root_off + root_secs * bps], "")
    return out


def _main() -> int:
    import argparse

    parser = argparse.ArgumentParser(description="Build an 8 MB FAT16 SD image for QEMU.")
    parser.add_argument("--out", required=True, help="Output image path")
    parser.add_argument(
        "entries",
        nargs="+",
        help="Files to embed as DEST_REL=SRC_PATH (e.g. Music/track1.mp3=/path/to/a.mp3)",
    )
    args = parser.parse_args()
    files: Dict[str, bytes] = {}
    for item in args.entries:
        if "=" not in item:
            parser.error(f"Expected DEST_REL=SRC_PATH, got: {item}")
        dest, src = item.split("=", 1)
        files[dest] = Path(src).read_bytes()
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    create_fat16_image(out_path, files)
    print(f"Created FAT16 SD image {out_path} ({len(files)} file(s))")
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())
