#!/usr/bin/env python3
"""Enforce layer include boundaries, PlayerSources.cmake completeness, and no-exceptions/RTTI safety."""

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
            r'#\s*include\s*[<"](lvgl|freertos|esp_|driver/|windows\.h|SDL|presentation/|workbench/|apps/|shell/)'
        ),
        "core must stay platform- and UI-agnostic",
    ),
    (
        "presentation",
        re.compile(r'#\s*include\s*[<"](freertos|esp_|driver/|windows\.h|SDL)'),
        "presentation must not depend on OS, FreeRTOS, ESP-IDF, or SDL headers",
    ),
    (
        "presentation/shell",
        re.compile(r'#\s*include\s*[<"](apps|music|workout|settings|home|workbench)/'),
        "presentation/shell must not depend on concrete apps, Home, or workbench headers",
    ),
]

# Explicit allowlist for theme-bound system widget providers living under presentation/shell/.
SHELL_ALLOW_WORKBENCH_FILES = {
    "presentation/shell/SystemSlotProviders.hpp",
    "presentation/shell/SystemSlotProviders.cpp",
}

APP_ISOLATION_RULES = [
    ("Music", re.compile(r'#\s*include\s*[<"](workout|settings)/'), "Music app must not include Workout or Settings"),
    ("Workout", re.compile(r'#\s*include\s*[<"](music|settings)/'), "Workout app must not include Music or Settings"),
    ("Settings", re.compile(r'#\s*include\s*[<"](music|workout)/'), "Settings app must not include Music or Workout"),
]

HOST_NO_APP_ROUTE_RE = re.compile(r'#\s*include\s*[<"]workbench/workout/')

SOURCE_MANIFEST_RE = re.compile(
    r"set\(\s*(PLAYER_[A-Z_]+_SRCS)\s*(.*?)\s*\)", re.DOTALL
)
PP_DIRECTIVE_RE = re.compile(r"^\s*#\s*(ifdef|ifndef|if|elifdef|elifndef|elif|else|endif)\b(.*)$")
INCLUDE_EXTS = {".h", ".hpp", ".c", ".cc", ".cpp"}

# Explicit allowlist for platform PSRAM hook guarded strictly by #ifdef ESP_PLATFORM.
ALLOW_ESP_PLATFORM_GUARDED = {
    "platform/interfaces/include/platform/LargeBuffer.hpp": {"esp_heap_caps.h"},
}


def _strip_comments_and_strings(text: str, strip_strings: bool) -> str:
    """Strip C/C++ comments (and optionally string/char literals) while preserving line numbers."""
    out: list[str] = []
    i = 0
    n = len(text)
    in_line_comment = False
    in_block_comment = False
    in_str = False
    in_chr = False
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if in_line_comment:
            if ch == "\n":
                in_line_comment = False
                out.append("\n")
            i += 1
        elif in_block_comment:
            if ch == "*" and nxt == "/":
                in_block_comment = False
                i += 2
            else:
                if ch == "\n":
                    out.append("\n")
                i += 1
        elif in_str:
            if ch == "\\" and i + 1 < n:
                i += 2
            elif ch == '"':
                in_str = False
                out.append('"' if not strip_strings else " ")
                i += 1
            else:
                if ch == "\n":
                    out.append("\n")
                elif not strip_strings:
                    out.append(ch)
                i += 1
        elif in_chr:
            if ch == "\\" and i + 1 < n:
                i += 2
            elif ch == "'":
                in_chr = False
                out.append("'" if not strip_strings else " ")
                i += 1
            else:
                if ch == "\n":
                    out.append("\n")
                elif not strip_strings:
                    out.append(ch)
                i += 1
        else:
            if ch == "/" and nxt == "/":
                in_line_comment = True
                i += 2
            elif ch == "/" and nxt == "*":
                in_block_comment = True
                i += 2
            elif ch == '"':
                in_str = True
                if not strip_strings:
                    out.append(ch)
                i += 1
            elif ch == "'":
                in_chr = True
                if not strip_strings:
                    out.append(ch)
                i += 1
            else:
                out.append(ch)
                i += 1
    return "".join(out)


