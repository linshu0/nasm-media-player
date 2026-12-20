#!/usr/bin/env python3
"""Isolated FEAT-09 pure memory M3U/M3U8 core test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat09-m3u-core"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source_path = ROOT / "src" / "m3u_core.inc"
    source = source_path.read_text(encoding="utf-8")
    for section in (".rdata", ".text"):
        require(
            re.search(rf"^section\s+{re.escape(section)}\s*$", source, re.M) is not None,
            f"missing {section} section",
        )
    require(
        re.search(r"^section\s+\.bss\s*$", source, re.M) is None,
        "memory core must not retain mutable module-global storage",
    )
    for api in ("m3u_core_parse", "m3u_core_serialize"):
        require(
            re.search(rf"^global\s+{re.escape(api)}\s*$", source, re.M) is not None,
            f"missing public symbol {api}",
        )
    require(
        re.search(r"^\s*extern\b", source, re.M | re.I) is None,
        "memory core must not declare external symbols",
    )
    instructions = "\n".join(line.split(";", 1)[0] for line in source.splitlines())
    require(
        re.search(r"\bcall\s+\[", instructions, re.I) is None,
        "memory core must not make indirect external calls",
    )
    calls = re.findall(r"\bcall\s+([A-Za-z_][A-Za-z0-9_]*)", instructions, re.I)
    require(
        bool(calls) and all(name.lower().startswith("m3u_") for name in calls),
        "memory core calls must stay within its internal helpers",
    )
    forbidden = (
        "CreateFile", "WriteFile", "ReadFile", "MessageBox", "CreateWindow",
        "GetOpenFileName", "GetSaveFileName", "mciSendString", "system(",
    )
    for name in forbidden:
        require(name not in source, f"memory core references forbidden API {name}")
    for symbol in (
        "M3U_MAX_ENTRIES", "M3U_MAX_LINE_BYTES", "M3U_MAX_DURATION_BYTES",
        "M3U_ERR_LINE_TOO_LONG", "M3U_ERR_TOO_MANY", "M3U_ERR_BAD_UTF8",
    ):
        require(symbol in source, f"missing defensive limit/error {symbol}")

    harness = (ROOT / "tools" / "test_v24_feat09_m3u_core.asm").read_text(
        encoding="utf-8"
    )
    for marker in (
        "basic_input", "unicode_input", "too_many_input", "bad_utf8_input",
        "control_input", "overlong_input", "pending_input", "serialized_b",
    ):
        require(marker in harness, f"assembly harness missing case marker {marker}")
    runner = Path(__file__).read_text(encoding="utf-8")
    require(("time." + "sleep") not in runner, "runner must not sleep or busy-poll")


def run_checked(command: list[str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
    command_text = " ".join(str(part) for part in command)
    try:
        result = subprocess.run(
            command,
            cwd=cwd,
            creationflags=subprocess.CREATE_NO_WINDOW,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="strict",
            timeout=TIMEOUT,
            check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"timeout after {TIMEOUT}s: {command_text}") from error
    require(
        result.returncode == 0,
        f"command failed ({result.returncode}): {command_text}\n"
        f"stdout: {result.stdout}\nstderr: {result.stderr}",
    )
    return result


def build_and_run() -> None:
    module_obj = WORK / "m3u_core.obj"
    harness_obj = WORK / "test_v24_feat09_m3u_core.obj"
    executable = WORK / "test_v24_feat09_m3u_core.exe"

    run_checked(
        [
            str(NASM), "-f", "win64", "-o", str(module_obj),
            str(ROOT / "src" / "m3u_core.inc"),
        ],
        cwd=WORK,
    )
    run_checked(
        [
            str(NASM), "-f", "win64", "-o", str(harness_obj),
            str(ROOT / "tools" / "test_v24_feat09_m3u_core.asm"),
        ],
        cwd=WORK,
    )
    run_checked(
        [
            str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry",
            "/machine:x64", "/nodefaultlib", f"/out:{executable}",
            str(module_obj), str(harness_obj), str(IMPORTS / "kernel32.lib"),
        ],
        cwd=WORK,
    )
    result = run_checked([str(executable)], cwd=WORK)
    require(
        result.stdout == "" and result.stderr == "",
        "isolated executable emitted unexpected output",
    )


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(
        WORK.resolve().is_relative_to(ROOT.resolve()),
        "refusing to remove a work path outside the project",
    )
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-09 M3U-core test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-09 M3U-core: PASS "
        "(buffer parse/serialize; BOM/CRLF/LF/markers/comments; UTF-8 to UTF-16LE; "
        "comma titles and roundtrip; Windows paths; NUL/control/bad UTF-8; "
        "line/count/capacity limits; export newline rejection; no-window timeout 15s; "
        "work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
