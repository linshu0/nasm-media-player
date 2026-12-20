#!/usr/bin/env python3
"""Windowless FEAT-06 cooperative import-task and cancellation tests."""

from __future__ import annotations

import shutil
import subprocess
import sys
import wave
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat06-import-cancel"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 25
LIBS = (
    "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
    "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
)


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
    model = (ROOT / "src" / "import_task.inc").read_text(encoding="utf-8")
    for forbidden in (
        "CreateThread", "CreateTimerQueue", "SetTimer", "MessageBox", "CreateFile",
        "WriteFile", "g_tracks", "g_pBASS", "identity_runtime", "save_library",
    ):
        require(forbidden not in model, f"pure task model references {forbidden}")
    code = "\n".join(line.split(";", 1)[0] for line in model.splitlines())
    require("extern " not in code and "call " not in code,
            "pure task model must not import or call runtime services")

    obj = WORK / "model.obj"
    exe = WORK / "model.exe"
    checked([
        NASM, "-f", "win64", "-I", ROOT / "src", "-o", obj,
        ROOT / "tools" / "test_v24_feat06_model.asm",
    ], WORK)
    checked([
        LLD, "/nologo", "/subsystem:console", "/entry:Entry", "/machine:x64",
        "/nodefaultlib", f"/out:{exe}", obj, IMPORTS / "kernel32.lib",
    ], WORK)
    result = checked([exe], WORK)
    require(result.stdout == "" and result.stderr == "", "model emitted output")


