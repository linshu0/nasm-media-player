#!/usr/bin/env python3
"""Build and run the isolated F-11 stage-6 playlist identity checks."""

from __future__ import annotations

import os
import shutil
import struct
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "f11-playlist-test"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"

HEADER = 88
RECORD = 908
LEGACY_MAGIC = 0x4C50504D
SIDE_MAGIC = b"MPPIDS01"

LOAD = {
    "applied": 2,
    "generation": 3,
    "corrupt": 4,
    "future": 5,
    "unresolved": 7,
    "digest": 8,
    "legacy": 10,
    "no_id": 11,
    "duplicate": 12,
}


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


def run_checked(args: list[str], label: str) -> None:
    result = subprocess.run(args, cwd=ROOT, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"{label} failed with exit code {result.returncode}")


def run_action(case: Path, action: int, expected_status: int | None = None) -> None:
    # The application keeps g_path_buf as a directory prefix ending in a slash.
    args = [str(WORK / "f11_playlist_test.exe"), str(case) + "\\", str(action)]
    if expected_status is not None:
        args.append(str(expected_status))
    flags = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
    result = subprocess.run(
        args, cwd=case, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        timeout=30, check=False, creationflags=flags,
    )
    if result.returncode != 0:
        raise RuntimeError(
            f"{case.name}: action {action} failed at fixture checkpoint {result.returncode}"
        )


def build_fixture() -> None:
    product = WORK / "mediaplayer_f11_playlist.obj"
    harness = WORK / "f11_playlist_test.obj"
    exe = WORK / "f11_playlist_test.exe"
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(product), str(ROOT / "src" / "mediaplayer.asm"),
    ], "product assembly")
    run_checked([
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(harness), str(ROOT / "tools" / "f11_playlist_test.asm"),
    ], "fixture assembly")
    lib_names = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )
    run_checked([
        str(LLD), "/nologo", "/subsystem:windows",
        "/entry:f11_playlist_test_entry", "/machine:x64", "/nodefaultlib",
        f"/out:{exe}", str(harness), str(product),
        *(str(IMPORTS / f"{name}.lib") for name in lib_names),
    ], "fixture link")


def clone_base(name: str) -> Path:
    target = WORK / name
    if target.exists():
        raise RuntimeError(f"case already exists: {name}")
    shutil.copytree(WORK / "base", target)
    return target


def legacy_bytes(case: Path) -> bytes:
    return (case / "playlists.dat").read_bytes()


def side_bytes(case: Path) -> bytes:
    return (case / "playlist_ids_v1.dat").read_bytes()


def write_side(case: Path, data: bytearray) -> None:
    checksum = fnv1a64(bytes(data[:48]) + bytes(data[56:]))
    struct.pack_into("<Q", data, 48, checksum)
    (case / "playlist_ids_v1.dat").write_bytes(data)


def unpack_side(data: bytes) -> tuple[int, int, int, int, int, list[int], list[int]]:
    if len(data) < HEADER or data[:8] != SIDE_MAGIC:
        raise RuntimeError("bad sidecar header")
    version, size = struct.unpack_from("<II", data, 8)
    generation, digest = struct.unpack_from("<QQ", data, 16)
    count, flags, total, reserved = struct.unpack_from("<IIII", data, 32)
    expected_size = HEADER + total * 8
    if version != 1 or size != HEADER or reserved != 0 or len(data) != expected_size:
        raise RuntimeError(f"bad sidecar shape: v{version}, header {size}, size {len(data)}")
    if fnv1a64(data[:48] + data[56:]) != struct.unpack_from("<Q", data, 48)[0]:
        raise RuntimeError("sidecar checksum mismatch")
    lengths = list(struct.unpack_from("<8I", data, 56))
    if count > 8 or any(lengths[count:]) or sum(lengths[:count]) != total:
        raise RuntimeError("sidecar lengths/count mismatch")
    if any(length > 64 for length in lengths[:count]):
        raise RuntimeError("sidecar playlist length exceeds 64")
    ids = list(struct.unpack_from(f"<{total}Q", data, HEADER)) if total else []
    return generation, digest, count, flags, total, lengths, ids


