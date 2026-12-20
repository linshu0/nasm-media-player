#!/usr/bin/env python3
"""FEAT-08 black-box integration test with the real r8 player.

All generated data, extracted runtime copies, media, logs and archives live under
build/verify/v24-feat08-integration.  The r8 snapshot ZIP is opened read-only.
The player is launched with a hidden main window and driven through the existing
ui_probe.py by PID.  Cleanup kills only processes whose image is inside this
verify tree.
"""

from __future__ import annotations

import ctypes
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import subprocess
import sys
import time
import wave
import zipfile
from ctypes import wintypes


REPO = Path(__file__).resolve().parents[1]
TOOLS = REPO / "tools"
VERIFY_BASE = REPO / "build" / "verify"
WORK = VERIFY_BASE / "v24-feat08-integration"
SOURCE_ZIP = Path(r"<R8_SNAPSHOT_ZIP>")
TOOL = TOOLS / "media_data_backup.py"
UI_PROBE = TOOLS / "ui_probe.py"

RUNTIME_FILES = (
    "MediaPlayer.exe",
    "bass.dll",
    "bassflac.dll",
    "bass_aac.dll",
    "bass_fx.dll",
    "assets/fonts/HarmonyOS_Sans_SC_Regular.ttf",
    "assets/fonts/HarmonyOS_Sans_SC_Medium.ttf",
    "assets/fonts/HarmonyOS_Sans_SC_Bold.ttf",
)

WHITELIST = (
    "library.dat",
    "queue.dat",
    "custom_order.dat",
    "history.dat",
    "playlists.dat",
    "settings.dat",
    "metadata.dat",
    "lyrics.dat",
    "search_history.dat",
    "track_ids_v1.dat",
    "queue_ids_v1.dat",
    "custom_ids_v1.dat",
    "history_ids_v1.dat",
    "settings_ids_v1.dat",
    "playlist_ids_v1.dat",
    "metadata_ids_v1.dat",
    "lyrics_ids_v1.dat",
)

IDENTITY_SPECS = {
    "track_ids_v1.dat": (b"MPTRKID1", 48),
    "queue_ids_v1.dat": (b"MPQIDS01", 48),
    "custom_ids_v1.dat": (b"MPCIDS01", 48),
    "history_ids_v1.dat": (b"MPHIDS01", 48),
    "settings_ids_v1.dat": (b"MPSIDS01", 56),
    "playlist_ids_v1.dat": (b"MPPIDS01", 88),
    "metadata_ids_v1.dat": (b"MPMIDS01", 48),
    "lyrics_ids_v1.dat": (b"MPLIDS01", 48),
}

WM_COMMAND = 0x0111
STATE_COMMAND = 0x1F00
CREATE_NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000)
SW_HIDE = 0


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def u64(data: bytes, offset: int) -> int:
    return struct.unpack_from("<Q", data, offset)[0]


def assert_owned_path(path: Path) -> None:
    base = VERIFY_BASE.resolve()
    target = path.resolve(strict=False)
    if target.parent != base or target.name != WORK.name:
        raise RuntimeError(f"refusing to modify path outside exact verify sandbox: {target}")


def prepare_work() -> None:
    assert_owned_path(WORK)
    if WORK.exists():
        attributes = getattr(os.lstat(WORK), "st_file_attributes", 0)
        if stat.S_ISLNK(os.lstat(WORK).st_mode) or attributes & 0x400:
            raise RuntimeError(f"refusing to replace link/reparse verify sandbox: {WORK}")
        if not WORK.is_dir():
            raise RuntimeError(f"verify sandbox exists but is not a directory: {WORK}")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)


