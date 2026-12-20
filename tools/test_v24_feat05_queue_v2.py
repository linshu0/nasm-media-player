#!/usr/bin/env python3
"""FEAT05 队列侧存 v2 独立纯内存核心测试（每命令 20 秒限时）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-queue-v2"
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
    source = (ROOT / "src" / "queue_identity_v2.inc").read_text(encoding="utf-8")
    harness = (ROOT / "tools" / "test_v24_feat05_queue_v2.asm").read_text(encoding="utf-8")
    v1_constants = (ROOT / "src" / "queue_identity_constants.inc").read_text(encoding="utf-8")
    v1_queue = (ROOT / "src" / "queue_identity.inc").read_text(encoding="utf-8")
    production = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")

    for contract in (
        "QIDV2_CAPACITY             equ 4096",
        "QIDV2_HEADER_SIZE          equ 48",
        "QIDV2_VERSION              equ 2",
        "QIDV2_HDR_OLD_QUEUE_DIGEST equ 24",
        "queue_identity_v2_init:",
        "queue_identity_v2_validate:",
        "queue_identity_v2_build_from_ids:",
        "queue_identity_v2_migrate_from_v1:",
        "queue_identity_v2_serialize:",
        "queue_identity_v2_deserialize:",
        "不保存当前曲目槽号",
        "新 ID 仍由曲目身份册分配",
    ):
        require(contract in source, f"v2 静态契约缺失：{contract}")

    for forbidden in (
        "__imp_", "CreateFile", "ReadFile", "WriteFile", "MessageBox",
        "g_track_count", "identity_runtime", "write_file_atomic",
    ):
        require(forbidden not in source, f"独立纯内存核心出现生产或 I/O 耦合：{forbidden}")
    for forbidden in ("__imp_CreateFile", "__imp_ReadFile", "__imp_WriteFile"):
        require(forbidden not in harness, f"纯内存夹具引入了文件 I/O：{forbidden}")

    require("queue_identity_v2.inc" not in production, "v2 核心被意外接入生产入口")
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "queue_identity_v2.inc":
            continue
        text = path.read_text(encoding="utf-8")
        require("queue_identity_v2.inc" not in text, f"v2 核心被其他生产模块引入：{path.name}")

    for unchanged in (
        "QUEUE_IDS_VERSION            equ 1",
        "QUEUE_IDS_HEADER_SIZE        equ 48",
        "QUEUE_IDS_ITEM_SIZE          equ 8",
        "QUEUE_IDS_HEADER_CHECKSUM    equ 40",
    ):
        require(unchanged in v1_constants, f"v1 队列布局被改动：{unchanged}")
    for unchanged in ("db 'MPQIDS01'", "cmp dword [rcx+4], 3", "cmp eax, MAX_TRACKS"):
        require(unchanged in v1_queue, f"v1 队列语义被改动：{unchanged}")
    require("MAX_TRACKS  equ 256" in (ROOT / "src" / "extras.inc").read_text(encoding="utf-8"),
            "MAX_TRACKS 生产容量被改动")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()), "拒绝清理越界测试目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        harness_obj = WORK / "test_v24_feat05_queue_v2.obj"
        executable = WORK / "test_v24_feat05_queue_v2.exe"
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_feat05_queue_v2.asm"),
            ]
        )
        checked(
            [
                str(LLD), "/nologo", "/subsystem:windows",
                "/entry:feat05_queue_v2_entry", "/machine:x64", "/nodefaultlib",
                f"/out:{executable}", str(harness_obj),
                str(IMPORTS / "kernel32.lib"),
            ]
        )
        process = checked([str(executable)], cwd=WORK)
        require(process.stdout == "" and process.stderr == "", "隔离夹具产生了未预期输出")
    finally:
        if WORK.exists():
            require(WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()), "拒绝清理越界测试目录")
            shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("此隔离测试需要 Windows。", file=sys.stderr)
        return 2
    check_static_contract()
    build_and_run()
    print(
        "FEAT05 queue v2: PASS (pure-memory v1 fixture migration and byte preservation; "
        "empty/3/300/4096 IDs, over-capacity and duplicate/zero rejection; "
        "roundtrip and digest/generation retention; magic/version/size/count/checksum/ID failures "
        "leave output untouched; temporary verification directory removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