def validate_side(
    case: Path,
    lengths: list[int],
    ids: list[int],
    *,
    incomplete: bool = False,
    digest_current: bool = True,
) -> bytes:
    legacy = legacy_bytes(case)
    side = side_bytes(case)
    generation, digest, count, flags, total, got_lengths, got_ids = unpack_side(side)
    if len(legacy) < 12 or legacy[:8] != struct.pack("<II", LEGACY_MAGIC, 3):
        raise RuntimeError(f"{case.name}: legacy file is not v3")
    legacy_count = struct.unpack_from("<I", legacy, 8)[0]
    if len(legacy) != 12 + legacy_count * RECORD:
        raise RuntimeError(f"{case.name}: legacy size does not match v3 records")
    if count != legacy_count:
        raise RuntimeError(f"{case.name}: sidecar playlist count mismatch")
    if got_lengths[:count] != lengths or any(got_lengths[count:]):
        raise RuntimeError(f"{case.name}: sidecar lengths {got_lengths} != {lengths}")
    if got_ids != ids:
        raise RuntimeError(f"{case.name}: sidecar IDs {got_ids} != {ids}")
    if flags != (1 if incomplete else 0):
        raise RuntimeError(f"{case.name}: sidecar flags {flags}")
    if total != sum(lengths) or len(got_ids) != total:
        raise RuntimeError(f"{case.name}: sidecar member total mismatch")
    book = (case / "track_ids_v1.dat").read_bytes()
    if len(book) < 24 or struct.unpack_from("<Q", book, 16)[0] != generation:
        raise RuntimeError(f"{case.name}: sidecar generation is not current")
    if digest_current and digest != fnv1a64(legacy):
        raise RuntimeError(f"{case.name}: sidecar digest does not match legacy bytes")
    return side


def legacy_document(version: int, slots: list[int], with_cover: bool) -> bytes:
    name = "P0 歌单\0".encode("utf-16le")
    name = name + b"\0" * (128 - len(name))
    if version == 1:
        record = name + struct.pack("<I", len(slots))
        record += struct.pack("<64I", *(slots + [0] * (64 - len(slots))))
    else:
        cover = "cover_old\0".encode("utf-16le")
        cover = cover + b"\0" * (520 - len(cover))
        record = name + cover + struct.pack("<I", len(slots))
        record += struct.pack("<64I", *(slots + [0] * (64 - len(slots))))
    if len(record) != (388 if version == 1 else RECORD):
        raise AssertionError("bad generated legacy record")
    return struct.pack("<III", LEGACY_MAGIC, version, 1) + record


