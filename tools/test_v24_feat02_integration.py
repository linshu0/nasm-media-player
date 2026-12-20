#!/usr/bin/env python3
"""FEAT-02 integration checks in no-window and isolated GUI sandboxes."""

from __future__ import annotations

import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat02-integration"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def decode_dw(source: str, label: str) -> str:
    match = re.search(rf"(?m)^{re.escape(label)}:\s*$", source)
    require(match is not None, f"missing label {label}")
    words: list[int] = []
    for line in source[match.end() :].splitlines():
        stripped = line.strip()
        if not stripped:
            continue
        if not stripped.startswith("dw "):
            break
        words.extend(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]+)", stripped))
    return "".join(chr(value) for value in words[: words.index(0)])


def check_static_contract() -> None:
    media = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    debug = (ROOT / "src" / "debug.inc").read_text(encoding="utf-8")
    probe = (ROOT / "tools" / "ui_probe.py").read_text(encoding="utf-8")

    require('%include "file_state.inc"' in media, "production does not include file_state.inc")
    scan_calls = [match.start() for match in re.finditer(r"call file_state_scan_tracks", media)]
    require(len(scan_calls) == 2, "expected startup and F5 scans only")
    scan_call = scan_calls[0]
    require(media.rfind("call load_library", 0, scan_call) >= 0,
            "startup scan is not after load_library")
    require(media.find("call rebuild_view", scan_call) >= 0,
            "startup scan is not before rebuild_view")
    require(media.index("WndProc:") < scan_calls[1], "F5 scan is outside WndProc")
    start = media.index("file_state_scan_tracks:")
    end = media.index("; ============================================================", start)
    scan = media[start:end]
    require("call file_state_reset" in scan, "startup scan does not reset states")
    require(scan.count("call file_state_refresh_slot") == 1, "startup scan does not refresh once per slot")
    require("cmp ebx, [rel g_track_count]" in scan, "scan is not bounded by the track count")
    require(media.count("call file_state_refresh_slot") == 1, "file scanning leaked outside startup")
    require(
        media.index("file_state_get", media.index("draw_list_row:"))
        < media.index("file_state_row_text_color", media.index("draw_list_row:")),
        "row drawing does not consume cached state",
    )
    require(decode_dw(media, "s_file_state_missing") == "文件不存在", "missing marker mismatch")
    require(decode_dw(media, "s_file_state_unavailable") == "不可访问", "unavailable marker mismatch")
    require("call [__imp_MessageBoxW]" not in scan, "startup scan can show a dialog")

    key_start = media.index(".keydown:")
    key_end = media.index(".char:", key_start)
    keydown = media[key_start:key_end]
    refresh = keydown[keydown.index(".key_refresh:"):]
    require("cmp r14d, VK_F5" in refresh, "WM_KEYDOWN does not dispatch F5")
    require("test r15d, 0x40000000" in refresh, "F5 does not ignore auto-repeat")
    require(refresh.index("g_search_active") < refresh.index("call file_state_scan_tracks"),
            "F5 can refresh while the search editor is active")
    require(refresh.index("call [__imp_IsWindowEnabled]") < refresh.index("call file_state_scan_tracks"),
            "F5 can run behind a disabled owner or modal dialog")
    require(refresh.index("call file_state_scan_tracks") < refresh.index("call invalidate_window"),
            "F5 does not invalidate after refreshing")

    require(re.search(r"mov \[rdx\+444\], eax", debug) is not None, "missing count missing at state tail")
    require(re.search(r"mov \[rdx\+448\], eax", debug) is not None, "unavailable count missing at state tail")
    require("cover_ok=" in probe, "existing cover_ok state field was removed")
    positions = [probe.index(name) for name in ("cover_ok=", "file_missing=", "file_unavail=", "search=")]
    require(positions == sorted(positions), "state tail field order changed")


def run(command: list[str], *, cwd: Path = WORK, timeout: int = 30) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            encoding="utf-8", errors="replace", timeout=timeout)
    require(result.returncode == 0, f"command failed: {command}\n{result.stdout}\n{result.stderr}")
    return result


