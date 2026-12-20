#!/usr/bin/env python3
"""Windowless FEAT-07 decision-helper and production-wiring tests."""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat07-skip"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def run(args: list[str | Path], cwd: Path) -> subprocess.CompletedProcess[str]:
    try:
        return subprocess.run(
            [str(x) for x in args],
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
        raise AssertionError(f"timeout after {TIMEOUT}s: {args}") from error


def checked(args: list[str | Path], cwd: Path) -> subprocess.CompletedProcess[str]:
    result = run(args, cwd)
    require(
        result.returncode == 0,
        f"command failed ({result.returncode}): {args}\n"
        f"stdout: {result.stdout}\nstderr: {result.stderr}",
    )
    return result


def between(text: str, start: str, end: str) -> str:
    left = text.index(start)
    return text[left:text.index(end, left)]


def check_model() -> None:
    model = (ROOT / "src" / "feat07_skip.inc").read_text(encoding="utf-8")
    for forbidden in (
        "CreateFile", "ReadFile", "WriteFile", "MessageBox", "SetTimer", "KillTimer",
        "history_record_current", "g_tracks", "g_pBASS", "g_current", "g_queue",
    ):
        require(forbidden not in model, f"pure helper unexpectedly references {forbidden}")
    require("extern " not in model, "pure helper must not import runtime services")
    require("call " not in model, "pure helper must remain a leaf-only decision module")

    obj = WORK / "feat07-model.obj"
    exe = WORK / "feat07-model.exe"
    checked([
        NASM, "-f", "win64", "-I", ROOT / "src", "-o", obj,
        ROOT / "tools" / "test_v24_feat07_model.asm",
    ], WORK)
    checked([
        LLD, "/nologo", "/subsystem:console", "/entry:Entry", "/machine:x64",
        "/nodefaultlib", f"/out:{exe}", obj, IMPORTS / "kernel32.lib",
    ], WORK)
    result = checked([exe], WORK)
    require(result.stdout == "" and result.stderr == "", "model emitted output")


def check_production_wiring() -> None:
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    extras = (ROOT / "src" / "extras.inc").read_text(encoding="utf-8")
    features = (ROOT / "src" / "features.inc").read_text(encoding="utf-8")
    integration = (ROOT / "src" / "feat07_integration.inc").read_text(encoding="utf-8")
    helper = (ROOT / "src" / "feat07_skip.inc").read_text(encoding="utf-8")

    require(main.count('%include "feat07_skip.inc"') == 1, "decision helper include count")
    require(main.count('%include "feat07_integration.inc"') == 1,
            "production integration include count")

    cycle = between(extras, "bass_start_current_cycle:", "bass_playback_fail:")
    success = cycle.index("call [rel g_pBASS_ChannelPlay]")
    success = cycle.index("call feat07_skip_mark_success", success)
    history = cycle.index("call history_record_current")
    require(success < history,
            "history is written before the real ChannelPlay success signal")
    require("call bass_playback_fail" in cycle,
            "the decision loop lacks the real failure rollback")
    require("call feat07_skip_note_failure" in cycle
            and "call feat07_skip_choose_next" in cycle,
            "production loop does not use the bounded decision helper")
    require("cmp dword [rel g_repeat_mode]" not in cycle,
            "production loop duplicates repeat-mode decisions instead of the helper")

    recover = between(extras, "bass_apply_playing:", "track_selected:")
    require(recover.count("call feat07_integration_recover") == 1,
            "resume-time ChannelPlay failure is not wired to recovery")
    imported = between(extras, "import_audio_path:", "parse_cmdline_import:")
    require("call feat07_integration_recover" in imported,
            "explicit import ChannelPlay failure is not wired to recovery")

    toggle = between(main, "toggle_play_sim:", "timer_smtc_pending:")
    require("call history_record_current" not in toggle,
            "Play command writes history before attempting the stream")

    timer = between(main, "on_timer:", "invalidate_window:")
    require("call bass_start_current_automatic" in timer,
            "natural repeat-one restart is not marked automatic")
    require("g_bass_start_auto_request" in timer,
            "natural repeat-all advance is not marked automatic")
    player_start = main.index("draw_player_bar:")
    require("call feat07_skip_status_text" in main[player_start:player_start + 8000],
            "recovery summary is not rendered as a non-modal in-app status")

    require("g_queue_order" in integration and "g_view_order" in integration,
            "candidate snapshot does not distinguish queue and existing view order")
    require("g_ab_" not in integration and "g_ab_" not in helper,
            "A-B range state should remain scoped to the original track")
    for forbidden in ("MessageBox", "history_record_current", "CreateFile", "WriteFile"):
        require(forbidden not in integration and forbidden not in helper,
                f"failure recovery unexpectedly references {forbidden}")

    require('bass_fn_errorget' in extras and "BASS_ErrorGetCode" in extras,
            "real BASS error code is not captured for per-track diagnostics")
    require("file_state_refresh_slot" in between(extras, "bass_playback_error_code:", "bass_start_current_cycle:"),
            "missing file is not separated from other open failures")

def main() -> int:
    if sys.platform != "win32":
        return 2
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "unsafe work path")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        check_model()
        check_production_wiring()
    finally:
        shutil.rmtree(WORK)
    print("FEAT-07 playback-failure skip: PASS (pure model + static production wiring; no window/audio)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