def check_wiring() -> None:
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    extras = (ROOT / "src" / "extras.inc").read_text(encoding="utf-8")
    folder = (ROOT / "src" / "folder.inc").read_text(encoding="utf-8")
    library = (ROOT / "src" / "library.inc").read_text(encoding="utf-8")
    debug = (ROOT / "src" / "debug.inc").read_text(encoding="utf-8")
    ui = (ROOT / "src" / "import_progress_ui.inc").read_text(encoding="utf-8")

    require(main.count('%include "import_task.inc"') == 1,
            "import task model must be included exactly once")
    require(main.count('%include "import_progress_ui.inc"') == 1,
            "import progress UI must be included exactly once")
    for source in (main, extras, folder, library):
        for forbidden in ("CreateThread", "CreateTimerQueue", "RegisterWaitForSingleObject"):
            require(forbidden not in source, f"synchronous import path introduced {forbidden}")

    ui_code = "\n".join(line.split(";", 1)[0] for line in ui.splitlines())
    for forbidden in (
        "GetMessageW", "TranslateMessage", "DispatchMessageW",
        "PostMessageW", "SendMessageW", "SetTimer", "CreateThread",
        "CreateTimerQueue", "RegisterWaitForSingleObject", "MessageBoxW",
        "call import_audio_path", "call save_library", "call media_stop",
        "call ExitProcess",
    ):
        require(forbidden not in ui_code,
                f"progress UI must not pump/reenter an unrelated action through {forbidden}")
    poll = between(ui, "import_progress_ui_poll_cancel:",
                   "; 每次真正绘制时从任务快照生成文本")
    require("WM_KEYDOWN" in poll and "PM_NOREMOVE" in poll and "PM_REMOVE" in poll
            and "VK_ESCAPE" in poll and "GetAsyncKeyState" in poll
            and "call import_task_request_cancel" in poll,
            "file-boundary message/physical Esc polling must request only cooperative cancellation")
    require(poll.index("call [__imp_PeekMessageW]") < poll.index("call import_task_request_cancel")
            and "call [__imp_TranslateMessage]" not in poll
            and "call [__imp_DispatchMessageW]" not in poll,
            "queued Esc inspection must not dispatch reentrant window messages")
    require("call import_progress_ui_refresh" in poll,
            "accepted Esc request must become visible immediately")
    refresh = between(ui, "import_progress_ui_refresh:",
                      "import_progress_ui_poll_cancel:")
    require("call invalidate_rect" in refresh and "__imp_UpdateWindow" in refresh,
            "progress updates must use an explicit local invalidate + UpdateWindow")
    draw = ui[ui.index("import_progress_ui_draw:"):]
    require(draw.index("call import_task_snapshot") < draw.index("call fill_rect")
            and "0x626B" in ui and "0x5BFC" in ui and "0x8DF3" in ui
            and "0x5931" in ui and "0x53D6" in ui,
            "paint-time overlay must derive visible scan/import/skip/fail/cancel text from the snapshot")
    for anchor in ("import_progress_ui_begin:", "import_progress_ui_end:"):
        require(anchor in ui, f"missing lifecycle hook {anchor}")
    require("mov dword [rel g_import_progress_ui_visible], 1" in ui
            and "mov dword [rel g_import_progress_ui_visible], 0" in ui,
            "progress lifecycle must switch the temporary artist-row overlay off")

    wrapper = between(extras, "import_batch_audio_path:", "; rcx = HDROP")
    calls = (
        wrapper.index("call import_progress_ui_poll_cancel"),
        wrapper.index("call import_task_should_cancel"),
        wrapper.index("call import_task_begin_file"),
        wrapper.index("call import_task_record_scanned"),
        wrapper.index("call import_audio_path"),
    )
    require(calls == tuple(sorted(calls)), "file wrapper calls are out of boundary order")
    require(wrapper.index("call import_task_record_imported")
            > wrapper.index("call import_audio_path")
            and "call import_task_record_skipped" in wrapper
            and "call import_task_record_failed" in wrapper
            and wrapper.count("call import_progress_ui_refresh") == 1,
            "duplicate/failure classifications are not both recorded")
    require("save_library" not in wrapper and "identity_runtime_flush" not in wrapper,
            "per-file import introduced an extra batch save")

    recursive = between(folder, "folder_import_recursive:", "; rcx=文件夹路径；开始静默批量导入")
    recursive_loop = between(recursive, ".loop:", ".file:")
    require(recursive_loop.index("call import_progress_ui_poll_cancel")
            < recursive_loop.index("call import_task_should_cancel"),
            "recursive Esc polling must precede the cooperative task check")
    require(recursive.index("call import_task_should_cancel") < recursive.index("FindFirstFileW"),
            "recursive entry does not poll cancellation before opening the directory")
    require("call import_task_should_cancel" in recursive[recursive.index(".loop:"):recursive.index(".file:")],
            "recursive loop lacks a file-boundary cancellation poll")
    require("call import_batch_audio_path" in recursive,
            "recursive audio files bypass the tracked file wrapper")

    drag = between(extras, "handle_dropfiles:", "identity_capacity_feedback_show_import:")
    require("call import_task_reset" in drag and "call import_progress_ui_begin" in drag
            and "call import_progress_ui_poll_cancel" in drag and "call import_task_should_cancel" in drag
            and "call import_batch_audio_path" in drag,
            "drag/drop batch is not wired to reset, boundary checks and tracking")
    require(drag.index("call import_task_reset") < drag.index("call import_progress_ui_begin")
            < drag.index("call import_progress_ui_poll_cancel"),
            "drag/drop progress starts before its first file boundary")
    multi = between(library, "process_import_selection:", "identity_capacity_feedback_record_batch:")
    require("call import_task_reset" in multi and "call import_progress_ui_begin" in multi
            and "call import_progress_ui_poll_cancel" in multi and "call import_task_should_cancel" in multi
            and "call import_batch_audio_path" in multi,
            "multi-selection batch is not wired to cooperative task state")
    require(multi.index("call import_task_reset") < multi.index("call import_progress_ui_begin")
            < multi.index("call import_progress_ui_poll_cancel"),
            "multi-selection progress starts before its first file boundary")
    cmd = between(extras, "parse_cmdline_import:", "mouse_wheel:")
    require("call import_task_reset" in cmd and "call import_progress_ui_begin" in cmd
            and "call import_progress_ui_poll_cancel" in cmd and "call import_task_should_cancel" in cmd
            and "call import_batch_audio_path" in cmd,
            "multi-argument command-line batch is not wired to cooperative task state")
    require(cmd.index("call import_task_reset") < cmd.index("call import_progress_ui_begin")
            < cmd.index("call import_progress_ui_poll_cancel"),
            "command-line progress starts before its first file boundary")
    start = between(folder, "folder_import_start:", "open_folder_dialog:")
    require(start.index("call import_task_reset") < start.index("call folder_import_recursive"),
            "folder start resets task state too late")
    require(start.index("call import_task_reset") < start.index("call import_progress_ui_begin")
            < start.index("call folder_import_recursive"),
            "folder progress starts only after traversal work")

    finish = between(library, "finish_batch_import:", "; rcx, rdx = UTF-16 路径")
    require(finish.count("call import_task_finish") == 1,
            "batch tail must finalize the task summary exactly once")
    require(finish.index("call save_library") < finish.index("call import_task_finish"),
            "task summary finalized before the existing single library save")
    require(finish.count("call save_library") == 1,
            "batch tail changed the existing one-save contract")
    require(finish.count("mov dword [rel g_import_silent], 0") == 1,
            "batch tail no longer restores g_import_silent exactly once")
    require(finish.index("call import_progress_ui_end")
            < finish.index("call save_library") < finish.index("call import_task_finish"),
            "batch tail must remove the overlay before save/messages and finalize state afterward")

    paint = between(main, "paint_root:", "; 标题栏区域")
    require("call import_progress_ui_draw" in paint
            and paint.index("call import_progress_ui_draw") < paint.index("call [__imp_BitBlt]"),
            "temporary import text must be drawn before the back buffer is copied")

    for offset in (452, 456, 460, 464, 468, 472, 476, 480):
        require(f"[rdx+{offset}]" in debug,
                f"hidden state export lacks import task dword {offset}")
    for source in (extras, folder, library):
        require("import_task_request_cancel" not in source,
                "only the guarded progress UI helper may request user cancellation")