def build_no_window_probe() -> None:
    product = WORK / "product.obj"
    harness = WORK / "harness.obj"
    executable = WORK / "feat02_integration.exe"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(product), str(ROOT / "src" / "mediaplayer.asm")])
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(harness), str(ROOT / "tools" / "test_v24_feat02_integration.asm")])
    libs = [IMPORTS / f"{name}.lib" for name in (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32", "comdlg32",
        "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )]
    run([
        str(LLD), "/nologo", "/subsystem:windows", "/entry:feat02_integration_entry",
        "/machine:x64", "/nodefaultlib", f"/out:{executable}", str(harness), str(product),
        *map(str, libs),
    ])
    result = subprocess.run([str(executable)], cwd=WORK, creationflags=subprocess.CREATE_NO_WINDOW,
                            capture_output=True, text=True, timeout=15)
    require(result.returncode == 0, f"no-window integration probe failed ({result.returncode})")


def write_wav(path: Path, frequency: int) -> None:
    samples = b"\x00\x00" * 2205
    header = b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt " + struct.pack(
        "<IHHIIHH", 16, 1, 1, 11025, 22050, 2, 16
    ) + b"data" + struct.pack("<I", len(samples))
    path.write_bytes(header + samples)
    require(frequency >= 0, "invalid fixture frequency")


def parse_state(output: str) -> dict[str, int]:
    line = next((line for line in output.splitlines() if line.startswith("state ")), "")
    require(bool(line), f"ui_probe returned no state:\n{output}")
    return {name: int(value) for name, value in re.findall(r"\b(\w+)=(-?\d+)", line)}


def run_ui(exe: Path, actions: str, arg: Path | None = None) -> tuple[str, dict[str, int]]:
    command = [sys.executable, str(ROOT / "tools" / "ui_probe.py"), "--exe", str(exe), "--launch"]
    if arg is not None:
        command += ["--arg", str(arg)]
    command += ["--actions", actions]
    result = run(command, timeout=25)
    require("launched process exit: 0" in result.stdout, f"sandbox app did not exit cleanly:\n{result.stdout}")
    return result.stdout, parse_state(result.stdout)


def check_ui_sandbox() -> None:
    sandbox = WORK / "sandbox"
    sandbox.mkdir()
    for item in (ROOT / "dist").iterdir():
        if item.name.lower() == "mediaplayer.exe" or item.suffix.lower() == ".dll":
            shutil.copy2(item, sandbox / item.name)
    shutil.copytree(ROOT / "dist" / "assets", sandbox / "assets")
    exe = sandbox / "MediaPlayer.exe"
    wavs = [sandbox / f"feat02_{index}.wav" for index in range(3)]
    for index, wav in enumerate(wavs):
        write_wav(wav, index)

    # Actual command-line import path creates the library through the application.
    for index, wav in enumerate(wavs, 1):
        state_file = sandbox / "state.bin"
        if state_file.exists():
            state_file.unlink()
        _, state = run_ui(exe, "wait 1800; state; cmd 0x1202; wait 1200", wav)
        require(state.get("view_count") == index, f"import {index} did not create {index} rows")
        require(state.get("file_missing") == 0 and state.get("file_unavail") == 0,
                "existing import fixtures were classified unavailable")

    require((sandbox / "library.dat").exists(), "application did not create sandbox library.dat")
    wavs[0].unlink()
    (sandbox / "state.bin").unlink(missing_ok=True)
    output, state = run_ui(exe, "wait 1500; list; state; cmd 0x1202; wait 1200")
    require("#32770" not in output, "missing-file startup opened a dialog")
    require(state.get("view_count") == 3 and state.get("file_missing") == 1 and state.get("file_unavail") == 0,
            f"post-delete state mismatch: {state}")

    wavs[1].unlink()
    wavs[1].mkdir()
    (sandbox / "state.bin").unlink(missing_ok=True)
    output, state = run_ui(exe, "wait 1500; list; state; cmd 0x1202; wait 1200")
    require("#32770" not in output, "directory-state startup opened a dialog")
    require(state.get("view_count") == 3 and state.get("file_missing") == 1 and state.get("file_unavail") == 1,
            f"post-directory state mismatch: {state}")


def cleanup_sandbox_processes() -> None:
    sandbox_exe = WORK / "sandbox" / "MediaPlayer.exe"
    script = (
        "$p=$env:FEAT02_SANDBOX_EXE; "
        "Get-CimInstance Win32_Process -Filter \"Name = 'MediaPlayer.exe'\" | "
        "Where-Object { $_.ExecutablePath -and ($_.ExecutablePath -ieq $p) } | "
        "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }"
    )
    env = dict(**__import__("os").environ, FEAT02_SANDBOX_EXE=str(sandbox_exe))
    subprocess.run(["powershell", "-NoProfile", "-Command", script], env=env, capture_output=True, timeout=15)


def remove_work_tree() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
        shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-02 integration test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    try:
        check_static_contract()
        WORK.mkdir(parents=True)
        (WORK / "feat02_fixture.wav").write_bytes(b"real FEAT-02 integration fixture")
        (WORK / "feat02_fixture_dir").mkdir()
        build_no_window_probe()
        check_ui_sandbox()
    finally:
        cleanup_sandbox_processes()
        remove_work_tree()
    print("FEAT-02 integration: PASS (production scan reset, real file/dir/missing, color helper, "
          "sandbox view_count=3 missing=1/0 unavailable=0/1, no dialog, clean exit)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
