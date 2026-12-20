#!/usr/bin/env python3
"""FEAT-03 Relink isolated API, transaction, persistence and static UI checks."""

from __future__ import annotations

import os
import ctypes
import ntpath
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat03-relink"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
LIBS = (
    "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32", "comdlg32",
    "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
)
IDENTITY_FILE_SIZE = 48 + 256 * 1072
IDENTITY_RECORD_SIZE = 1072
IDENTITY_HEADER_SIZE = 48


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run(command: list[str], *, cwd: Path, timeout: int = 20) -> subprocess.CompletedProcess[str]:
    try:
        result = subprocess.run(
            command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            encoding="utf-8", errors="replace", timeout=timeout,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
    except subprocess.TimeoutExpired as exc:
        stdout = exc.stdout.decode("utf-8", "replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        stderr = exc.stderr.decode("utf-8", "replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
        raise AssertionError(f"timeout ({timeout}s): {command}\nstdout: {stdout}\nstderr: {stderr}") from exc
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {command}\nstdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def check_static_contract() -> None:
    source = (ROOT / "src" / "relink.inc").read_text(encoding="utf-8")
    product = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    features = (ROOT / "src" / "features.inc").read_text(encoding="utf-8")
    require('%include "relink.inc"' in product, "relink.inc is not part of the application")
    require("identity_register_path" not in source, "Relink must not call ordinary identity registration")
    require("call identity_runtime_relink_prepare" in source
            and "call relink_write_library" in source
            and "call identity_runtime_relink_restore" in source,
            "identity/library transaction sequence is missing")
    require(source.count("call identity_runtime_relink_restore") == 1, "rollback must be one controlled branch")
    require("call identity_rebind_path" in (ROOT / "src" / "track_identity_runtime.inc").read_text(encoding="utf-8"),
            "dedicated identity mutation is not wired")
    require("call relink_probe_bass" in source and "BASS_UNICODE | BASS_STREAM_DECODE" in source,
            "Relink does not verify with real BASS open")
    require("call identity_runtime_relink_commit" in source, "two-file commit is missing")
    require("call cover_dispose" in source and "mov dword [rel g_playing], 0" in source,
            "current-cover/playback policy is missing")
    require("call save_library" not in source, "Relink must use its quiet transaction writer")
    require("metadata_identity_save" not in source and "lyrics_identity_save" not in source,
            "unchanged ID sidecars must not be rewritten")

    menu_start = features.index("show_track_menu:")
    menu_end = features.index("show_playlist_menu:", menu_start)
    menu = features[menu_start:menu_end]
    require("CMD_TRACK_RELOCATE" in menu and "s_mi_relocate" in menu, "right-click menu item missing")
    relink_branch = menu[menu.index(".add_relink_menu:") - 500 : menu.index(".after_relink_menu:")]
    require("FILE_STATE_MISSING" in relink_branch and "FILE_STATE_UNAVAILABLE" in relink_branch,
            "Relink menu is not limited to missing/unavailable")
    require("CMD_TRACK_INFO" in menu and "FILE_STATE_AVAILABLE" not in relink_branch,
            "available/unknown rows must not gain Relink")
    dispatch = features[features.index("handle_menu_command:"):]
    require("cmp ecx, CMD_TRACK_RELOCATE" in dispatch and "call relink_prompt_slot" in dispatch,
            "context-menu command is not dispatched")

    prompt = source[source.index("relink_prompt_slot:"):]
    require("call relink_choose_file" in prompt and "call track_relink" in prompt,
            "UI entry does not use the file picker and core API")
    require(prompt.index("call relink_choose_file") < prompt.index("call track_relink"),
            "core Relink can run before selection")
    choose = source[source.index("relink_choose_file:"):source.index("relink_prompt_slot:")]
    require("GetOpenFileNameW" in choose and "process_import_selection" not in choose,
            "Relink picker is not isolated from ordinary import")
    core = source[source.index("track_relink:"):source.index("relink_choose_file:")]
    require("MessageBoxW" not in core, "core API must not display dialogs")


def encode_dw(label: str, value: str) -> str:
    raw = value.encode("utf-16-le")
    words = [str(struct.unpack_from("<H", raw, offset)[0]) for offset in range(0, len(raw), 2)]
    words.append("0")
    lines = []
    for start in range(0, len(words), 12):
        lines.append("    dw " + ",".join(f"0x{int(word):04X}" for word in words[start : start + 12]))
    return f"{label}:\n" + "\n".join(lines) + "\n"


def wav_bytes(frequency: int = 440) -> bytes:
    samples = b"\x00\x00" * 2205
    del frequency
    return (
        b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt "
        + struct.pack("<IHHIIHH", 16, 1, 1, 11025, 22050, 2, 16)
        + b"data" + struct.pack("<I", len(samples)) + samples
    )


def product_object() -> Path:
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    generated = WORK / "product.with_globals.asm"
    generated.write_text(
        "global g_tracks, g_bass_ok, save_library, bass_init, paths_equal_w, g_identity_runtime_book\n" + source,
        encoding="utf-8", newline="\n",
    )
    obj = WORK / "product.obj"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(obj), str(generated)],
        cwd=WORK, timeout=20)
    return obj


