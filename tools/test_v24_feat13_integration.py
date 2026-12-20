#!/usr/bin/env python3
"""Windowless FEAT-13 integration contract and forged-clock helper test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat13-integration"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def between(text: str, start: str, end: str) -> str:
    left = text.index(start)
    return text[left:text.index(end, left)]


def check_source_contract() -> None:
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    tray = (ROOT / "src" / "tray.inc").read_text(encoding="utf-8")
    features = (ROOT / "src" / "features.inc").read_text(encoding="utf-8")

    require(re.search(r"^IMPORT GetTickCount64\s*$", main, re.M),
            "real monotonic clock import is missing")
    require(main.count('%include "sleep_timer.inc"') == 1,
            "sleep core must be included exactly once")
    require(main.count('%include "sleep_timer_integration.inc"') == 1,
            "sleep integration helper must be included exactly once")

    desired = between(main, "timer_desired_interval:", "timer_sync:")
    require("call [__imp_GetTickCount64]" in desired,
            "desired interval does not pass the real clock to the helper")
    require("call sleep_timer_interval_at_now" in desired,
            "desired interval ignores the sleep deadline")
    require("cmp edx, eax" in desired and "mov eax, edx" in desired,
            "desired interval does not choose the shorter sleep deadline")

    tick = between(main, "on_timer_tick:", "on_timer:")
    require("call [__imp_GetTickCount64]" in tick and "call sleep_timer_tick" in tick,
            "WM_TIMER path does not evaluate the core with an explicit clock")
    require("SLEEP_TIMER_ACTION_STOP_NOW" in tick and "call media_stop" in tick,
            "STOP_NOW is not wired to real stream/playback cleanup")

    timer_work = between(main, "on_timer:", "invalidate_window:")
    end_pos = timer_work.index("call sleep_timer_on_track_end")
    repeat_pos = timer_work.index("cmp dword [rel g_repeat_mode], 1")
    require(end_pos < repeat_pos,
            "natural track-end sleep decision is after repeat/next-track dispatch")
    require(".repeat_one:" in timer_work[end_pos:] and ".repeat_all:" in timer_work[end_pos:],
            "repeat branches are not covered by the early track-end decision")
    require(".sleep_timer_stop:" in timer_work and "call media_stop" in timer_work,
            "track-end stop does not use real playback cleanup")

    shutdown = between(main, "timer_shutdown:", "sleep_timer_set_seconds:")
    require("call sleep_timer_cancel" in shutdown,
            "timer shutdown does not reset sleep state")
    require(main.count("call [__imp_SetTimer]") == 1,
            "a second Timer owner was introduced")

    require("call sleep_timer_remaining_seconds" in tray,
            "tray entry cannot display remaining time")
    require("SLEEP_TIMER_MODE_TIMED" in tray and "SLEEP_TIMER_MODE_END_OF_TRACK" in tray,
            "tray status does not distinguish timed and track-end modes")
    for command in ("CMD_SLEEP_CANCEL", "CMD_SLEEP_15", "CMD_SLEEP_30",
                    "CMD_SLEEP_60", "CMD_SLEEP_TRACK_END"):
        require(tray.count(command) == 1, f"tray menu entry/order mismatch: {command}")
        require(command in features, f"command handler missing: {command}")
    require("call sleep_timer_cancel_runtime" in features,
            "cancel command does not reschedule the owner")
    require("call sleep_timer_set_seconds" in features,
            "timed commands do not arm through the real-clock helper")
    require("call sleep_timer_arm_track_end" in features,
            "track-end command is not wired")


def run_checked(command: list[str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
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
        raise AssertionError(f"timeout after {TIMEOUT}s") from error
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {' '.join(command)}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def build_probe() -> None:
    obj = WORK / "feat13-integration.obj"
    exe = WORK / "feat13-integration.exe"
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(obj), str(ROOT / "tools" / "test_v24_feat13_integration.asm"),
    ], cwd=WORK)
    run_checked([
        str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry",
        "/machine:x64", "/nodefaultlib", f"/out:{exe}", str(obj),
        str(IMPORTS / "kernel32.lib"),
    ], cwd=WORK)
    result = run_checked([str(exe)], cwd=WORK)
    require(result.stdout == "" and result.stderr == "",
            "windowless probe emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-13 integration test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_probe()
    finally:
        remove_work_tree()
    print("FEAT-13 integration: PASS (production deadline helper with forged now; "
          "<= remaining; STOP_NOW; cancel; track-end order; single Timer owner; "
          "no window, live clock, audio, or elapsed wait; work tree removed)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

