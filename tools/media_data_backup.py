#!/usr/bin/env python3
"""MediaPlayer 数据目录的离线明文备份/恢复工具（仅标准库）。

只处理 18 个用户数据文件；为兼容旧备份，读取端也接受 version 1 的 17 项清单。
备份、恢复和恢复回滚前必须完全关闭播放器；Windows 上通过产品的命名互斥体只读检测同目录实例。
工具不保存媒体、字体、DLL 或 EXE。
退出码：0 成功，1 校验或 I/O 失败，2 命令行用法错误。
"""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import sys
import tempfile
from typing import Dict, Iterable, List, Mapping, Optional, Tuple
import zipfile


FORMAT_NAME = "media-player-backup"
FORMAT_VERSION = 2
APP_VERSION = "v2.5.1"
MAX_MANIFEST_BYTES = 1024 * 1024
MAX_MEMBER_BYTES = 64 * 1024 * 1024
MAX_TOTAL_BYTES = 128 * 1024 * 1024

# version 1 只认识最初的 17 项。旧备份恢复必须保持这个范围，不能把目标目录中
# 后来才有的其它文件纳入快照、替换或回滚。
LEGACY_WHITELIST: Tuple[str, ...] = (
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
# 新格式在原顺序后追加  统计。state.bin 是 debug.inc 的诊断转储，不属用户数据。
WHITELIST: Tuple[str, ...] = LEGACY_WHITELIST + ("history_stats_v1.dat",)
WHITELIST_SET = frozenset(WHITELIST)
BACKUP_WHITELISTS = {
    1: LEGACY_WHITELIST,
    2: WHITELIST,
}
CORE_FILES = frozenset(("library.dat", "track_ids_v1.dat"))

_FNV_OFFSET = 0xCBF29CE484222325
_FNV_PRIME = 0x00000100000001B3
_HEX_SHA256 = re.compile(r"[0-9a-f]{64}\Z")
_DRIVE_PREFIX = re.compile(r"^[A-Za-z]:")
_ERROR_FILE_NOT_FOUND = 2
_SYNCHRONIZE = 0x00100000


class BackupError(Exception):
    """可向用户报告的校验或 I/O 错误。"""


def _is_link_or_reparse(st: os.stat_result) -> bool:
    if stat.S_ISLNK(st.st_mode):
        return True
    reparse = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400)
    attrs = getattr(st, "st_file_attributes", 0)
    return bool(attrs & reparse)


def _require_directory(path: Path, label: str) -> None:
    try:
        st = os.lstat(path)
    except FileNotFoundError as exc:
        raise BackupError(f"{label}不存在: {path}") from exc
    except OSError as exc:
        raise BackupError(f"无法检查{label}: {path}: {exc}") from exc
    if _is_link_or_reparse(st):
        raise BackupError(f"拒绝符号链接或重解析点: {path}")
    if not stat.S_ISDIR(st.st_mode):
        raise BackupError(f"{label}不是目录: {path}")


def _inside(path: Path, directory: Path) -> bool:
    try:
        return os.path.commonpath((os.path.normcase(str(path)), os.path.normcase(str(directory)))) == os.path.normcase(str(directory))
    except ValueError:
        return False


def _read_regular_file(path: Path, label: str) -> bytes:
    try:
        before = os.lstat(path)
    except FileNotFoundError as exc:
        raise BackupError(f"文件不存在: {label}") from exc
    except OSError as exc:
        raise BackupError(f"无法检查 {label}: {exc}") from exc
    if _is_link_or_reparse(before):
        raise BackupError(f"拒绝符号链接或重解析文件: {label}")
    if not stat.S_ISREG(before.st_mode):
        raise BackupError(f"不是常规文件: {label}")
    if before.st_size > MAX_MEMBER_BYTES:
        raise BackupError(f"文件过大，拒绝备份: {label}")
    try:
        with path.open("rb") as stream:
            opened = os.fstat(stream.fileno())
            if not stat.S_ISREG(opened.st_mode) or _is_link_or_reparse(opened):
                raise BackupError(f"文件在读取前改变类型: {label}")
            data = stream.read(MAX_MEMBER_BYTES + 1)
    except BackupError:
        raise
    except OSError as exc:
        raise BackupError(f"读取失败 {label}: {exc}") from exc
    if len(data) > MAX_MEMBER_BYTES:
        raise BackupError(f"文件过大，拒绝备份: {label}")
    return data


def _hash_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _player_mutex_name(data_dir: Path) -> str:
    """按 mediaplayer.asm 的目录 FNV-1a 算法生成产品单实例互斥体名。"""
    directory = os.path.normpath(os.path.abspath(os.fspath(data_dir)))
    if not directory.endswith(os.sep):
        directory += os.sep
    value = 0x811C9DC5
    encoded = directory.encode("utf-16-le", errors="surrogatepass")
    for offset in range(0, len(encoded), 2):
        value ^= encoded[offset] | (encoded[offset + 1] << 8)
        value = (value * 0x01000193) & 0xFFFFFFFF
    return f"Local\\MediaPlayer_{value:08X}"


def _reject_if_player_running(data_dir: Path) -> None:
    """只读打开产品互斥体；非 Windows 平台没有可检测的产品实例。"""
    if os.name != "nt":
        return

    import ctypes
    from ctypes import wintypes

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    open_mutex = kernel32.OpenMutexW
    open_mutex.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.LPCWSTR)
    open_mutex.restype = wintypes.HANDLE
    ctypes.set_last_error(0)
    handle = open_mutex(_SYNCHRONIZE, False, _player_mutex_name(data_dir))
    if handle:
        close_handle = kernel32.CloseHandle
        close_handle.argtypes = (wintypes.HANDLE,)
        close_handle.restype = wintypes.BOOL
        close_handle(handle)
        raise BackupError("检测到播放器正在使用该数据目录；请先关闭播放器后再运行")
    error = ctypes.get_last_error()
    if error == _ERROR_FILE_NOT_FOUND:
        return
    raise BackupError(f"无法确认播放器是否已关闭（Win32 错误 {error}）；请关闭播放器后重试")


