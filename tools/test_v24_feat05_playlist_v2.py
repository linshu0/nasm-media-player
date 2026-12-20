#!/usr/bin/env python3
"""FEAT05 playlist 侧存 v2 独立纯内存核心测试（每命令 20 秒限时）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-playlist-v2"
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
            f"20 秒超时：{' '.join(arguments)}\nstdout: {stdout}\nstderr: {stderr}"
        ) from error
    require(
        process.returncode == 0,
        f"命令失败（{process.returncode}）：{' '.join(arguments)}\n"
        f"stdout: {process.stdout}\nstderr: {process.stderr}",
    )
    return process


def read_source(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace")


def check_static_contract() -> None:
    source = read_source(ROOT / "src" / "playlist_identity_v2.inc")
    harness = read_source(ROOT / "tools" / "test_v24_feat05_playlist_v2.asm")
    v1_constants = read_source(ROOT / "src" / "playlist_identity_constants.inc")
    v1_identity = read_source(ROOT / "src" / "playlist_identity.inc")
    playlists = read_source(ROOT / "src" / "playlists.inc")

    for contract in (
        "PIDSV2_MAX_PLAYLISTS       equ 8",
        "PIDSV2_PLAYLIST_CAPACITY   equ 512",
        "PIDSV2_TOTAL_CAPACITY      equ 4096",
        "PIDSV2_HEADER_SIZE         equ 48",
        "PIDSV2_HDR_COUNTS          equ 48",
        "PIDSV2_HDR_IDS             equ 80",
        "PIDSV2_VERSION             equ 2",
        "PIDSV2_HDR_OLD_DAT_DIGEST  equ 24",
        "PIDSV2_HDR_PLAYLISTS_FLAGS equ 36",
        "PIDSV2_PF_INCOMPLETE       equ 0x00000100",
        "playlist_identity_v2_init:",
        "playlist_identity_v2_validate:",
        "playlist_identity_v2_migrate_from_v1:",
        "playlist_identity_v2_build_from_ids:",
        "playlist_identity_v2_serialize:",
        "playlist_identity_v2_deserialize:",
        "每单容量 512，总量 4096",
        "同一歌单内非零 ID 不重复，跨歌单重复合法",
        "不连接生产状态、文件或 GUI",
    ):
        require(contract in source, f"v2 静态契约缺失：{contract}")

    for forbidden in (
        "__imp_",
        "CreateFile",
        "ReadFile",
        "WriteFile",
        "MessageBox",
        "g_user_playlist",
        "identity_runtime",
        "write_file_atomic",
        "playlist_identity_constants.inc",
        "playlist_identity.inc",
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

    require(
        "playlist_identity_v2.inc" not in read_source(ROOT / "src" / "mediaplayer.asm"),
        "v2 核心被意外接入生产入口",
    )
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "playlist_identity_v2.inc":
            continue
        text = read_source(path)
        require(
            "playlist_identity_v2.inc" not in text,
            f"v2 核心被其他生产模块引入：{path.name}",
        )
        require("MPPIDS02" not in text, f"playlist v2 magic 与其他域冲突：{path.name}")

    for unchanged in (
        "PLAYLIST_IDS_VERSION         equ 1",
        "PLAYLIST_IDS_HEADER_SIZE     equ 88",
        "PLAYLIST_IDS_LENGTHS_OFFSET  equ 56",
        "PLAYLIST_IDS_IDS_OFFSET      equ 88",
        "PLAYLIST_IDS_CHECKSUM_OFFSET equ 48",
        "PLAYLIST_IDS_MAX_ITEMS       equ 8*64",
        "PLAYLIST_IDS_FLAG_INCOMPLETE equ 1",
    ):
        require(unchanged in v1_constants, f"v1 playlist 布局被改动：{unchanged}")
    for unchanged in (
        'mov rax, 0x313053444950504D       ; "MPPIDS01"',
        "cmp eax, PLAYLIST_IDS_VERSION",
        "cmp dword [r10+12], PLAYLIST_IDS_HEADER_SIZE",
        "or dword [r10+36], PLAYLIST_IDS_FLAG_INCOMPLETE",
        "cmp eax, 64",
    ):
        require(unchanged in v1_identity, f"v1 playlist 语义被改动：{unchanged}")
    require("PLAYLIST_VERSION equ 3" in playlists, "旧 playlists.dat 被改版")
    require(
        "MAX_TRACKS  equ 256"
        in read_source(ROOT / "src" / "extras.inc"),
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
        harness_obj = WORK / "test_v24_feat05_playlist_v2.obj"
        executable = WORK / "test_v24_feat05_playlist_v2.exe"
        checked(
            [
                str(NASM),
                "-f",
                "win64",
                "-I",
                str(ROOT / "src"),
                "-o",
                str(harness_obj),
                str(ROOT / "tools" / "test_v24_feat05_playlist_v2.asm"),
            ]
        )
        checked(
            [
                str(LLD),
                "/nologo",
                "/subsystem:windows",
                "/entry:feat05_playlist_v2_entry",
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
        "FEAT05 playlist v2: PASS (真实 v1 活动/空歌单/incomplete 屏障迁移保留；"
        "300/4096 往返；单体 513/歌单 9 拒绝；零、同单重复、校验、跨域、截断、"
        "未来版本原子拒绝；原 v1 不变；验证目录已清理)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
