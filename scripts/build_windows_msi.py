#!/usr/bin/env python3
"""Build a self-contained per-user Windows MSI installer for Modern Player Simulator.

Uses WiX Toolset v3 (candle.exe / light.exe) from --wix-dir, PATH, %WIX%\\bin,
or standard Program Files install locations.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import tempfile
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

NAMESPACE = uuid.UUID("a4b9c2d1-6f35-4e82-9a10-202612290001")
CRT_DLL_NAMES = ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll")


def stable_guid(tag: str) -> str:
    return str(uuid.uuid5(NAMESPACE, tag)).upper()


def safe_id(prefix: str, rel: str) -> str:
    digest = hashlib.sha1(rel.encode("utf-8")).hexdigest()[:12]
    clean = "".join(c if c.isalnum() else "_" for c in rel)[-24:]
    return f"{prefix}_{clean}_{digest}"


def parse_msi_version(raw: str) -> str:
    """Convert tags like 'v0.0.2-alpha' or '0.3.0' to WiX numeric 'M.m.p.0'."""
    match = re.search(r"(\d+)\.(\d+)(?:\.(\d+))?(?:\.(\d+))?", raw or "")
    if not match:
        return "0.3.0.0"
    parts = [int(g) if g is not None else 0 for g in match.groups()]
    parts[0] = min(parts[0], 255)
    parts[1] = min(parts[1], 255)
    parts[2] = min(parts[2], 65535)
    parts[3] = min(parts[3], 65535)
    return ".".join(str(p) for p in parts)


def find_wix_bin(explicit: Path | None) -> Path:
    candidates: list[Path] = []
    if explicit is not None:
        candidates.append(explicit)
    which_candle = shutil.which("candle.exe")
    if which_candle:
        candidates.append(Path(which_candle).parent)
    wix_env = os.environ.get("WIX")
    if wix_env:
        candidates.append(Path(wix_env) / "bin")
    for base in (r"C:\Program Files (x86)", r"C:\Program Files"):
        root = Path(base)
        if root.exists():
            for d in sorted(root.glob("WiX Toolset v3*"), reverse=True):
                candidates.append(d / "bin")
    for cand in candidates:
        if (cand / "candle.exe").is_file() and (cand / "light.exe").is_file():
            return cand
    raise FileNotFoundError(
        "WiX Toolset v3 (candle.exe / light.exe) not found. Pass --wix-dir or install WiX v3.14."
    )


def find_msvc_crt_dir() -> Path | None:
    redist_env = os.environ.get("VCToolsRedistDir")
    if redist_env:
        x64 = Path(redist_env) / "x64"
        if x64.exists():
            for crt in sorted(x64.glob("Microsoft.VC*.CRT"), reverse=True):
                if all((crt / dll).is_file() for dll in CRT_DLL_NAMES):
                    return crt
    for vs_root in (
        Path(r"C:\Program Files\Microsoft Visual Studio"),
        Path(r"C:\Program Files (x86)\Microsoft Visual Studio"),
    ):
        if not vs_root.exists():
            continue
        found = sorted(vs_root.rglob("Microsoft.VC*.CRT"), reverse=True)
        for crt in found:
            parts = {p.lower() for p in crt.parts}
            if "x64" in parts and "onecore" not in parts and all(
                (crt / dll).is_file() for dll in CRT_DLL_NAMES
            ):
                return crt
    return None


def write_default_readme(path: Path) -> None:
    path.write_text(
        "\n".join(
            [
                "Modern Player - Windows Simulator",
                "Created by Jugal Shah",
                "https://github.com/shahjugal/Modern-Day-MP3-Player-Project",
                "=========================================================",
                "",
                "Controls (focus the Modern Player window):",
                "  Up / Right / Wheel Down  : Scroll next (RotateCW)",
                "  Down / Left / Wheel Up   : Scroll previous (RotateCCW)",
                "  Enter                    : Select        (hold 600 ms: customize Home slot)",
                "  Esc / Backspace          : Back          (hold 600 ms: return Home)",
                "  Space                    : Play / Pause",
                "  [ / ]                    : Previous / Next track  (hold 600 ms: seek)",
                "  - / =                    : Volume down / up       (hold 600 ms: fast step)",
                "  P                        : Display Sleep / Wake   (hold 600 ms: Power Off/On)",
                "  F1 / F2 / F3 / F4        : Resize (320x240, 320x480, 480x320, 800x480)",
                "  F5 / F6 / F7             : Toggle microSD Inserted / Read-Only / Full",
                "  F8 / F9 / F10            : Toggle Headphones / Charging / Cycle Battery %",
                "",
                "Adding Music:",
                "  Drop .mp3 / .flac / cover.jpg / <SongName>.gif files into:",
                "    device_storage\\sdcard\\Music\\",
                "  Then run Music -> Rescan Library (or Settings -> Storage -> Rescan).",
                "",
                "Runtime Data:",
                "  Stored per-user under %LOCALAPPDATA%\\Programs\\ModernPlayer\\device_storage\\",
                "",
            ]
        ),
        encoding="utf-8",
    )


def build_wxs(stage_dir: Path, icon_path: Path, msi_version: str, wxs_path: Path) -> None:
    wix = ET.Element("Wix", {"xmlns": "http://schemas.microsoft.com/wix/2006/wi"})
    prod = ET.SubElement(
        wix,
        "Product",
        {
            "Id": "*",
            "Name": "Modern Player Simulator",
            "Language": "1033",
            "Version": msi_version,
            "Manufacturer": "Jugal Shah",
            "UpgradeCode": "7C2B9E4A-8D11-4F3C-B5A2-202612290002",
        },
    )
    ET.SubElement(
        prod,
        "Package",
        {
            "InstallerVersion": "500",
            "Compressed": "yes",
            "InstallScope": "perUser",
            "Platform": "x64",
            "Manufacturer": "Jugal Shah",
            "Description": "Modern Player Windows Simulator by Jugal Shah",
            "Comments": "https://github.com/shahjugal/Modern-Day-MP3-Player-Project",
        },
    )
    ET.SubElement(
        prod,
        "MajorUpgrade",
        {"DowngradeErrorMessage": "A newer version of Modern Player Simulator is already installed."},
    )
    ET.SubElement(prod, "MediaTemplate", {"EmbedCab": "yes", "CompressionLevel": "high"})

    ET.SubElement(prod, "Icon", {"Id": "AppIcon.ico", "SourceFile": str(icon_path)})
    ET.SubElement(prod, "Property", {"Id": "ARPPRODUCTICON", "Value": "AppIcon.ico"})
    ET.SubElement(prod, "Property", {"Id": "ARPCONTACT", "Value": "Jugal Shah"})
    ET.SubElement(
        prod,
        "Property",
        {
            "Id": "ARPURLINFOABOUT",
            "Value": "https://github.com/shahjugal/Modern-Day-MP3-Player-Project",
        },
    )
    ET.SubElement(
        prod,
        "Property",
        {
            "Id": "ARPCOMMENTS",
            "Value": "Offline portable music & workout player simulator by Jugal Shah",
        },
    )

    target_dir = ET.SubElement(prod, "Directory", {"Id": "TARGETDIR", "Name": "SourceDir"})
    local_app = ET.SubElement(target_dir, "Directory", {"Id": "LocalAppDataFolder"})
    programs = ET.SubElement(local_app, "Directory", {"Id": "ProgramsDir", "Name": "Programs"})
    install_dir = ET.SubElement(programs, "Directory", {"Id": "INSTALLFOLDER", "Name": "ModernPlayer"})

    prog_menu = ET.SubElement(target_dir, "Directory", {"Id": "ProgramMenuFolder"})
    menu_dir = ET.SubElement(
        prog_menu, "Directory", {"Id": "ApplicationProgramsFolder", "Name": "Modern Player"}
    )
    desktop_dir = ET.SubElement(target_dir, "Directory", {"Id": "DesktopFolder", "Name": "Desktop"})

    feat = ET.SubElement(
        prod, "Feature", {"Id": "MainFeature", "Title": "Modern Player Simulator", "Level": "1"}
    )

    dir_nodes: dict[Path, ET.Element] = {Path("."): install_dir}
    created_dirs: list[str] = []

    def ensure_dir(rel_dir: Path) -> ET.Element:
        if rel_dir in dir_nodes:
            return dir_nodes[rel_dir]
        parent = ensure_dir(rel_dir.parent)
        did = safe_id("D", rel_dir.as_posix())
        node = ET.SubElement(parent, "Directory", {"Id": did, "Name": rel_dir.name})
        dir_nodes[rel_dir] = node
        created_dirs.append(did)
        return node

    for fp in sorted(p for p in stage_dir.rglob("*") if p.is_file()):
        rel = fp.relative_to(stage_dir)
        dnode = ensure_dir(rel.parent)
        cid = safe_id("C", rel.as_posix())
        fid = safe_id("F", rel.as_posix())
        comp = ET.SubElement(
            dnode, "Component", {"Id": cid, "Guid": stable_guid(f"comp:{rel.as_posix()}"), "Win64": "yes"}
        )
        ET.SubElement(comp, "File", {"Id": fid, "Source": str(fp), "Name": fp.name})
        ET.SubElement(
            comp,
            "RegistryValue",
            {
                "Root": "HKCU",
                "Key": r"Software\ModernPlayer\Install",
                "Name": cid,
                "Type": "integer",
                "Value": "1",
                "KeyPath": "yes",
            },
        )
        ET.SubElement(feat, "ComponentRef", {"Id": cid})

    sc_comp = ET.SubElement(
        menu_dir, "Component", {"Id": "C_StartMenuShortcut", "Guid": stable_guid("comp:startmenu"), "Win64": "yes"}
    )
    ET.SubElement(
        sc_comp,
        "Shortcut",
        {
            "Id": "StartMenuLaunch",
            "Name": "Modern Player Simulator",
            "Description": "Modern Player Windows Simulator by Jugal Shah",
            "Target": "[INSTALLFOLDER]modern_player_sim.exe",
            "WorkingDirectory": "INSTALLFOLDER",
            "Icon": "AppIcon.ico",
        },
    )
    ET.SubElement(sc_comp, "RemoveFolder", {"Id": "RmStartMenuDir", "Directory": "ApplicationProgramsFolder", "On": "uninstall"})
    ET.SubElement(
        sc_comp,
        "RegistryValue",
        {"Root": "HKCU", "Key": r"Software\ModernPlayer\Install", "Name": "start_menu_shortcut", "Type": "integer", "Value": "1", "KeyPath": "yes"},
    )
    ET.SubElement(feat, "ComponentRef", {"Id": "C_StartMenuShortcut"})

    dt_comp = ET.SubElement(
        desktop_dir, "Component", {"Id": "C_DesktopShortcut", "Guid": stable_guid("comp:desktop"), "Win64": "yes"}
    )
    ET.SubElement(
        dt_comp,
        "Shortcut",
        {
            "Id": "DesktopLaunch",
            "Name": "Modern Player Simulator",
            "Description": "Modern Player Windows Simulator by Jugal Shah",
            "Target": "[INSTALLFOLDER]modern_player_sim.exe",
            "WorkingDirectory": "INSTALLFOLDER",
            "Icon": "AppIcon.ico",
        },
    )
    ET.SubElement(
        dt_comp,
        "RegistryValue",
        {"Root": "HKCU", "Key": r"Software\ModernPlayer\Install", "Name": "desktop_shortcut", "Type": "integer", "Value": "1", "KeyPath": "yes"},
    )
    ET.SubElement(feat, "ComponentRef", {"Id": "C_DesktopShortcut"})

    clean_comp = ET.SubElement(
        install_dir, "Component", {"Id": "C_DirCleanup", "Guid": stable_guid("comp:cleanup"), "Win64": "yes"}
    )
    for did in reversed(created_dirs):
        ET.SubElement(clean_comp, "RemoveFolder", {"Id": f"Rm_{did}", "Directory": did, "On": "uninstall"})
    ET.SubElement(clean_comp, "RemoveFolder", {"Id": "Rm_INSTALLFOLDER", "Directory": "INSTALLFOLDER", "On": "uninstall"})
    ET.SubElement(clean_comp, "RemoveFolder", {"Id": "Rm_ProgramsDir", "Directory": "ProgramsDir", "On": "uninstall"})
    ET.SubElement(
        clean_comp,
        "RegistryValue",
        {"Root": "HKCU", "Key": r"Software\ModernPlayer\Install", "Name": "installed", "Type": "integer", "Value": "1", "KeyPath": "yes"},
    )
    ET.SubElement(feat, "ComponentRef", {"Id": "C_DirCleanup"})

    ET.indent(wix, space="  ")
    ET.ElementTree(wix).write(wxs_path, encoding="utf-8", xml_declaration=True)


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe-dir", type=Path, required=True, help="Directory with modern_player_sim.exe and SDL2.dll")
    parser.add_argument("--out", type=Path, required=True, help="Output .msi path")
    parser.add_argument("--icon", type=Path, default=repo_root / "simulator" / "desktop" / "modern_player.ico")
    parser.add_argument("--version", default="0.3.0.0", help="Numeric or tag version (e.g. v0.0.2-alpha)")
    parser.add_argument("--wix-dir", type=Path, default=None, help="Directory containing candle.exe and light.exe")
    parser.add_argument("--extra-dir", type=Path, default=None, help="Optional extra folder (e.g. device_storage) to copy into install root")
    args = parser.parse_args()

    exe_path = args.exe_dir / "modern_player_sim.exe"
    sdl_path = args.exe_dir / "SDL2.dll"
    if not exe_path.is_file() or not sdl_path.is_file():
        raise FileNotFoundError(f"Expected modern_player_sim.exe and SDL2.dll in {args.exe_dir}")
    if not args.icon.is_file():
        raise FileNotFoundError(f"Icon not found: {args.icon}")

    wix_bin = find_wix_bin(args.wix_dir)
    msi_version = parse_msi_version(args.version)
    args.out.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="mp_msi_") as tmp_str:
        tmp = Path(tmp_str)
        stage = tmp / "stage"
        stage.mkdir()
        shutil.copy2(exe_path, stage / "modern_player_sim.exe")
        shutil.copy2(sdl_path, stage / "SDL2.dll")
        shutil.copy2(args.icon, stage / "modern_player.ico")
        write_default_readme(stage / "README.txt")

        crt_dir = find_msvc_crt_dir()
        if crt_dir is not None:
            for dll in CRT_DLL_NAMES:
                shutil.copy2(crt_dir / dll, stage / dll)
            print(f"Bundled MSVC CRT DLLs from: {crt_dir}")
        else:
            print("WARNING: MSVC CRT redistributable DLLs not found; skipping app-local CRT bundle.")

        if args.extra_dir is not None and args.extra_dir.exists():
            shutil.copytree(args.extra_dir, stage / args.extra_dir.name, dirs_exist_ok=True)

        wxs = tmp / "ModernPlayer.wxs"
        wixobj = tmp / "ModernPlayer.wixobj"
        build_wxs(stage, stage / "modern_player.ico", msi_version, wxs)

        subprocess.run([str(wix_bin / "candle.exe"), "-nologo", "-arch", "x64", "-out", str(wixobj), str(wxs)], check=True)
        subprocess.run([str(wix_bin / "light.exe"), "-nologo", "-sval", "-out", str(args.out), str(wixobj)], check=True)

    print(f"MSI built: {args.out} ({args.out.stat().st_size} B, version={msi_version})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
