#!/usr/bin/env python3
"""FEAT05 v2 身份册独立内存核心与 v1 迁移测试（20 秒限时）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-identity-v2"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def checked(arguments: list[str], **kwargs: object) -> subprocess.CompletedProcess[str]:
    try:
        process = subprocess.run(
            arguments,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=TIMEOUT_SECONDS,
            creationflags=subprocess.CREATE_NO_WINDOW,
            **kwargs,
        )
    except subprocess.TimeoutExpired as error:
        stdout = error.stdout.decode("utf-8", "replace") if isinstance(error.stdout, bytes) else error.stdout
        stderr = error.stderr.decode("utf-8", "replace") if isinstance(error.stderr, bytes) else error.stderr
        raise RuntimeError(
            f"20 秒超时：{' '.join(arguments)}\nstdout: {stdout}\nstderr: {stderr}"
        ) from error
    require(
        process.returncode == 0,
        f"命令失败（{process.returncode}）：{' '.join(arguments)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def check_static_contract() -> None:
    source = (ROOT / "src" / "track_identity_v2.inc").read_text(encoding="utf-8")
    v1_constants = (ROOT / "src" / "track_identity_constants.inc").read_text(encoding="utf-8")
    for contract in (
        "IDV2_CAPACITY             equ 4096",
        "IDV2_RECORD_SIZE          equ 1072",
        "IDV2_VERSION              equ 2",
        "IDV2_MAGIC                equ 0x3244494B5254504D",
        "identity_v2_migrate_from_v1:",
        "新分配始终使用 next_id",
        "不做 FileId 回退",
    ):
        require(contract in source, f"v2 静态契约缺失：{contract}")
    for forbidden in ("__imp_", "CreateFile", "write_file", "ReadFile", "WriteFile"):
        require(forbidden not in source, f"v2 纯内存核心出现 I/O 符号：{forbidden}")
    for unchanged in (
        "TRACK_IDENTITY_CAPACITY       equ 256",
        "TRACK_IDENTITY_RECORD_SIZE    equ 1072",
        "TRACK_IDENTITY_VERSION        equ 1",
    ):
        require(unchanged in v1_constants, f"v1 布局被改动：{unchanged}")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "临时目录越出工程根目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        product_obj = WORK / "mediaplayer_feat05_v2.obj"
        harness_obj = WORK / "test_v24_feat05_identity_v2.obj"
        executable = WORK / "test_v24_feat05_identity_v2.exe"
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
                str(ROOT / "tools" / "test_v24_feat05_identity_v2.asm"),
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
        checked(
            [
                str(LLD),
                "/nologo",
                "/subsystem:windows",
                "/entry:feat05_identity_v2_entry",
                "/machine:x64",
                "/nodefaultlib",
                f"/out:{executable}",
                str(harness_obj),
                str(product_obj),
                *map(str, libraries),
            ]
        )
        process = checked([str(executable)], cwd=WORK)
        require(
            process.stdout == "" and process.stderr == "",
            "隔离夹具产生了未预期输出",
        )
    finally:
        if WORK.exists():
            resolved_root = ROOT.resolve()
            resolved_work = WORK.resolve()
            if resolved_work.is_relative_to(resolved_root):
                shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("此隔离测试需要 Windows。", file=sys.stderr)
        return 2
    check_static_contract()
    build_and_run()
    print(
        "FEAT05 v2 identity: PASS (real v1 fixture migration + field roundtrip; "
        "300 sequential IDs, 4096 full, tombstone reclaim, monotonic IDs, reset; "
        "bad length/record/version/count/pathlen rejected without partial output; "
        "temporary verification directory removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