def _eval_simple_positive_guard(expr: str, token: str) -> bool:
    """Return True only when expr strictly guarantees token is defined."""
    norm = re.sub(r"\s+", " ", expr.strip())
    while norm.startswith("(") and norm.endswith(")"):
        depth = 0
        wraps = True
        for idx, ch in enumerate(norm):
            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
                if depth == 0 and idx < len(norm) - 1:
                    wraps = False
                    break
        if wraps:
            norm = norm[1:-1].strip()
        else:
            break
    # Split only top-level conjunctions; never accept || or negated forms.
    parts = [p.strip() for p in re.split(r"&&", norm)]
    for part in parts:
        p = part.strip()
        while p.startswith("(") and p.endswith(")"):
            p = p[1:-1].strip()
        if p == token or p == f"defined({token})" or p == f"defined {token}":
            return True
    return False


def _track_pp_stack(line: str, stack: list[tuple[str, bool]]) -> bool:
    """Track preprocessor frames as (expr, active_branch_negated). Returns True if directive line."""
    m = PP_DIRECTIVE_RE.match(line)
    if not m:
        return False
    kind, rest = m.group(1), m.group(2).strip()
    if kind == "ifdef":
        stack.append((f"defined({rest})", False))
    elif kind == "ifndef":
        stack.append((f"defined({rest})", True))
    elif kind == "if":
        if re.fullmatch(r"!\s*defined\s*\(\s*[A-Za-z_][A-Za-z0-9_]*\s*\)", rest):
            tok = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*\)", rest).group(1)
            stack.append((f"defined({tok})", True))
        else:
            stack.append((rest, False))
    elif kind in ("elif", "elifdef", "elifndef"):
        if stack:
            if kind == "elifdef":
                stack[-1] = (f"defined({rest})", False)
            elif kind == "elifndef":
                stack[-1] = (f"defined({rest})", True)
            else:
                stack[-1] = (rest, False)
    elif kind == "else":
        if stack:
            expr, neg = stack[-1]
            stack[-1] = (expr, not neg)
    elif kind == "endif":
        if stack:
            stack.pop()
    return True


def _in_strict_guard(stack: list[tuple[str, bool]], token: str) -> bool:
    return any((not neg) and _eval_simple_positive_guard(expr, token) for expr, neg in stack)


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
            pp_stack: list[tuple[str, bool]] = []
            cleaned = _strip_comments_and_strings(
                path.read_text(encoding="utf-8", errors="ignore"), strip_strings=False
            )
            for idx, line in enumerate(cleaned.splitlines(), start=1):
                if _track_pp_stack(line, pp_stack):
                    continue
                if pattern.search(line):
                    if (
                        _in_strict_guard(pp_stack, "ESP_PLATFORM")
                        and any(f'"{h}"' in line or f"<{h}>" in line for h in allowed_headers)
                    ):
                        continue
                    if rel in SHELL_ALLOW_WORKBENCH_FILES and rel_dir == "presentation/shell":
                        if re.search(r'#\s*include\s*[<"]workbench/', line):
                            continue
                    errors.append(f"{rel}:{idx}: {message}: {line.strip()}")
    return errors


