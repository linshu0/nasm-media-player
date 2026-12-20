#!/usr/bin/env python3
"""Isolated FEAT-14 history-statistics core and static-contract test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat14-stats-core"
NASM = Path(r'<NASM_EXE>')
LLD = Path(r'<LLVM_BIN>/lld-link.exe')
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15

APIS = (
    "history_stats_reset",
    "history_stats_record_start",
    "history_stats_record_abort",
    "history_stats_record_commit",
    "history_stats_clear_all",
    "history_stats_required_ms",
    "history_stats_total_plays",
    "history_stats_play_count",
    "history_stats_track_total_ms",
    "history_stats_last_played",
    "history_stats_recent_count",
    "history_stats_most_played",
    "history_stats_checksum",
    "history_stats_save",
    "history_stats_load",
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = (ROOT / "src" / "history_stats.inc").read_text(
        encoding="utf-8", errors="strict"
    )
    require("bits 64" in source and "default rel" in source,
            "module must be a relative-addressed Windows x64 NASM source")
    require(re.search(r"^section\s+\.bss\s*$", source, re.M),
            "module missing .bss section")
    require(re.search(r"^section\s+\.text\s*$", source, re.M),
            "module missing .text section")
    for api in APIS:
        require(re.search(rf"^global\s+{re.escape(api)}\s*$", source, re.M),
                f"missing public symbol {api}")
    require(re.search(r"^\s*%define\s+HISTORY_STATS_CAPACITY\s+256\s*$",
                      source, re.M), "capacity must be fixed at 256")
    require(re.search(r"^\s*%define\s+HISTORY_STATS_BUFFER_SIZE\s+8232\s*$",
                      source, re.M), "v1 frame must be fixed at 8232 bytes")
    require(re.search(r"^\s*%define\s+HISTORY_STATS_VERSION\s+1\s*$",
                      source, re.M), "serialized model version must be 1")
    require(not re.search(r"^\s*extern\b", source, re.M),
            "pure core must not declare external symbols")
    require(not re.search(r"^\s*call\b", source, re.M),
            "pure core must not call external or runtime services")

    forbidden = (
        "GetTickCount", "GetTickCount64", "timeGetTime", "QueryPerformance",
        "CreateFile", "ReadFile", "WriteFile", "SetTimer", "CreateWindow",
        "MessageBox", "SendMessage", "CreateThread", "WaitFor",
    )
    for name in forbidden:
        require(name not in source, f"pure core references forbidden API {name}")

    harness = (ROOT / "tools" / "test_v24_feat14_stats_core.asm").read_text(
        encoding="utf-8", errors="strict"
    )
    for required_text in (
        "history_stats_record_commit", "history_stats_save", "history_stats_load",
        "EXPECT_EAX -4", "EXPECT_EAX -3", "EXPECT_EAX -1",
    ):
        require(required_text in harness, f"harness missing {required_text}")
    require("GetTickCount" not in harness and "timeGetTime" not in harness,
            "test harness must use explicit caller-supplied time")
    require(not re.search(r"\b(?:CreateFile|WriteFile|MessageBox)\b", harness),
            "test harness must not use file or UI APIs")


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
        raise AssertionError(
            f"timeout after {TIMEOUT}s: {command_text}"
        ) from error
    require(
        result.returncode == 0,
        f"command failed ({result.returncode}): {command_text}\n"
        f"stdout: {result.stdout}\nstderr: {result.stderr}",
    )
    return result


def build_and_run() -> None:
    module_obj = WORK / "history_stats.obj"
    harness_obj = WORK / "test_v24_feat14_stats_core.obj"
    executable = WORK / "test_v24_feat14_stats_core.exe"

    run_checked(
        [str(NASM), "-f", "win64", "-o", str(module_obj),
         str(ROOT / "src" / "history_stats.inc")],
        cwd=WORK,
    )
    run_checked(
        [str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat14_stats_core.asm")],
        cwd=WORK,
    )
    run_checked(
        [str(LLD), "/nologo", "/subsystem:console", "/entry:Entry",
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
        print("FEAT-14 stats-core test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-14 stats-core: PASS "
        "(threshold/once/multi-track/query/ranking/windows/v1 round-trip/"
        "bad-frame atomic rejection/clear token/capacity; timeout 15s; "
        "UTF-8 capture; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
