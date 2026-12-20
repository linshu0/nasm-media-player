#!/usr/bin/env python3
"""Build and run the isolated F-11 stage 8 lyrics identity fixture."""

from __future__ import annotations

import shutil
import struct
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "f11-lyrics-test"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"

LYRICS_SIZE = 16 + 256 * 4096
IDS_SIZE = 48 + 256 * 8
CASES = (
    "legacy", "roundtrip", "reorder", "duplicate", "oor", "missing",
    "orphan", "corrupt", "future", "digest", "generation", "clear",
    "revive", "noid", "sidefail",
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


def read_pair(case: str) -> tuple[bytes, bytes]:
    lyrics = (WORK / case / "lyrics.dat").read_bytes()
    if len(lyrics) != LYRICS_SIZE or lyrics[:8] != b"LYRC\x03\0\0\0":
        raise RuntimeError(f"{case}: legacy lyrics.dat is not v3/fixed size")
    side = (WORK / case / "lyrics_ids_v1.dat").read_bytes()
    if len(side) != IDS_SIZE or side[:8] != b"MPLIDS01":
        raise RuntimeError(f"{case}: bad sidecar magic/size")
    return lyrics, side


def unpack_side(side: bytes) -> tuple[int, int, int, int, list[int]]:
    version, header_size = struct.unpack_from("<II", side, 8)
    generation, digest, count, flags, checksum = struct.unpack_from("<QQIIQ", side, 16)
    if header_size != 48:
        raise RuntimeError("sidecar header size is not 48")
    if checksum != fnv1a64(side[:40] + side[48:]):
        raise RuntimeError("sidecar overall checksum mismatch")
    ids = list(struct.unpack_from("<256Q", side, 48))
    return version, generation, digest, flags | (count << 32), ids


def validate_pair(case: str, *, active: bool) -> tuple[bytes, bytes]:
    lyrics, side = read_pair(case)
    version, generation, digest, packed, ids = unpack_side(side)
    count = packed >> 32
    flags = packed & 0xFFFFFFFF
    if version != 1:
        raise RuntimeError(f"{case}: unexpected sidecar version {version}")
    if digest != fnv1a64(lyrics):
        raise RuntimeError(f"{case}: sidecar digest does not bind lyrics.dat")
    if generation == 0:
        raise RuntimeError(f"{case}: zero identity generation")
    if active:
        if flags != 1 or count != 3 or ids[:3] != [1, 2, 3]:
            raise RuntimeError(f"{case}: expected complete 1/2/3 binding")
    else:
        if flags != 0 or count != 0 or any(ids):
            raise RuntimeError(f"{case}: expected inactive full barrier")
    return lyrics, side


def main() -> int:
    reset_work_dir()
    product = WORK / "mediaplayer_f11_lyrics.obj"
    harness = WORK / "f11_lyrics_test.obj"
    exe = WORK / "f11_lyrics_test.exe"
    product_source = WORK / "mediaplayer_f11_lyrics.asm"
    exports = (
        "global lyrics_load, lyrics_save, lyrics_clear_imported, lyrics_build_path\n"
        "global lyrics_identity_build_path, lyrics_identity_set_checksum\n"
        "global parse_lrc_time_span\n"
        "global g_lyrics_buf, g_lyrics_path, g_lyrics_identity_path, g_lyrics_identity_buf\n"
        "global g_lyrics_identity_load_status, g_lyrics_identity_save_status\n"
        "global g_lyrics_identity_save_blocked, g_identity_runtime_slot_ids\n"
        "global g_track_count, g_path_buf, g_lrc_loaded, g_lrc_dirty\n"
    )
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    product_source.write_text(exports + source, encoding="utf-8")

    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(product), str(product_source),
    ], "product assembly")
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(harness), str(ROOT / "tools" / "f11_lyrics_test.asm"),
    ], "fixture assembly")

    lib_names = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )
    run_checked([
        str(LLD), "/nologo", "/subsystem:windows", "/entry:f11_lyrics_test_entry",
        "/machine:x64", "/nodefaultlib", f"/out:{exe}", str(harness), str(product),
        *(str(IMPORTS / f"{name}.lib") for name in lib_names),
    ], "fixture link")

    result = subprocess.run([str(exe), str(WORK)], cwd=WORK, timeout=60, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"isolated checks failed at checkpoint {result.returncode}")

    if (WORK / "legacy" / "lyrics_ids_v1.dat").exists():
        raise RuntimeError("legacy: sidecar was not absent")
    legacy = (WORK / "legacy" / "lyrics.dat").read_bytes()
    if len(legacy) != LYRICS_SIZE or legacy[:8] != b"LYRC\x03\0\0\0":
        raise RuntimeError("legacy: lyrics.dat format changed")

    for case in ("roundtrip", "reorder", "revive", "sidefail"):
        validate_pair(case, active=True)
    _, revive_side = read_pair("revive")
    revive_gen = struct.unpack_from("<Q", revive_side, 16)[0]
    revive_book = (WORK / "revive" / "track_ids_v1.dat").read_bytes()
    if revive_gen != struct.unpack_from("<Q", revive_book, 16)[0]:
        raise RuntimeError("revive: revived IDs were not saved at the new generation")

    duplicate_lyrics, duplicate = read_pair("duplicate")
    _, _, duplicate_digest, _, duplicate_ids = unpack_side(duplicate)
    if duplicate_digest != fnv1a64(duplicate_lyrics) or duplicate_ids[:3] != [1, 2, 2]:
        raise RuntimeError("duplicate: invalid test corpus")
    oor_lyrics, oor = read_pair("oor")
    _, _, oor_digest, _, oor_ids = unpack_side(oor)
    if oor_digest != fnv1a64(oor_lyrics) or oor_ids[:3] != [1, 2, 999]:
        raise RuntimeError("oor: invalid test corpus")
    missing_lyrics, missing = read_pair("missing")
    _, _, missing_digest, packed, missing_ids = unpack_side(missing)
    if missing_digest != fnv1a64(missing_lyrics) or (packed >> 32) != 2 or missing_ids[:3] != [1, 2, 0]:
        raise RuntimeError("missing: invalid test corpus")
    orphan_lyrics, orphan = read_pair("orphan")
    _, _, orphan_digest, packed, orphan_ids = unpack_side(orphan)
    if orphan_digest != fnv1a64(orphan_lyrics) or packed != (3 << 32) | 1 or orphan_ids[:3] != [1, 2, 3]:
        raise RuntimeError("orphan: invalid test corpus")

    corrupt_lyrics = (WORK / "corrupt" / "lyrics.dat").read_bytes()
    if len(corrupt_lyrics) != LYRICS_SIZE or corrupt_lyrics[:8] != b"LYRC\x03\0\0\0":
        raise RuntimeError("corrupt: legacy lyrics.dat changed after blocked sidecar save")
    corrupt = (WORK / "corrupt" / "lyrics_ids_v1.dat").read_bytes()
    if len(corrupt) != IDS_SIZE:
        raise RuntimeError("corrupt: damaged sidecar size changed")
    if corrupt[:8] == b"MPLIDS01":
        raise RuntimeError("corrupt: blocked save overwrote damaged sidecar")
    _, future = read_pair("future")
    if struct.unpack_from("<I", future, 8)[0] != 2:
        raise RuntimeError("future: blocked save overwrote future sidecar")
    digest_lyrics, digest_side = read_pair("digest")
    version, _, digest, _, _ = unpack_side(digest_side)
    if version != 1 or digest == fnv1a64(digest_lyrics):
        raise RuntimeError("digest: mismatch corpus changed unexpectedly")

    for case in ("generation", "clear", "noid"):
        validate_pair(case, active=False)

    generation_lyrics, generation_side = validate_pair("generation", active=False)
    version, side_gen, digest, packed, ids = unpack_side(generation_side)
    book = (WORK / "generation" / "track_ids_v1.dat").read_bytes()
    if side_gen != struct.unpack_from("<Q", book, 16)[0]:
        raise RuntimeError("generation: fallback barrier does not use identity generation")

    leftovers = list(WORK.rglob("*.tmp"))
    if leftovers:
        raise RuntimeError(f"isolated run left temporary files: {leftovers}")

    print("F11 lyrics identity: PASS (16 isolated groups; no user data)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
