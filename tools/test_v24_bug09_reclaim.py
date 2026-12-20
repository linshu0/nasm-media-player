#!/usr/bin/env python3
"""V24-09/BUG-08 isolated full-book tombstone reclaim test."""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-bug09-reclaim"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def invoke(arguments: list[str], **kwargs: object) -> subprocess.CompletedProcess[str]:
    """Capture a command, permitting at most one retry after a timeout only."""
    for attempt in range(2):
        try:
            return subprocess.run(
                arguments,
                capture_output=True,
                text=True,
                timeout=TIMEOUT_SECONDS,
                **kwargs,
            )
        except subprocess.TimeoutExpired:
            if attempt == 1:
                raise
    raise AssertionError("unreachable")


def checked(arguments: list[str], **kwargs: object) -> subprocess.CompletedProcess[str]:
    process = invoke(arguments, **kwargs)
    require(
        process.returncode == 0,
        f"command failed ({process.returncode}): {' '.join(arguments)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def check_static_contract() -> None:
    source = (ROOT / "src" / "track_identity.inc").read_text(encoding="utf-8")
    constants = (ROOT / "src" / "track_identity_constants.inc").read_text(encoding="utf-8")
    for contract in ("256 个活动／历史记录槽", "不保证已回收路径复活原 ID", "未被回收的墓碑仍以原 ID 执行 REVIVED"):
        require(contract in source, f"identity policy comment is missing: {contract}")
    for layout in (
        "TRACK_IDENTITY_CAPACITY       equ 256",
        "TRACK_IDENTITY_RECORD_SIZE    equ 1072",
        "TRACK_IDENTITY_VERSION        equ 1",
    ):
        require(layout in constants, f"v1 identity layout changed: {layout}")
    require("非零表示本次从满册墓碑槽回收" in source, "reclaimed-allocation stack flag is missing")
    require("cmp dword [rsp + 0x58], 0" in source, "count update does not check the reclaim flag")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work directory escaped project root")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)

    product_obj = WORK / "mediaplayer_v24_bug09.obj"
    harness_obj = WORK / "test_v24_bug09_reclaim.obj"
    checked(
        [
            str(NASM),
            "-f",
            "win64",
            "-I",
            str(ROOT / "src"),
            "-o",
            str(product_obj),
            str(ROOT / "src" / "mediaplayer.asm"),
        ]
    )
    checked(
        [
            str(NASM),
            "-f",
            "win64",
            "-I",
            str(ROOT / "src"),
            "-o",
            str(harness_obj),
            str(ROOT / "tools" / "test_v24_bug09_reclaim.asm"),
        ]
    )

    libraries = [
        IMPORTS / f"{name}.lib"
        for name in (
            "kernel32",
            "user32",
            "gdi32",
            "gdiplus",
            "dwmapi",
            "advapi32",
            "comdlg32",
            "shell32",
            "ole32",
            "imm32",
            "combase",
            "comctl32",
            "shlwapi",
        )
    ]
    executable = WORK / "test_v24_bug09_reclaim.exe"
    checked(
        [
            str(LLD),
            "/nologo",
            "/subsystem:windows",
            "/entry:v24_bug09_reclaim_entry",
            "/machine:x64",
            "/nodefaultlib",
            f"/out:{executable}",
            str(harness_obj),
            str(product_obj),
            *map(str, libraries),
        ]
    )

    process = checked(
        [str(executable)],
        cwd=WORK,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )
    require(process.stdout == "" and process.stderr == "", "isolated harness produced unexpected text")
    require(not list(WORK.glob("*.tmp")), "identity save left a temporary file")


def main() -> int:
    if sys.platform != "win32":
        print("This isolated test requires Windows.", file=sys.stderr)
        return 2
    check_static_contract()
    build_and_run()
    print(
        "V24-09 reclaim: PASS (full-full unchanged, lowest-index reclaim, "
        "old ID UNRESOLVED/stale slot unchanged, retained REVIVED, 3000 rolling rounds, "
        "next-id exhaustion unchanged)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
