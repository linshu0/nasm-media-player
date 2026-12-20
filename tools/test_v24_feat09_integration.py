#!/usr/bin/env python3
"""FEAT-09 real-file M3U integration test; never opens a visible window."""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat09-m3u-integration"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run(command: list[str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
    try:
        result = subprocess.run(
            command, cwd=cwd, stdin=subprocess.DEVNULL, capture_output=True,
            text=True, encoding="utf-8", errors="replace", timeout=TIMEOUT,
            creationflags=subprocess.CREATE_NO_WINDOW, check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise AssertionError(f"timeout after {TIMEOUT}s: {command}") from exc
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {command}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def check_contract() -> None:
    integration = (ROOT / "src" / "m3u_feat09.inc").read_text(encoding="utf-8")
    features = (ROOT / "src" / "features.inc").read_text(encoding="utf-8")
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    for symbol in (
        "m3u_feat09_import", "m3u_feat09_export",
        "m3u_feat09_import_selected", "m3u_feat09_export_selected",
    ):
        require(symbol in integration, f"missing public API {symbol}")
    require("m3u_feat09_ui_import_ctx" in integration, "missing playlist menu import wrapper")
    require("m3u_feat09_ui_export_ctx" in integration, "missing playlist menu export wrapper")
    require("CMD_PLAYLIST_IMPORT_M3U" in features, "import command is not wired into dispatch")
    require("CMD_PLAYLIST_EXPORT_M3U" in features, "export command is not wired into dispatch")
    require("s_m3u_menu_import" in features and "s_m3u_menu_export" in features,
            "playlist context menu entries are missing")
    require("IMPORT GetSaveFileNameW" in main, "save dialog import is missing")
    require("IMPORT GetFullPathNameW" in main, "canonical path import is missing")
    for forbidden in ("CreateProcess", "ShellExecute", "WinExec", "system(", "mciSendString"):
        require(forbidden not in integration, f"integration contains forbidden API {forbidden}")


def prepare_fixture() -> None:
    cases = WORK / "cases"
    media = cases / "media"
    data = WORK / "data"
    media.mkdir(parents=True)
    data.mkdir()
    (data / "playlists.dat").write_bytes(b"MPPL" + (3).to_bytes(4, "little") + (0).to_bytes(4, "little"))
    for index in range(65):
        (media / f"t{index:02d}.wav").write_bytes(b"FEAT09 fixture " + str(index).encode("ascii"))
    (media / "outside.wav").write_bytes(b"exists but is not in the library")

    absolute_one = str((media / "t01.wav").resolve())
    basic = (
        b"\xef\xbb\xbf#EXTM3U\r\n"
        + "#EXTINF:12.50,Alpha 中文\r\n".encode("utf-8")
        + b"media\\t00.wav\r\n# a comment\n"
        + absolute_one.encode("utf-8") + b"\n"
        + b"#EXTINF:1.0,t00 duplicate\nmedia/../media/t00.wav\n"
    )
    (cases / "basic.m3u8").write_bytes(basic)
    (cases / "missing.m3u").write_bytes(b"#EXTM3U\n#EXTINF:1,missing\nmedia\\missing.wav\n")
    (cases / "unknown.m3u8").write_bytes(b"#EXTM3U\n#EXTINF:1,outside\nmedia\\outside.wav\n")
    (cases / "one63.m3u8").write_bytes(b"#EXTM3U\r\nmedia/t63.wav\r\n")
    (cases / "one64.m3u8").write_bytes(b"#EXTM3U\nmedia/t64.wav\n")
    (cases / "wrong.txt").write_bytes(b"#EXTM3U\nmedia/t00.wav\n")
    blocked = cases / "blocked.m3u8"
    blocked.mkdir()
    (blocked / "sentinel.txt").write_bytes(b"EXISTING DATA MUST SURVIVE\r\n")


FAILURE_STAGES = {
    1: "library fixture path initialization",
    11: "BOM/CRLF/LF/UTF-8/EXTINF/relative/absolute/duplicate import",
    12: "missing file transaction", 13: "unregistered library track transaction",
    14: "slot/unselected/extension validation", 15: "export write",
    16: "exported M3U8 roundtrip", 17: "existing-playlist dedupe",
    18: "63-to-64 capacity boundary", 19: "65th entry capacity rejection",
    20: "full-playlist duplicate", 21: "empty/out-of-range export",
    22: "playlist write-failure rollback", 23: "export write-failure old-file preservation",
}


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()), "refusing to remove outside project")
    shutil.rmtree(WORK)


