#!/usr/bin/env python3
"""FEAT05 v2 身份册独立文件 IO、首次迁移、备份和回滚测试（20 秒限时）。"""

from __future__ import annotations

import shutil
import struct
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-identity-v2-store"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 20
V1_SIZE = 48 + 256 * 1072
V2_SIZE = 48 + 4096 * 1072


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
    source = (ROOT / "src" / "track_identity_v2_store.inc").read_text(encoding="utf-8")
    production = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    for contract in (
        "identity_v2_store_load_or_migrate",
        "identity_v2_store_save",
        "identity_validate",
        "write_file_atomic",
        "IDV2_STORE_MIGRATED",
        "IDV2_STORE_FUTURE",
        "不替换目标",
    ):
        require(contract in source, f"store 静态契约缺失：{contract}")
    require("track_ids_v" not in source, "store 不应硬编码真实数据文件名或目录")
    require("track_identity_v2_store.inc" not in production, "store 被意外接入生产")
    for forbidden in ("MessageBox", "GetModuleFileName", "g_data"):
        require(forbidden not in source, f"独立 store 出现生产/GUI 耦合：{forbidden}")


def check_files() -> None:
    unicode_dir = WORK / "数据"
    u_v1 = unicode_dir / "track_ids_v1.dat"
    u_v2 = unicode_dir / "track_ids_v2.dat"
    u_bak = unicode_dir / "track_ids_v1.dat.bak"

    for path in (u_v1, u_v2, u_bak):
        require(path.is_file(), f"Unicode 迁移产物缺失：{path.name}")
    require(u_v1.stat().st_size == V1_SIZE and u_bak.read_bytes() == u_v1.read_bytes(), "Unicode v1/备份不相同")
    require(u_v2.stat().st_size == V2_SIZE, "Unicode v2 长度错误")
    require(u_v2.read_bytes()[:8] == b"MPTRKID2", "Unicode v2 magic 错误")

    # 同一真实 v1 夹具生成的良好副本必须与 Unicode 源逐字节一致。
    original = u_v1.read_bytes()
    for name in ("c_v1.dat", "f_v1.dat", "t_v1.dat", "mf_v1.dat"):
        require((WORK / name).read_bytes() == original, f"{name} 被意外改动")

    c_v2 = (WORK / "c_v2.dat").read_bytes()
    require(len(c_v2) == V2_SIZE and c_v2[:8] != b"MPTRKID2", "损坏 v2 被覆盖或修复")
    future = (WORK / "f_v2.dat").read_bytes()
    require(len(future) == V2_SIZE and future[:8] == b"MPTRKID2", "未来 v2 magic 被改写")
    require(struct.unpack_from("<I", future, 8)[0] == 3, "未来 v2 版本被改写")
    require(not (WORK / "f_v1.dat.bak").exists(), "拒绝未来 v2 时创建了备份")
    require((WORK / "t_v2.dat").stat().st_size == 10, "截断 v2 被覆盖")
    require(not (WORK / "t_v1.dat.bak").exists(), "拒绝截断 v2 时创建了备份")

    bad_v1 = (WORK / "dv1.dat").read_bytes()
    require(len(bad_v1) == V1_SIZE and bad_v1[:8] != original[:8], "损坏 v1 被覆盖")
    require(not (WORK / "dv2.dat").exists() and not (WORK / "dv1.dat.bak").exists(), "坏 v1 被迁移")
    future_v1 = (WORK / "fv1.dat").read_bytes()
    require(struct.unpack_from("<I", future_v1, 8)[0] == 2, "未来 v1 被改写")
    require(not (WORK / "fv2.dat").exists() and not (WORK / "fv1.dat.bak").exists(), "未来 v1 被迁移")

    require(not (WORK / "n_v1.dat").exists() and (WORK / "n_v2.dat").stat().st_size == V2_SIZE, "新册写盘结果错误")
    require(not (WORK / "n_v1.dat.bak").exists(), "新册错误创建备份")
    require((WORK / "mf_v1.dat").read_bytes() == original, "迁移失败改坏 v1")
    require((WORK / "mf_v1.dat.bak").read_bytes() == original, "迁移失败备份不完整")
    require(not (WORK / "mf_v2.dat").exists(), "迁移失败留下 v2")
    sentinel = WORK / "mf_v2.dat.tmp"
    require(sentinel.is_dir(), "测试注入的冲突目录被不安全删除")

    old_saved = (WORK / "s_v2.dat").read_bytes()
    expected = (WORK / "se.dat").read_bytes()
    require(len(expected) == V2_SIZE and old_saved == expected, "保存失败没有保留旧 v2")
    require(not (WORK / "s_v2.dat.bak").exists(), "保存新 v2 时错误创建备份")

    leftovers = [
        p.relative_to(WORK).as_posix()
        for p in WORK.rglob("*.tmp")
        if p != sentinel
    ]
    require(not leftovers, f"原子写临时文件残留：{leftovers}")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()), "拒绝清理越界测试目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    (WORK / "数据").mkdir()
    # 这是测试注入的既有目录，store 必须只让 CREATE_NEW 失败，不能删掉它。
    (WORK / "mf_v2.dat.tmp").mkdir()
    try:
        product_obj = WORK / "mediaplayer_production.obj"
        harness_obj = WORK / "test_v24_feat05_identity_v2_store.obj"
        executable = WORK / "test_v24_feat05_identity_v2_store.exe"
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(product_obj), str(ROOT / "src" / "mediaplayer.asm"),
            ]
        )
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_feat05_identity_v2_store.asm"),
            ]
        )
        libraries = [
            IMPORTS / f"{name}.lib"
            for name in (
                "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
                "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
            )
        ]
        checked(
            [
                str(LLD), "/nologo", "/subsystem:windows",
                "/entry:feat05_identity_v2_store_entry", "/machine:x64", "/nodefaultlib",
                f"/out:{executable}", str(harness_obj), str(product_obj), *map(str, libraries),
            ]
        )
        process = checked([str(executable)], cwd=WORK)
        require(process.stdout == "" and process.stderr == "", "隔离夹具产生了未预期输出")
        check_files()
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
        "FEAT05 v2 store: PASS（Unicode 临时文件、真实 v1 迁移与字节校验、"
        "首次备份、重复加载、删除回滚、损坏/未来/截断拒绝、坏 v1 拒绝、"
        "原子保存失败、目标发布失败、临时文件清理；测试目录已移除）"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