def copy_runtime_dlls(destination: Path) -> None:
    for dll in (ROOT / "dist").glob("*.dll"):
        target = destination / dll.name
        if not target.exists():
            shutil.copy2(dll, target)


def canonical(path: str) -> str:
    return "".join("/" if char == "\\" else chr(ord(char) + 32) if "A" <= char <= "Z" else char
                   for char in path)


def windows_path_key(path: str) -> str:
    buffer = ctypes.create_unicode_buffer(32768)
    length = ctypes.windll.kernel32.GetLongPathNameW(path, buffer, len(buffer))
    expanded = buffer.value if 0 < length < len(buffer) else path
    return canonical(ntpath.normpath(expanded))


def expected_library(paths: list[str]) -> bytes:
    return b"\xff\xfe" + "".join(path + "\r\n" for path in paths).encode("utf-16-le")


def build_harness(case: Path, config: dict[str, object], paths: dict[str, str],
                  product: Path, name: str) -> Path:
    config_dir = WORK / "config" / name
    if config_dir.exists():
        shutil.rmtree(config_dir)
    config_dir.mkdir(parents=True)
    labels = {
        "scenario_base": str(case) + "\\", "scenario_identity": str(case / "track_ids_v1.dat"),
        "scenario_baseline": str(case / "baseline_ids.dat"),
    }
    labels.update(paths)
    text = []
    for key in (
        "FEAT03_KIND", "FEAT03_SLOT1", "FEAT03_COUNT", "FEAT03_STATE0", "FEAT03_STATE1",
        "FEAT03_INIT_BASS", "FEAT03_MOVE", "FEAT03_EXPECT", "FEAT03_HOOK_ID",
        "FEAT03_HOOK_LIB", "FEAT03_EXTRA", "FEAT03_TOMBSTONE",
    ):
        text.append(f"%define {key} {int(config[key])}")
    for label in (
        "scenario_base", "scenario_identity", "scenario_baseline", "p0_old", "p0_new",
        "p1_old", "p1_new", "p_extra",
    ):
        text.append(encode_dw(label, labels.get(label, "")))
    (config_dir / "feat03_config.asm").write_text("\n".join(text), encoding="utf-8", newline="\n")
    harness_obj = config_dir / "harness.obj"
    run([str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-I", str(config_dir),
         "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_feat03_relink.asm")], cwd=WORK)
    exe = case / f"{name}.exe"
    run([str(LLD), "/nologo", "/subsystem:windows", "/entry:feat03_relink_entry", "/machine:x64",
         "/nodefaultlib", f"/out:{exe}", str(harness_obj), str(product),
         *[str(IMPORTS / f"{lib}.lib") for lib in LIBS]], cwd=WORK)
    copy_runtime_dlls(case)
    return exe


def base_config(kind: int, *, slot1: int = 0, count: int | None = None, state0: int = 2,
                state1: int = 3, bass: int = 0, move: int = 0, expected: int = 0,
                hook_id: int = 0, hook_lib: int = 0, extra: int = 0, tombstone: int = 0) -> dict[str, int]:
    return {
        "FEAT03_KIND": kind, "FEAT03_SLOT1": slot1, "FEAT03_COUNT": slot1 + 1 if count is None else count,
        "FEAT03_STATE0": state0, "FEAT03_STATE1": state1, "FEAT03_INIT_BASS": bass,
        "FEAT03_MOVE": move, "FEAT03_EXPECT": expected, "FEAT03_HOOK_ID": hook_id,
        "FEAT03_HOOK_LIB": hook_lib, "FEAT03_EXTRA": extra, "FEAT03_TOMBSTONE": tombstone,
    }


