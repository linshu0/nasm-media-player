#!/usr/bin/env python3
"""FEAT05 lyrics 侧存 v2 独立纯内存核心测试（每命令 15 秒限时）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-lyrics-v2"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 15


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def read_source(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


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
    source = read_source(ROOT / "src" / "lyrics_identity_v2.inc")
    harness = read_source(ROOT / "tools" / "test_v24_feat05_lyrics_v2.asm")
    v1_constants = read_source(ROOT / "src" / "lyrics_identity_constants.inc")
    v1_lyrics = read_source(ROOT / "src" / "lyrics_identity.inc")
    production = read_source(ROOT / "src" / "mediaplayer.asm")

    for contract in (
        "LIDV2_CAPACITY             equ 4096",
        "LIDV2_HEADER_SIZE          equ 48",
        "LIDV2_VERSION              equ 2",
        "LIDV2_HDR_OLD_DAT_DIGEST   equ 24",
        "LIDV2_HDR_CAPACITY_FLAGS   equ 36",
        "LIDV2_FLAG_INACTIVE        equ 0x80000000",
        "LIDV2_V1_FILE_SIZE         equ LIDV2_V1_HEADER_SIZE + LIDV2_V1_CAPACITY * LIDV2_V1_ITEM_SIZE",
        "lyrics_identity_v2_init:",
        "lyrics_identity_v2_validate:",
        "lyrics_identity_v2_migrate_from_v1:",
        "lyrics_identity_v2_build_from_ids:",
        "lyrics_identity_v2_serialize:",
        "lyrics_identity_v2_deserialize:",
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
        "lyrics_identity_constants.inc",
        "lyrics_identity.inc",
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

    require("lyrics_identity_v2.inc" not in production, "v2 核心被意外接入生产入口")
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "lyrics_identity_v2.inc":
            continue
        text = read_source(path)
        require(
            "lyrics_identity_v2.inc" not in text,
            f"v2 核心被其他生产模块引入：{path.name}",
        )
        require("MPLIDS02" not in text, f"lyrics v2 magic 与其他域冲突：{path.name}")

    for unchanged in (
        "LYRICS_IDS_VERSION       equ 1",
        "LYRICS_IDS_HEADER_SIZE   equ 48",
        "LYRICS_IDS_RECORD_SIZE   equ 8",
        "LYRICS_IDS_HDR_GENERATION equ 16",
        "LYRICS_IDS_HDR_DIGEST     equ 24",
        "LYRICS_IDS_HDR_COUNT      equ 32",
        "LYRICS_IDS_HDR_FLAGS      equ 36",
        "LYRICS_IDS_HDR_CHECKSUM   equ 40",
        "LYRICS_IDS_FLAG_COMPLETE  equ 1",
    ):
        require(unchanged in v1_constants, f"v1 lyrics 布局被改动：{unchanged}")
    for unchanged in (
        "db 'MPLIDS01'",
        "cmp dword [rcx+4], 3",
        "cmp eax, MAX_TRACKS",
        "LYRICS_IDS_FLAG_COMPLETE",
        "LYRICS_IDS_HDR_DIGEST",
        "LYRICS_IDS_HDR_GENERATION",
    ):
        require(unchanged in v1_lyrics, f"v1 lyrics 语义被改动：{unchanged}")
    require(
        "MAX_TRACKS  equ 256" in read_source(ROOT / "src" / "extras.inc"),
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
        harness_obj = WORK / "test_v24_feat05_lyrics_v2.obj"
        executable = WORK / "test_v24_feat05_lyrics_v2.exe"
        checked(
            [
                str(NASM),
                "-f",
                "win64",
                "-I",
                str(ROOT / "src"),
                "-o",
                str(harness_obj),
                str(ROOT / "tools" / "test_v24_feat05_lyrics_v2.asm"),
            ]
        )
        checked(
            [
                str(LLD),
                "/nologo",
                "/subsystem:windows",
                "/entry:feat05_lyrics_v2_entry",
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
        "FEAT05 lyrics v2: PASS (真实 v1 活动/不活动屏障迁移逐字段保留；"
        "empty/3/300/4096 往返；4097、零/重复 ID 及跨域拒绝；"
        "magic/version/len/count/checksum/截断/未来均不部分输出；"
        "原 v1 缓冲不变；验证目录已清理)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