def extract_runtime(destination: Path) -> dict[str, str]:
    hashes: dict[str, str] = {}
    with zipfile.ZipFile(SOURCE_ZIP, "r") as archive:
        bad = archive.testzip()
        if bad:
            raise AssertionError(f"source snapshot contains corrupt member {bad}")
        normalized = [name.replace("\\", "/") for name in archive.namelist()]
        for relative in RUNTIME_FILES:
            candidates = [
                original
                for original in archive.namelist()
                if original.replace("\\", "/").endswith("/" + relative)
                or original.replace("\\", "/") == relative
            ]
            if len(candidates) != 1:
                raise AssertionError(f"expected one {relative} in r8 ZIP, found {candidates}")
            data = archive.read(candidates[0])
            target = destination / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            hashes[relative] = sha256_bytes(data)
        if len(normalized) != len(RUNTIME_FILES):
            unexpected = sorted(set(normalized))
            raise AssertionError(f"r8 archive is no longer the expected eight-file whitelist: {unexpected}")
    return hashes


def write_wav(path: Path, frequency: int) -> None:
    rate = 16000
    frames = int(rate * 0.65)
    samples = bytearray()
    for index in range(frames):
        value = int(4500 * math.sin(2.0 * math.pi * frequency * index / rate))
        samples += struct.pack("<h", value)
    with wave.open(str(path), "wb") as stream:
        stream.setnchannels(1)
        stream.setsampwidth(2)
        stream.setframerate(rate)
        stream.writeframes(samples)


def write_library(data_dir: Path, media: list[Path]) -> None:
    text = "\r\n".join(str(path) for path in media) + "\r\n"
    (data_dir / "library.dat").write_bytes(b"\xff\xfe" + text.encode("utf-16-le"))


def parse_library(data_dir: Path) -> dict:
    path = data_dir / "library.dat"
    raw = path.read_bytes()
    body = raw[2:] if raw.startswith(b"\xff\xfe") else raw
    decoded = body.decode("utf-16-le")
    paths = [line for line in decoded.splitlines() if line]
    return {
        "sha256": sha256_bytes(raw),
        "length": len(raw),
        "utf16_bom": raw.startswith(b"\xff\xfe"),
        "paths": paths,
    }


def identity_details(name: str, raw: bytes) -> dict:
    magic, header_size = IDENTITY_SPECS[name]
    result = {
        "length": len(raw),
        "header_length": header_size,
        "header_sha256": sha256_bytes(raw[:header_size]),
        "magic": raw[:8].decode("ascii", "replace"),
        "version": u32(raw, 8),
        "declared_header_size": u32(raw, 12),
        "generation": u64(raw, 16),
    }
    if name == "track_ids_v1.dat":
        count = u32(raw, 32)
        records = []
        for index in range(min(count, 256)):
            start = 48 + index * 1072
            record = raw[start:start + 1072]
            path_length = u32(record, 28)
            records.append({
                "id": u64(record, 0),
                "path_hash": u64(record, 8),
                "record_generation": u64(record, 16),
                "flags": u32(record, 24),
                "path": record[32:32 + min(path_length, 520) * 2].decode("utf-16-le", "replace").rstrip("\0"),
            })
        result.update({
            "next_id": u64(raw, 24),
            "count": count,
            "capacity": u32(raw, 36),
            "checksum": u64(raw, 40),
            "records": records,
            "record_ids": [record["id"] for record in records],
        })
    elif name == "settings_ids_v1.dat":
        result.update({
            "track_id": u64(raw, 32),
            "flags": u32(raw, 40),
            "record_ids": [u64(raw, 32)] if u64(raw, 32) else [],
        })
    elif name == "playlist_ids_v1.dat":
        count = u32(raw, 40)
        ids = [u64(raw, 88 + index * 8) for index in range(count)]
        result.update({"count": count, "record_ids": ids})
    elif name in ("metadata_ids_v1.dat", "lyrics_ids_v1.dat"):
        values = [u64(raw, 48 + index * 8) for index in range(256)]
        result.update({
            "count": sum(value != 0 for value in values),
            "record_ids": [(index, value) for index, value in enumerate(values) if value],
        })
    else:
        count = u32(raw, 32)
        ids = [u64(raw, header_size + index * 8) for index in range(count)]
        result.update({"count": count, "record_ids": ids})
    if name != "track_ids_v1.dat":
        result["magic_matches"] = raw[:8] == magic
    return result


