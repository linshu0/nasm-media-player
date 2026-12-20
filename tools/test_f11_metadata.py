#!/usr/bin/env python3
"""Build and run the isolated F-11 stage 7 metadata identity fixture."""

from __future__ import annotations

import shutil
import struct
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "f11-metadata-test"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"

META_TOTAL = 16 + 256 * 2080
SIDE_TOTAL = 48 + 256 * 8
FNV_OFFSET = 0xCBF29CE484222325
FNV_PRIME = 0x00000100000001B3

CASES = {
    1: "legacy",
    2: "roundtrip",
    3: "reorder",
    4: "modify",
    5: "noid-save",
    6: "duplicate",
    7: "missing-id",
    8: "out-of-range",
    9: "unresolved",
    10: "corrupt-block",
    11: "future-block",
    12: "generation",
    13: "digest",
    14: "clear",
    15: "sidecar-io",
    16: "revive",
}


def fnv1a64(data: bytes, initial: int = FNV_OFFSET) -> int:
    value = initial
    for byte in data:
        value ^= byte
        value = (value * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return value


def reset_work_dir() -> None:
    root = ROOT.resolve()
    target = WORK.resolve(strict=False)
    if target == root or root not in target.parents:
        raise RuntimeError(f"unsafe isolated directory: {target}")
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    for case in CASES.values():
        (target / case).mkdir()


def run_checked(args: list[str], label: str) -> None:
    result = subprocess.run(args, cwd=ROOT, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"{label} failed with exit code {result.returncode}")


def build_fixture() -> Path:
    product = WORK / "mediaplayer_f11_metadata.obj"
    harness = WORK / "f11_metadata_test.obj"
    exe = WORK / "f11_metadata_test.exe"
    product_source = WORK / "mediaplayer_f11_metadata.asm"
    exports = (
        "global metadata_save, metadata_load, metadata_clear_imported, metadata_build_path\n"
        "global g_meta_buf, g_meta_path\n"
        "global g_meta_identity_buf, g_meta_identity_path\n"
        "global g_meta_identity_load_status, g_meta_identity_save_status, g_meta_identity_save_blocked\n"
        "global metadata_identity_set_checksum, metadata_identity_build_path\n"
        "global g_identity_runtime_slot_ids, g_track_count, g_tracks, g_path_buf\n"
        "global write_file_atomic\n"
    )
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    product_source.write_text(exports + source, encoding="utf-8")
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(product), str(product_source),
    ], "product assembly")
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(harness), str(ROOT / "tools" / "f11_metadata_test.asm"),
    ], "fixture assembly")
    lib_names = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )
    run_checked([
        str(LLD), "/nologo", "/subsystem:windows",
        "/entry:f11_metadata_test_entry", "/machine:x64", "/nodefaultlib",
        f"/out:{exe}", str(harness), str(product),
        *(str(IMPORTS / f"{name}.lib") for name in lib_names),
    ], "fixture link")
    return exe


def read_meta(case: str) -> bytes:
    data = (WORK / case / "metadata.dat").read_bytes()
    if len(data) != META_TOTAL or data[:8] != b"META\x02\0\0\0":
        raise RuntimeError(f"{case}: metadata.dat is not fixed v2 layout")
    return data


def payload_word(meta: bytes, slot: int) -> int:
    return struct.unpack_from("<H", meta, 16 + slot * 2080)[0]


def payloads(case: str) -> str:
    meta = read_meta(case)
    return "".join(chr(payload_word(meta, slot)) for slot in range(3))


def read_side(case: str) -> bytes:
    data = (WORK / case / "metadata_ids_v1.dat").read_bytes()
    if len(data) != SIDE_TOTAL or data[:8] != b"MPMIDS01":
        raise RuntimeError(f"{case}: sidecar magic or fixed size is wrong")
    if struct.unpack_from("<I", data, 8)[0] != 1 or struct.unpack_from("<I", data, 12)[0] != 48:
        raise RuntimeError(f"{case}: sidecar version/header size is wrong")
    return data


def fields(side: bytes) -> tuple[int, int, int, int, list[int]]:
    generation, digest = struct.unpack_from("<QQ", side, 16)
    count, flags = struct.unpack_from("<II", side, 32)
    ids = list(struct.unpack_from("<256Q", side, 48))
    return generation, digest, count, flags, ids


def checksum(side: bytes) -> int:
    first = fnv1a64(side[:40])
    return fnv1a64(side[48:], first)


def valid_side(case: str) -> tuple[bytes, tuple[int, int, int, int, list[int]]]:
    side = read_side(case)
    info = fields(side)
    if struct.unpack_from("<Q", side, 40)[0] != checksum(side):
        raise RuntimeError(f"{case}: sidecar checksum mismatch")
    generation, _digest, count, flags, ids = info
    if generation == 0 or flags not in (0, 1):
        raise RuntimeError(f"{case}: invalid generation/flags")
    if flags == 0 and count != 0:
        raise RuntimeError(f"{case}: inactive barrier has active records")
    if flags == 1 and (count > 256 or any(x == 0 for x in ids[:count]) or any(ids[count:])):
        raise RuntimeError(f"{case}: active mapping has bad count/ID shape")
    return side, info


def expect_payloads(case: str, expected: str) -> None:
    actual = payloads(case)
    if actual != expected:
        raise RuntimeError(f"{case}: payload slots {actual!r} != {expected!r}")