def execute(exe: Path, case: Path, expected_exit: int) -> None:
    try:
        result = subprocess.run([str(exe)], cwd=case, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                encoding="utf-8", errors="replace", timeout=20,
                                creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    except subprocess.TimeoutExpired as exc:
        raise AssertionError(f"Relink probe timeout: {exe}\nstdout: {exc.stdout!r}\nstderr: {exc.stderr!r}") from exc
    require(result.returncode == expected_exit,
            f"probe exit {result.returncode}, expected {expected_exit}: {exe}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")


def fnv1a(data: bytes) -> int:
    value = 0xCBF29CE484222325
    for byte in data:
        value ^= byte
        value = (value * 0x00000100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def identity_records(data: bytes) -> tuple[dict[str, int], list[dict[str, object]]]:
    require(len(data) == IDENTITY_FILE_SIZE, "identity file size mismatch")
    magic, version, size, generation, next_id, count, capacity, checksum = struct.unpack_from("<QIIQQIIQ", data, 0)
    require(magic == 0x3144494B5254504D and version == 1 and size == 48 and capacity == 256,
            "identity header mismatch")
    require(checksum == fnv1a(data[IDENTITY_HEADER_SIZE:]), "identity checksum mismatch")
    records = []
    for index in range(count):
        offset = IDENTITY_HEADER_SIZE + index * IDENTITY_RECORD_SIZE
        ident, path_hash, rec_generation, flags, path_len = struct.unpack_from("<QQQII", data, offset)
        raw = data[offset + 32 : offset + 32 + path_len * 2]
        path = raw.decode("utf-16-le")
        require(path_len and len(path) == path_len, "identity record path mismatch")
        records.append({"id": ident, "path": path, "path_hash": path_hash, "generation": rec_generation,
                        "flags": flags, "path_len": path_len})
    return {"generation": generation, "next_id": next_id, "count": count}, records


def make_sidecars(case: Path) -> dict[str, bytes]:
    names = ("queue_ids.dat", "playlist_ids.dat", "metadata_ids_v1.dat", "lyrics_ids_v1.dat", "history_ids.dat")
    fixtures = {name: b"FEAT03\0" + b"".join(struct.pack("<QI", ident, ident - 1) for ident in (1, 2))
                for name in names}
    for name, data in fixtures.items():
        (case / name).write_bytes(data)
    return fixtures


def check_success_and_restart(product: Path, cross_dest: Path) -> None:
    case = WORK / "success"
    case.mkdir(parents=True)
    same_old = case / "same_old.wav"
    chinese_dir = case / "曲目"
    chinese_dir.mkdir()
    same_new = chinese_dir / "重新定位歌曲.wav"
    cross_old = case / "cross_old.wav"
    cross_dest.parent.mkdir(parents=True, exist_ok=True)
    same_old.write_bytes(wav_bytes())
    cross_old.write_bytes(wav_bytes())
    fixtures = make_sidecars(case)
    paths = {"p0_old": str(same_old), "p0_new": str(same_new), "p1_old": str(cross_old), "p1_new": str(cross_dest)}
    config = base_config(0, slot1=1, state0=2, state1=3, bass=1, move=1)
    exe = build_harness(case, config, paths, product, "success")
    execute(exe, case, 0)
    require(same_new.exists() and cross_dest.exists() and not same_old.exists() and not cross_old.exists(),
            "real same-disk/cross-disk moves did not complete")
    identity_bytes = (case / "track_ids_v1.dat").read_bytes()
    header, records = identity_records(identity_bytes)
    require(header == {"generation": 1, "next_id": 3, "count": 2}, f"stable header changed: {header}")
    by_id = {int(record["id"]): record for record in records}
    require(set(by_id) == {1, 2}, "Relink changed stable IDs")
    actual_new0 = same_new.resolve()
    actual_new1 = cross_dest.resolve()
    require([windows_path_key(str(by_id[1]["path"])), windows_path_key(str(by_id[2]["path"]))]
            == [windows_path_key(str(actual_new0)), windows_path_key(str(actual_new1))],
            "identity paths were not rebound to canonical destinations")
    require(all(record["generation"] == 1 and record["flags"] == 1 for record in records),
            "Relink changed record generation/flags")
    library_bytes = (case / "library.dat").read_bytes()
    require(library_bytes[:2] == b"\xff\xfe", "library.dat BOM missing")
    library_paths = library_bytes[2:].decode("utf-16-le").splitlines()
    require([windows_path_key(path) for path in library_paths]
            == [windows_path_key(str(actual_new0)), windows_path_key(str(actual_new1))],
            "library.dat did not persist the two new paths")
    for name, data in fixtures.items():
        require((case / name).read_bytes() == data, f"Relink rewrote ID sidecar fixture {name}")
        for ident, slot in struct.iter_unpack("<QI", data[7:]):
            require(windows_path_key(str(by_id[ident]["path"]))
                    == windows_path_key(str(actual_new0 if slot == 0 else actual_new1)),
                    f"{name} ID/slot no longer resolves to original track")

    restart_config = base_config(1, slot1=1, count=2)
    restart_exe = build_harness(case, restart_config, paths, product, "restart")
    execute(restart_exe, case, 0)
    require((case / "library.dat").read_bytes() == library_bytes, "restart probe rewrote library.dat")
    for name, data in fixtures.items():
        require((case / name).read_bytes() == data, f"restart changed {name}")


def check_other_slot_mapping(product: Path) -> None:
    case = WORK / "other-slot-mapping"
    case.mkdir(parents=True)
    old = case / "shared-old.wav"
    second = case / "second-identity.wav"
    new = case / "relinked-target.wav"
    old.write_bytes(wav_bytes())
    second.write_bytes(wav_bytes())
    paths = {"p0_old": str(old), "p0_new": str(new), "p1_old": str(second), "p1_new": "", "p_extra": ""}
    exe = build_harness(case, base_config(5, slot1=1, count=2, bass=1), paths, product, "other-slot")
    execute(exe, case, 0)
    header, records = identity_records((case / "track_ids_v1.dat").read_bytes())
    require(header == {"generation": 1, "next_id": 3, "count": 2}, "other-slot header changed")
    by_id = {int(record["id"]): record for record in records}
    require(windows_path_key(str(by_id[1]["path"])) == windows_path_key(str(new.resolve())),
            "target identity did not move to the selected path")
    require(windows_path_key(str(by_id[2]["path"])) == windows_path_key(str(second.resolve())),
            "another identity record was changed by target Relink")
    rows = (case / "library.dat").read_bytes()[2:].decode("utf-16-le").splitlines()
    require([windows_path_key(path) for path in rows]
            == [windows_path_key(str(new.resolve())), windows_path_key(str(old))],
            "other slot was rewritten instead of retaining its old-path mapping")


def run_rejection_case(product: Path, name: str, config: dict[str, int], paths: dict[str, str],
                       prepare=None) -> None:
    case = WORK / name
    case.mkdir(parents=True)
    if prepare is not None:
        prepare(case, paths)
    exe = build_harness(case, config, paths, product, name)
    execute(exe, case, int(config["FEAT03_EXPECT"]))
    before_ids = (case / "baseline_ids.dat").read_bytes()
    require((case / "track_ids_v1.dat").read_bytes() == before_ids,
            f"{name}: identity disk bytes changed on rejection/failure")
    row_count = int(config["FEAT03_COUNT"])
    old_rows = [paths["p0_old"]]
    if int(config["FEAT03_SLOT1"]):
        old_rows.append(paths["p1_old"])
    require(len(old_rows) >= row_count, f"{name}: invalid fixture row count")
    require((case / "library.dat").read_bytes() == expected_library(old_rows[:row_count]),
            f"{name}: library.dat bytes changed on rejection/failure")


def rejection_paths(case: Path, old_suffix: str = "old.wav", new_suffix: str = "new.wav") -> dict[str, str]:
    return {"p0_old": str(case / old_suffix), "p0_new": str(case / new_suffix),
            "p1_old": "", "p1_new": "", "p_extra": str(case / "extra.wav")}


def check_rejections_and_faults(product: Path) -> None:
    # Invalid slot/count.
    paths = rejection_paths(WORK / "invalid-slot")
    run_rejection_case(product, "invalid-slot", base_config(2, count=0, expected=1), paths)

    # UNKNOWN/AVAILABLE current slots must not be overwritten.
    for name, state in (("unknown", 0), ("available", 1)):
        paths = rejection_paths(WORK / name)
        run_rejection_case(product, name, base_config(2, state0=state, expected=2), paths,
                           lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))

    # Empty, missing and directory targets.
    paths = rejection_paths(WORK / "empty-path")
    paths["p0_new"] = ""
    run_rejection_case(product, "empty-path", base_config(2, expected=3), paths)
    paths = rejection_paths(WORK / "missing-target")
    run_rejection_case(product, "missing-target", base_config(2, expected=4), paths)
    paths = rejection_paths(WORK / "directory-target")
    run_rejection_case(product, "directory-target", base_config(2, expected=4), paths,
                       lambda c, p: Path(p["p0_new"]).mkdir())

    # Valid BASS absence and invalid audio open are distinct failures.
    paths = rejection_paths(WORK / "bass-unavailable")
    run_rejection_case(product, "bass-unavailable", base_config(2, expected=5), paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))
    paths = rejection_paths(WORK / "bass-open-failed")
    run_rejection_case(product, "bass-open-failed", base_config(2, bass=1, expected=6), paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(b"not an audio stream"))

    # Same text/old path still present, including an unavailable directory.
    case = WORK / "old-path-exists"
    paths = rejection_paths(case, old_suffix="same.wav")
    paths["p0_new"] = paths["p0_old"]
    run_rejection_case(product, "old-path-exists", base_config(2, expected=7), paths,
                       lambda c, p: Path(p["p0_old"]).write_bytes(wav_bytes()))
    case = WORK / "old-dir-exists"
    paths = rejection_paths(case, old_suffix="old-dir")
    run_rejection_case(product, "old-dir-exists", base_config(2, state0=3, expected=7), paths,
                       lambda c, p: (Path(p["p0_old"]).mkdir(), Path(p["p0_new"]).write_bytes(wav_bytes())))

    # New path occupied by another active track by text, then by FileId through a hard link.
    case = WORK / "active-text-conflict"
    paths = rejection_paths(case, old_suffix="lost.wav", new_suffix="claimed.wav")
    paths["p1_old"] = paths["p0_new"]
    cfg = base_config(2, slot1=1, expected=7)
    run_rejection_case(product, "active-text-conflict", cfg, paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))
    case = WORK / "active-fileid-conflict"
    paths = rejection_paths(case, old_suffix="lost.wav", new_suffix="target-a.wav")
    paths["p1_old"] = str(case / "different-length-alias.wav")
    def hard_link(c: Path, p: dict[str, str]) -> None:
        Path(p["p0_new"]).write_bytes(wav_bytes())
        os.link(p["p0_new"], p["p1_old"])
    run_rejection_case(product, "active-fileid-conflict", base_config(2, slot1=1, expected=7), paths, hard_link)

    # A tombstone already owns the chosen text and must never be silently reused.
    paths = rejection_paths(WORK / "tombstone-conflict")
    paths["p_extra"] = paths["p0_new"]
    run_rejection_case(product, "tombstone-conflict", base_config(2, bass=1, expected=7, extra=1, tombstone=1), paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))

    # Fault injection after in-memory mutation and between the two disk commits.
    paths = rejection_paths(WORK / "identity-write-failure")
    run_rejection_case(product, "identity-write-failure", base_config(2, bass=1, expected=8, hook_id=1), paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))
    paths = rejection_paths(WORK / "library-write-failure")
    run_rejection_case(product, "library-write-failure", base_config(2, bass=1, expected=9, hook_lib=1), paths,
                       lambda c, p: Path(p["p0_new"]).write_bytes(wav_bytes()))


def cleanup_work_tree() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "verify path escaped project")
        shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-03 test requires Windows", file=sys.stderr)
        return 2
    check_static_contract()
    cleanup_work_tree()
    WORK.mkdir(parents=True)
    cross_root = Path(tempfile.gettempdir()) / f"v24-feat03-cross-{os.getpid()}"
    try:
        product = product_object()
        check_success_and_restart(product, cross_root / "跨盘歌曲.wav")
        check_other_slot_mapping(product)
        check_rejections_and_faults(product)
    finally:
        cleanup_work_tree()
        if cross_root.exists():
            require(cross_root.resolve().is_relative_to(Path(tempfile.gettempdir()).resolve()), "cross temp escaped")
            shutil.rmtree(cross_root)
    print("FEAT-03 Relink: PASS (real same-disk rename + cross-volume move, BASS barrier, stable ID/slot/header, "
          "library/restart/ID-sidecars, conflict/state/path/tombstone rejections, both injected write failures rollback; "
          "file picker contract checked statically without opening UI)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