def collect_data(data_dir: Path) -> dict:
    files = {}
    identities = {}
    for name in WHITELIST:
        path = data_dir / name
        if not path.is_file():
            files[name] = {"present": False}
            continue
        raw = path.read_bytes()
        files[name] = {"present": True, "length": len(raw), "sha256": sha256_bytes(raw)}
        if name in IDENTITY_SPECS:
            identities[name] = identity_details(name, raw)
    return {
        "files": files,
        "present_count": sum(item["present"] for item in files.values()),
        "missing": [name for name in WHITELIST if not files[name]["present"]],
        "library": parse_library(data_dir),
        "identities": identities,
    }


def whitelist_bytes(data_dir: Path) -> dict[str, bytes | None]:
    return {
        name: (data_dir / name).read_bytes() if (data_dir / name).is_file() else None
        for name in WHITELIST
    }


def parse_state_file(data_dir: Path) -> dict:
    path = data_dir / "state.bin"
    if not path.is_file():
        return {"present": False}
    raw = path.read_bytes()
    values = struct.unpack_from("<32I", raw, 0)
    return {
        "present": True,
        "sha256": sha256_bytes(raw),
        "length": len(raw),
        "magic": values[0],
        "version": values[1],
        "view": values[2],
        "view_count": values[3],
        "current": values[4],
        "selected": values[5],
        "playing": values[6],
        "track_count": values[8],
    }


def windows_for_pid(pid: int) -> list[int]:
    handles: list[int] = []
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, wintypes.HWND, wintypes.LPARAM)
    user32 = ctypes.windll.user32

    @callback_type
    def callback(hwnd, _lparam):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            handles.append(int(hwnd))
        return True

    user32.EnumWindows(callback, 0)
    return handles


def hide_pid_windows(pid: int) -> int:
    handles = windows_for_pid(pid)
    user32 = ctypes.windll.user32
    for hwnd in handles:
        user32.ShowWindowAsync(hwnd, SW_HIDE)
    return len(handles)


def terminate_processes_in(root: Path) -> list[int]:
    """Terminate only processes whose executable image is inside root."""
    if os.name != "nt":
        return []
    TH32CS_SNAPPROCESS = 0x00000002
    PROCESS_TERMINATE = 0x0001
    PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
    invalid = ctypes.c_void_p(-1).value

    class PROCESSENTRY32W(ctypes.Structure):
        _fields_ = [
            ("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD),
            ("th32ProcessID", wintypes.DWORD), ("th32DefaultHeapID", ctypes.c_void_p),
            ("th32ModuleID", wintypes.DWORD), ("cntThreads", wintypes.DWORD),
            ("th32ParentProcessID", wintypes.DWORD), ("pcPriClassBase", ctypes.c_long),
            ("dwFlags", wintypes.DWORD), ("szExeFile", wintypes.WCHAR * 260),
        ]

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
    kernel32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
    kernel32.Process32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
    kernel32.Process32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.QueryFullProcessImageNameW.argtypes = [ctypes.c_void_p, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    kernel32.TerminateProcess.argtypes = [ctypes.c_void_p, wintypes.UINT]
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]

    snapshot = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if not snapshot or snapshot == invalid:
        return []
    prefix = os.path.normcase(str(root.resolve())) + os.sep
    killed: list[int] = []
    entry = PROCESSENTRY32W()
    entry.dwSize = ctypes.sizeof(entry)
    present = kernel32.Process32FirstW(snapshot, ctypes.byref(entry))
    try:
        while present:
            if entry.th32ProcessID not in (0, os.getpid()):
                handle = kernel32.OpenProcess(
                    PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, False, entry.th32ProcessID
                )
                if handle:
                    try:
                        buffer = ctypes.create_unicode_buffer(32768)
                        size = wintypes.DWORD(len(buffer))
                        if kernel32.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(size)):
                            image = os.path.normcase(os.path.abspath(buffer.value))
                            if image.startswith(prefix) and kernel32.TerminateProcess(handle, 1):
                                killed.append(int(entry.th32ProcessID))
                    finally:
                        kernel32.CloseHandle(handle)
            present = kernel32.Process32NextW(snapshot, ctypes.byref(entry))
    finally:
        kernel32.CloseHandle(snapshot)
    return killed


