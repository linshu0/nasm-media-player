#!/usr/bin/env python3
"""Isolated real-filesystem tests for the FEAT-02 file-state module."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat02-file-state"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = (ROOT / "src" / "file_state.inc").read_text(encoding="utf-8")
    for section in (".data", ".bss", ".text"):
        require(re.search(rf"^section\s+{re.escape(section)}\s*$", source, re.M), f"missing {section}")
    for api in (
        "file_state_reset",
        "file_state_classify_path",
        "file_state_classify_error",
        "file_state_refresh_slot",
        "file_state_get",
        "file_state_count_state",
    ):
        require(re.search(rf"^global\s+{api}\s*$", source, re.M), f"missing global {api}")
    require("g_track_file_state: resd FILE_STATE_SLOT_COUNT" in source, "state array is not 256 dwords")
    imports = set(re.findall(r"^extern\s+(__imp_\w+)", source, re.M))
    require(
        imports == {"__imp_GetFileAttributesW", "__imp_GetLastError"},
        f"module acquired an unexpected import: {sorted(imports)}",
    )
    for forbidden in ("CreateWindow", "MessageBox", "InternetOpen", "WinHttp"):
        require(forbidden not in source, f"module references forbidden API {forbidden}")


def run_checked(command: list[str], timeout: int | None = None) -> subprocess.CompletedProcess[str]:
    process = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    require(
        process.returncode == 0,
        f"command failed ({process.returncode}): {' '.join(command)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def build_and_run() -> None:
    module_obj = WORK / "file_state.obj"
    harness_obj = WORK / "test_v24_feat02_file_state.obj"
    executable = WORK / "test_v24_feat02_file_state.exe"

    run_checked(
        [str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(module_obj), str(ROOT / "src" / "file_state.inc")]
    )
    run_checked(
        [
            str(NASM),
            "-f",
            "win64",
            "-o",
            str(harness_obj),
            str(ROOT / "tools" / "test_v24_feat02_file_state.asm"),
        ]
    )
    run_checked(
        [
            str(LLD),
            "/nologo",
            "/subsystem:windows",
            "/entry:Entry",
            "/machine:x64",
            "/nodefaultlib",
            f"/out:{executable}",
            str(module_obj),
            str(harness_obj),
            str(IMPORTS / "kernel32.lib"),
        ]
    )

    process = subprocess.run(
        [str(executable)],
        cwd=WORK,
        creationflags=subprocess.CREATE_NO_WINDOW,
        capture_output=True,
        text=True,
        timeout=15,
    )
    require(process.returncode == 0, f"test executable returned {process.returncode}")
    require(process.stdout == "" and process.stderr == "", "isolated executable emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    resolved_root = ROOT.resolve()
    resolved_work = WORK.resolve()
    require(resolved_work.is_relative_to(resolved_root), "refusing to remove a path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-02 file-state test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        (WORK / "feat02_probe.wav").write_bytes(b"real FEAT-02 temporary file")
        (WORK / "feat02_dir").mkdir()
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-02 file-state: PASS (real file/dir/missing; 2/3 vs transient/access/device errors; "
        "256-slot reset/get/refresh/count/limits; no-window timeout 15s; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