def check_app_isolation() -> list[str]:
    errors: list[str] = []
    apps_dir = ROOT / "presentation" / "apps"
    if apps_dir.is_dir():
        for path in sorted(apps_dir.rglob("*")):
            if path.suffix.lower() not in INCLUDE_EXTS or not path.is_file():
                continue
            name = path.name
            rel = path.relative_to(ROOT).as_posix()
            cleaned = _strip_comments_and_strings(
                path.read_text(encoding="utf-8", errors="ignore"), strip_strings=False
            )
            for prefix, pattern, message in APP_ISOLATION_RULES:
                if not name.startswith(prefix):
                    continue
                for idx, line in enumerate(cleaned.splitlines(), start=1):
                    if pattern.search(line):
                        errors.append(f"{rel}:{idx}: {message}: {line.strip()}")
            if path.suffix.lower() == ".hpp" and name.endswith("AppModule.hpp"):
                for idx, line in enumerate(cleaned.splitlines(), start=1):
                    if re.search(r'#\s*include\s*[<"]workbench/', line):
                        errors.append(
                            f"{rel}:{idx}: app module header must not include workbench/ internals: {line.strip()}"
                        )

    for host_dir in ("simulator/desktop", "esp32s3/main"):
        base = ROOT / host_dir
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix.lower() not in INCLUDE_EXTS or not path.is_file():
                continue
            rel = path.relative_to(ROOT).as_posix()
            cleaned = _strip_comments_and_strings(
                path.read_text(encoding="utf-8", errors="ignore"), strip_strings=False
            )
            for idx, line in enumerate(cleaned.splitlines(), start=1):
                if HOST_NO_APP_ROUTE_RE.search(line):
                    errors.append(
                        f"{rel}:{idx}: host must delegate Workout routes to WorkoutAppModule: {line.strip()}"
                    )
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
        "PLAYER_OS_SHELL_SRCS": ROOT / "presentation",
        "PLAYER_PRESENTATION_UI_SRCS": ROOT / "presentation",
        "PLAYER_APP_MUSIC_SRCS": ROOT / "presentation",
        "PLAYER_APP_SETTINGS_SRCS": ROOT / "presentation",
        "PLAYER_APP_WORKOUT_SRCS": ROOT / "presentation",
    }
    manifest_disk_files: set[pathlib.Path] = set()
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
            full = (base / item).resolve()
            manifest_disk_files.add(full)
            if not full.is_file():
                errors.append(
                    f"cmake/PlayerSources.cmake: missing file for {var_name}: "
                    f"{(base / item).relative_to(ROOT).as_posix()}"
                )
    for required in prefix_map:
        if required not in seen_vars:
            errors.append(f"cmake/PlayerSources.cmake: missing list {required}")

    # Cross-check disk *.cpp files in core/ and presentation/ so none are silently omitted.
    for rel_dir in ("core", "presentation"):
        base = ROOT / rel_dir
        for cpp in sorted(base.rglob("*.cpp")):
            if cpp.resolve() not in manifest_disk_files:
                errors.append(
                    f"cmake/PlayerSources.cmake: orphaned .cpp not listed in manifest: "
                    f"{cpp.relative_to(ROOT).as_posix()}"
                )
    return errors


def check_exception_rtti_guards() -> list[str]:
    errors: list[str] = []
    exc_re = re.compile(r"\b(try|catch|throw)\b")
    rtti_re = re.compile(r"\b(dynamic_cast\s*<|typeid\s*\()")
    for rel_dir in ("platform/interfaces", "core", "presentation"):
        base = ROOT / rel_dir
        for path in sorted(base.rglob("*")):
            if path.suffix.lower() not in INCLUDE_EXTS or not path.is_file():
                continue
            rel = path.relative_to(ROOT).as_posix()
            pp_stack: list[tuple[str, bool]] = []
            cleaned = _strip_comments_and_strings(
                path.read_text(encoding="utf-8", errors="ignore"), strip_strings=True
            )
            for idx, line in enumerate(cleaned.splitlines(), start=1):
                if _track_pp_stack(line, pp_stack):
                    continue
                stripped = line.strip()
                if not stripped:
                    continue
                if exc_re.search(stripped) and not _in_strict_guard(pp_stack, "__cpp_exceptions"):
                    errors.append(
                        f"{rel}:{idx}: unguarded exception usage (wrap in #if defined(__cpp_exceptions)): {stripped}"
                    )
                if rtti_re.search(stripped):
                    errors.append(
                        f"{rel}:{idx}: RTTI usage disallowed under -fno-rtti: {stripped}"
                    )
    return errors


def main() -> int:
    errors = (
        check_include_boundaries()
        + check_app_isolation()
        + check_source_manifest()
        + check_exception_rtti_guards()
    )
    if errors:
        print("Architecture checks FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1
    print(
        "Architecture checks OK (include boundaries, app isolation, PlayerSources.cmake, no-exceptions/no-RTTI)."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
