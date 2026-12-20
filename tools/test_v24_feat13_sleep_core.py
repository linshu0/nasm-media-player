#!/usr/bin/env python3
"""Isolated FEAT-13 pure sleep-timer state-machine test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat13-sleep-core"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15

APIS = (
    "g_sleep_timer_state",
    "sleep_timer_reset",
    "sleep_timer_arm_seconds",
    "sleep_timer_set_end_of_track",
    "sleep_timer_cancel",
    "sleep_timer_deadline",
    "sleep_timer_remaining_seconds",
    "sleep_timer_get_mode",
    "sleep_timer_tick",
    "sleep_timer_on_track_end",
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = (ROOT / "src" / "sleep_timer.inc").read_text(encoding="utf-8")
    for section in (".rdata", ".bss", ".text"):
        require(re.search(rf"^section\s+{re.escape(section)}\s*$", source, re.M),
                f"missing {section} section")
    for api in APIS:
        require(re.search(rf"^global\s+{re.escape(api)}\s*$", source, re.M),
                f"missing public symbol {api}")
    require(re.search(r"^g_sleep_timer_state:\s*resd\s+1\s*$", source, re.M),
            "public state must be one dword")
    require(not re.search(r"^\s*extern\b", source, re.M),
            "pure state core must not declare external symbols")
    instructions = "\n".join(line.split(";", 1)[0] for line in source.splitlines())
    require(not re.search(r"\b(?:call|syscall)\b", instructions, re.M),
            "pure state core must not make external calls")
    forbidden = (
        "GetTickCount64", "SetTimer", "CreateTimerQueue", "CreateThread",
        "CreateFile", "WriteFile", "MessageBox", "CreateWindow",
    )
    for name in forbidden:
        require(name not in source, f"pure state core references forbidden API {name}")

    harness = (ROOT / "tools" / "test_v24_feat13_sleep_core.asm").read_text(encoding="utf-8")
    for section in (".rdata", ".bss", ".text"):
        require(re.search(rf"^section\s+{re.escape(section)}\s*$", harness, re.M),
                f"test harness missing {section} section")
    require("GetTickCount64" not in harness,
            "test harness must use explicit supplied times, not a live clock")

    runner = Path(__file__).read_text(encoding="utf-8")
    require(("time." + "sleep") not in runner,
            "test must not depend on elapsed sleep time")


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
    module_obj = WORK / "sleep_timer.obj"
    harness_obj = WORK / "test_v24_feat13_sleep_core.obj"
    executable = WORK / "test_v24_feat13_sleep_core.exe"

    run_checked(
        [str(NASM), "-f", "win64", "-o", str(module_obj),
         str(ROOT / "src" / "sleep_timer.inc")],
        cwd=WORK,
    )
    run_checked(
        [str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat13_sleep_core.asm")],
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
        print("FEAT-13 sleep-core test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-13 sleep-core: PASS "
        "(NONE/bounds/overflow; ceil/rollback/exact due; one-shot STOP_NOW; "
        "cancel; EOT event-only/once; BOTH priority/consumption; explicit times; "
        "no-window timeout 15s; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
