#!/usr/bin/env python3
"""Windowless FEAT-14 production-helper integration and persistence test."""

from __future__ import annotations

import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat14-integration"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def between(text: str, start: str, end: str) -> str:
    left = text.index(start)
    return text[left:text.index(end, left)]


def check_source_contract() -> None:
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    extras = (ROOT / "src" / "extras.inc").read_text(encoding="utf-8")
    integration = (ROOT / "src" / "history_stats_integration.inc").read_text(
        encoding="utf-8"
    )
    store = (ROOT / "src" / "history_stats_store.inc").read_text(encoding="utf-8")

    require(main.count('%include "history_stats_integration.inc"') == 1,
            "production integration include must be unique")
    for call in (
        "call history_stats_integration_init",
        "call history_stats_integration_tick",
        "call history_stats_integration_finish",
        "call history_stats_integration_shutdown",
    ):
        require(call in main, f"application lifecycle hook missing: {call}")

    destroy = between(main, ".destroy:", ".def:")
    require(destroy.index("history_stats_integration_shutdown")
            < destroy.index("timer_shutdown"),
            "statistics are not finalized before Timer teardown")
    timer = between(main, "on_timer:", "invalidate_window:")
    require("call history_stats_integration_tick" in timer,
            "real 200 ms Timer work does not sample playback statistics")
    end_decision = timer.index("call sleep_timer_on_track_end")
    first_repeat = timer.index("cmp dword [rel g_repeat_mode], 1")
    finish = timer.index("call history_stats_integration_finish", end_decision)
    require(finish < first_repeat,
            "natural track end is finalized after repeat/next dispatch")

    start = between(extras, "bass_start_current:", "bass_playback_fail:")
    play = start.index("call [rel g_pBASS_ChannelPlay]")
    begin = start.index("call history_stats_integration_begin_current")
    require(play < begin, "a session starts before the real channel starts")
    imported = between(extras, ".explicit_continue:", ".stored_path_fail:")
    imported_play = imported.index("call [rel g_pBASS_ChannelPlay]")
    imported_begin = imported.index("call history_stats_integration_begin_current")
    require(imported_play < imported_begin,
            "import-start playback does not start a statistics session")
    release = between(extras, "bass_release_stream:", "; 将解码流包装")
    require("call history_stats_integration_playing_changed" in release,
            "releasing a stream does not stop elapsed playback")
    apply = between(extras, "bass_apply_playing:", "track_selected:")
    require(apply.count("call history_stats_integration_playing_changed") >= 3,
            "pause/resume transitions do not drive the statistics session")
    failed = between(extras, "bass_playback_fail:", "bass_apply_playing:")
    require(failed.index("history_stats_integration_failed")
            < failed.index("call bass_release_stream"),
            "failed playback is not cancelled before final-time sampling")
    stop = between(extras, "media_stop:", "; ============================================================\n; 原子写文件")
    require("call history_stats_integration_finish" in stop,
            "manual stop does not finalize the session")

    filename_block = between(integration, "s_history_stats_file:", ".bss")
    for token in ("'h'", "'s'", "'_'", "'v'", "'1'", "'.'", "'d'", "'a'", "'t'"):
        require(token in filename_block,
                f"fixed history_stats_v1.dat token is missing: {token}")
    require("HISTORY_STORE_FRAME_SIZE           8232" in store,
            "store frame is not fixed at 8232 bytes")
    require("GetSystemTimeAsFileTime" in store,
            "persistent last-played timestamps are not UTC FILETIME")
    require(not re.search(r"\bMessageBox\w*\b", store + integration),
            "statistics persistence must not display dialogs")
    require("Sleep" not in store, "persistence failure must not retry with sleeps")


def run_checked(command: list[str], *, cwd: Path,
                env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    command_text = " ".join(str(part) for part in command)
    try:
        result = subprocess.run(
            command,
            cwd=cwd,
            env=env,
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


def build_probe() -> Path:
    core_obj = WORK / "history_stats.obj"
    store_obj = WORK / "history_stats_store.obj"
    harness_obj = WORK / "test_v24_feat14_integration.obj"
    executable = WORK / "test_v24_feat14_integration.exe"

    for source, obj in (
        (ROOT / "src" / "history_stats.inc", core_obj),
        (ROOT / "src" / "history_stats_store.inc", store_obj),
        (ROOT / "tools" / "test_v24_feat14_integration.asm", harness_obj),
    ):
        run_checked([
            str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
            "-o", str(obj), str(source),
        ], cwd=WORK)
    run_checked([
        str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry",
        "/machine:x64", "/nodefaultlib", f"/out:{executable}",
        str(core_obj), str(store_obj), str(harness_obj),
        str(IMPORTS / "kernel32.lib"),
    ], cwd=WORK)
    return executable


def run_mode(executable: Path, mode: str) -> None:
    env = os.environ.copy()
    env["FEAT14_MODE"] = mode
    result = run_checked([str(executable)], cwd=WORK, env=env)
    require(result.stdout == "" and result.stderr == "",
            f"windowless {mode} probe emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-14 integration test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        executable = build_probe()

        run_mode(executable, "session")
        session_frame = (WORK / "session.dat").read_bytes()
        require(len(session_frame) == 8232, "saved frame length is not 8232")
        require(struct.unpack_from("<I", session_frame, 8)[0] == 1,
                "saved frame version is not v1")

        future_frame = bytearray(session_frame)
        struct.pack_into("<I", future_frame, 8, 2)
        (WORK / "future.dat").write_bytes(future_frame)
        (WORK / "bad.dat").write_bytes(session_frame[:123])
        checksum_frame = bytearray(session_frame)
        checksum_frame[100] ^= 0x5A
        (WORK / "checksum.dat").write_bytes(checksum_frame)

        for mode, path in (
            ("future", WORK / "future.dat"),
            ("bad", WORK / "bad.dat"),
            ("k", WORK / "checksum.dat"),
        ):
            before = path.read_bytes()
            run_mode(executable, mode)
            require(path.read_bytes() == before,
                    f"rejected {mode} frame was overwritten")

        run_mode(executable, "old")
        old_before = (WORK / "old.dat").read_bytes()
        (WORK / "old.dat.tmp").mkdir()
        run_mode(executable, "x")
        require((WORK / "old.dat").read_bytes() == old_before,
                "failed atomic save changed the previous frame")
        run_mode(executable, "verify_old")

        (WORK / "clear.dat").write_bytes(future_frame)
        run_mode(executable, "clear")
        cleared = (WORK / "clear.dat").read_bytes()
        require(len(cleared) == 8232, "clear did not preserve the v1 frame size")
        require(struct.unpack_from("<I", cleared, 8)[0] == 1,
                "clear did not preserve v1")
        require(struct.unpack_from("<I", cleared, 16)[0] == 0,
                "clear did not write an empty book")

        run_mode(executable, "l")
    finally:
        remove_work_tree()

    print(
        "FEAT-14 integration: PASS (production store helpers with forged clock; "
        "threshold/pause-resume/repeat/cancel/clamp; UTC snapshot; cross-restart "
        "v1 save/load; bad/future rejection; atomic-save old-frame preservation; "
        "clear recovery; source hooks; timeout 20s; UTF-8 replace; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
