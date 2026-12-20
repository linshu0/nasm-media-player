#!/usr/bin/env python3
"""FEAT-02 F5 integration in a real isolated application sandbox."""

from __future__ import annotations

import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat02-f5"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
RC = Path(r"<LLVM_BIN>/llvm-rc.exe")
IMPORTS = ROOT / "build" / "imports"
LIBS = ("kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32", "comdlg32",
        "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run(command: list[str], *, cwd: Path = WORK, timeout: int = 30) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            encoding="utf-8", errors="replace", timeout=timeout)
    require(result.returncode == 0,
            f"command failed: {command}\nstdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def check_source_contract() -> None:
    media = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    require(re.search(r"(?m)^VK_F5\s+equ\s+0x74\s*$", media), "VK_F5 value mismatch")
    start = media.index(".key_refresh:")
    end = media.index(".char:", start)
    branch = media[start:end]
    require(branch.count("call file_state_scan_tracks") == 1, "F5 must call the existing scan exactly once")
    require("test r15d, 0x40000000" in branch, "F5 does not reject auto-repeat")
    require(branch.index("g_search_active") < branch.index("call file_state_scan_tracks"),
            "F5 is not guarded against the active main-window editor")
    require(branch.index("call [__imp_IsWindowEnabled]") < branch.index("call file_state_scan_tracks"),
            "F5 is not guarded against a disabled owner or modal dialog")
    require(branch.index("call file_state_scan_tracks") < branch.index("call invalidate_window"),
            "F5 does not invalidate after scanning")
    for forbidden in ("rebuild_view", "DeleteFile", "WriteFile", "save_", "g_current", "g_selected",
                      "g_scroll", "MessageBox"):
        require(forbidden not in branch, f"F5 branch unexpectedly references {forbidden}")


def write_wav(path: Path) -> None:
    samples = b"\x00\x00" * 2205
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


def parser(line: str) -> dict[str, int]:
    return {name: int(value) for name, value in re.findall(r"\b(\w+)=(-?\d+)", line)}


def run_ui(exe: Path, actions: str, arg: Path | None = None) -> tuple[str, list[dict[str, int]]]:
    command = [sys.executable, str(ROOT / "tools" / "ui_probe.py"), "--exe", str(exe), "--launch"]
    if arg is not None:
        command += ["--arg", str(arg)]
    command += ["--actions", actions]
    output = run(command, timeout=25).stdout
    states = [parser(line) for line in output.splitlines() if line.startswith("state ")]
    require("launched process exit: 0" in output, f"sandbox app did not exit cleanly:\n{output}")
    return output, states


def state_tail(path: Path) -> tuple[int, int] | None:
    try:
        data = path.read_bytes()
    except FileNotFoundError:
        return None
    return (struct.unpack_from("<I", data, 444)[0], struct.unpack_from("<I", data, 448)[0]) \
        if len(data) >= 452 else None


def wait_for_state(process: subprocess.Popen[str], path: Path, target: tuple[int, int] | None) -> None:
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        try:
            tail = state_tail(path)
        except (OSError, struct.error):
            tail = None
        if (tail is not None if target is None else tail == target):
            return
        require(process.poll() is None, "ui_probe exited before the requested state dump")
        time.sleep(0.02)
    raise AssertionError(f"timed out waiting for state tail {target}")


def cleanup_sandbox_processes(sandbox_exe: Path) -> None:
    script = (
        "$p=$env:FEAT02_F5_SANDBOX_EXE; "
        "Get-CimInstance Win32_Process -Filter \"Name = 'MediaPlayer.exe'\" | "
        "Where-Object { $_.ExecutablePath -and ($_.ExecutablePath -ieq $p) } | "
        "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"
    )
    env = dict(os.environ, FEAT02_F5_SANDBOX_EXE=str(sandbox_exe))
    subprocess.run(["powershell", "-NoProfile", "-Command", script], env=env,
                   capture_output=True, timeout=15)


def remove_work_tree() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
        shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-02 F5 test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    WORK.mkdir(parents=True)
    sandbox = WORK / "sandbox"
    sandbox.mkdir()
    exe = build_sandbox(sandbox)
    wavs = [sandbox / f"f5_{index}.wav" for index in range(3)]
    pending: subprocess.Popen[str] | None = None
    try:
        check_source_contract()
        for wav in wavs:
            write_wav(wav)
        for index, wav in enumerate(wavs, 1):
            (sandbox / "state.bin").unlink(missing_ok=True)
            _, states = run_ui(exe, "wait 1800; state; cmd 0x1202; wait 1200", wav)
            state = states[0]
            require(state["view_count"] == index and state["file_missing"] == 0
                    and state["file_unavail"] == 0, f"import {index} mismatch: {state}")

        original = wavs[0].read_bytes()
        library_before = (sandbox / "library.dat").read_bytes()
        wavs[0].unlink()
        state_path = sandbox / "state.bin"
        state_path.unlink(missing_ok=True)
        actions = (
            "wait 1600; list; state; wait 1000; click 600 20; wait 250; state; "
            "vk 0x74; wait 300; state; click 920 20; wait 250; vk 0x74; wait 300; state; "
            "wait 700; state; vk 0x74; wait 300; state; list; cmd 0x1202; wait 1200"
        )
        command = [sys.executable, str(ROOT / "tools" / "ui_probe.py"), "--exe", str(exe),
                   "--launch", "--actions", actions]
        pending = subprocess.Popen(command, cwd=WORK, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   encoding="utf-8", errors="replace")

        wait_for_state(pending, state_path, None)
        wavs[0].write_bytes(original)
        wait_for_state(pending, state_path, (0, 0))
        wavs[0].unlink()
        wavs[0].mkdir()

        try:
            output, errors = pending.communicate(timeout=35)
        except subprocess.TimeoutExpired:
            pending.kill()
            output, errors = pending.communicate()
            raise AssertionError(f"ui_probe timed out:\n{output}\n{errors}")
        pending = None
        require("launched process exit: 0" in output, f"F5 sandbox did not exit:\n{output}\n{errors}")
        require("#32770" not in output, "F5 or missing state opened a dialog")
        states = [parser(line) for line in output.splitlines() if line.startswith("state ")]
        require(len(states) == 6, f"expected six state samples, got {len(states)}:\n{output}")
        require(all(state["view_count"] == 3 for state in states), f"F5 changed view/count: {states}")
        for field in ("current", "selected", "scroll", "track_count"):
            require(len({state[field] for state in states}) == 1, f"F5 changed {field}: {states}")
        expected = ((1, 0), (1, 0), (1, 0), (0, 0), (0, 0), (0, 1))
        actual = tuple((state["file_missing"], state["file_unavail"]) for state in states)
        require(actual == expected, f"F5 state sequence mismatch: {actual} != {expected}")
        require((sandbox / "library.dat").read_bytes() == library_before, "F5 rewrote library.dat")
    finally:
        if pending is not None and pending.poll() is None:
            pending.kill()
        cleanup_sandbox_processes(exe)
        remove_work_tree()
    print("FEAT-02 F5: PASS (isolated dev build; 3 WAVs; missing 1 -> restore blocked in editor -> "
          "F5 missing 0; directory -> F5 unavailable 1; view/current/selected/scroll/track count stable; no dialog)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
