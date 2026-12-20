#!/usr/bin/env python3
"""FEAT05 队列 v2 独立文件 IO、首次迁移、备份复核和原子回滚测试（20 秒限时）。"""

from __future__ import annotations

import shutil
import struct
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "feat05-queue-v2-store"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT_SECONDS = 20
IDS = (0x111, 0x333, 0x222)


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


def fnv1a(data: bytes, value: int = 0xCBF29CE484222325) -> int:
    for byte in data:
        value ^= byte
        value = (value * 0x00000100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def queue_bytes(kind: int, generation: int, digest: int, ids: tuple[int, ...]) -> bytes:
    magic = b"MPQIDS01" if kind == 1 else b"MPQIDS02"
    capacity = 256 if kind == 1 else 4096
    prefix = magic + struct.pack("<IIQQII", kind, 48, generation, digest, len(ids), 0 if kind == 1 else capacity)
    body = b"".join(struct.pack("<Q", item) for item in ids)
    return prefix + struct.pack("<Q", fnv1a(prefix + body)) + body


def check_static_contract() -> None:
    source = (ROOT / "src" / "queue_identity_v2_store.inc").read_text(encoding="utf-8")
    production = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    for contract in (
        "queue_identity_v2_store_load_or_migrate",
        "queue_identity_v2_store_save",
        "queue_identity_v2_migrate_from_v1",
        "queue_identity_v2_deserialize",
        "write_file_atomic",
        "QIDV2_STORE_MIGRATED",
        "QIDV2_STORE_FUTURE",
        "不替换目标",
        "逐字节",
    ):
        require(contract in source, f"store 静态契约缺失：{contract}")
    for forbidden in (
        "queue.dat", "queue_ids_v1.dat", "identity_runtime", "MessageBox",
        "GetModuleFileName", "g_data", "g_queue",
    ):
        require(forbidden not in source, f"独立 store 出现生产数据或 GUI 耦合：{forbidden}")
    require("queue_identity_v2_store.inc" not in production, "store 被意外接入生产入口")
    for path in (ROOT / "src").glob("*.inc"):
        if path.name == "queue_identity_v2_store.inc":
            continue
        require(
            "queue_identity_v2_store.inc" not in path.read_text(encoding="utf-8"),
            f"store 被其他源码引入：{path.name}",
        )


def check_files() -> None:
    v1 = queue_bytes(1, 42, 0x0123456789ABCDEF, IDS)
    v2 = queue_bytes(2, 42, 0x0123456789ABCDEF, IDS)
    empty = queue_bytes(2, 1, 0, ())
    unicode_dir = WORK / "数据"
    u_v1 = unicode_dir / "q_v1.dat"
    u_v2 = unicode_dir / "q_v2.dat"
    u_bak = unicode_dir / "q_v1.dat.bak"

    for path in (u_v1, u_v2, u_bak):
        require(path.is_file(), f"Unicode 迁移产物缺失：{path.name}")
    require(len(v1) == 72 and len(v2) == 72 and len(empty) == 48, "独立期望布局错误")
    require(u_v1.read_bytes() == v1 and u_bak.read_bytes() == v1, "Unicode v1/备份不完全相同")
    require(u_v2.read_bytes() == v2, "删除 v2 后没有从原 v1 重新迁移")

    bad_v1 = bytearray(v1)
    bad_v1[40] ^= 1
    future_v1 = bytearray(v1)
    struct.pack_into("<I", future_v1, 8, 2)
    alt_backup = bytearray(v1)
    alt_backup[16] ^= 1
    for name, expected in (
        ("mm_v1.dat", v1),
        ("mm_v1.dat.bak", bytes(alt_backup)),
        ("dv1.dat", bytes(bad_v1)),
        ("fv1.dat", bytes(future_v1)),
        ("mf_v1.dat", v1),
        ("mf_v1.dat.bak", v1),
        ("s_v2.dat", v2),
    ):
        require((WORK / name).read_bytes() == expected, f"{name} 被意外改写")
    for name in ("mm_v2.dat", "dv2.dat", "dv1.dat.bak", "fv2.dat", "fv1.dat.bak"):
        require(not (WORK / name).exists(), f"拒绝路径错误创建了 {name}")
    require((WORK / "n_v2.dat").read_bytes() == empty, "ABSENT 后保存的空 v2 布局错误")
    require(not (WORK / "n_v1.dat").exists() and not (WORK / "n_v1.dat.bak").exists(), "新 v2 错误创建 v1/备份")

    corrupt_magic = bytearray(v2)
    corrupt_magic[0] ^= 1
    future_v2 = bytearray(v2)
    struct.pack_into("<I", future_v2, 8, 3)
    extra = v2 + b"\0"
    for name, expected in (
        ("c_v2.dat", bytes(corrupt_magic)),
        ("f_v2.dat", bytes(future_v2)),
        ("t_v2.dat", v2[:10]),
        ("x_v2.dat", extra),
    ):
        require((WORK / name).read_bytes() == expected, f"拒绝的 v2 被覆盖：{name}")
    require(not (WORK / "sbad.dat").exists(), "非法内存册被保存")
    require(not (WORK / "mf_v2.dat").exists(), "迁移失败留下 v2")
    sentinel = WORK / "mf_v2.dat.tmp"
    require(sentinel.is_dir(), "原子发布冲突目录被删除或替换")
    require(not (WORK / "s_v2.dat.tmp").exists(), "保存失败留下临时文件")

    leftovers = [
        path.relative_to(WORK).as_posix()
        for path in WORK.rglob("*.tmp")
        if path != sentinel
    ]
    require(not leftovers, f"原子写临时文件残留：{leftovers}")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.is_dir() and WORK.resolve().is_relative_to(ROOT.resolve()), "拒绝清理越界测试目录")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    (WORK / "数据").mkdir()
    # 预先存在的目录必须让 v2 的 CREATE/发布路径失败，store 只能返回 IO，不能清掉它。
    (WORK / "mf_v2.dat.tmp").mkdir()
    try:
        product_obj = WORK / "mediaplayer_production.obj"
        harness_obj = WORK / "test_v24_feat05_queue_v2_store.obj"
        executable = WORK / "test_v24_feat05_queue_v2_store.exe"
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(product_obj), str(ROOT / "src" / "mediaplayer.asm"),
            ]
        )
        checked(
            [
                str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
                "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_feat05_queue_v2_store.asm"),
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
                "/entry:feat05_queue_v2_store_entry", "/machine:x64", "/nodefaultlib",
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
        "FEAT05 queue v2 store: PASS（Unicode 临时文件、真实 v1/摘要/代次迁移、首次备份重读复核、"
        "重复加载、删除 v2 重迁、损坏/未来/截断/大小/count/校验/zero/dup 拒绝、坏 v1 与异备份拒绝、"
        "原子保存失败保留旧文件、临时文件清理；验证目录已移除）"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
