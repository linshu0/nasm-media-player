#!/usr/bin/env python3
"""FEAT05 custom/history 顺序侧存 v2 独立纯内存测试（每命令 15 秒）。"""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-ordered-v2"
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
        stdout = error.stdout.decode("utf-8", "replace") if isinstance(error.stdout, bytes) else error.stdout
        stderr = error.stderr.decode("utf-8", "replace") if isinstance(error.stderr, bytes) else error.stderr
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
    source = (ROOT / "src" / "ordered_identity_v2.inc").read_text(encoding="utf-8")
    harness = (ROOT / "tools" / "test_v24_feat05_ordered_v2.asm").read_text(encoding="utf-8")
    v1_constants = (ROOT / "src" / "ordered_identity_constants.inc").read_text(encoding="utf-8")
    v1_ordered = (ROOT / "src" / "ordered_identity.inc").read_text(encoding="utf-8")
    production = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")

    for contract in (
        "OIDV2_CAPACITY             equ 4096",
        "OIDV2_HEADER_SIZE          equ 48",
        "OIDV2_VERSION              equ 2",
        "OIDV2_CUSTOM_MAGIC         equ 0x323053444943504D",
        "OIDV2_HISTORY_MAGIC        equ 0x323053444948504D",
        "OIDV2_HDR_GENERATION       equ 16",
        "OIDV2_HDR_OLD_DAT_DIGEST   equ 24",
        "OIDV2_V1_CUSTOM_CAPACITY   equ 256",
        "OIDV2_V1_HISTORY_CAPACITY  equ 64",
        "ordered_identity_v2_init:",
        "ordered_identity_v2_validate:",
        "ordered_identity_v2_migrate_from_v1:",
        "ordered_identity_v2_build_from_ids:",
        "ordered_identity_v2_serialize:",
        "ordered_identity_v2_deserialize:",
        "旧 DAT 的域内 FNV-64 摘要",
        "所有接口只处理调用者内存",
    ):
        require(contract in source, f"v2 静态契约缺失：{contract}")

    for forbidden in (
        "__imp_", "CreateFile", "ReadFile", "WriteFile", "MessageBox",
        "g_track_count", "identity_runtime", "write_file_atomic",
    ):
        require(forbidden not in source, f"独立纯内存核心出现生产或文件耦合：{forbidden}")
    for forbidden in ("__imp_CreateFile", "__imp_ReadFile", "__imp_WriteFile"):
        require(forbidden not in harness, f"纯内存夹具引入了文件操作：{forbidden}")

    require("ordered_identity_v2.inc" not in production, "v2 核心被接入生产入口")
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "ordered_identity_v2.inc":
            continue
        text = path.read_text(encoding="utf-8")
        require("ordered_identity_v2.inc" not in text, f"v2 核心被其他模块引入：{path.name}")

    for unchanged in (
        "ORDERED_IDS_VERSION         equ 1",
        "ORDERED_IDS_HEADER_SIZE     equ 48",
        "ORDERED_IDS_ITEM_SIZE       equ 8",
        "ORDERED_IDS_HEADER_CHECKSUM equ 40",
        "HISTORY_IDS_MAX_ITEMS       equ 64",
    ):
        require(unchanged in v1_constants, f"v1 顺序侧存布局被改动：{unchanged}")
    for unchanged in (
        "db 'MPCIDS01'", "db 'MPHIDS01'",
        "mov [r10+rcx*8+ORDERED_IDS_HEADER_SIZE], rax",
        "cmp [r10+rdx*8+ORDERED_IDS_HEADER_SIZE], rax",
        "call ordered_identity_fnv",
    ):
        require(unchanged in v1_ordered, f"v1 顺序与摘要语义被改动：{unchanged}")
    require(
        "MAX_TRACKS  equ 256" in (ROOT / "src" / "extras.inc").read_text(encoding="utf-8"),
        "MAX_TRACKS 生产容量被改动",
    )


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()), "拒绝清理越界测试目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        harness_obj = WORK / "test_v24_feat05_ordered_v2.obj"
        executable = WORK / "test_v24_feat05_ordered_v2.exe"
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_feat05_ordered_v2.asm"),
            ]
        )
        checked(
            [
                str(LLD), "/nologo", "/subsystem:windows",
                "/entry:feat05_ordered_v2_entry", "/machine:x64", "/nodefaultlib",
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
        "FEAT05 ordered v2: PASS (pure-memory custom/history v1 migration and byte preservation; "
        "empty/3/300/4096 roundtrip, 4097 rejection; domain magic, generation and old-DAT digest retention; "
        "truncated/extra/future/length/count/checksum/zero/duplicate failures leave output untouched; "
        "temporary verification directory removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
