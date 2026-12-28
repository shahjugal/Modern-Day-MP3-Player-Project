#!/usr/bin/env python3
"""Enforce layer include boundaries, PlayerSources.cmake integrity, and no-exceptions/RTTI safety."""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

RULES = [
    (
        "platform/interfaces",
        re.compile(
            r'#\s*include\s*[<"](lvgl|freertos|esp_|driver/|windows\.h|SDL|core/|presentation/|apps/|shell/)'
        ),
        "platform/interfaces must not depend on OS, LVGL, core, or presentation headers",
    ),
    (
        "core",
        re.compile(
            r'#\s*include\s*[<"](lvgl|freertos|esp_|driver/|windows\.h|SDL|presentation|workbench|apps/|shell/)'
        ),
        "core must stay platform- and UI-agnostic",
    ),
    (
        "presentation",
        re.compile(r'#\s*include\s*[<"](freertos|esp_|driver/|windows\.h|SDL)'),
        "presentation must not depend on OS, FreeRTOS, ESP-IDF, or SDL headers",
    ),
]

SOURCE_MANIFEST_RE = re.compile(
    r"set\(\s*(PLAYER_[A-Z_]+_SRCS)\s*(.*?)\s*\)", re.DOTALL
)
INCLUDE_EXTS = {".h", ".hpp", ".c", ".cc", ".cpp"}
# Explicit allowlist for platform PSRAM hook guarded strictly by #ifdef ESP_PLATFORM.
ALLOW_ESP_PLATFORM_GUARDED = {
    "platform/interfaces/include/platform/LargeBuffer.hpp": {"esp_heap_caps.h"},
}


def _track_pp_stack(line: str, stack: list[str]) -> str | None:
    stripped = line.strip()
    if stripped.startswith("#ifdef "):
        stack.append(stripped[7:].strip())
    elif stripped.startswith("#ifndef "):
        stack.append("!" + stripped[8:].strip())
    elif stripped.startswith("#if "):
        stack.append(stripped[4:].strip())
    elif stripped.startswith("#elif "):
        if stack:
            stack[-1] = stripped[6:].strip()
    elif stripped.startswith("#else"):
        if stack:
            stack[-1] = "!" + stack[-1]
    elif stripped.startswith("#endif"):
        if stack:
            stack.pop()
    else:
        return None
    return stripped


def _in_guard(stack: list[str], token: str) -> bool:
    return any(cond == token or (not cond.startswith("!") and token in cond) for cond in stack)


def check_include_boundaries() -> list[str]:
    errors: list[str] = []
    for rel_dir, pattern, message in RULES:
        base = ROOT / rel_dir
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix.lower() not in INCLUDE_EXTS or not path.is_file():
                continue
            rel = path.relative_to(ROOT).as_posix()
            allowed_headers = ALLOW_ESP_PLATFORM_GUARDED.get(rel, set())
            pp_stack: list[str] = []
            text = path.read_text(encoding="utf-8", errors="ignore")
            for idx, line in enumerate(text.splitlines(), start=1):
                if _track_pp_stack(line, pp_stack) is not None:
                    continue
                if pattern.search(line):
                    if (
                        _in_guard(pp_stack, "ESP_PLATFORM")
                        and any(f'"{h}"' in line or f"<{h}>" in line for h in allowed_headers)
                    ):
                        continue
                    errors.append(f"{rel}:{idx}: {message}: {line.strip()}")
    return errors


def check_source_manifest() -> list[str]:
    errors: list[str] = []
    manifest = ROOT / "cmake" / "PlayerSources.cmake"
    if not manifest.is_file():
        return ["cmake/PlayerSources.cmake is missing"]

    text = manifest.read_text(encoding="utf-8")
    prefix_map = {
        "PLAYER_CORE_SRCS": ROOT / "core",
        "PLAYER_PRESENTATION_MODEL_SRCS": ROOT / "presentation",
        "PLAYER_PRESENTATION_UI_SRCS": ROOT / "presentation",
    }
    seen_vars: set[str] = set()
    for match in SOURCE_MANIFEST_RE.finditer(text):
        var_name, body = match.group(1), match.group(2)
        seen_vars.add(var_name)
        base = prefix_map.get(var_name)
        if base is None:
            continue
        seen_files: set[str] = set()
        for raw_line in body.splitlines():
            item = raw_line.split("#", 1)[0].strip()
            if not item:
                continue
            if item in seen_files:
                errors.append(f"cmake/PlayerSources.cmake: duplicate entry in {var_name}: {item}")
            seen_files.add(item)
            if not (base / item).is_file():
                errors.append(
                    f"cmake/PlayerSources.cmake: missing file for {var_name}: "
                    f"{(base / item).relative_to(ROOT).as_posix()}"
                )
    for required in prefix_map:
        if required not in seen_vars:
            errors.append(f"cmake/PlayerSources.cmake: missing list {required}")
    return errors


def check_exception_rtti_guards() -> list[str]:
    errors: list[str] = []
    exc_re = re.compile(r"\b(try\s*\{|catch\s*\(|throw\s+)")
    rtti_re = re.compile(r"\b(dynamic_cast<|typeid\s*\()")
    for rel_dir in ("platform/interfaces", "core", "presentation"):
        base = ROOT / rel_dir
        for path in sorted(base.rglob("*")):
            if path.suffix.lower() not in INCLUDE_EXTS or not path.is_file():
                continue
            rel = path.relative_to(ROOT).as_posix()
            pp_stack: list[str] = []
            text = path.read_text(encoding="utf-8", errors="ignore")
            for idx, line in enumerate(text.splitlines(), start=1):
                if _track_pp_stack(line, pp_stack) is not None:
                    continue
                stripped = line.strip()
                if stripped.startswith("//") or stripped.startswith("*"):
                    continue
                if exc_re.search(stripped) and not _in_guard(pp_stack, "__cpp_exceptions"):
                    errors.append(
                        f"{rel}:{idx}: unguarded exception usage (wrap in #if defined(__cpp_exceptions)): {stripped}"
                    )
                if rtti_re.search(stripped):
                    errors.append(
                        f"{rel}:{idx}: RTTI usage disallowed under -fno-rtti: {stripped}"
                    )
    return errors


def main() -> int:
    errors = check_include_boundaries() + check_source_manifest() + check_exception_rtti_guards()
    if errors:
        print("Architecture checks FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1
    print("Architecture checks OK (include boundaries, PlayerSources.cmake, no-exceptions/no-RTTI).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