def write_tiny_wavs(directory: Path) -> None:
    for number in range(1, 5):
        with wave.open(str(directory / f"track{number}.wav"), "wb") as output:
            output.setparams((1, 1, 8000, 0, "NONE", ""))
            output.writeframes(b"\x00\x00" * 80)


def check_integration() -> None:
    fixture = WORK / "fixture"
    fixture.mkdir()
    write_tiny_wavs(fixture)
    obj = WORK / "integration.obj"
    exe = WORK / "integration.exe"
    checked([
        NASM, "-f", "win64", "-I", ROOT / "src", "-o", obj,
        ROOT / "tools" / "test_v24_feat06_integration.asm",
    ], WORK)
    checked([
        LLD, "/nologo", "/subsystem:windows", "/entry:feat06_integration_entry",
        "/machine:x64", "/nodefaultlib", f"/out:{exe}", obj,
        *(IMPORTS / f"{name}.lib" for name in LIBS),
    ], WORK)
    result = run([exe, fixture], WORK)
    require(result.returncode == 0,
            f"integration failed ({result.returncode}); first check is the exit code")
    require(result.stdout == "" and result.stderr == "", "integration emitted output")

    library_file = fixture / "library.dat"
    require(library_file.is_file(), "batch tail did not persist the surviving track")
    lines = library_file.read_bytes().decode("utf-16").splitlines()
    require(len(lines) == 1, f"cancel kept {len(lines)} tracks instead of one committed track")
    saved = Path(lines[0]).resolve()
    require(saved.parent == fixture.resolve() and saved.is_file()
            and saved.name in {f"track{i}.wav" for i in range(1, 5)},
            "persisted track is not the first real temporary WAV that committed")
    require((fixture / "track_ids_v1.dat").is_file(), "identity batch was not flushed")
    require(not list(fixture.glob("*.tmp")), "atomic save left a temporary file")


def main() -> int:
    if sys.platform != "win32":
        return 2
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "unsafe work path")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        check_model()
        check_wiring()
        check_integration()
    finally:
        shutil.rmtree(WORK)
    print(
        "FEAT-06 cooperative import task: PASS "
        "(pure state + static wiring + real temp cancel import; no window)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
