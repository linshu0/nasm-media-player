#!/usr/bin/env python3
"""Isolated FEAT-05 virtual-view arithmetic test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat05-virtual-view"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15

APIS = (
    "vv_max_scroll",
    "vv_clamp_scroll",
    "vv_window_end",
    "vv_hit_test",
    "vv_row_offset",
    "vv_scroll_step",
    "vv_ensure_visible",
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = (ROOT / "src" / "virtual_view.inc").read_text(encoding="utf-8")
    for api in APIS:
        require(
            re.search(rf"^global\s+{re.escape(api)}\s*$", source, re.M) is not None,
            f"missing public symbol {api}",
        )
    require(re.search(r"^section\s+\.text\s*$", source, re.M) is not None,
            "virtual view must have a text section")
    require(re.search(r"^section\s+(?:\.data|\.bss)\s*$", source, re.M) is None,
            "virtual view must not allocate a visible-row array or mutable state")
    require(re.search(r"^\s*extern\b", source, re.M) is None,
            "pure arithmetic model must not declare external symbols")

    instructions = "\n".join(line.split(";", 1)[0] for line in source.splitlines())
    require(re.search(r"\b(?:call|syscall|loop|loope|loopne|rep|repe|repne)\b",
                      instructions, re.I) is None,
            "virtual view must stay constant-time without calls or iterations")
    require("g_visible_rows" not in source and "g_scroll_top" not in source,
            "model must not bind to production list state")
    for name in (
        "CreateFile", "ReadFile", "WriteFile", "MessageBox", "CreateWindow",
        "GetTickCount", "Sleep",
    ):
        require(name not in source, f"pure model references I/O or GUI API {name}")

    harness = (ROOT / "tools" / "test_v24_feat05_virtual_view.asm").read_text(
        encoding="utf-8"
    )
    for marker in (
        "10,000 entries x 16 visible", "First, middle and last",
        "Wheel-like steps", "Minimal selection movement",
        "Empty total and empty viewport", "Out-of-range scroll",
        "Full uint32 coordinates",
    ):
        require(marker in harness, f"assembly harness missing case marker {marker}")
    runner = Path(__file__).read_text(encoding="utf-8")
    require("time." + "sleep" not in runner, "runner must not rely on elapsed sleep")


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
            errors="replace",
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
    module_obj = WORK / "virtual_view.obj"
    harness_obj = WORK / "test_v24_feat05_virtual_view.obj"
    executable = WORK / "test_v24_feat05_virtual_view.exe"

    run_checked(
        [str(NASM), "-f", "win64", "-o", str(module_obj),
         str(ROOT / "src" / "virtual_view.inc")],
        cwd=WORK,
    )
    run_checked(
        [str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat05_virtual_view.asm")],
        cwd=WORK,
    )
    run_checked(
        [str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}",
         str(module_obj), str(harness_obj), str(IMPORTS / "kernel32.lib")],
        cwd=WORK,
    )
    result = run_checked([str(executable)], cwd=WORK)
    require(result.stdout == "" and result.stderr == "",
            "isolated executable emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-05 virtual-view test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-05 virtual-view: PASS (10000x16 start/middle/max, clicks, inverse "
        "slots, saturated steps, ensure-visible, empty/short/tail windows, uint32 "
        "overflow limits; no-window timeout 15s; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
