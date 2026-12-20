#!/usr/bin/env python3
"""FEAT05 阶段3独立 4096 槽 runtime v2 测试（总限时 20 秒）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-runtime-v2"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
KERNEL32 = ROOT / "build" / "imports" / "kernel32.lib"
TIMEOUT_SECONDS = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def checked(arguments: list[str], deadline: float, **kwargs: object) -> subprocess.CompletedProcess[str]:
    timeout = deadline - time.monotonic()
    if timeout <= 0:
        raise TimeoutError("20 秒限时已耗尽")
    try:
        process = subprocess.run(
            arguments,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
            creationflags=subprocess.CREATE_NO_WINDOW,
            **kwargs,
        )
    except subprocess.TimeoutExpired as error:
        stdout = error.stdout.decode("utf-8", "replace") if isinstance(error.stdout, bytes) else error.stdout
        stderr = error.stderr.decode("utf-8", "replace") if isinstance(error.stderr, bytes) else error.stderr
        raise RuntimeError(
            f"20 秒超时：{' '.join(arguments)}\nstdout: {stdout}\nstderr: {stderr}"
        ) from error
    except OSError as error:
        raise RuntimeError(f"无法启动：{' '.join(arguments)}") from error
    require(
        process.returncode == 0,
        f"命令失败（{process.returncode}）：{' '.join(arguments)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def check_static_contract() -> None:
    runtime = (ROOT / "src" / "track_identity_runtime_v2.inc").read_text(encoding="utf-8")
    harness = (ROOT / "tools" / "test_v24_feat05_runtime_v2.asm").read_text(encoding="utf-8")
    for contract in (
        "RTV2_CAPACITY              equ IDV2_CAPACITY",
        "RTV2_STATE_SLOT_TO_ID",
        "RTV2_STATE_ID_HASH",
        "%include \"track_identity_v2.inc\"",
        "identity_runtime_v2_load_bridge_from_v1:",
        "identity_runtime_v2_resolve_id:",
        "identity_runtime_v2_register_path:",
        "identity_runtime_v2_remove_slot:",
        "resolve_id 必须同时证明运行时映射一致且册中记录 ACTIVE",
    ):
        require(contract in runtime, f"runtime 静态契约缺失：{contract}")
    for forbidden in (
        "g_identity_runtime_",
        "__imp_",
        "CreateFile",
        "ReadFile",
        "WriteFile",
        "identity_save",
        "identity_load",
    ):
        require(forbidden not in runtime, f"独立 runtime 侵入旧状态或 I/O：{forbidden}")

    for required in (
        '%include "track_identity.inc"',
        '%include "track_identity_runtime_v2.inc"',
        "identity_validate",
        "identity_rehash",
        "identity_runtime_v2_load_bridge_from_v1",
    ):
        require(required in harness, f"真实迁移夹具契约缺失：{required}")
    for forbidden_call in (
        "call identity_save",
        "call identity_load",
        "call [rel __imp_CreateFileW]",
        "call [rel __imp_ReadFile]",
        "call [rel __imp_WriteFile]",
    ):
        require(forbidden_call not in harness, f"测试运行路径出现文件 I/O：{forbidden_call}")

    # 新独立核心不得进入当前生产入口或旧 runtime。
    for relative in (
        "src/mediaplayer.asm",
        "src/track_identity_runtime.inc",
        "src/track_identity.inc",
    ):
        text = (ROOT / relative).read_text(encoding="utf-8")
        require(
            "track_identity_runtime_v2" not in text and "identity_runtime_v2_" not in text,
            f"生产文件意外接入 runtime v2：{relative}",
        )


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "临时目录越出工程根目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    deadline = time.monotonic() + TIMEOUT_SECONDS
    try:
        harness_obj = WORK / "test_v24_feat05_runtime_v2.obj"
        executable = WORK / "test_v24_feat05_runtime_v2.exe"
        checked(
            [
                str(NASM),
                "-f",
                "win64",
                "-I",
                str(ROOT / "src"),
                "-o",
                str(harness_obj),
                str(ROOT / "tools" / "test_v24_feat05_runtime_v2.asm"),
            ],
            deadline,
        )
        checked(
            [
                str(LLD),
                "/nologo",
                "/subsystem:console",
                "/entry:test_v24_feat05_runtime_v2_entry",
                "/machine:x64",
                "/nodefaultlib",
                f"/out:{executable}",
                str(harness_obj),
                str(KERNEL32),
            ],
            deadline,
        )
        process = checked([str(executable)], deadline, cwd=WORK)
        require(process.stdout == "" and process.stderr == "", "隔离夹具产生输出")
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
    try:
        check_static_contract()
        build_and_run()
    except Exception as error:
        print(f"FEAT05 runtime v2: FAIL - {error}", file=sys.stderr)
        return 1
    print(
        "FEAT05 runtime v2: PASS (4096 slots, real v1 bridge 0..255, new IDs/slot 256.., "
        "active/found and tombstone/revived paths, FULL unchanged, lowest-index reclaim, "
        "monotonic IDs, corrupt invariants rejected, 20s total, verify removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