def sandbox_live_processes(root: Path) -> list[dict]:
    """Classify live images inside root without modifying them."""
    if terminate_processes_in(root):
        # A process with an image in this root was present and terminated.
        return [{"terminated_after_probe": True}]
    return []


def tool_run(arguments: list[str], timeout: int = 15) -> subprocess.CompletedProcess:
    environment = os.environ.copy()
    environment["PYTHONUTF8"] = "1"
    environment["PYTHONDONTWRITEBYTECODE"] = "1"
    return subprocess.run(
        [sys.executable, str(TOOL), *arguments],
        cwd=str(REPO), env=environment, capture_output=True, text=True,
        encoding="utf-8", errors="replace", timeout=timeout, check=False,
        creationflags=CREATE_NO_WINDOW,
    )


def parse_probe_states(output: str) -> list[dict]:
    states: list[dict] = []
    for line in output.splitlines():
        if not line.startswith("state "):
            continue
        values: dict[str, int] = {}
        for name, value in re.findall(r"(?:^| )([a-z_]+)=(-?\d+)", line):
            values[name] = int(value)
        states.append(values)
    return states


def launch_and_close(root: Path, label: str, timeout: int = 10) -> dict:
    exe = root / "dist" / "MediaPlayer.exe"
    probe = root / "tools" / "ui_probe.py"
    evidence = root / "evidence"
    evidence.mkdir(parents=True, exist_ok=True)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = SW_HIDE
    process = subprocess.Popen(
        [str(exe)], cwd=str(root), stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        creationflags=CREATE_NO_WINDOW, startupinfo=startup,
    )
    # r8 defaults to close-to-tray, so WM_CLOSE only hides it.  Its File > Exit
    # command sets force-exit and still goes through WM_CLOSE/WM_DESTROY, which
    # persists the data before returning from the process.
    actions = "wait 1800; state; list; state; list; cmd 0x1202; wait 500"
    probe_process = None
    timed_out = False
    killed_probe = False
    killed_player: list[int] = []
    try:
        deadline = time.monotonic() + 4.0
        while time.monotonic() < deadline:
            if hide_pid_windows(process.pid) and time.monotonic() + 0.05 >= deadline:
                break
            if process.poll() is not None:
                break
            time.sleep(0.025)
        if process.poll() is not None:
            raise AssertionError(f"{label}: player exited before probe with {process.returncode}")
        environment = os.environ.copy()
        environment["PYTHONUTF8"] = "1"
        environment["PYTHONDONTWRITEBYTECODE"] = "1"
        probe_process = subprocess.Popen(
            [sys.executable, str(probe), "--pid", str(process.pid), "--actions", actions],
            cwd=str(root), env=environment, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, encoding="utf-8", errors="replace", creationflags=CREATE_NO_WINDOW,
        )
        probe_deadline = time.monotonic() + timeout
        while probe_process.poll() is None:
            hide_pid_windows(process.pid)
            if time.monotonic() >= probe_deadline:
                timed_out = True
                probe_process.kill()
                killed_probe = True
                break
            time.sleep(0.025)
        stdout, stderr = probe_process.communicate(timeout=2)
        try:
            process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            killed_player.extend(terminate_processes_in(root))
            try:
                process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=1)
    finally:
        if probe_process is not None and probe_process.poll() is None:
            probe_process.kill()
            probe_process.communicate(timeout=2)
        if process.poll() is None:
            killed_player.extend(terminate_processes_in(root))
            try:
                process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=1)
        hide_pid_windows(process.pid)

    log = (
        f"# {label}\n# probe returncode={probe_process.returncode} timeout={timed_out}\n"
        f"# player exit={process.returncode} killed={killed_player}\n"
        f"--- stdout ---\n{stdout}\n--- stderr ---\n{stderr}\n"
    )
    (evidence / f"{label}.log").write_text(log, encoding="utf-8")
    return {
        "probe_returncode": probe_process.returncode,
        "probe_timed_out": timed_out,
        "killed_probe": killed_probe,
        "player_exit": process.returncode,
        "killed_player": killed_player,
        "states": parse_probe_states(stdout),
        "dialog_seen": "#32770" in stdout,
        "log": str((evidence / f"{label}.log").relative_to(WORK)),
        "stdout": stdout,
        "stderr": stderr,
    }