def main() -> int:
    reset_work_dir()
    (WORK / "base").mkdir()
    build_fixture()
    run_action(WORK / "base", 1)

    base_side = validate_side(WORK / "base", [3, 2], [1, 2, 3, 2, 4])
    base_legacy = legacy_bytes(WORK / "base")
    base_digest = fnv1a64(base_legacy)
    if struct.unpack_from("<Q", base_side, 24)[0] != base_digest:
        raise RuntimeError("base save did not bind the complete legacy digest")

    # Save/reload and resolution after a full slot permutation.
    reorder = clone_base("roundtrip-reorder")
    run_action(reorder, 2)
    validate_side(reorder, [3, 2], [1, 2, 3, 2, 4])

    # A missing real track rejects the whole sidecar. The legacy positions remain
    # intact (including invalid slots) instead of being compacted or rearranged.
    missing = clone_base("missing-track")
    run_action(missing, 23)

    # v3 without sidecar keeps legacy slot values. v1/v2 retain migration behavior.
    legacy_v3 = clone_base("legacy-v3")
    (legacy_v3 / "playlist_ids_v1.dat").unlink()
    run_action(legacy_v3, 5)
    if (legacy_v3 / "playlist_ids_v1.dat").exists():
        raise RuntimeError("v3 legacy load unexpectedly created a sidecar")

    legacy_v1 = clone_base("legacy-v1")
    (legacy_v1 / "playlist_ids_v1.dat").unlink()
    (legacy_v1 / "playlists.dat").write_bytes(legacy_document(1, [12, 14, 13], False))
    run_action(legacy_v1, 6)

    legacy_v2 = clone_base("legacy-v2")
    (legacy_v2 / "playlist_ids_v1.dat").unlink()
    (legacy_v2 / "playlists.dat").write_bytes(legacy_document(2, [12, 14], True))
    run_action(legacy_v2, 7)
    for case in (legacy_v1, legacy_v2):
        if (case / "playlist_ids_v1.dat").exists():
            raise RuntimeError(f"{case.name}: load unexpectedly created a sidecar")

    # Saving a duplicated member must become an explicit zero/no-ID barrier.
    duplicate_save = clone_base("duplicate-save")
    run_action(duplicate_save, 8)
    validate_side(
        duplicate_save, [2, 2], [1, 0, 2, 4], incomplete=True,
    )
    run_action(duplicate_save, 9)

    def changed_case(name: str, mutate) -> Path:
        case = clone_base(name)
        data = bytearray(side_bytes(case))
        mutate(data)
        write_side(case, data)
        return case

    duplicate = changed_case(
        "duplicate-load",
        lambda data: struct.pack_into("<Q", data, HEADER + 2 * 8, 1),
    )
    run_action(duplicate, 3, LOAD["duplicate"])

    out_of_range = changed_case(
        "out-of-range",
        lambda data: struct.pack_into("<Q", data, HEADER + 4 * 8, 1 << 60),
    )
    run_action(out_of_range, 3, LOAD["unresolved"])

    incomplete = changed_case(
        "incomplete",
        lambda data: struct.pack_into("<I", data, 36, 1),
    )
    run_action(incomplete, 3, LOAD["no_id"])

    generation = clone_base("generation")
    gen_data = bytearray(side_bytes(generation))
    struct.pack_into("<Q", gen_data, 16, struct.unpack_from("<Q", gen_data, 16)[0] + 1)
    write_side(generation, gen_data)
    run_action(generation, 3, LOAD["generation"])

    digest = clone_base("digest")
    changed_legacy = bytearray(legacy_bytes(digest))
    changed_legacy[12:14] = "X0".encode("utf-16le")[:2]
    (digest / "playlists.dat").write_bytes(changed_legacy)
    run_action(digest, 3, LOAD["digest"])

    # Corrupt/future sidecars fall back and permanently block replacement of the unknown file.
    corrupt = clone_base("corrupt")
    corrupt_data = bytearray(side_bytes(corrupt))
    corrupt_data[-1] ^= 0x40
    (corrupt / "playlist_ids_v1.dat").write_bytes(corrupt_data)
    run_action(corrupt, 3, LOAD["corrupt"])
    before_corrupt = side_bytes(corrupt)
    run_action(corrupt, 22, LOAD["corrupt"])
    if side_bytes(corrupt) != before_corrupt:
        raise RuntimeError("corrupt sidecar was overwritten by blocked save")

    future = clone_base("future")
    future_data = bytearray(side_bytes(future))
    struct.pack_into("<I", future_data, 8, 2)
    (future / "playlist_ids_v1.dat").write_bytes(future_data)
    run_action(future, 3, LOAD["future"])
    before_future = side_bytes(future)
    run_action(future, 22, LOAD["future"])
    if side_bytes(future) != before_future:
        raise RuntimeError("future sidecar was overwritten by blocked save")

    bad_length = changed_case(
        "bad-length",
        lambda data: struct.pack_into("<I", data, 56, 65),
    )
    run_action(bad_length, 3, LOAD["corrupt"])

    length_mismatch = clone_base("length-mismatch")
    mismatch_data = bytearray(side_bytes(length_mismatch))
    del mismatch_data[HEADER + 2 * 8:HEADER + 3 * 8]
    struct.pack_into("<I", mismatch_data, 40, 4)
    struct.pack_into("<I", mismatch_data, 56, 2)
    write_side(length_mismatch, mismatch_data)
    run_action(length_mismatch, 3, LOAD["legacy"])

    # A failed sidecar write leaves dirty memory, writes no new summary, and the old
    # sidecar cannot bind the newly written legacy bytes on reload.
    fail_leave = clone_base("save-fail-stale")
    original_side = side_bytes(fail_leave)
    temp_block = fail_leave / "playlist_ids_v1.dat.tmp"
    temp_block.mkdir()
    run_action(fail_leave, 10)
    if side_bytes(fail_leave) != original_side:
        raise RuntimeError("failed sidecar save changed the previous sidecar")
    new_legacy = legacy_bytes(fail_leave)
    if fnv1a64(new_legacy) == fnv1a64(base_legacy):
        raise RuntimeError("failed save did not write the independently atomic legacy file")
    if struct.unpack_from("<Q", original_side, 24)[0] == fnv1a64(new_legacy):
        raise RuntimeError("stale sidecar unexpectedly binds new legacy bytes")
    temp_block.rmdir()
    run_action(fail_leave, 4)

    # Same-process retry clears dirty only after both writes succeed.
    retry = clone_base("save-retry")
    (retry / "playlist_ids_v1.dat.tmp").mkdir()
    run_action(retry, 11)
    validate_side(retry, [1, 2], [1, 2, 4])
    if (retry / "playlist_ids_v1.dat.tmp").exists():
        raise RuntimeError("retry left its injected temporary blocker")

    # Clearing advances generation. An old same-digest sidecar is rejected as stale.
    clear = clone_base("clear-invalidation")
    run_action(clear, 12)
    old_generation = struct.unpack_from("<Q", base_side, 16)[0]
    clear_generation = struct.unpack_from("<Q", side_bytes(clear), 16)[0]
    if clear_generation != old_generation:
        raise RuntimeError("clear unexpectedly rewrote the old playlist sidecar")
    book_generation = struct.unpack_from("<Q", (clear / "track_ids_v1.dat").read_bytes(), 16)[0]
    if book_generation <= old_generation:
        raise RuntimeError("clear did not advance identity generation")
    run_action(clear, 3, LOAD["generation"])

    # Rebuilding after a clear stores a new-generation empty sidecar.
    cleared = clone_base("clear-rebuild")
    run_action(cleared, 13)
    empty_side = validate_side(cleared, [0, 0], [])
    if empty_side == base_side:
        raise RuntimeError("clear rebuild left the old sidecar bytes unchanged")
    run_action(cleared, 24)

    # Rename/cover, add, remove and playlist deletion each rebuild the complete digest.
    rename = clone_base("rename-cover")
    run_action(rename, 14)
    validate_side(rename, [3, 2], [1, 2, 3, 2, 4])
    if struct.unpack_from("<Q", side_bytes(rename), 24)[0] == base_digest:
        raise RuntimeError("rename/cover did not change the legacy digest")
    run_action(rename, 15)

    add = clone_base("add-member")
    run_action(add, 16)
    validate_side(add, [4, 2], [1, 2, 3, 4, 2, 4])
    run_action(add, 17)

    remove = clone_base("remove-member")
    run_action(remove, 18)
    validate_side(remove, [2, 2], [1, 2, 2, 4])
    run_action(remove, 19)

    delete = clone_base("delete-playlist")
    run_action(delete, 20)
    validate_side(delete, [2], [2, 4])
    run_action(delete, 21)

    leftovers = [path for path in WORK.rglob("*") if path.name.endswith(".tmp")]
    if leftovers:
        raise RuntimeError(f"isolated run left temporary entries: {leftovers}")

    print(
        "F11 playlist identity: PASS (24 isolated groups: legacy v1/v2/v3, "
        "roundtrip/reorder, missing tracks/ID, malformed/fallback/blocking, "
        "failure/retry, clear/revive, mutations)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