def main() -> int:
    reset_work_dir()
    exe = build_fixture()
    for mode, case in CASES.items():
        result = subprocess.run(
            [str(exe), str(WORK), str(WORK / case), str(mode)],
            cwd=WORK,
            timeout=30,
            check=False,
        )
        if result.returncode != 0:
            raise RuntimeError(f"{case}: isolated checks failed at checkpoint {result.returncode}")

    if (WORK / "legacy" / "metadata_ids_v1.dat").exists():
        raise RuntimeError("legacy: sidecar unexpectedly created by load")
    expect_payloads("legacy", "ABC")

    for case in ("roundtrip", "reorder"):
        meta = read_meta(case)
        side, info = valid_side(case)
        generation, digest, count, flags, ids = info
        if generation == 0 or digest != fnv1a64(meta) or count != 3 or flags != 1:
            raise RuntimeError(f"{case}: sidecar does not bind complete v2 metadata")
        if len(set(ids[:3])) != 3 or any(ids[3:]):
            raise RuntimeError(f"{case}: sidecar IDs are not unique/complete")
        expect_payloads(case, "ABC")

    modified = read_meta("modify")
    _side, info = valid_side("modify")
    if info[1] != fnv1a64(modified) or info[2] != 3:
        raise RuntimeError("modify: digest did not follow the changed metadata bytes")
    expect_payloads("modify", "ADC")

    side, info = valid_side("noid-save")
    if info[3] != 0 or info[2] != 0:
        raise RuntimeError("noid-save: missing ID did not produce an inactive barrier")
    expect_payloads("noid-save", "ADC")

    duplicate = read_side("duplicate")
    dup_fields = fields(duplicate)
    if struct.unpack_from("<Q", duplicate, 40)[0] != checksum(duplicate):
        raise RuntimeError("duplicate: test fixture checksum was not valid")
    if dup_fields[4][0] == 0 or dup_fields[4][0] != dup_fields[4][1]:
        raise RuntimeError("duplicate: expected duplicate ID fixture")
    expect_payloads("duplicate", "ABC")

    missing = read_side("missing-id")
    if struct.unpack_from("<Q", missing, 40)[0] != checksum(missing):
        raise RuntimeError("missing-id: test fixture checksum was not valid")
    if 0 not in fields(missing)[4][:3]:
        raise RuntimeError("missing-id: expected zero ID record")
    expect_payloads("missing-id", "ABC")

    for case in ("out-of-range", "unresolved"):
        valid_side(case)
        expect_payloads(case, "ABC")

    corrupt = (WORK / "corrupt-block" / "metadata_ids_v1.dat").read_bytes()
    if len(corrupt) != SIDE_TOTAL or struct.unpack_from("<Q", corrupt, 40)[0] == checksum(corrupt):
        raise RuntimeError("corrupt-block: damaged sidecar was overwritten or repaired")
    expect_payloads("corrupt-block", "ABC")

    future = (WORK / "future-block" / "metadata_ids_v1.dat").read_bytes()
    if struct.unpack_from("<I", future, 8)[0] != 2:
        raise RuntimeError("future-block: future sidecar was overwritten")
    expect_payloads("future-block", "ABC")

    _side, info = valid_side("generation")
    book = (WORK / "generation" / "track_ids_v1.dat").read_bytes()
    if info[0] == struct.unpack_from("<Q", book, 16)[0]:
        raise RuntimeError("generation: fixture did not contain mismatched generation")
    expect_payloads("generation", "ABC")

    meta = read_meta("digest")
    _side, info = valid_side("digest")
    if info[1] == fnv1a64(meta):
        raise RuntimeError("digest: fixture digest unexpectedly matched")
    expect_payloads("digest", "ADC")

    clear_meta = read_meta("clear")
    _side, info = valid_side("clear")
    clear_book = (WORK / "clear" / "track_ids_v1.dat").read_bytes()
    if info[2] != 0 or info[3] != 1:
        raise RuntimeError("clear: expected an active empty mapping after clear save")
    if info[0] != struct.unpack_from("<Q", clear_book, 16)[0] or info[0] <= 1:
        raise RuntimeError("clear: generation did not advance and bind the new sidecar")
    if info[1] != fnv1a64(clear_meta) or any(payload_word(clear_meta, n) for n in range(3)):
        raise RuntimeError("clear: old metadata payload survived the clear")

    _side, info = valid_side("sidecar-io")
    io_meta = read_meta("sidecar-io")
    if info[1] == fnv1a64(io_meta):
        raise RuntimeError("sidecar-io: failed sidecar save unexpectedly committed new digest")
    expect_payloads("sidecar-io", "ADC")

    revive_meta = read_meta("revive")
    _side, info = valid_side("revive")
    revive_book = (WORK / "revive" / "track_ids_v1.dat").read_bytes()
    if (
        info[1] != fnv1a64(revive_meta)
        or info[2] != 3
        or info[3] != 1
        or info[0] != struct.unpack_from("<Q", revive_book, 16)[0]
        or info[0] <= 1
        or len(set(info[4][:3])) != 3
    ):
        raise RuntimeError("revive: current-generation metadata binding is incomplete")
    expect_payloads("revive", "CAB")

    leftovers = list(WORK.rglob("*.tmp"))
    if leftovers:
        raise RuntimeError(f"isolated run left temporary files: {leftovers}")

    print("F11 metadata identity: PASS (16 isolated groups; no user data)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
