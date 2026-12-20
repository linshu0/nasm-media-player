#!/usr/bin/env python3
"""FEAT-15 windowless pure-model, persistence and failure-recovery test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat15-drag-reorder"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 20
LIBS = (
    "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
    "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32",
    "shlwapi",
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def read_source(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="strict")


def check_contract() -> None:
    model = read_source(ROOT / "src" / "drag_reorder.inc")
    for symbol in (
        "drag_reorder_start", "drag_reorder_update", "drag_reorder_commit",
        "drag_reorder_cancel", "drag_reorder_move_range",
        "drag_reorder_find_track", "drag_reorder_has_duplicate",
    ):
        require(symbol in model, f"missing model API {symbol}")
    require(not re.search(r"^\s*(?:call|extern)\b", model, re.M),
            "pure drag model must not call runtime or external services")
    for forbidden in (
        "CreateFile", "WriteFile", "MessageBox", "SetCapture", "ReleaseCapture",
        "SetTimer", "InvalidateRect",
    ):
        require(forbidden not in model, f"pure model references {forbidden}")
    require("setne dl" in model and "drag_reorder_has_duplicate" in model,
            "model must distinguish change state and queue duplicates")

    ui = read_source(ROOT / "src" / "mediaplayer.asm")
    start = ui.index("; FEAT-15 拖动排序窗口协调")
    end = ui.index("\nmouse_move:\n", start)
    drag_ui = ui[start:end]
    for token in (
        "SetCapture", "ReleaseCapture", "WM_CAPTURECHANGED",
        "drag_reorder_has_duplicate", "drag_reorder_ui_cancel",
        "drag_reorder_ui_mouse_up", "queue_save_file_no_notify",
        "playlists_save_no_notify", "g_drag_reorder_old_current",
        "g_drag_reorder_old_selected", "g_drag_reorder_old_scroll",
        "g_drag_reorder_backup", "drag_reorder_draw_overlay",
    ):
        require(token in drag_ui, f"drag UI contract missing {token}")
    for token in ("notify_save_failure", "MessageBoxW", "queue_save_file\n"):
        require(token not in drag_ui, f"drag UI must not use blocking path {token.strip()}")
    require("cmp dword [rel g_sort_mode], 0" in drag_ui
            and "cmp dword [rel g_search_len], 0" in drag_ui,
            "drag must require the unfiltered original-order view")
    require(".killfocus:\n.cancelmode:" in ui and ".capturechanged:" in ui,
            "focus/cancel/capture-loss messages must cancel the drag")
    require("r14d, VK_ESCAPE" in ui and "drag_reorder_ui_cancel" in ui,
            "Escape must cancel without changing order")

    playlists = read_source(ROOT / "src" / "playlists.inc")
    start = playlists.index("playlists_save_no_notify:")
    end = playlists.index("playlists_flush:", start)
    helper = playlists[start:end]
    require("playlists_flush" in helper and "playlist_identity_save" in helper,
            "playlist drag save must update both disk files")
    require("MessageBox" not in helper and "notify_save_failure" not in helper,
            "playlist drag save helper must be non-modal")


def run(command: list[Path | str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
    text = " ".join(str(part) for part in command)
    try:
        result = subprocess.run(
            [str(part) for part in command],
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
        raise AssertionError(f"timeout after {TIMEOUT}s: {text}") from error
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {text}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def link(output: Path, objects: list[Path], *, console: bool, entry: str) -> None:
    command: list[Path | str] = [
        LLD, "/nologo", f"/subsystem:{'console' if console else 'windows'}",
        f"/entry:{entry}", "/machine:x64", "/nodefaultlib",
        f"/out:{output}", *objects,
        *(IMPORTS / f"{name}.lib" for name in ("kernel32",) if console),
    ]
    if not console:
        command.extend(IMPORTS / f"{name}.lib" for name in LIBS)
    run(command, cwd=WORK)


def test_pure_model() -> None:
    model_obj = WORK / "drag_model.obj"
    harness_obj = WORK / "drag_pure.obj"
    executable = WORK / "drag_pure.exe"
    run([NASM, "-f", "win64", "-o", model_obj,
         ROOT / "src" / "drag_reorder.inc"], cwd=WORK)
    run([NASM, "-f", "win64", "-o", harness_obj,
         ROOT / "tools" / "test_v24_feat15_drag_reorder.asm"], cwd=WORK)
    link(executable, [model_obj, harness_obj], console=True, entry="Entry")
    result = run([executable], cwd=WORK)
    require(result.stdout == "" and result.stderr == "",
            "pure model emitted unexpected output")


def test_integration() -> None:
    harness_obj = WORK / "drag_integration.obj"
    executable = WORK / "drag_integration.exe"
    fixture = WORK / "fixture"
    fixture.mkdir()
    run([NASM, "-f", "win64", "-I", ROOT / "src", "-o", harness_obj,
         ROOT / "tools" / "test_v24_feat15_integration.asm"], cwd=WORK)
    link(executable, [harness_obj], console=False, entry="feat15_integration_entry")
    result = run([executable, fixture], cwd=fixture)
    require(result.stdout == "" and result.stderr == "",
            "integration fixture emitted unexpected output")
    require((fixture / "queue.dat").is_file()
            and (fixture / "playlists.dat").is_file(),
            "integration fixture did not create both persistence files")
    require(not list(fixture.rglob("*.tmp")),
            "integration fixture left temporary save files")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove work outside project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-15 drag test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    try:
        check_contract()
        WORK.mkdir(parents=True)
        test_pure_model()
        test_integration()
    finally:
        remove_work_tree()
    print(
        "FEAT-15 drag-reorder: PASS "
        "(pure boundaries/duplicates/current-ID projection + real temp "
        "queue/playlist save-load + failure rollback; timeout 20s; UTF-8 "
        "capture; no visible window; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
