#!/usr/bin/env python3
"""FEAT-10 keyboard base slice: no-window assertions and isolated ui_probe sandbox."""

from __future__ import annotations

import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat10-keyboard"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
RC = Path(r"<LLVM_BIN>/llvm-rc.exe")
IMPORTS = ROOT / "build" / "imports"
LIBS = ("kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32", "comdlg32",
        "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi")
TIMEOUT = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run(command: list[str], *, cwd: Path = WORK) -> subprocess.CompletedProcess[str]:
    command_text = " ".join(str(part) for part in command)
    try:
        result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                encoding="utf-8", errors="replace", timeout=TIMEOUT, check=False)
    except subprocess.TimeoutExpired as error:
        stdout = error.stdout.decode("utf-8", "replace") if isinstance(error.stdout, bytes) else error.stdout
        stderr = error.stderr.decode("utf-8", "replace") if isinstance(error.stderr, bytes) else error.stderr
        raise AssertionError(f"timeout after {TIMEOUT}s: {command_text}\nstdout: {stdout}\nstderr: {stderr}") from error
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {command_text}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def remove_work_tree() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
        shutil.rmtree(WORK)


def run_no_window_checks() -> None:
    unit = WORK / "unit"
    unit.mkdir()
    product = unit / "mediaplayer_under_test.asm"
    exports = (
        "global main_keydown\n"
        "global g_view_count, g_view_order, g_track_count, g_selected, g_current\n"
        "global g_playing, g_scroll_top, g_visible_rows, g_multi_select, g_checked_tracks\n"
        "global g_search_active\n"
    )
    product.write_text(exports + (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8"),
                       encoding="utf-8")
    product_obj = unit / "product.obj"
    harness_obj = unit / "harness.obj"
    executable = unit / "feat10_no_window.exe"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(product_obj), str(product)])
    run([str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat10_keyboard_unit.asm")])
    run([str(LLD), "/nologo", "/subsystem:console", "/entry:feat10_no_window_entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}", str(harness_obj), str(product_obj),
         *[str(IMPORTS / f"{name}.lib") for name in LIBS]])
    run([str(executable)])


def write_wav(path: Path) -> None:
    # 20 seconds keeps the queued playback stable throughout the synthetic probes.
    samples = b"\x00\x00" * 220500
    header = b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt " + struct.pack(
        "<IHHIIHH", 16, 1, 1, 11025, 22050, 2, 16
    ) + b"data" + struct.pack("<I", len(samples))
    path.write_bytes(header + samples)


def build_sandbox(sandbox: Path) -> Path:
    obj = WORK / "mediaplayer.obj"
    resource = WORK / "app.res"
    exe = sandbox / "MediaPlayer.exe"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(obj),
         str(ROOT / "src" / "mediaplayer.asm")])
    run([str(RC), "/FO", str(resource), "app.rc"], cwd=ROOT / "res")
    run([str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry", "/machine:x64",
         "/nodefaultlib", f"/out:{exe}", str(obj), str(resource),
         *[str(IMPORTS / f"{name}.lib") for name in LIBS]])
    for item in (ROOT / "dist").iterdir():
        if item.suffix.lower() == ".dll":
            shutil.copy2(item, sandbox / item.name)
    shutil.copytree(ROOT / "dist" / "assets", sandbox / "assets")
    return exe


def parse_states(output: str) -> list[dict[str, int]]:
    states = []
    for line in output.splitlines():
        if line.startswith("state "):
            states.append({name: int(value) for name, value in re.findall(r"\b(\w+)=(-?\d+)", line)})
    return states


def run_ui(exe: Path, actions: str, *, folder: Path | None = None) -> tuple[str, list[dict[str, int]]]:
    command = [sys.executable, str(ROOT / "tools" / "ui_probe.py"), "--exe", str(exe), "--launch"]
    if folder is not None:
        command += ["--arg", str(folder)]
    command += ["--actions", actions]
    result = run(command)
    require("launched process exit: 0" in result.stdout,
            f"ui_probe app did not exit cleanly:\n{result.stdout}\n{result.stderr}")
    return result.stdout, parse_states(result.stdout)


def cleanup_sandbox_processes(exe: Path) -> None:
    script = (
        "$p=$env:FEAT10_SANDBOX_EXE; "
        "Get-CimInstance Win32_Process -Filter \"Name = 'MediaPlayer.exe'\" | "
        "Where-Object { $_.ExecutablePath -and ($_.ExecutablePath -ieq $p) } | "
        "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"
    )
    try:
        subprocess.run(["powershell", "-NoProfile", "-Command", script],
                       env={**__import__("os").environ, "FEAT10_SANDBOX_EXE": str(exe)},
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8", errors="replace",
                       timeout=15, check=False)
    except subprocess.TimeoutExpired:
        pass