def create_backup(data_dir: Path, output: Path, force: bool = False) -> int:
    data_dir = data_dir.absolute()
    _reject_if_player_running(data_dir)
    output = output.absolute()
    _require_directory(data_dir, "数据目录")
    canonical_data = data_dir.resolve()
    canonical_output = output.resolve(strict=False)
    if _inside(canonical_output, canonical_data):
        raise BackupError("备份输出不能位于数据目录内；备份过程必须保持数据目录只读")
    _require_directory(output.parent, "输出目录")
    try:
        out_st = os.lstat(output)
    except FileNotFoundError:
        out_st = None
    except OSError as exc:
        raise BackupError(f"无法检查输出文件: {exc}") from exc
    if out_st is not None:
        if _is_link_or_reparse(out_st):
            raise BackupError(f"拒绝符号链接或重解析输出文件: {output}")
        if not stat.S_ISREG(out_st.st_mode):
            raise BackupError(f"输出路径不是常规文件: {output}")
        if not force:
            raise BackupError("输出文件已存在；如需替换请显式使用 --force")

    payloads: Dict[str, bytes] = {}
    missing: List[str] = []
    for name in WHITELIST:
        source = data_dir / name
        try:
            os.lstat(source)
        except FileNotFoundError:
            missing.append(name)
            continue
        except OSError as exc:
            raise BackupError(f"无法检查 {name}: {exc}") from exc
        payloads[name] = _read_regular_file(source, name)
    if sum(len(item) for item in payloads.values()) > MAX_TOTAL_BYTES:
        raise BackupError("待备份数据总量超过 128 MiB")

    files = [
        {"name": name, "length": len(payloads[name]), "sha256": _hash_bytes(payloads[name])}
        for name in WHITELIST if name in payloads
    ]
    manifest = {
        "format": FORMAT_NAME,
        "version": FORMAT_VERSION,
        "app_version": APP_VERSION,
        "created_utc": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
        "present": list(payloads),
        "missing": missing,
        "files": files,
    }
    manifest_bytes = (json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8")
    fd, temp_name = tempfile.mkstemp(prefix=".media-backup-", suffix=".tmp", dir=output.parent)
    os.close(fd)
    temp_path = Path(temp_name)
    reserved_output = False
    committed = False
    try:
        with zipfile.ZipFile(temp_path, "w", compression=zipfile.ZIP_DEFLATED, allowZip64=True) as archive:
            archive.writestr("manifest.json", manifest_bytes)
            for name in payloads:
                archive.writestr(f"data/{name}", payloads[name])
        if force:
            os.replace(temp_path, output)
            committed = True
        else:
            # 独占占位后替换，避免预检与提交之间静默覆盖新出现的文件。
            try:
                reserve = os.open(output, os.O_WRONLY | os.O_CREAT | os.O_EXCL)
            except FileExistsError as exc:
                raise BackupError("输出文件已存在；如需替换请显式使用 --force") from exc
            os.close(reserve)
            reserved_output = True
            os.replace(temp_path, output)
            committed = True
    finally:
        if reserved_output and not committed:
            try:
                output.unlink()
            except FileNotFoundError:
                pass
        try:
            temp_path.unlink()
        except FileNotFoundError:
            pass
    print(f"备份完成: {len(payloads)} 个文件，{len(missing)} 个缺失域；输出 {output}")
    return 0


def _safe_archive_name(name: str) -> None:
    if not name or "\x00" in name or "\\" in name:
        raise BackupError(f"ZIP 含非法文件名: {name!r}")
    if name.startswith("/") or _DRIVE_PREFIX.match(name) or PurePosixPath(name).is_absolute():
        raise BackupError(f"ZIP 拒绝绝对路径: {name!r}")
    parts = name.split("/")
    if any(part in ("", ".", "..") for part in parts):
        raise BackupError(f"ZIP 拒绝路径穿越或非规范路径: {name!r}")


def _archive_entry_kind(info: zipfile.ZipInfo) -> str:
    mode = (info.external_attr >> 16) & 0xFFFF
    if stat.S_ISLNK(mode):
        return "link"
    if info.is_dir() or stat.S_ISDIR(mode):
        return "directory"
    return "file"


def _parse_manifest(raw: bytes) -> Tuple[Dict[str, dict], frozenset, int]:
    try:
        manifest = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise BackupError(f"manifest.json 不是有效 UT JSON: {exc}") from exc
    if not isinstance(manifest, dict):
        raise BackupError("manifest.json 顶层必须是对象")
    if manifest.get("format") != FORMAT_NAME:
        raise BackupError(f"不支持的备份格式: {manifest.get('format')!r}")
    version = manifest.get("version")
    if type(version) is not int or version not in BACKUP_WHITELISTS:
        if type(version) is int and version > FORMAT_VERSION:
            raise BackupError(f"不支持未来备份版本: {version}")
        if type(version) is int and version < 1:
            raise BackupError(f"不支持旧版或无效备份版本: {version!r}")
        raise BackupError(f"不支持无效备份版本: {version!r}")
    whitelist = BACKUP_WHITELISTS[version]
    whitelist_set = frozenset(whitelist)
    if not isinstance(manifest.get("app_version"), str) or not manifest["app_version"]:
        raise BackupError("manifest 缺少应用版本标签")
    if not isinstance(manifest.get("created_utc"), str) or not manifest["created_utc"]:
        raise BackupError("manifest 缺少 created_utc")

    present_value = manifest.get("present")
    missing_value = manifest.get("missing")
    files_value = manifest.get("files")
    if not all(isinstance(item, list) for item in (present_value, missing_value, files_value)):
        raise BackupError("manifest 的 present/missing/files 必须是列表")
    if any(not isinstance(name, str) for name in present_value + missing_value):
        raise BackupError("manifest 文件名必须是字符串")
    present_list = present_value
    missing_list = missing_value
    if len(present_list) != len(set(present_list)) or len(missing_list) != len(set(missing_list)):
        raise BackupError("manifest 的文件列表有重复项")
    present = frozenset(present_list)
    missing = frozenset(missing_list)
    if present & missing or present | missing != whitelist_set:
        raise BackupError(f"manifest 的 present/missing 未完整且互斥地描述 version {version} 白名单")

    entries: Dict[str, dict] = {}
    for item in files_value:
        if not isinstance(item, dict):
            raise BackupError("manifest 的 files 项必须是对象")
        name = item.get("name")
        if not isinstance(name, str) or name not in whitelist_set or name in entries:
            raise BackupError(f"manifest 含未知或重复文件名: {name!r}")
        length = item.get("length")
        digest = item.get("sha256")
        if type(length) is not int or not 0 <= length <= MAX_MEMBER_BYTES:
            raise BackupError(f"manifest 含无效长度: {name}")
        if not isinstance(digest, str) or not _HEX_SHA256.fullmatch(digest):
            raise BackupError(f"manifest 含无效 SHA-256: {name}")
        entries[name] = {"length": length, "sha256": digest}
    if frozenset(entries) != present:
        raise BackupError("manifest 的 files 与 present 不一致")
    if CORE_FILES & missing:
        raise BackupError("invalid：核心文件 library.dat 或 track_ids_v1.dat 被列为 missing")
    return entries, missing, version


def _extract_and_audit(input_zip: Path, staging: Path) -> Tuple[List[str], int]:
    try:
        zip_st = os.lstat(input_zip)
    except OSError as exc:
        raise BackupError(f"无法检查输入 ZIP: {exc}") from exc
    if _is_link_or_reparse(zip_st):
        raise BackupError("拒绝符号链接或重解析 ZIP 输入")
    if not stat.S_ISREG(zip_st.st_mode):
        raise BackupError("输入不是常规 ZIP 文件")

    try:
        with zipfile.ZipFile(input_zip, "r") as archive:
            infos = archive.infolist()
            names = [info.filename for info in infos]
            if len(names) != len(set(names)):
                raise BackupError("ZIP 含重复项")
            normalized: Dict[str, zipfile.ZipInfo] = {}
            for info in infos:
                _safe_archive_name(info.filename)
                if _archive_entry_kind(info) != "file":
                    raise BackupError(f"ZIP 含目录或链接项: {info.filename}")
                normalized[info.filename] = info
            manifest_info = normalized.get("manifest.json")
            if manifest_info is None:
                raise BackupError("ZIP 缺少顶层 manifest.json")
            if manifest_info.file_size > MAX_MANIFEST_BYTES:
                raise BackupError("manifest.json 过大")
            for name in normalized:
                if name != "manifest.json" and not (name.startswith("data/") and name[5:] in WHITELIST_SET):
                    raise BackupError(f"ZIP 含未知文件: {name}")
            try:
                manifest_raw = archive.read(manifest_info)
            except (zipfile.BadZipFile, RuntimeError, OSError) as exc:
                raise BackupError(f"manifest.json CRC 或读取失败: {exc}") from exc
            entries, _missing, backup_version = _parse_manifest(manifest_raw)
            whitelist = BACKUP_WHITELISTS[backup_version]
            data_infos = {name: normalized.get(f"data/{name}") for name in entries}
            actual_data = {name[5:] for name in normalized if name.startswith("data/")}
            if actual_data != frozenset(entries):
                raise BackupError("ZIP data/ 项与 manifest.files 不一致")
            expected_total = sum(item["length"] for item in entries.values())
            if expected_total > MAX_TOTAL_BYTES:
                raise BackupError("备份数据总量超过 128 MiB")
            data_dir = staging / "data"
            data_dir.mkdir()
            for name in whitelist:
                if name not in entries:
                    continue
                info = data_infos[name]
                expected = entries[name]
                if info is None:
                    raise BackupError(f"manifest 列出但 ZIP 缺失 data/{name}")
                if info.flag_bits & 0x1:
                    raise BackupError(f"不支持加密 ZIP 项: data/{name}")
                if info.file_size != expected["length"]:
                    raise BackupError(f"长度不符: data/{name}")
                digest = hashlib.sha256()
                written = 0
                destination = data_dir / name
                try:
                    with archive.open(info, "r") as source, destination.open("xb") as output:
                        while True:
                            chunk = source.read(1024 * 1024)
                            if not chunk:
                                break
                            written += len(chunk)
                            if written > expected["length"]:
                                raise BackupError(f"长度不符: data/{name}")
                            digest.update(chunk)
                            output.write(chunk)
                except BackupError:
                    raise
                except zipfile.BadZipFile as exc:
                    raise BackupError(f"ZIP CRC 不符: data/{name}: {exc}") from exc
                except (RuntimeError, OSError) as exc:
                    raise BackupError(f"读取 data/{name} 失败: {exc}") from exc
                if written != expected["length"]:
                    raise BackupError(f"长度不符: data/{name}")
                if digest.hexdigest() != expected["sha256"]:
                    raise BackupError(f"SHA-256 不符: data/{name}")
            return [name for name in whitelist if name in entries], backup_version
    except BackupError:
        raise
    except (zipfile.BadZipFile, OSError) as exc:
        raise BackupError(f"ZIP 损坏或无法读取: {exc}") from exc


def _fnv64(data: bytes, value: int = _FNV_OFFSET) -> int:
    for byte in data:
        value ^= byte
        value = (value * _FNV_PRIME) & 0xFFFFFFFFFFFFFFFF
    return value


def _u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def _u64(data: bytes, offset: int) -> int:
    return struct.unpack_from("<Q", data, offset)[0]


def _check_identity_header(data: bytes, name: str, magic: bytes, header_size: int) -> Tuple[int, int]:
    if len(data) < 16 or data[:8] != magic:
        raise BackupError(f"身份/侧存 magic 无效: {name}")
    version = _u32(data, 8)
    if version != 1:
        if version > 1:
            raise BackupError(f"拒绝未来身份/侧存版本 {version}: {name}")
        raise BackupError(f"不支持身份/侧存旧版本或零版本 {version}: {name}")
    actual_header = _u32(data, 12)
    if actual_header != header_size or len(data) < header_size:
        raise BackupError(f"身份/侧存 header_size/长度无效: {name}")
    return version, actual_header


def _validate_track_identity(data: bytes) -> None:
    name = "track_ids_v1.dat"
    _check_identity_header(data, name, b"MPTRKID1", 48)
    if len(data) != 48 + 1072 * 256:
        raise BackupError("track_ids_v1.dat 固定尺寸无效")
    generation = _u64(data, 16)
    next_id = _u64(data, 24)
    count = _u32(data, 32)
    capacity = _u32(data, 36)
    if generation == 0 or next_id == 0 or count > capacity or capacity != 256:
        raise BackupError("track_ids_v1.dat 基本头字段无效")
    if _fnv64(data[48:]) != _u64(data, 40):
        raise BackupError("track_ids_v1.dat 记录校验失败")


def _validate_sidecar(data: bytes, name: str, magic: bytes, header_size: int, max_items: int) -> None:
    _check_identity_header(data, name, magic, header_size)
    if header_size == 56:  # settings：固定头，checksum 位于 48。
        if len(data) != 56 or _fnv64(data[:48]) != _u64(data, 48):
            raise BackupError(f"{name} 固定尺寸或校验失败")
        return
    if len(data) < header_size:
        raise BackupError(f"{name} 头不完整")
    count = _u32(data, 32)
    if count > max_items:
        raise BackupError(f"{name} count 越界")
    if name == "playlist_ids_v1.dat":
        if header_size != 88:
            raise BackupError(f"{name} header_size 无效")
        lengths_offset, ids_offset = 56, 88
        total = 0
        playlist_count = _u32(data, 32)
        if playlist_count > 8:
            raise BackupError(f"{name} 歌单数越界")
        for index in range(8):
            length = _u32(data, lengths_offset + index * 4)
            if index >= playlist_count and length != 0:
                raise BackupError(f"{name} 未使用长度非零")
            if length > 64:
                raise BackupError(f"{name} 歌单成员数越界")
            total += length
        if total != _u32(data, 40) or len(data) != ids_offset + total * 8 or total > max_items:
            raise BackupError(f"{name} 长度与成员总数不符")
        checksum = _fnv64(data[:48])
        checksum = _fnv64(data[56:ids_offset + total * 8], checksum)
        if checksum != _u64(data, 48):
            raise BackupError(f"{name} 校验失败")
        return
    ids_offset = header_size
    if name in ("metadata_ids_v1.dat", "lyrics_ids_v1.dat"):
        if len(data) != ids_offset + max_items * 8:
            raise BackupError(f"{name} 固定尺寸无效")
        checksum_data = data[:40] + data[ids_offset:]
    else:
        if len(data) != ids_offset + count * 8:
            raise BackupError(f"{name} 长度与 count 不符")
        checksum_data = data[:40] + data[ids_offset:]
    if _fnv64(checksum_data) != _u64(data, 40):
        raise BackupError(f"{name} 校验失败")


def _validate_staged_formats(staging: Path, present: Iterable[str]) -> None:
    data_dir = staging / "data"
    for name in present:
        data = _read_regular_file(data_dir / name, f"staging/data/{name}")
        if name == "track_ids_v1.dat":
            _validate_track_identity(data)
        elif name == "queue_ids_v1.dat":
            _validate_sidecar(data, name, b"MPQIDS01", 48, 256)
        elif name == "custom_ids_v1.dat":
            _validate_sidecar(data, name, b"MPCIDS01", 48, 256)
        elif name == "history_ids_v1.dat":
            _validate_sidecar(data, name, b"MPHIDS01", 48, 64)
        elif name == "settings_ids_v1.dat":
            _validate_sidecar(data, name, b"MPSIDS01", 56, 0)
        elif name == "playlist_ids_v1.dat":
            _validate_sidecar(data, name, b"MPPIDS01", 88, 512)
        elif name == "metadata_ids_v1.dat":
            _validate_sidecar(data, name, b"MPMIDS01", 48, 256)
        elif name == "lyrics_ids_v1.dat":
            _validate_sidecar(data, name, b"MPLIDS01", 48, 256)


def _atomic_replace(source: Path, destination: Path) -> None:
    """单文件原子替换点；测试可仅在导入后的进程中替换此函数。"""
    os.replace(source, destination)


def _fsync_directory(directory: Path) -> None:
    """尽力同步目录项；Windows 不允许用普通标准库句柄 fsync 目录。"""
    flags = os.O_RDONLY | getattr(os, "O_DIRECTORY", 0)
    try:
        fd = os.open(directory, flags)
    except OSError:
        return
    try:
        os.fsync(fd)
    except OSError:
        pass
    finally:
        os.close(fd)


def _write_json_atomic(path: Path, value: Mapping[str, object]) -> None:
    data = (json.dumps(value, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8")
    fd, temporary_name = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".tmp", dir=path.parent)
    temporary = Path(temporary_name)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
        _fsync_directory(path.parent)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def _copy_snapshot(source: Path, destination: Path) -> None:
    with source.open("rb") as src, destination.open("xb") as dst:
        shutil.copyfileobj(src, dst, length=1024 * 1024)
        dst.flush()
        os.fsync(dst.fileno())


def _pre_restore_snapshot(
    target: Path, existing: Iterable[str], whitelist: Iterable[str]
) -> Optional[Path]:
    existing_list = [name for name in whitelist if name in set(existing)]
    if not existing_list:
        return None
    snapshot = Path(tempfile.mkdtemp(prefix=".pre-restore-", dir=target.parent))
    try:
        files = []
        for name in existing_list:
            source = target / name
            before = _read_regular_file(source, name)
            destination = snapshot / name
            _copy_snapshot(source, destination)
            copied = _read_regular_file(destination, f"恢复前备份/{name}")
            if copied != before:
                raise BackupError(f"恢复前备份复制后内容改变: {name}")
            files.append({"name": name, "length": len(copied), "sha256": _hash_bytes(copied)})
        manifest = {
            "format": "media-player-pre-restore/1",
            "created_utc": datetime.now(timezone.utc).replace(microsecond=0).isoformat(),
            "files": files,
        }
        _write_json_atomic(snapshot / "manifest.json", manifest)
    except Exception:
        shutil.rmtree(snapshot, ignore_errors=True)
        raise
    return snapshot


LEGACY_TRANSACTION_FORMAT = "media-player-restore-transaction/1"
TRANSACTION_FORMAT = "media-player-restore-transaction/2"
TRANSACTION_STATES = frozenset(("prepared", "switching", "completed", "rolled_back"))


def _normal_path(path: Path) -> Path:
    return Path(os.path.abspath(str(path)))


def _same_path(left: Path, right: Path) -> bool:
    return os.path.normcase(os.path.normpath(str(left))) == os.path.normcase(os.path.normpath(str(right)))


def _transaction_path(target: Path) -> Path:
    identity = os.path.normcase(os.path.normpath(str(target))).encode("utf-8")
    return target.parent / f".media-player-restore-{hashlib.sha256(identity).hexdigest()[:16]}.json"


def _lock_path(target: Path) -> Path:
    return _transaction_path(target).with_suffix(".lock")


class _RestoreLock:
    """系统级进程锁；进程退出后自动释放，锁文件本身不含事务内容。"""

    def __init__(self, target: Path) -> None:
        self.path = _lock_path(target)
        self.fd: Optional[int] = None

    def __enter__(self) -> "_RestoreLock":
        fd = os.open(self.path, os.O_RDWR | os.O_CREAT, 0o600)
        try:
            if os.fstat(fd).st_size == 0:
                os.write(fd, b"\0")
                os.fsync(fd)
            os.lseek(fd, 0, os.SEEK_SET)
            if os.name == "nt":
                import msvcrt
                msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except (BlockingIOError, OSError) as exc:
            os.close(fd)
            raise BackupError("另一个恢复操作正在使用该数据目录；请等待其完成") from exc
        self.fd = fd
        return self

    def __exit__(self, exc_type, exc, traceback) -> None:
        if self.fd is None:
            return
        try:
            os.lseek(self.fd, 0, os.SEEK_SET)
            if os.name == "nt":
                import msvcrt
                msvcrt.locking(self.fd, msvcrt.LK_UNLCK, 1)
            else:
                import fcntl
                fcntl.flock(self.fd, fcntl.LOCK_UN)
        finally:
            os.close(self.fd)
            self.fd = None


def _tool_directory(path: Path, parent: Path, prefix: str, label: str) -> Path:
    if not path.is_absolute() or not _same_path(path.parent, parent) or not path.name.startswith(prefix) or path.name in (prefix, ".", ".."):
        raise BackupError(f"{label}路径不属于此恢复事务；请人工介入")
    return path


def _remove_tool_directory(path: Path, parent: Path, prefix: str, label: str) -> None:
    path = _tool_directory(path, parent, prefix, label)
    try:
        st = os.lstat(path)
    except FileNotFoundError:
        return
    if _is_link_or_reparse(st) or not stat.S_ISDIR(st.st_mode):
        raise BackupError(f"{label}是链接或非目录，拒绝清理；请人工介入")
    shutil.rmtree(path)


def _remove_marker(marker: Path) -> None:
    marker.unlink()
    _fsync_directory(marker.parent)


def _manifest_original_records(
    snapshot: Optional[Path], whitelist: Iterable[str]
) -> List[dict]:
    records = []
    stored: Dict[str, dict] = {}
    if snapshot is not None:
        try:
            raw = _read_regular_file(snapshot / "manifest.json", "恢复前备份清单")
            manifest = json.loads(raw.decode("utf-8"))
            if manifest.get("format") != "media-player-pre-restore/1":
                raise BackupError("恢复前备份清单格式无效；请人工介入")
            for item in manifest.get("files", []):
                stored[item["name"]] = item
        except (OSError, UnicodeDecodeError, json.JSONDecodeError, KeyError, TypeError, AttributeError) as exc:
            raise BackupError(f"恢复前备份清单损坏；请人工介入: {exc}") from exc
    for name in whitelist:
        if name in stored:
            item = stored[name]
            records.append({"name": name, "existed": True, "length": item["length"], "sha256": item["sha256"]})
        else:
            records.append({"name": name, "existed": False, "length": 0, "sha256": ""})
    return records


def _save_transaction(marker: Path, transaction: dict) -> None:
    _write_json_atomic(marker, transaction)


def _validate_original_records(
    records: object, whitelist: Tuple[str, ...]
) -> List[dict]:
    if not isinstance(records, list) or len(records) != len(whitelist):
        raise BackupError("恢复事务的原文件清单不完整；请人工介入")
    expected_keys = {"name", "existed", "length", "sha256"}
    for name, record in zip(whitelist, records):
        if not isinstance(record, dict) or set(record) != expected_keys or record.get("name") != name:
            raise BackupError("恢复事务的原文件清单无效；请人工介入")
        existed = record.get("existed")
        length = record.get("length")
        digest = record.get("sha256")
        if not isinstance(existed, bool) or not isinstance(length, int) or isinstance(length, bool) or length < 0 or length > MAX_MEMBER_BYTES or not isinstance(digest, str):
            raise BackupError("恢复事务的原文件校验信息无效；请人工介入")
        if existed:
            if not _HEX_SHA256.fullmatch(digest):
                raise BackupError("恢复事务的原文件摘要无效；请人工介入")
        elif length != 0 or digest != "":
            raise BackupError("恢复事务的缺失文件记录无效；请人工介入")
    return records


def _read_transaction(marker: Path, target: Path) -> Tuple[dict, Tuple[str, ...]]:
    try:
        raw = _read_regular_file(marker, "恢复事务状态文件")
        transaction = json.loads(raw.decode("utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise BackupError(f"恢复事务状态文件损坏；请人工介入: {exc}") from exc
    if not isinstance(transaction, dict):
        raise BackupError("恢复事务状态文件结构无效；请人工介入")
    transaction_format = transaction.get("format")
    legacy_keys = {
        "format", "state", "target", "snapshot", "staging", "target_existed",
        "original", "current", "completed",
    }
    current_keys = legacy_keys | {"backup_version"}
    if transaction_format == LEGACY_TRANSACTION_FORMAT:
        if set(transaction) != legacy_keys:
            raise BackupError("恢复事务状态文件结构无效；请人工介入")
        whitelist = LEGACY_WHITELIST
    elif transaction_format == TRANSACTION_FORMAT:
        if set(transaction) != current_keys:
            raise BackupError("恢复事务状态文件结构无效；请人工介入")
        backup_version = transaction.get("backup_version")
        if type(backup_version) is not int or backup_version not in BACKUP_WHITELISTS:
            raise BackupError("恢复事务的备份版本未知；请人工介入")
        whitelist = BACKUP_WHITELISTS[backup_version]
    else:
        raise BackupError("恢复事务状态文件格式未知；请人工介入")
    whitelist_set = frozenset(whitelist)
    state = transaction.get("state")
    if not isinstance(state, str) or state not in TRANSACTION_STATES:
        raise BackupError(f"未知恢复事务状态 {state!r}；请人工介入")
    if not isinstance(transaction.get("target"), str) or not _same_path(Path(transaction["target"]), target):
        raise BackupError("恢复事务状态文件的目标不匹配；请人工介入")
    if not isinstance(transaction.get("target_existed"), bool):
        raise BackupError("恢复事务状态的目录信息无效；请人工介入")
    staging_text = transaction.get("staging")
    if not isinstance(staging_text, str):
        raise BackupError("恢复事务状态的 staging 路径无效；请人工介入")
    _tool_directory(Path(staging_text), target.parent, ".media-restore-staging-", "staging")
    original = _validate_original_records(transaction.get("original"), whitelist)
    snapshot_text = transaction.get("snapshot")
    if any(item["existed"] for item in original):
        if not isinstance(snapshot_text, str):
            raise BackupError("恢复事务缺少 pre-restore 路径；请人工介入")
        _tool_directory(Path(snapshot_text), target.parent, ".pre-restore-", "pre-restore")
    elif snapshot_text is not None:
        raise BackupError("恢复事务的 pre-restore 路径无效；请人工介入")
    completed = transaction.get("completed")
    if (
        not isinstance(completed, list)
        or any(not isinstance(item, str) for item in completed)
        or len(set(completed)) != len(completed)
        or any(item not in whitelist_set for item in completed)
    ):
        raise BackupError("恢复事务的步骤清单无效；请人工介入")
    current = transaction.get("current")
    if current is not None and (not isinstance(current, str) or current not in whitelist_set):
        raise BackupError("恢复事务的当前步骤无效；请人工介入")
    return transaction, whitelist


def _validate_pre_snapshot(
    snapshot: Path, original: List[dict], whitelist: Tuple[str, ...]
) -> None:
    _require_directory(snapshot, "pre-restore 备份目录")
    expected = {item["name"]: item for item in original if item["existed"]}
    try:
        manifest_raw = _read_regular_file(snapshot / "manifest.json", "pre-restore 清单")
        manifest = json.loads(manifest_raw.decode("utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise BackupError(f"pre-restore 备份清单损坏，拒绝恢复；请人工介入: {exc}") from exc
    if not isinstance(manifest, dict) or manifest.get("format") != "media-player-pre-restore/1" or not isinstance(manifest.get("files"), list):
        raise BackupError("pre-restore 备份清单无效，拒绝恢复；请人工介入")
    manifest_files: Dict[str, dict] = {}
    for item in manifest["files"]:
        if not isinstance(item, dict) or item.get("name") not in whitelist or item.get("name") in manifest_files:
            raise BackupError("pre-restore 备份清单含未知或重复文件，拒绝恢复；请人工介入")
        manifest_files[item["name"]] = item
    if set(manifest_files) != set(expected):
        raise BackupError("pre-restore 备份清单与事务不一致，拒绝恢复；请人工介入")
    try:
        actual_names = {entry.name for entry in os.scandir(snapshot)}
    except OSError as exc:
        raise BackupError(f"无法读取 pre-restore 备份目录；请人工介入: {exc}") from exc
    if actual_names != set(expected) | {"manifest.json"}:
        raise BackupError("pre-restore 备份目录不完整或含多余项目，拒绝恢复；请人工介入")
    for name, record in expected.items():
        try:
            data = _read_regular_file(snapshot / name, f"pre-restore/{name}")
        except BackupError as exc:
            raise BackupError(f"pre-restore 快照文件不完整，拒绝恢复；请人工介入: {exc}") from exc
        manifest_item = manifest_files[name]
        if len(data) != record["length"] or _hash_bytes(data) != record["sha256"] or manifest_item.get("length") != record["length"] or manifest_item.get("sha256") != record["sha256"]:
            raise BackupError(f"pre-restore 快照文件长度或摘要不符，拒绝恢复；请人工介入: {name}")


def _rollback(
    target: Path,
    work: Path,
    original_existing: frozenset,
    snapshot: Optional[Path],
    target_existed: bool,
    whitelist: Tuple[str, ...],
) -> Tuple[bool, List[str]]:
    errors: List[str] = []
    for name in whitelist:
        candidate = target / name
        try:
            st = os.lstat(candidate)
        except FileNotFoundError:
            continue
        except OSError as exc:
            errors.append(f"{name}: {exc}")
            continue
        if _is_link_or_reparse(st) or not stat.S_ISREG(st.st_mode):
            errors.append(f"{name}: 链接或非普通文件")
    if errors:
        return False, errors
    try:
        if target_existed and not target.exists():
            target.mkdir()
    except OSError as exc:
        return False, [f"无法重建目标目录: {exc}"]
    for ordinal, name in enumerate(whitelist):
        destination = target / name
        try:
            if name in original_existing:
                if snapshot is None:
                    raise OSError("缺少恢复前快照")
                rollback_src = work / f"rollback-{ordinal}-{name}"
                try:
                    stale = os.lstat(rollback_src)
                except FileNotFoundError:
                    stale = None
                if stale is not None:
                    if _is_link_or_reparse(stale) or not stat.S_ISREG(stale.st_mode):
                        raise OSError(f"回滚临时路径不是普通文件: {name}")
                    os.unlink(rollback_src)
                _copy_snapshot(snapshot / name, rollback_src)
                _atomic_replace(rollback_src, destination)
            else:
                try:
                    os.unlink(destination)
                except FileNotFoundError:
                    pass
            _fsync_directory(target)
        except OSError as exc:
            errors.append(f"{name}: {exc}")
    if not target_existed and not errors:
        try:
            target.rmdir()
        except OSError:
            pass
    return not errors, errors


def _after_restore_step(steps_completed: int) -> None:
    """测试注入点；仅当显式设置私有环境变量时硬退出，模拟断电。"""
    injected = os.environ.get("MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER")
    if injected:
        try:
            limit = int(injected)
        except ValueError as exc:
            raise BackupError("MEDIA_DATA_BACKUP_TEST_HARD_EXIT_AFTER 必须是正整数") from exc
        if limit > 0 and steps_completed >= limit:
            os._exit(86)


def restore_backup(data_dir: Path, input_zip: Path, yes: bool = False) -> int:
    if not yes:
        raise BackupError("恢复会替换白名单数据；必须显式传入 --yes")
    target = _normal_path(data_dir)
    _reject_if_player_running(target)
    input_zip = _normal_path(input_zip)
    _require_directory(target.parent, "目标父目录")
    marker = _transaction_path(target)
    with _RestoreLock(target):
        try:
            marker_st = os.lstat(marker)
        except FileNotFoundError:
            marker_st = None
        except OSError as exc:
            raise BackupError(f"无法检查恢复事务状态: {exc}") from exc
        if marker_st is not None:
            raise BackupError("检测到未完成或遗留的恢复事务；拒绝覆盖证据，请先运行 restore --recover --data-dir DIR")

        target_st = None
        try:
            target_st = os.lstat(target)
        except FileNotFoundError:
            pass
        except OSError as exc:
            raise BackupError(f"无法检查恢复目标: {exc}") from exc
        target_existed = target_st is not None
        if target_st is not None:
            if _is_link_or_reparse(target_st):
                raise BackupError(f"拒绝符号链接或重解析目标目录: {target}")
            if not stat.S_ISDIR(target_st.st_mode):
                raise BackupError(f"恢复目标不是目录: {target}")

        staging = Path(tempfile.mkdtemp(prefix=".media-restore-staging-", dir=target.parent))
        snapshot: Optional[Path] = None
        transaction: Optional[dict] = None
        marker_written = False
        switching = False
        cleanup_staging = True
        try:
            try:
                present, backup_version = _extract_and_audit(input_zip, staging)
                whitelist = BACKUP_WHITELISTS[backup_version]
                _validate_staged_formats(staging, present)
                for name in present:
                    # Windows 的 FlushFileBuffers 需要写入权限；staging 是本进程创建的临时文件。
                    fd = os.open(staging / "data" / name, os.O_RDWR)
                    try:
                        os.fsync(fd)
                    finally:
                        os.close(fd)

                checked: List[str] = []
                if target_existed:
                    for name in whitelist:
                        candidate = target / name
                        try:
                            st = os.lstat(candidate)
                        except FileNotFoundError:
                            continue
                        except OSError as exc:
                            raise BackupError(f"无法检查目标文件 {name}: {exc}") from exc
                        if _is_link_or_reparse(st) or not stat.S_ISREG(st.st_mode):
                            raise BackupError(f"目标白名单路径是链接或非普通文件: {name}")
                        checked.append(name)
                original_existing = frozenset(checked)
                snapshot = _pre_restore_snapshot(target, original_existing, whitelist)
                original = _manifest_original_records(snapshot, whitelist)
                transaction = {
                    "format": TRANSACTION_FORMAT,
                    "backup_version": backup_version,
                    "state": "prepared",
                    "target": str(target),
                    "snapshot": str(snapshot) if snapshot is not None else None,
                    "staging": str(staging),
                    "target_existed": target_existed,
                    "original": original,
                    "current": None,
                    "completed": [],
                }
                _save_transaction(marker, transaction)
                marker_written = True
                transaction["state"] = "switching"
                transaction["current"] = whitelist[0]
                _save_transaction(marker, transaction)
                switching = True
            except (BackupError, OSError) as exc:
                if marker_written and not switching:
                    try:
                        _remove_marker(marker)
                    except OSError:
                        pass
                if switching:
                    raise
                if isinstance(exc, BackupError):
                    raise
                raise BackupError(f"恢复准备失败: {exc}") from exc

            present_set = frozenset(present)
            try:
                if not target_existed:
                    target.mkdir()
                for ordinal, name in enumerate(whitelist):
                    assert transaction is not None
                    transaction["current"] = name
                    destination = target / name
                    if name in present_set:
                        _atomic_replace(staging / "data" / name, destination)
                    else:
                        try:
                            os.unlink(destination)
                        except FileNotFoundError:
                            pass
                    _fsync_directory(target)
                    transaction["completed"].append(name)
                    transaction["current"] = whitelist[ordinal + 1] if ordinal + 1 < len(whitelist) else None
                    _save_transaction(marker, transaction)
                    _after_restore_step(len(transaction["completed"]))
                transaction["state"] = "completed"
                transaction["current"] = None
                _save_transaction(marker, transaction)
            except (BackupError, OSError) as exc:
                assert transaction is not None
                rolled_back, errors = _rollback(
                    target, staging, original_existing, snapshot, target_existed, whitelist
                )
                if not rolled_back:
                    cleanup_staging = False
                    raise BackupError(
                        f"切换白名单数据时失败: {exc}；回滚不完整: " + "; ".join(errors)
                        + "；事务证据已保留，请运行 restore --recover --data-dir DIR"
                    ) from exc
                cleanup_error: Optional[Exception] = None
                try:
                    transaction["state"] = "rolled_back"
                    transaction["current"] = None
                    _save_transaction(marker, transaction)
                    _remove_tool_directory(staging, target.parent, ".media-restore-staging-", "staging")
                    cleanup_staging = False
                    _remove_marker(marker)
                except (BackupError, OSError) as rollback_cleanup_exc:
                    cleanup_error = rollback_cleanup_exc
                    cleanup_staging = False
                detail = "已完全回滚到恢复前状态"
                if cleanup_error is not None:
                    detail += f"；事务标记清理失败，请运行 --recover: {cleanup_error}"
                raise BackupError(f"切换白名单数据时失败: {exc}；{detail}") from exc

            _remove_tool_directory(staging, target.parent, ".media-restore-staging-", "staging")
            cleanup_staging = False
            _remove_marker(marker)
        finally:
            if cleanup_staging:
                shutil.rmtree(staging, ignore_errors=True)

    snapshot_text = str(snapshot) if snapshot is not None else "无（目标原先没有白名单数据）"
    print(f"恢复完成: {len(present)} 个文件；恢复前备份: {snapshot_text}")
    return 0


def recover_restore(data_dir: Path) -> int:
    target = _normal_path(data_dir)
    _reject_if_player_running(target)
    _require_directory(target.parent, "目标父目录")
    marker = _transaction_path(target)
    with _RestoreLock(target):
        try:
            os.lstat(marker)
        except FileNotFoundError:
            print("没有需要恢复的未完成事务")
            return 0
        except OSError as exc:
            raise BackupError(f"无法检查恢复事务状态: {exc}") from exc

        transaction, whitelist = _read_transaction(marker, target)
        state = transaction["state"]
        staging = Path(transaction["staging"])
        if state in ("completed", "rolled_back"):
            _remove_tool_directory(staging, target.parent, ".media-restore-staging-", "staging")
            _remove_marker(marker)
            print(f"事务状态为 {state}，已清理遗留项")
            return 0

        original = transaction["original"]
        original_existing = frozenset(item["name"] for item in original if item["existed"])
        snapshot: Optional[Path] = Path(transaction["snapshot"]) if transaction["snapshot"] is not None else None
        if original_existing:
            assert snapshot is not None
            _validate_pre_snapshot(snapshot, original, whitelist)

        try:
            st = os.lstat(staging)
        except FileNotFoundError:
            staging.mkdir()
        else:
            if _is_link_or_reparse(st) or not stat.S_ISDIR(st.st_mode):
                raise BackupError("staging 是链接或非目录，拒绝恢复；请人工介入")

        rolled_back, errors = _rollback(
            target, staging, original_existing, snapshot, transaction["target_existed"], whitelist
        )
        if not rolled_back:
            raise BackupError(
                "恢复未完成，事务证据已保留: " + "; ".join(errors)
                + "；请排除文件占用或权限问题后再次运行 --recover"
            )

        transaction["state"] = "rolled_back"
        transaction["current"] = None
        _save_transaction(marker, transaction)
        _remove_tool_directory(staging, target.parent, ".media-restore-staging-", "staging")
        _remove_marker(marker)
    print("恢复事务已回滚到 pre-restore 原样；pre-restore 备份保留")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "播放器离线数据备份/恢复。备份写 version 2 的 18 项白名单（含 history_stats_v1.dat）；"
            "读取端兼容 version 1 的旧 17 项备份，并拒绝未来版本。恢复前后须关闭播放器；"
            "断电或强制结束恢复后须运行 restore --recover --data-dir DIR。不复制媒体、字体、DLL、EXE，"
            "state.bin 不属用户数据。"
        ),
    )
    subparsers = parser.add_subparsers(dest="command", required=True, metavar="{backup,restore}")
    backup = subparsers.add_parser("backup", help="只读备份指定数据目录")
    backup.add_argument("--data-dir", required=True, type=Path, help="现有播放器数据目录")
    backup.add_argument("--output", required=True, type=Path, help="ZIP 输出路径（不能位于数据目录内）")
    backup.add_argument("--force", action="store_true", help="显式覆盖已有输出文件")
    restore = subparsers.add_parser("restore", help="校验并恢复，或从断电后的未完成恢复回滚")
    restore.add_argument("--data-dir", required=True, type=Path, help="目标目录（恢复及 --recover 前须关闭播放器）")
    restore.add_argument("--input", type=Path, help="由本工具创建的备份 ZIP（普通恢复必填）")
    restore.add_argument("--yes", action="store_true", help="确认执行白名单数据替换")
    restore.add_argument("--recover", action="store_true", help="校验 pre-restore 并回滚未完成恢复；断电后使用")
    return parser


def main(argv: Optional[List[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)  # argparse 的用法错误由它返回 2。
    try:
        if args.command == "backup":
            return create_backup(args.data_dir, args.output, force=args.force)
        if args.recover:
            if args.input is not None or args.yes:
                raise BackupError("--recover 不能与 --input 或 --yes 同时使用")
            return recover_restore(args.data_dir)
        if args.input is None:
            parser.error("普通恢复必须指定 --input；断电恢复请使用 --recover")
        return restore_backup(args.data_dir, args.input, yes=args.yes)
    except BackupError as exc:
        print(f"错误: {exc}", file=sys.stderr)
        if "必须显式传入 --yes" in str(exc):
            return 2
        return 1
    except OSError as exc:
        print(f"错误: I/O 失败: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