def build_and_run() -> None:
    app_obj = WORK / "mediaplayer.obj"
    harness_obj = WORK / "harness.obj"
    executable = WORK / "feat09_integration.exe"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(app_obj),
         str(ROOT / "src" / "mediaplayer.asm")], cwd=WORK)
    run([str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat09_integration.asm")], cwd=WORK)
    libraries = [
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    ]
    run([str(LLD), "/nologo", "/subsystem:windows", "/entry:Feat09Entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}", str(app_obj),
         str(harness_obj), *[str(IMPORTS / f"{name}.lib") for name in libraries]], cwd=WORK)
    try:
        result = subprocess.run(
            [str(executable)], cwd=WORK, stdin=subprocess.DEVNULL, capture_output=True,
            text=True, encoding="utf-8", errors="replace", timeout=TIMEOUT,
            creationflags=subprocess.CREATE_NO_WINDOW, check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise AssertionError(f"integration executable timeout after {TIMEOUT}s") from exc
    require(result.stdout == "" and result.stderr == "", "no-window fixture emitted text")
    require(result.returncode == 0,
            f"integration stage {result.returncode} failed: "
            f"{FAILURE_STAGES.get(result.returncode, 'unknown stage')}")


def check_results() -> None:
    cases = WORK / "cases"
    exported = cases / "exported.m3u8"
    require(exported.is_file(), "exported M3U8 is missing")
    text = exported.read_bytes().decode("utf-8")
    require(text.startswith("#EXTM3U\r\n"), "export must be M3U8 with CRLF")
    path0 = str((cases / "media" / "t00.wav").resolve())
    path1 = str((cases / "media" / "t01.wav").resolve())
    expected = (
        f"#EXTM3U\r\n#EXTINF:7,Alpha 中文\r\n{path0}\r\n"
        f"#EXTINF:8,Song\r\n{path1}\r\n"
    )
    require(text == expected, f"unexpected exported M3U8: {text!r}")
    path_lines = [line for line in text.splitlines() if line and not line.startswith("#")]
    require(all(Path(line).is_absolute() and Path(line).exists() for line in path_lines),
            "export contains a non-absolute or missing media path")
    blocked = cases / "blocked.m3u8"
    require(blocked.is_dir() and (blocked / "sentinel.txt").read_bytes() == b"EXISTING DATA MUST SURVIVE\r\n",
            "failed export damaged existing destination data")
    playlists = (WORK / "data" / "playlists.dat").read_bytes()
    require(playlists[:4] == b"MPPL", "playlists.dat magic was damaged")
    version = int.from_bytes(playlists[4:8], "little")
    count = int.from_bytes(playlists[8:12], "little")
    tracks = int.from_bytes(playlists[660:664], "little")
    require(version == 3 and count == 1 and tracks == 0 and len(playlists) == 920,
            f"failed playlist write changed the old file: version={version}, count={count}, "
            f"tracks={tracks}, size={len(playlists)}")
    for leftover in (WORK / "data" / "playlists.dat.tmp", cases / "exported.m3u8.tmp",
                     cases / "blocked.m3u8.tmp"):
        require(not leftover.exists(), f"temporary residue was not cleaned: {leftover}")


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-09 integration test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    try:
        check_contract()
        WORK.mkdir(parents=True)
        prepare_fixture()
        build_and_run()
        check_results()
    finally:
        remove_work_tree()
    print(
        "FEAT-09 M3U integration: PASS "
        "(real temp files; BOM/CRLF/LF/UTF-8/EXTINF; relative-to-M3U and absolute paths; "
        "path/FileId lookup reuse; missing/unknown all-or-nothing; dedupe; 64 boundary; "
        "export roundtrip; atomic write failures preserve old files; no-window 20s timeout; "
        "temporary tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