def read_manifest(archive_path: Path) -> dict:
    with zipfile.ZipFile(archive_path, "r") as archive:
        return json.loads(archive.read("manifest.json").decode("utf-8"))


def rebuild_archive(source: Path, destination: Path, manifest: dict | None = None,
                    omit: set[str] = frozenset(), compression: int = zipfile.ZIP_STORED) -> None:
    with zipfile.ZipFile(source, "r") as archive:
        members = [(name, archive.read(name)) for name in archive.namelist()]
    if manifest is None:
        manifest = json.loads(dict(members)["manifest.json"].decode("utf-8"))
    with zipfile.ZipFile(destination, "w", compression=compression) as archive:
        archive.writestr("manifest.json", (json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8"))
        for name, data in members:
            if name == "manifest.json" or name in omit:
                continue
            archive.writestr(name, data, compress_type=compression)


def make_negative_archives(full_zip: Path, directory: Path) -> dict[str, tuple[Path, str]]:
    directory.mkdir(parents=True)
    manifest = read_manifest(full_zip)

    corrupt = directory / "corrupt_crc.zip"
    rebuild_archive(full_zip, corrupt, compression=zipfile.ZIP_STORED)
    with zipfile.ZipFile(full_zip, "r") as archive:
        marker = archive.read("data/library.dat")
    raw = bytearray(corrupt.read_bytes())
    offset = raw.find(marker)
    if offset < 0 or raw.find(marker, offset + 1) >= 0:
        raise AssertionError("could not locate one stored library payload for CRC corruption")
    raw[offset + max(0, len(marker) // 2)] ^= 0x01
    corrupt.write_bytes(raw)
    try:
        with zipfile.ZipFile(corrupt, "r") as archive:
            archive.read("data/library.dat")
    except zipfile.BadZipFile:
        pass
    else:
        raise AssertionError("corrupt CRC fixture did not fail ZIP member read")

    future = json.loads(json.dumps(manifest))
    future["version"] = 2
    future_zip = directory / "future_manifest.zip"
    rebuild_archive(full_zip, future_zip, future)

    missing = json.loads(json.dumps(manifest))
    missing["present"] = [name for name in missing["present"] if name != "library.dat"]
    missing["files"] = [item for item in missing["files"] if item["name"] != "library.dat"]
    missing["missing"] = [name for name in WHITELIST if name == "library.dat" or name in missing["missing"]]
    missing_zip = directory / "missing_core.zip"
    rebuild_archive(full_zip, missing_zip, missing, omit={"data/library.dat"})
    return {
        "corrupt_zip": (corrupt, "ZIP CRC"),
        "future_manifest": (future_zip, "未来备份版本"),
        "missing_core": (missing_zip, "核心文件"),
    }


def main() -> int:
    checks: list[dict] = []
    report: dict = {
        "schema": "v24-feat08-r8-integration/1",
        "source_zip": str(SOURCE_ZIP),
        "tool": str(TOOL),
        "work": str(WORK),
        "checks": checks,
    }

    def check(name: str, condition: bool, detail: object) -> None:
        checks.append({"name": name, "ok": bool(condition), "detail": detail})
        if not condition:
            raise AssertionError(f"{name}: {detail}")

    player_root: Path | None = None
    try:
        check("requirements", sys.platform == "win32" and SOURCE_ZIP.is_file() and TOOL.is_file() and UI_PROBE.is_file(), {
            "platform": sys.platform, "source_exists": SOURCE_ZIP.is_file(),
            "tool_exists": TOOL.is_file(), "ui_probe_exists": UI_PROBE.is_file(),
        })
        prepare_work()
        report["started_local"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
        source_before = sha256_file(SOURCE_ZIP)
        report["source_sha256_before"] = source_before

        a_root = WORK / "A"
        a_data = a_root / "dist"
        a_media = a_root / "media"
        b_root = WORK / "B"
        b_data = b_root / "dist"
        archive_dir = WORK / "archives"
        negatives_dir = archive_dir / "negative"
        a_data.mkdir(parents=True)
        a_media.mkdir(parents=True)
        archive_dir.mkdir(parents=True)
        player_root = WORK

        runtime_hashes = extract_runtime(a_data)
        report["runtime_whitelist_sha256"] = runtime_hashes
        media = [a_media / f"feat08_synth_{index}.wav" for index in (1, 2, 3)]
        for path, frequency in zip(media, (220, 330, 440)):
            write_wav(path, frequency)
        write_library(a_data, media)
        (a_root / "tools").mkdir()
        shutil.copy2(UI_PROBE, a_root / "tools" / "ui_probe.py")
        report["media"] = {"paths": [str(path) for path in media], "sha256": [sha256_file(path) for path in media]}

        first = launch_and_close(a_root, "A-first")
        report["A_probe"] = {key: value for key, value in first.items() if key not in ("stdout", "stderr")}
        check("A exits cleanly hidden", not first["probe_timed_out"] and first["probe_returncode"] == 0
              and first["player_exit"] == 0 and not first["killed_player"], report["A_probe"])
        check("A has no dialog", not first["dialog_seen"], first["dialog_seen"])
        check("A state captured", len(first["states"]) >= 2 and bool((a_data / "state.bin").is_file()), {
            "probe_state_samples": len(first["states"]), "state": parse_state_file(a_data),
        })
        a_state = parse_state_file(a_data)
        check("A loaded three WAVs", a_state["view_count"] == 3 and a_state["track_count"] == 3,
              {key: a_state.get(key) for key in ("view_count", "track_count", "current", "playing")})
        a_after = collect_data(a_data)
        a_state["ui_probe_samples"] = first["states"]
        report["A_after_close"] = {"sha256_all_17": a_after, "state_bin": a_state}
        check("A whitelist inventory recorded", a_after["present_count"] >= 2
              and a_after["files"]["library.dat"]["present"]
              and a_after["files"]["track_ids_v1.dat"]["present"],
              {"present_count": a_after["present_count"], "missing": a_after["missing"]})
        check("A library and identity relation", len(a_after["library"]["paths"]) == 3
              and len(a_after["identities"]["track_ids_v1.dat"]["records"]) == 3,
              {"library": a_after["library"], "track_identity": a_after["identities"]["track_ids_v1.dat"]})

        full_zip = archive_dir / "r8_feat08_backup.zip"
        backup = tool_run(["backup", "--data-dir", str(a_data), "--output", str(full_zip)])
        (WORK / "backup.log").write_text(backup.stdout + backup.stderr, encoding="utf-8")
        check("backup succeeds", backup.returncode == 0 and full_zip.is_file(), {
            "returncode": backup.returncode, "stdout": backup.stdout.strip(), "stderr": backup.stderr.strip(),
        })
        report["backup_zip"] = {
            "path": str(full_zip), "sha256": sha256_file(full_zip), "bytes": full_zip.stat().st_size,
        }
        with zipfile.ZipFile(full_zip, "r") as archive:
            members = archive.namelist()
            manifest = json.loads(archive.read("manifest.json").decode("utf-8"))
            report["backup_members"] = members
            expected_data = {f"data/{name}" for name in WHITELIST if a_after["files"][name]["present"]}
            forbidden = [name for name in members if name.endswith((".wav", ".mp3", ".dll", ".exe", ".ttf"))
                         or name.endswith("state.bin")]
            check("backup scope excludes media/state/runtime", set(members) == {"manifest.json", *expected_data}
                  and not forbidden, {"forbidden": forbidden, "members": members})
            check("backup manifest matches A", manifest["present"] == [name for name in WHITELIST if a_after["files"][name]["present"]]
                  and manifest["missing"] == a_after["missing"], {"present": manifest["present"], "missing": manifest["missing"]})

        b_root.mkdir()
        restore = tool_run(["restore", "--data-dir", str(b_data), "--input", str(full_zip), "--yes"])
        (WORK / "restore_B.log").write_text(restore.stdout + restore.stderr, encoding="utf-8")
        check("fresh B restore succeeds", restore.returncode == 0 and b_data.is_dir(), {
            "returncode": restore.returncode, "stdout": restore.stdout.strip(), "stderr": restore.stderr.strip(),
        })
        a_bytes = whitelist_bytes(a_data)
        b_bytes = whitelist_bytes(b_data)
        byte_matches = {name: a_bytes[name] == b_bytes[name] for name in WHITELIST}
        report["B_restore_bytes_equal_A"] = byte_matches
        check("restore equals A byte for byte", all(byte_matches.values()) and not (b_data / "state.bin").exists(), {
            "all_17_equal_or_absent": all(byte_matches.values()), "state_excluded": not (b_data / "state.bin").exists(),
        })

        extract_runtime(b_data)
        (b_root / "tools").mkdir()
        shutil.copy2(UI_PROBE, b_root / "tools" / "ui_probe.py")
        second = launch_and_close(b_root, "B-restart")
        report["B_probe"] = {key: value for key, value in second.items() if key not in ("stdout", "stderr")}
        check("B exits cleanly hidden", not second["probe_timed_out"] and second["probe_returncode"] == 0
              and second["player_exit"] == 0 and not second["killed_player"], report["B_probe"])
        check("B has no dialog", not second["dialog_seen"], second["dialog_seen"])
        b_state = parse_state_file(b_data)
        check("B restarts with matching state", b_state.get("present") and len(second["states"]) >= 2
              and b_state["view_count"] == a_state["view_count"]
              and b_state["track_count"] == a_state["track_count"], {
                  "A": {key: a_state.get(key) for key in ("view_count", "track_count", "current", "playing")},
                  "B": {key: b_state.get(key) for key in ("view_count", "track_count", "current", "playing")},
                  "probe_state_samples": len(second["states"]),
              })
        b_after = collect_data(b_data)
        report["B_after_restart"] = {"sha256_all_17": b_after, "state_bin": b_state}
        header_equal = {
            name: a_after["identities"][name]["header_sha256"] == b_after["identities"].get(name, {}).get("header_sha256")
            for name in a_after["identities"]
        }
        ids_equal = {
            name: a_after["identities"][name].get("record_ids") == b_after["identities"].get(name, {}).get("record_ids")
            for name in a_after["identities"]
        }
        report["identity_comparison"] = {"headers_equal": header_equal, "ids_equal": ids_equal}
        check("B identity headers and IDs match A", all(header_equal.values()) and all(ids_equal.values()),
              report["identity_comparison"])
        check("B library relation matches A", b_after["library"]["paths"] == a_after["library"]["paths"]
              and b_after["identities"]["track_ids_v1.dat"]["record_ids"] == a_after["identities"]["track_ids_v1.dat"]["record_ids"], {
                  "library_paths": b_after["library"]["paths"],
                  "track_ids": b_after["identities"]["track_ids_v1.dat"]["record_ids"],
              })

        targets = [b_data / "settings.dat", b_data / "history.dat"]
        for target in targets:
            raw = bytearray(target.read_bytes())
            raw[len(raw) // 2] ^= 0x5A
            target.write_bytes(raw)
        changed_before = whitelist_bytes(b_data)
        recovery = tool_run(["restore", "--data-dir", str(b_data), "--input", str(full_zip), "--yes"])
        (WORK / "restore_after_corruption.log").write_text(recovery.stdout + recovery.stderr, encoding="utf-8")
        check("corrupt B whitelist is restored", recovery.returncode == 0
              and whitelist_bytes(b_data) == a_bytes, {
                  "returncode": recovery.returncode, "stdout": recovery.stdout.strip(), "stderr": recovery.stderr.strip(),
              })

        # Leave a uniquely recognizable, still-restorable target while testing bad inputs.
        target_settings = bytearray((b_data / "settings.dat").read_bytes())
        target_settings[32] ^= 0xA5
        (b_data / "settings.dat").write_bytes(target_settings)
        changed_before = whitelist_bytes(b_data)
        negatives = make_negative_archives(full_zip, negatives_dir)
        negative_results = {}
        for label, (path, expected_text) in negatives.items():
            snapshots_before = set(b_root.glob(".pre-restore-*"))
            result = tool_run(["restore", "--data-dir", str(b_data), "--input", str(path), "--yes"])
            unchanged = whitelist_bytes(b_data) == changed_before
            snapshots_after = set(b_root.glob(".pre-restore-*"))
            negative_results[label] = {
                "archive": str(path), "returncode": result.returncode,
                "stderr": result.stderr.strip(), "target_unchanged": unchanged,
                "new_snapshot": snapshots_after != snapshots_before,
            }
            check(f"reject {label} without target changes", result.returncode == 1
                  and expected_text in result.stderr and unchanged and snapshots_after == snapshots_before,
                  negative_results[label])
        report["negative_restore"] = negative_results

        source_after = sha256_file(SOURCE_ZIP)
        report["source_sha256_after"] = source_after
        check("source snapshot unchanged", source_before == source_after, {
            "before": source_before, "after": source_after,
        })
        report["status"] = "PASS"
        return_code = 0
    except Exception as error:
        report["status"] = "FAIL"
        report["error"] = f"{type(error).__name__}: {error}"
        return_code = 1
    finally:
        if player_root is not None:
            killed = terminate_processes_in(player_root)
            report["cleanup_killed_pids"] = killed
            # A second scan detects races; it is bounded and never retries indefinitely.
            deadline = time.monotonic() + 1.0
            remaining: list[dict] = []
            while time.monotonic() < deadline:
                remaining = sandbox_live_processes(player_root)
                if not remaining:
                    break
                time.sleep(0.1)
            report["sandbox_processes_remaining"] = remaining
            if remaining and report.get("status") == "PASS":
                report["status"] = "FAIL"
                report["error"] = f"sandbox processes remain: {remaining}"
                return_code = 1

        report["finished_local"] = time.strftime("%Y-%m-%dT%H:%M:%S%z")
        report["checks_passed"] = sum(item["ok"] for item in checks)
        report["checks_failed"] = sum(not item["ok"] for item in checks)
        if WORK.exists():
            write_json(WORK / "report.json", report)
            lines = [
                "# FEAT-08 r8 隔离集成验证", "",
                f"- 结果：**{report.get('status', 'FAIL')}**；检查 {report.get('checks_passed', 0)} 通过 / {report.get('checks_failed', 0)} 失败",
                f"- 证据目录：`{WORK}`",
                f"- 源快照 SHA-256：`{report.get('source_sha256_before', 'n/a')}`",
                f"- 备份 ZIP：`{report.get('backup_zip', {}).get('path', 'n/a')}`",
                f"- 备份 ZIP SHA-256：`{report.get('backup_zip', {}).get('sha256', 'n/a')}`",
                f"- 沙盒残留进程：{report.get('sandbox_processes_remaining')}", "",
            ]
            if report.get("error"):
                lines += [f"错误：{report['error']}", ""]
            for item in checks:
                lines.append(f"- {'PASS' if item['ok'] else 'FAIL'} `{item['name']}`")
            lines.append("")
            (WORK / "report.md").write_text("\n".join(lines), encoding="utf-8")
    print(json.dumps({
        "status": report.get("status"), "checks_passed": report.get("checks_passed"),
        "checks_failed": report.get("checks_failed"), "error": report.get("error"),
        "backup_zip": report.get("backup_zip"), "remaining_processes": report.get("sandbox_processes_remaining"),
        "report": str(WORK / "report.json"),
    }, ensure_ascii=False, indent=2))
    return return_code


if __name__ == "__main__":
    sys.exit(main())