def assert_main_keyboard_states(states: list[dict[str, int]]) -> None:
    require(len(states) == 11, f"expected 11 main keyboard states, got {len(states)}")
    initial, paused, resumed, down, paused_after_down, entered, paused_after_enter, bottom, bottom_again, top, top_again = states
    require(all(state["track_count"] == 18 and state["view_count"] == 18 for state in states),
            f"fixture count mismatch: {states}")
    require((initial["selected"], initial["current"], initial["playing"]) == (0, 0, 1),
            f"unexpected initial playback state: {initial}")
    require((paused["selected"], paused["current"], paused["playing"]) == (0, 0, 0),
            f"Space did not pause: {paused}")
    require((resumed["selected"], resumed["current"], resumed["playing"]) == (0, 0, 1),
            f"Space did not resume: {resumed}")
    require(down["selected"] != 0 and down["current"] == 0 and down["playing"] == 1,
            f"Down changed playback/carried selection incorrectly: {down}")
    require(paused_after_down["selected"] == down["selected"]
            and (paused_after_down["current"], paused_after_down["playing"]) == (0, 0),
            f"Space changed selection or paused the wrong track: {paused_after_down}")
    require((entered["current"], entered["playing"], entered["selected"])
            == (down["selected"], 1, down["selected"]),
            f"Enter did not play selected: {entered}")
    require((paused_after_enter["current"], paused_after_enter["playing"])
            == (entered["current"], 0), f"Space did not pause entered track: {paused_after_enter}")
    require(bottom["selected"] == 17 and bottom["scroll"] > 0,
            f"Down did not reach/scroll to list bottom: {bottom}")
    require((bottom_again["selected"], bottom_again["scroll"])
            == (bottom["selected"], bottom["scroll"]), "Down wrapped or scrolled past bottom")
    require((top["selected"], top["scroll"]) == (0, 0),
            f"Up did not return/scroll to list top: {top}")
    require((top_again["selected"], top_again["scroll"])
            == (top["selected"], top["scroll"]), "Up wrapped or scrolled past top")
    require(len({state["current"] for state in states[6:]}) == 1
            and all(state["playing"] == 0 for state in states[6:]),
            "list navigation changed current track or playback state")


def assert_modal_and_search_states(output: str, states: list[dict[str, int]]) -> None:
    require(len(states) == 12, f"expected 12 edit-focus states, got {len(states)}:\n{output}")
    (initial, multi, meta_base, meta_keys, lyrics_base, lyrics_keys, search_base, search_typed,
     search_keys, search_entered, search_escaped, multi_escaped) = states
    require(initial["track_count"] == 18 and multi["multi"] == 1 and multi["multi_count"] == 0,
            f"fixture/multi setup mismatch: {initial}, {multi}")
    fields = ("selected", "current", "playing", "scroll", "multi", "multi_count", "search_active",
              "search_len", "file_missing", "file_unavail")
    for label, before, after in (("metadata", meta_base, meta_keys), ("lyrics", lyrics_base, lyrics_keys)):
        require(all(before[field] == after[field] for field in fields),
                f"{label} editor leaked a main shortcut: {before} -> {after}")
    require(output.count("#32770") >= 2, "metadata/lyrics modal dialog was not observed")
    require((search_base["search_active"], search_base["multi"], search_base["multi_count"])
            == (1, 1, 0), f"search focus setup mismatch: {search_base}")
    require(search_typed["search_len"] == 1 and search_typed["search_active"] == 1,
            f"search input was not active: {search_typed}")
    search_fields = ("selected", "current", "playing", "scroll", "multi", "multi_count",
                     "file_missing", "file_unavail")
    require(search_keys["search_active"] == 1 and search_keys["search_len"] == 3,
            f"Space/A did not yield to the search editor: {search_keys}")
    require(all(search_typed[field] == search_keys[field] for field in search_fields),
            f"search editor leaked a main shortcut: {search_typed} -> {search_keys}")
    require(search_entered["search_active"] == 0
            and all(search_typed[field] == search_entered[field] for field in search_fields),
            f"Enter did not remain with search editor/no playback: {search_entered}")
    require((search_escaped["search_active"], search_escaped["search_len"], search_escaped["multi"],
             search_escaped["multi_count"]) == (0, 0, 1, 0),
            f"first Esc did not exit search before multi-select: {search_escaped}")
    require(all(search_typed[field] == search_escaped[field] for field in search_fields),
            f"search Esc changed playback/list state: {search_escaped}")
    require((multi_escaped["search_active"], multi_escaped["multi"], multi_escaped["multi_count"])
            == (0, 0, 0), f"second Esc did not exit multi-select: {multi_escaped}")


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-10 keyboard test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    WORK.mkdir(parents=True)
    sandbox = WORK / "sandbox"
    sandbox.mkdir()
    exe: Path | None = None
    try:
        run_no_window_checks()
        exe = build_sandbox(sandbox)
        media = sandbox / "media"
        media.mkdir()
        for index in range(18):
            write_wav(media / f"track_{index:03d}.wav")

        actions = (
            "wait 3000; state; vk 0x20; state; vk 0x20; state; vk 0x28; state; "
            "vk 0x20; state; vk 0x0D; state; vk 0x20; state; "
            "vk 0x28 18; state; vk 0x28; state; vk 0x26 18; state; vk 0x26; state; cmd 0x1202"
        )
        output, states = run_ui(exe, actions, folder=media)
        require("#32770" not in output, f"main keyboard path opened a dialog:\n{output}")
        assert_main_keyboard_states(states)

        actions = (
            "wait 1800; state; click 667 60; state; "
            "cmd 0x1222; wait 250; state; vk 0x28; vk 0x0D; vk 0x20; vk 0x41; vk 0x74; state; list; dialog 2; "
            "cmd 0x1221; wait 250; state; vk 0x26; vk 0x0D; vk 0x20; vk 0x41; vk 0x74; state; list; dialog 2; "
            "click 600 20; state; type z; state; "
            "vk 0x28; vk 0x26; vk 0x20; vk 0x41; vk 0x74; state; vk 0x0D; state; "
            "click 600 20; type q; vk 0x1B; state; vk 0x1B; state; cmd 0x1202"
        )
        output, states = run_ui(exe, actions)
        assert_modal_and_search_states(output, states)
        require("MessageBox" not in output, "unexpected MessageBox marker")
    finally:
        if exe is not None:
            cleanup_sandbox_processes(exe)
        remove_work_tree()
    print("FEAT-10 keyboard base slice: PASS "
          "(no-window Up/Down bounds + Ctrl+A/F modifiers + Esc; sandbox 18 WAVs: "
          "Up/Down/scroll/Enter/Space/Esc, metadata/lyrics/search focus yield; no dialog)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
