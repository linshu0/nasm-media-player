#!/usr/bin/env python3
"""FEAT-08 离线工具测试；工作目录严格限于 build/verify/v24-feat08-backup。"""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import unittest
import warnings
import zipfile


TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
TOOL = TOOLS / "media_data_backup.py"
VERIFY_ROOT = REPO / "build" / "verify" / "v24-feat08-backup"
FNV_OFFSET = 0xCBF29CE484222325
FNV_PRIME = 0x00000100000001B3

NAMES = (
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
CORE = ("library.dat", "track_ids_v1.dat")


def fnv(data: bytes, value: int = FNV_OFFSET) -> int:
    for byte in data:
        value ^= byte
        value = (value * FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return value


def pack_u32(value: int) -> bytes:
    return int(value).to_bytes(4, "little")


def pack_u64(value: int) -> bytes:
    return int(value).to_bytes(8, "little")


def sidecar_header(magic: bytes, header_size: int, checksum_size: int = 40) -> bytearray:
    data = bytearray(header_size)
    data[:8] = magic
    data[8:12] = pack_u32(1)
    data[12:16] = pack_u32(header_size)
    data[16:24] = pack_u64(1)
    data[24:32] = pack_u64(FNV_OFFSET)
    data[checksum_size:checksum_size + 8] = pack_u64(fnv(data[:checksum_size]))
    return data


def identity_samples() -> dict:
    values = {}

    queue = sidecar_header(b"MPQIDS01", 48)
    queue[40:48] = pack_u64(fnv(queue[:40]))
    values["queue_ids_v1.dat"] = bytes(queue)

    for name, magic in (
        ("custom_ids_v1.dat", b"MPCIDS01"),
        ("history_ids_v1.dat", b"MPHIDS01"),
    ):
        item = sidecar_header(magic, 48)
        item[40:48] = pack_u64(fnv(item[:40]))
        values[name] = bytes(item)

    settings = sidecar_header(b"MPSIDS01", 56, 48)
    settings[48:56] = pack_u64(fnv(settings[:48]))
    values["settings_ids_v1.dat"] = bytes(settings)

    for name, magic in (
        ("metadata_ids_v1.dat", b"MPMIDS01"),
        ("lyrics_ids_v1.dat", b"MPLIDS01"),
    ):
        fixed = bytearray(48 + 256 * 8)
        fixed[:40] = sidecar_header(magic, 48)[:40]
        fixed[40:48] = pack_u64(fnv(fixed[:40] + fixed[48:]))
        values[name] = bytes(fixed)

    playlist = bytearray(88)
    playlist[:48] = sidecar_header(b"MPPIDS01", 88, 48)[:48]
    playlist[48:56] = pack_u64(fnv(playlist[:48] + playlist[56:]))
    values["playlist_ids_v1.dat"] = bytes(playlist)

    track = bytearray(48 + 1072 * 256)
    track[:8] = b"MPTRKID1"
    track[8:12] = pack_u32(1)
    track[12:16] = pack_u32(48)
    track[16:24] = pack_u64(1)
    track[24:32] = pack_u64(1)
    track[32:36] = pack_u32(0)
    track[36:40] = pack_u32(256)
    track[40:48] = pack_u64(fnv(track[48:]))
    values["track_ids_v1.dat"] = bytes(track)
    return values


IDENTITIES = identity_samples()


def sample_files() -> dict:
    # 各主文件取源码中的当前头版本；内容保持最小、确定的合法开形状。
    values = {
        "library.dat": b"\xff\xfe" + pack_u32(0),
        "queue.dat": pack_u32(0x55455551) + pack_u32(3) + pack_u32(0) + pack_u32(0),
        "custom_order.dat": pack_u32(0x5244524F) + pack_u32(2) + pack_u32(0) + pack_u32(0),
        "history.dat": pack_u32(0x54534948) + pack_u32(2) + pack_u32(0),
        "playlists.dat": pack_u32(0x4C50504D) + pack_u32(3) + pack_u32(0),
        "settings.dat": pack_u32(9) + b"\0" * 664,
        "metadata.dat": pack_u32(2) + b"\0" * 12 + b"\0" * (256 * 2080),
        "lyrics.dat": pack_u32(3) + b"\0" * 12 + b"\0" * (256 * 4096),
        "search_history.dat": pack_u32(0x48435253) + pack_u32(1) + pack_u32(0) + b"\0" * 1028,
    }
    values.update(IDENTITIES)
    return values


BASE_FILES = sample_files()


def write_data(directory: Path, overrides: dict | None = None, omit=()) -> None:
    directory.mkdir(parents=True, exist_ok=True)
    values = dict(BASE_FILES)
    values.update(overrides or {})
    for name, data in values.items():
        if name not in omit:
            (directory / name).write_bytes(data)


def run_tool(
    arguments: list[str], timeout: int = 20, extra_env: dict[str, str] | None = None
) -> subprocess.CompletedProcess:
    environment = os.environ.copy()
    environment["PYTHONUTF8"] = "1"
    environment["PYTHONDONTWRITEBYTECODE"] = "1"
    environment.update(extra_env or {})
    return subprocess.run(
        [sys.executable, str(TOOL), *arguments],
        cwd=REPO,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
        check=False,
        env=environment,
    )


_PLAYER_MUTEX_HELPER = r'''
import ctypes
import json
import os
import subprocess
import sys

tool, data_dir, encoded_arguments = sys.argv[1:]
arguments = json.loads(encoded_arguments)

# 与 src/mediaplayer.asm 的 ensure_single_instance 同算法：目录尾部保留分隔符，
# 按 UTF-16 WCHAR 码元做 FNV-1a，再格式化 Local\\MediaPlayer_XXXXXXXX。
directory = os.path.normpath(os.path.abspath(data_dir))
if not directory.endswith(os.sep):
    directory += os.sep
value = 0x811C9DC5
encoded = directory.encode("utf-16-le", errors="surrogatepass")
for offset in range(0, len(encoded), 2):
    value ^= encoded[offset] | (encoded[offset + 1] << 8)
    value = (value * 0x01000193) & 0xFFFFFFFF
name = f"Local\\MediaPlayer_{value:08X}"

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
create_mutex = kernel32.CreateMutexW
create_mutex.argtypes = (ctypes.c_void_p, ctypes.c_int, ctypes.c_wchar_p)
create_mutex.restype = ctypes.c_void_p
close_handle = kernel32.CloseHandle
close_handle.argtypes = (ctypes.c_void_p,)
close_handle.restype = ctypes.c_int
ctypes.set_last_error(0)
mutex = create_mutex(None, 0, name)
if not mutex:
    raise SystemExit(f"CreateMutexW failed: Win32 error {ctypes.get_last_error()}")
try:
    environment = os.environ.copy()
    environment["PYTHONUTF8"] = "1"
    environment["PYTHONDONTWRITEBYTECODE"] = "1"
    result = subprocess.run(
        [sys.executable, tool, *arguments],
        cwd=os.path.dirname(os.path.dirname(tool)),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=20,
        check=False,
        env=environment,
    )
    print(json.dumps({
        "returncode": result.returncode,
        "stdout": result.stdout,
        "stderr": result.stderr,
    }, ensure_ascii=False))
finally:
    close_handle(mutex)
'''


def run_with_player_mutex(data_dir: Path, arguments: list[str]) -> dict:
    """在独立 Python helper 持有产品同名互斥体期间运行工具子进程。"""
    environment = os.environ.copy()
    environment["PYTHONUTF8"] = "1"
    environment["PYTHONDONTWRITEBYTECODE"] = "1"
    result = subprocess.run(
        [
            sys.executable,
            "-c",
            _PLAYER_MUTEX_HELPER,
            str(TOOL),
            str(data_dir),
            json.dumps(arguments, ensure_ascii=False),
        ],
        cwd=REPO,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=25,
        check=False,
        env=environment,
    )
    if result.returncode != 0:
        raise AssertionError(f"互斥体 helper 失败: {result.returncode}\n{result.stderr}")
    return json.loads(result.stdout)


def read_tree(root: Path) -> dict[str, bytes]:
    return {
        path.relative_to(root).as_posix(): path.read_bytes()
        for path in root.rglob("*")
        if path.is_file()
    }


def rewrite_zip(source: Path, destination: Path, manifest: dict, extra: list[tuple[str, bytes]] = ()) -> None:
    with zipfile.ZipFile(source, "r") as original:
        entries = [(name, original.read(name)) for name in original.namelist() if name not in ("manifest.json", *[x[0] for x in extra])]
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_STORED) as output:
        output.writestr("manifest.json", (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))
        for name, data in entries:
            output.writestr(name, data)
        for name, data in extra:
            output.writestr(name, data)


def read_manifest(archive: Path) -> dict:
    with zipfile.ZipFile(archive, "r") as stream:
        return json.loads(stream.read("manifest.json"))


class Feat08BackupTests(unittest.TestCase):
    def setUp(self) -> None:
        self.case = VERIFY_ROOT / self._testMethodName
        if self.case.exists():
            shutil.rmtree(self.case)
        self.case.mkdir(parents=True)

    def teardown_case(self) -> None:
        if self.case.exists():
            shutil.rmtree(self.case)

    def make_backup(self, name: str = "backup.zip", source: Path | None = None) -> Path:
        source = source or self.case / "source"
        if not source.exists():
            write_data(source)
        result = run_tool(["backup", "--data-dir", str(source), "--output", str(self.case / name)])
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.case / name

    def assert_restore_rejected(self, archive: Path, expected: str) -> subprocess.CompletedProcess:
        target = self.case / "target"
        if not target.exists():
            write_data(target)
        before = {name: (target / name).read_bytes() for name in NAMES}
        result = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(expected, result.stderr)
        self.assertEqual(before, {name: (target / name).read_bytes() for name in NAMES}, "校验失败却修改了目标")
        return result

    def test_full_backup_restore_roundtrip_and_scope(self) -> None:
        source = self.case / "source"
        write_data(source)
        (source / "song.mp3").write_bytes(b"MEDIA-MUST-NOT-ENTER")
        (source / "bass.dll").write_bytes(b"DLL-MUST-NOT-ENTER")
        (source / "extra.bin").write_bytes(b"EXTRA")
        (source / "state.bin").write_bytes(b"DEBUG-DUMP-MUST-NOT-ENTER")
        archive = self.make_backup(source=source)
        manifest = read_manifest(archive)
        self.assertEqual(manifest["format"], "media-player-backup")
        self.assertEqual(manifest["version"], 1)
        self.assertEqual(manifest["present"], list(NAMES))
        self.assertEqual(manifest["missing"], [])
        self.assertNotIn(str(source), json.dumps(manifest, ensure_ascii=False))
        with zipfile.ZipFile(archive, "r") as stream:
            self.assertEqual(stream.namelist()[0], "manifest.json")
            self.assertFalse(any(name.endswith((".mp3", ".dll")) or "extra" in name for name in stream.namelist()))
            self.assertNotIn("data/state.bin", stream.namelist())

        target = self.case / "target"
        write_data(target)
        (target / "song.mp3").write_bytes(b"KEEP-USER-MEDIA")
        (target / "other.dll").write_bytes(b"KEEP-OTHER")
        for name in NAMES:
            (target / name).write_bytes(b"corrupt-before-restore-" + name.encode())
        result = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
        self.assertEqual(result.returncode, 0, result.stderr)
        for name in NAMES:
            self.assertEqual((target / name).read_bytes(), BASE_FILES[name], name)
        self.assertEqual((target / "song.mp3").read_bytes(), b"KEEP-USER-MEDIA")
        self.assertEqual((target / "other.dll").read_bytes(), b"KEEP-OTHER")
        snapshots = list(self.case.glob(".pre-restore-*"))
        self.assertEqual(len(snapshots), 1)
        self.assertTrue((snapshots[0] / "manifest.json").is_file())
        self.assertEqual(len(json.loads((snapshots[0] / "manifest.json").read_text("utf-8"))["files"]), len(NAMES))

    def test_missing_optional_domain_is_removed_after_snapshot(self) -> None:
        source = self.case / "source"
        write_data(source, omit=("lyrics_ids_v1.dat",))
        archive = self.make_backup(source=source)
        self.assertIn("lyrics_ids_v1.dat", read_manifest(archive)["missing"])
        target = self.case / "target"
        write_data(target)
        old = (target / "lyrics_ids_v1.dat").read_bytes()
        result = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse((target / "lyrics_ids_v1.dat").exists())
        snapshot = next(self.case.glob(".pre-restore-*"))
        self.assertEqual((snapshot / "lyrics_ids_v1.dat").read_bytes(), old)

    def test_missing_core_is_rejected_without_target_changes(self) -> None:
        source = self.case / "source"
        write_data(source, omit=CORE)
        archive = self.make_backup(source=source)
        result = self.assert_restore_rejected(archive, "invalid：核心文件")
        self.assertIn("核心", result.stderr)

    def test_corrupt_crc_is_rejected(self) -> None:
        original = self.make_backup()
        corrupt = self.case / "crc.zip"
        rewrite_zip(original, corrupt, read_manifest(original))
        marker = BASE_FILES["queue.dat"]
        raw = bytearray(corrupt.read_bytes())
        offset = raw.find(marker)
        self.assertGreater(offset, 0)
        raw[offset] ^= 0x01
        corrupt.write_bytes(raw)
        self.assert_restore_rejected(corrupt, "ZIP CRC")

    def test_digest_length_and_bad_json_are_rejected(self) -> None:
        original = self.make_backup()
        manifest = read_manifest(original)
        bad_digest = json.loads(json.dumps(manifest))
        bad_digest["files"][0]["sha256"] = "0" * 64
        digest_zip = self.case / "digest.zip"
        rewrite_zip(original, digest_zip, bad_digest)
        self.assert_restore_rejected(digest_zip, "SHA-256 不符")

        bad_length = json.loads(json.dumps(manifest))
        bad_length["files"][0]["length"] += 1
        length_zip = self.case / "length.zip"
        rewrite_zip(original, length_zip, bad_length)
        self.assert_restore_rejected(length_zip, "长度不符")

        bad_json = self.case / "bad-json.zip"
        with zipfile.ZipFile(bad_json, "w") as output:
            output.writestr("manifest.json", b"{not json")
        self.assert_restore_rejected(bad_json, "有效 UTF-8 JSON")

        missing_manifest = self.case / "missing-manifest.zip"
        with zipfile.ZipFile(missing_manifest, "w") as output:
            output.writestr("data/library.dat", BASE_FILES["library.dat"])
        self.assert_restore_rejected(missing_manifest, "缺少顶层 manifest.json")

    def test_unknown_traversal_duplicate_and_symlink_entries_are_rejected(self) -> None:
        original = self.make_backup()
        manifest = read_manifest(original)
        cases = [
            (self.case / "unknown.zip", [("data/extra.txt", b"x")], "未知文件"),
            (self.case / "traversal.zip", [("data/../escape.dat", b"x")], "路径穿越"),
            (self.case / "absolute.zip", [("/absolute.dat", b"x")], "绝对路径"),
        ]
        for path, extra, expected in cases:
            rewrite_zip(original, path, manifest, extra)
            self.assert_restore_rejected(path, expected)

        duplicate = self.case / "duplicate.zip"
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(duplicate, "w") as output:
                output.writestr("manifest.json", (json.dumps(manifest) + "\n").encode())
                for name in manifest["present"]:
                    output.writestr(f"data/{name}", BASE_FILES[name])
                output.writestr("data/library.dat", BASE_FILES["library.dat"])
        self.assert_restore_rejected(duplicate, "重复项")

        link = self.case / "link.zip"
        with zipfile.ZipFile(original, "r") as source, zipfile.ZipFile(link, "w") as output:
            for info in source.infolist():
                data = source.read(info)
                target = zipfile.ZipInfo(info.filename)
                target.external_attr = (0o120777 << 16) if info.filename == "data/library.dat" else info.external_attr
                output.writestr(target, data)
        self.assert_restore_rejected(link, "目录或链接")

    def test_old_and_future_formats_are_rejected(self) -> None:
        original = self.make_backup()
        manifest = read_manifest(original)
        old = json.loads(json.dumps(manifest))
        old["version"] = 0
        old_zip = self.case / "old.zip"
        rewrite_zip(original, old_zip, old)
        self.assert_restore_rejected(old_zip, "旧版或无效")
        future = json.loads(json.dumps(manifest))
        future["version"] = 2
        future_zip = self.case / "future.zip"
        rewrite_zip(original, future_zip, future)
        self.assert_restore_rejected(future_zip, "未来备份版本")
        wrong = json.loads(json.dumps(manifest))
        wrong["format"] = "another-player/1"
        wrong_zip = self.case / "wrong.zip"
        rewrite_zip(original, wrong_zip, wrong)
        self.assert_restore_rejected(wrong_zip, "不支持的备份格式")

    def test_future_identity_version_is_rejected_before_target_change(self) -> None:
        source = self.case / "source"
        write_data(source)
        future = self.case / "future-identity.zip"
        manifest = read_manifest(self.make_backup(name="base.zip", source=source))
        altered = bytearray(BASE_FILES["queue_ids_v1.dat"])
        altered[8:12] = pack_u32(2)
        altered[40:48] = pack_u64(fnv(altered[:40] + altered[48:]))
        digest = hashlib.sha256(altered).hexdigest()
        for item in manifest["files"]:
            if item["name"] == "queue_ids_v1.dat":
                item["sha256"] = digest
                item["length"] = len(altered)
        rewrite_zip(source.parent / "base.zip", future, manifest, extra=[("data/queue_ids_v1.dat", bytes(altered))])
        self.assert_restore_rejected(future, "未来身份/侧存版本")

    def test_restore_requires_yes_and_new_target_is_created(self) -> None:
        archive = self.make_backup()
        target = self.case / "new-target"
        denied = run_tool(["restore", "--data-dir", str(target), "--input", str(archive)])
        self.assertEqual(denied.returncode, 2)
        self.assertIn("--yes", denied.stderr)
        self.assertFalse(target.exists())
        allowed = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
        self.assertEqual(allowed.returncode, 0, allowed.stderr)
        self.assertTrue(target.is_dir())
        self.assertEqual((target / "library.dat").read_bytes(), BASE_FILES["library.dat"])

    def test_output_exists_requires_force_and_data_dir_must_exist(self) -> None:
        source = self.case / "source"
        write_data(source)
        output = self.case / "exists.zip"
        output.write_bytes(b"keep until forced")
        refused = run_tool(["backup", "--data-dir", str(source), "--output", str(output)])
        self.assertEqual(refused.returncode, 1)
        self.assertEqual(output.read_bytes(), b"keep until forced")
        forced = run_tool(["backup", "--data-dir", str(source), "--output", str(output), "--force"])
        self.assertEqual(forced.returncode, 0, forced.stderr)
        self.assertTrue(zipfile.is_zipfile(output))
        inside = run_tool(["backup", "--data-dir", str(source), "--output", str(source / "inside.zip")])
        self.assertEqual(inside.returncode, 1)
        missing = run_tool(["backup", "--data-dir", str(self.case / "absent"), "--output", str(self.case / "x.zip")])
        self.assertEqual(missing.returncode, 1)
        help_result = run_tool(["--help"])
        self.assertEqual(help_result.returncode, 0)
        self.assertIn("backup", help_result.stdout)
        self.assertIn("restore", help_result.stdout)

    def test_midway_replace_failure_rolls_back_completely(self) -> None:
        source = self.case / "source"
        write_data(source, overrides={"library.dat": b"BACKUP-LIBRARY", "queue.dat": b"BACKUP-QUEUE"})
        archive = self.make_backup(source=source)
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY", "queue.dat": b"ORIGINAL-QUEUE"})
        before = {name: (target / name).read_bytes() for name in NAMES}
        script = f'''\
import sys
sys.path.insert(0, {str(TOOLS)!r})
import media_data_backup as module
real_replace = module._atomic_replace
calls = 0
def flaky(source, destination):
    global calls
    calls += 1
    if calls == 2:
        raise OSError("injected midway replace failure")
    return real_replace(source, destination)
module._atomic_replace = flaky
raise SystemExit(module.main(["restore", "--data-dir", {str(target)!r}, "--input", {str(archive)!r}, "--yes"]))
'''
        result = subprocess.run(
            [sys.executable, "-c", script], cwd=REPO, capture_output=True, text=True,
            encoding="utf-8", errors="replace", timeout=20, check=False,
            env={**os.environ, "PYTHONUTF8": "1", "PYTHONDONTWRITEBYTECODE": "1"},
        )
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("已完全回滚", result.stderr)
        self.assertEqual(before, {name: (target / name).read_bytes() for name in NAMES})
        self.assertFalse(list(self.case.glob(".media-restore-staging-*")))
        self.assertEqual(len(list(self.case.glob(".pre-restore-*"))), 1)

    def test_hard_exit_then_recover_restores_bytes_and_is_idempotent(self) -> None:
        source = self.case / "source"
        write_data(source, overrides={
            "library.dat": b"BACKUP-LIBRARY",
            "queue.dat": b"BACKUP-QUEUE",
            "custom_order.dat": b"BACKUP-CUSTOM-ORDER",
        })
        archive = self.make_backup(source=source)
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY", "queue.dat": b"ORIGINAL-QUEUE"}, omit=("custom_order.dat",))
        before = {name: (target / name).read_bytes() if (target / name).exists() else None for name in NAMES}

        crashed = run_tool(
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
            extra_env={"MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER": "3"},
        )
        self.assertEqual(crashed.returncode, 86, crashed.stderr)
        markers = list(self.case.glob(".media-player-restore-*.json"))
        self.assertEqual(len(markers), 1)
        transaction = json.loads(markers[0].read_text("utf-8"))
        self.assertEqual(transaction["state"], "switching")
        self.assertEqual(len(transaction["completed"]), 3)
        self.assertIn("sha256", transaction["original"][0])
        self.assertEqual((target / "library.dat").read_bytes(), b"BACKUP-LIBRARY")
        snapshots = list(self.case.glob(".pre-restore-*"))
        self.assertEqual(len(snapshots), 1)
        self.assertEqual((snapshots[0] / "library.dat").read_bytes(), b"ORIGINAL-LIBRARY")

        recovered = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(recovered.returncode, 0, recovered.stderr)
        self.assertIn("pre-restore 原样", recovered.stdout)
        after = {name: (target / name).read_bytes() if (target / name).exists() else None for name in NAMES}
        self.assertEqual(before, after)
        self.assertFalse(markers[0].exists())
        self.assertTrue((snapshots[0] / "library.dat").is_file())
        self.assertFalse(list(self.case.glob(".media-restore-staging-*")))

        again = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(again.returncode, 0, again.stderr)
        self.assertIn("没有需要恢复", again.stdout)
        self.assertEqual(before, {name: (target / name).read_bytes() if (target / name).exists() else None for name in NAMES})

    def test_restore_refuses_pending_transaction_without_erasing_evidence(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY"})
        crashed = run_tool(
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
            extra_env={"MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER": "2"},
        )
        self.assertEqual(crashed.returncode, 86, crashed.stderr)
        marker = next(self.case.glob(".media-player-restore-*.json"))
        evidence = marker.read_bytes()
        target_before = {name: (target / name).read_bytes() for name in NAMES}
        refused = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
        self.assertEqual(refused.returncode, 1, refused.stderr)
        self.assertIn("--recover", refused.stderr)
        self.assertEqual(marker.read_bytes(), evidence)
        self.assertEqual(target_before, {name: (target / name).read_bytes() for name in NAMES})
        recovered = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(recovered.returncode, 0, recovered.stderr)

    def test_recover_rejects_unknown_state(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target)
        crashed = run_tool(
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
            extra_env={"MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER": "1"},
        )
        self.assertEqual(crashed.returncode, 86, crashed.stderr)
        marker = next(self.case.glob(".media-player-restore-*.json"))
        transaction = json.loads(marker.read_text("utf-8"))
        transaction["state"] = "unknown-test-state"
        marker.write_text(json.dumps(transaction), encoding="utf-8")
        before = {name: (target / name).read_bytes() for name in NAMES}
        result = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("未知恢复事务状态", result.stderr)
        self.assertIn("人工介入", result.stderr)
        self.assertTrue(marker.exists())
        self.assertEqual(before, {name: (target / name).read_bytes() for name in NAMES})

    def test_recover_refuses_corrupt_pre_snapshot_without_touching_target(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY"})
        crashed = run_tool(
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
            extra_env={"MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER": "2"},
        )
        self.assertEqual(crashed.returncode, 86, crashed.stderr)
        marker = next(self.case.glob(".media-player-restore-*.json"))
        snapshot = next(self.case.glob(".pre-restore-*"))
        damaged = bytearray((snapshot / "library.dat").read_bytes())
        damaged[0] ^= 0x01
        (snapshot / "library.dat").write_bytes(damaged)
        before = {name: (target / name).read_bytes() for name in NAMES}
        result = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("长度或摘要不符", result.stderr)
        self.assertIn("人工介入", result.stderr)
        self.assertTrue(marker.exists())
        self.assertEqual(before, {name: (target / name).read_bytes() for name in NAMES})

    def test_concurrent_restore_is_rejected_while_lock_is_held(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target)
        entered = self.case / "entered"
        release = self.case / "release"
        script = f'''\
import pathlib
import time
import sys
sys.path.insert(0, {str(TOOLS)!r})
import media_data_backup as module
def pause(step):
    pathlib.Path({str(entered)!r}).write_text(str(step), encoding="ascii")
    deadline = time.monotonic() + 15
    while not pathlib.Path({str(release)!r}).exists():
        if time.monotonic() >= deadline:
            raise SystemExit("test pause timeout")
        time.sleep(0.05)
module._after_restore_step = pause
raise SystemExit(module.main(["restore", "--data-dir", {str(target)!r}, "--input", {str(archive)!r}, "--yes"]))
'''
        environment = {**os.environ, "PYTHONUTF8": "1", "PYTHONDONTWRITEBYTECODE": "1"}
        first = subprocess.Popen(
            [sys.executable, "-c", script], cwd=REPO, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, text=True, encoding="utf-8", errors="replace", env=environment,
        )
        try:
            deadline = time.monotonic() + 20
            while not entered.exists():
                if first.poll() is not None:
                    stdout, stderr = first.communicate(timeout=20)
                    self.fail(f"首个恢复提前退出: {first.returncode}; {stdout}; {stderr}")
                if time.monotonic() >= deadline:
                    self.fail("等待首个恢复持锁超时")
                time.sleep(0.05)
            refused = run_tool(["restore", "--data-dir", str(target), "--input", str(archive), "--yes"])
            self.assertEqual(refused.returncode, 1, refused.stderr)
            self.assertIn("另一个恢复操作", refused.stderr)
        finally:
            release.write_text("yes", encoding="ascii")
            try:
                stdout, stderr = first.communicate(timeout=20)
            except subprocess.TimeoutExpired as exc:
                self.fail(f"释放锁后首个恢复未在 20 秒内结束: {exc}")
        self.assertEqual(first.returncode, 0, stderr)
        self.assertIn("恢复完成", stdout)

    @unittest.skipUnless(os.name == "nt", "产品命名互斥体检测仅适用于 Windows")
    def test_backup_refuses_same_data_dir_player_mutex(self) -> None:
        source = self.case / "source"
        write_data(source)
        before = read_tree(source)
        output = self.case / "player-running.zip"
        refused = run_with_player_mutex(
            source, ["backup", "--data-dir", str(source), "--output", str(output)]
        )
        self.assertEqual(refused["returncode"], 1, refused["stderr"])
        self.assertIn("请先关闭播放器", refused["stderr"])
        self.assertFalse(output.exists())
        self.assertEqual(read_tree(source), before)

        allowed = run_tool(["backup", "--data-dir", str(source), "--output", str(output)])
        self.assertEqual(allowed.returncode, 0, allowed.stderr)
        self.assertTrue(zipfile.is_zipfile(output))

    @unittest.skipUnless(os.name == "nt", "产品命名互斥体检测仅适用于 Windows")
    def test_restore_refuses_same_data_dir_player_mutex(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY"})
        case_before = read_tree(self.case)
        target_before = read_tree(target)
        refused = run_with_player_mutex(
            target,
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
        )
        self.assertEqual(refused["returncode"], 1, refused["stderr"])
        self.assertIn("请先关闭播放器", refused["stderr"])
        self.assertEqual(read_tree(target), target_before)
        self.assertEqual(read_tree(self.case), case_before)

        allowed = run_tool([
            "restore", "--data-dir", str(target), "--input", str(archive), "--yes"
        ])
        self.assertEqual(allowed.returncode, 0, allowed.stderr)
        self.assertEqual((target / "library.dat").read_bytes(), BASE_FILES["library.dat"])

    @unittest.skipUnless(os.name == "nt", "产品命名互斥体检测仅适用于 Windows")
    def test_recover_refuses_same_data_dir_player_mutex(self) -> None:
        archive = self.make_backup()
        target = self.case / "target"
        write_data(target, overrides={"library.dat": b"ORIGINAL-LIBRARY"})
        crashed = run_tool(
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
            extra_env={"MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER": "2"},
        )
        self.assertEqual(crashed.returncode, 86, crashed.stderr)
        marker = next(self.case.glob(".media-player-restore-*.json"))
        evidence_before = read_tree(self.case)
        target_before = read_tree(target)
        refused = run_with_player_mutex(
            target, ["restore", "--recover", "--data-dir", str(target)]
        )
        self.assertEqual(refused["returncode"], 1, refused["stderr"])
        self.assertIn("请先关闭播放器", refused["stderr"])
        self.assertTrue(marker.is_file())
        self.assertEqual(read_tree(self.case), evidence_before)
        self.assertEqual(read_tree(target), target_before)

        allowed = run_tool(["restore", "--recover", "--data-dir", str(target)])
        self.assertEqual(allowed.returncode, 0, allowed.stderr)
        self.assertFalse(marker.exists())
        self.assertEqual((target / "library.dat").read_bytes(), b"ORIGINAL-LIBRARY")

    @unittest.skipUnless(os.name == "nt", "产品命名互斥体检测仅适用于 Windows")
    def test_player_mutex_for_other_data_dir_does_not_block(self) -> None:
        playing_dir = self.case / "playing"
        source = self.case / "source"
        target = self.case / "target"
        playing_dir.mkdir()
        write_data(source)
        archive = self.case / "unrelated.zip"

        backed_up = run_with_player_mutex(
            playing_dir, ["backup", "--data-dir", str(source), "--output", str(archive)]
        )
        self.assertEqual(backed_up["returncode"], 0, backed_up["stderr"])
        restored = run_with_player_mutex(
            playing_dir,
            ["restore", "--data-dir", str(target), "--input", str(archive), "--yes"],
        )
        self.assertEqual(restored["returncode"], 0, restored["stderr"])
        recovered = run_with_player_mutex(
            playing_dir, ["restore", "--recover", "--data-dir", str(target)]
        )
        self.assertEqual(recovered["returncode"], 0, recovered["stderr"])
        self.assertIn("没有需要恢复", recovered["stdout"])

    def test_backup_refuses_whitelist_symlink(self) -> None:
        source = self.case / "source"
        write_data(source, omit=("settings.dat",))
        external = self.case / "outside.dat"
        external.write_bytes(b"outside")
        try:
            os.symlink(external, source / "settings.dat")
        except OSError as exc:
            self.skipTest(f"当前 Windows 权限不支持创建测试符号链接: {exc}")
        result = run_tool(["backup", "--data-dir", str(source), "--output", str(self.case / "link.zip")])
        self.assertEqual(result.returncode, 1)
        self.assertIn("符号链接", result.stderr)


def main() -> int:
    verify = VERIFY_ROOT.resolve()
    expected = (REPO / "build" / "verify" / "v24-feat08-backup").resolve()
    if verify != expected:
        raise RuntimeError("测试目录逃逸")
    if verify.exists():
        shutil.rmtree(verify)
    verify.mkdir(parents=True)
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(Feat08BackupTests)
    try:
        result = unittest.TextTestRunner(verbosity=2, failfast=True).run(suite)
        return 0 if result.wasSuccessful() else 1
    finally:
        shutil.rmtree(verify, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
