#!/usr/bin/env python3
"""FEAT05 metadata 侧存 v2 独立纯内存核心测试（每命令 15 秒限时）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-metadata-v2"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 15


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
        stdout = (
            error.stdout.decode("utf-8", "replace")
            if isinstance(error.stdout, bytes)
            else error.stdout
        )
        stderr = (
            error.stderr.decode("utf-8", "replace")
            if isinstance(error.stderr, bytes)
            else error.stderr
        )
        raise RuntimeError(
            f"15 秒超时：{' '.join(arguments)}\nstdout: {stdout}\nstderr: {stderr}"
        ) from error
    require(
        process.returncode == 0,
        f"命令失败（{process.returncode}）：{' '.join(arguments)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def check_static_contract() -> None:
    source = (ROOT / "src" / "metadata_identity_v2.inc").read_text(encoding="utf-8")
    harness = (ROOT / "tools" / "test_v24_feat05_metadata_v2.asm").read_text(
        encoding="utf-8"
    )
    v1_constants = (ROOT / "src" / "metadata_identity_constants.inc").read_text(
        encoding="utf-8"
    )
    v1_metadata = (ROOT / "src" / "metadata_identity.inc").read_text(
        encoding="utf-8"
    )
    production = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")

    for contract in (
        "MIDV2_CAPACITY             equ 4096",
        "MIDV2_HEADER_SIZE          equ 48",
        "MIDV2_VERSION              equ 2",
        "MIDV2_HDR_OLD_DAT_DIGEST   equ 24",
        "MIDV2_HDR_CAPACITY_FLAGS   equ 36",
        "MIDV2_FLAG_INACTIVE        equ 0x80000000",
        "MIDV2_V1_FILE_SIZE         equ MIDV2_V1_HEADER_SIZE + MIDV2_V1_CAPACITY * MIDV2_V1_ITEM_SIZE",
        "metadata_identity_v2_init:",
        "metadata_identity_v2_validate:",
        "metadata_identity_v2_migrate_from_v1:",
        "metadata_identity_v2_build_from_ids:",
        "metadata_identity_v2_serialize:",
        "metadata_identity_v2_deserialize:",
        "v1 没有逐项 tombstone",
        "不分配 ID，不做文件或 GUI 操作",
    ):
        require(contract in source, f"v2 静态契约缺失：{contract}")

    for forbidden in (
        "__imp_",
        "CreateFile",
        "ReadFile",
        "WriteFile",
        "MessageBox",
        "g_track_count",
        "identity_runtime",
        "write_file_atomic",
        "metadata_identity_constants.inc",
        "metadata_identity.inc",
    ):
        require(forbidden not in source, f"纯内存核心出现生产或 I/O 耦合：{forbidden}")
    for forbidden in (
        "__imp_CreateFile",
        "__imp_ReadFile",
        "__imp_WriteFile",
        "MessageBox",
    ):
        require(forbidden not in harness, f"纯内存夹具引入了文件或 GUI 操作：{forbidden}")
    require(harness.count("extern __imp_") == 1, "夹具应只导入退出码接口")
    require("__imp_ExitProcess" in harness, "夹具缺少退出码接口")

    require("metadata_identity_v2.inc" not in production, "v2 核心被意外接入生产入口")
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "metadata_identity_v2.inc":
            continue
        text = path.read_text(encoding="utf-8")
        require(
            "metadata_identity_v2.inc" not in text,
            f"v2 核心被其他生产模块引入：{path.name}",
        )
        require("MPMIDS02" not in text, f"metadata v2 magic 与其他域冲突：{path.name}")

    for unchanged in (
        "META_IDS_VERSION        equ 1",
        "META_IDS_HEADER_SIZE    equ 48",
        "META_IDS_RECORD_SIZE    equ 8",
        "META_IDS_HDR_GENERATION equ 16",
        "META_IDS_HDR_DIGEST     equ 24",
        "META_IDS_HDR_COUNT      equ 32",
        "META_IDS_HDR_FLAGS      equ 36",
        "META_IDS_HDR_CHECKSUM   equ 40",
        "META_IDS_FLAG_INACTIVE  equ 0",
        "META_IDS_FLAG_ACTIVE    equ 1",
    ):
        require(unchanged in v1_constants, f"v1 metadata 布局被改动：{unchanged}")
    for unchanged in (
        "db 'MPMIDS01'",
        "cmp dword [rcx+4], 2",
        "cmp eax, MAX_TRACKS",
        "META_IDS_FLAG_INACTIVE",
        "META_IDS_FLAG_ACTIVE",
        "META_IDS_HDR_DIGEST",
        "META_IDS_HDR_GENERATION",
    ):
        require(unchanged in v1_metadata, f"v1 metadata 语义被改动：{unchanged}")
    require(
        "MAX_TRACKS  equ 256" in (ROOT / "src" / "extras.inc").read_text(
            encoding="utf-8"
        ),
        "MAX_TRACKS 生产容量被改动",
    )


def build_and_run() -> None:
    if WORK.exists():
        require(
            WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()),
            "拒绝清理越界测试目录",
        )
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        harness_obj = WORK / "test_v24_feat05_metadata_v2.obj"
        executable = WORK / "test_v24_feat05_metadata_v2.exe"
        checked(
            [
                str(NASM),
                "-f",
                "win64",
                "-I",
                str(ROOT / "src"),
                "-o",
                str(harness_obj),
                str(ROOT / "tools" / "test_v24_feat05_metadata_v2.asm"),
            ]
        )
        checked(
            [
                str(LLD),
                "/nologo",
                "/subsystem:windows",
                "/entry:feat05_metadata_v2_entry",
                "/machine:x64",
                "/nodefaultlib",
                f"/out:{executable}",
                str(harness_obj),
                str(IMPORTS / "kernel32.lib"),
            ]
        )
        process = checked([str(executable)], cwd=WORK)
        require(
            process.stdout == "" and process.stderr == "",
            "隔离夹具产生了未预期输出",
        )
    finally:
        if WORK.exists():
            require(
                WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()),
                "拒绝清理越界测试目录",
            )
            shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("此隔离测试需要 Windows。", file=sys.stderr)
        return 2
    check_static_contract()
    build_and_run()
    print(
        "FEAT05 metadata v2: PASS (真实 v1 活动/不活动屏障迁移逐字段保留；"
        "empty/3/300/4096 往返；4097、零/重复 ID 及跨域拒绝；"
        "magic/version/len/count/checksum/截断/未来均不部分输出；"
        "原 v1 缓冲不变；验证目录已清理)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
