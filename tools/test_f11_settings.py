#!/usr/bin/env python3
"""Build and run the isolated F-11 stage 5 settings identity fixture."""

from __future__ import annotations

import shutil
import struct
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "f11-settings-test"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"

CASES = (
    "legacy", "roundtrip", "late", "duplicate", "oor", "corrupt",
    "future", "digest", "stale", "noid", "clear", "orphanfuture", "default",
)


def fnv1a64(data: bytes) -> int:
    value = 0xCBF29CE484222325
    for byte in data:
        value ^= byte
        value = (value * 0x00000100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def reset_work_dir() -> None:
    root = ROOT.resolve()
    target = WORK.resolve(strict=False)
    if target == root or root not in target.parents:
        raise RuntimeError(f"unsafe isolated directory: {target}")
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    for case in CASES:
        (target / case).mkdir()


def run_checked(args: list[str], label: str) -> None:
    result = subprocess.run(args, cwd=ROOT, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"{label} failed with exit code {result.returncode}")


def read_side(case: str) -> bytes:
    path = WORK / case / "settings_ids_v1.dat"
    data = path.read_bytes()
    if len(data) != 56:
        raise RuntimeError(f"{case}: sidecar size {len(data)} != 56")
    return data


def check_side(case: str, *, active: bool, track_id: int = 0) -> tuple[bytes, bytes]:
    settings = (WORK / case / "settings.dat").read_bytes()
    if len(settings) != 668 or settings[:8] != b"SETT\x09\0\0\0":
        raise RuntimeError(f"{case}: legacy settings is not v9/668")
    side = read_side(case)
    if side[:8] != b"MPSIDS01" or struct.unpack_from("<I", side, 8)[0] != 1:
        raise RuntimeError(f"{case}: bad sidecar magic/version")
    if struct.unpack_from("<I", side, 12)[0] != 56:
        raise RuntimeError(f"{case}: bad sidecar header size")
    flags = struct.unpack_from("<I", side, 40)[0]
    actual_id = struct.unpack_from("<Q", side, 32)[0]
    if flags != (1 if active else 0) or actual_id != (track_id if active else 0):
        raise RuntimeError(f"{case}: unexpected flags/id {flags}/{actual_id}")
    checksum = struct.unpack_from("<Q", side, 48)[0]
    if checksum != fnv1a64(side[:48]):
        raise RuntimeError(f"{case}: sidecar checksum mismatch")
    digest = struct.unpack_from("<Q", side, 24)[0]
    return settings, side if digest == fnv1a64(settings) else b""


def main() -> int:
    reset_work_dir()
    product = WORK / "mediaplayer_f11_settings.obj"
    harness = WORK / "f11_settings_test.obj"
    exe = WORK / "f11_settings_test.exe"
    product_source = WORK / "mediaplayer_f11_settings.asm"
    exports = (
        "global settings_save, settings_load\n"
        "global g_settings_theme, g_settings_resume, g_settings_last_track, g_settings_last_pos\n"
        "global g_identity_runtime_slot_ids\n"
    )
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    product_source.write_text(exports + source, encoding="utf-8")

    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(product), str(product_source),
    ], "product assembly")
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(harness), str(ROOT / "tools" / "f11_settings_test.asm"),
    ], "fixture assembly")

    lib_names = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )
    link = [
        str(LLD), "/nologo", "/subsystem:windows",
        "/entry:f11_settings_test_entry", "/machine:x64", "/nodefaultlib",
        f"/out:{exe}", str(harness), str(product),
        *(str(IMPORTS / f"{name}.lib") for name in lib_names),
    ]
    run_checked(link, "fixture link")

    result = subprocess.run([str(exe), str(WORK)], cwd=WORK, timeout=60, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"isolated checks failed at checkpoint {result.returncode}")

    # 兼容旧文件、最终重排采用、延迟启动采用和跨代回退的持久文件检查。
    legacy_settings = (WORK / "legacy" / "settings.dat").read_bytes()
    if len(legacy_settings) != 668 or (WORK / "legacy" / "settings_ids_v1.dat").exists():
        raise RuntimeError("legacy: expected v9/668 without sidecar")
    for case in CASES[1:]:
        settings = (WORK / case / "settings.dat").read_bytes()
        if len(settings) != 668 or settings[:8] != b"SETT\x09\0\0\0":
            raise RuntimeError(f"{case}: expected unchanged v9/668")

    check_side("roundtrip", active=True, track_id=2)
    check_side("late", active=True, track_id=2)
    check_side("duplicate", active=True, track_id=2)
    check_side("oor", active=True, track_id=2)

    corrupt = read_side("corrupt")
    if corrupt[:8] == b"MPSIDS01":
        raise RuntimeError("corrupt: blocked save overwrote damaged sidecar")
    future = read_side("future")
    if struct.unpack_from("<I", future, 8)[0] != 2:
        raise RuntimeError("future: blocked save overwrote future sidecar")
    orphan = read_side("orphanfuture")
    if struct.unpack_from("<I", orphan, 8)[0] != 2:
        raise RuntimeError("orphanfuture: missing-settings save overwrote future sidecar")

    check_side("digest", active=True, track_id=2)
    check_side("stale", active=True, track_id=1)
    check_side("noid", active=False)
    check_side("default", active=False)

    clear_settings, clear_side = check_side("clear", active=True, track_id=2)
    if not clear_side:
        raise RuntimeError("clear: paired digest was not preserved")
    book = (WORK / "clear" / "track_ids_v1.dat").read_bytes()
    if struct.unpack_from("<Q", clear_side, 16)[0] >= struct.unpack_from("<Q", book, 16)[0]:
        raise RuntimeError("clear: identity generation did not advance")

    leftovers = list(WORK.rglob("*.tmp"))
    if leftovers:
        raise RuntimeError(f"isolated run left temporary files: {leftovers}")

    print("F11 settings identity: PASS (14 isolated groups; no user data)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
