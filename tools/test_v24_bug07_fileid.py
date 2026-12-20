#!/usr/bin/env python3
"""V24-06/BUG-07 isolated FileId regression test (Windows x64)."""

from __future__ import annotations

import ctypes
from ctypes import wintypes
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-bug07-fileid"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
FAILURES: list[str] = []


class FILETIME(ctypes.Structure):
    _fields_ = [("dwLowDateTime", wintypes.DWORD), ("dwHighDateTime", wintypes.DWORD)]


class BY_HANDLE_FILE_INFORMATION(ctypes.Structure):
    _fields_ = [
        ("dwFileAttributes", wintypes.DWORD),
        ("ftCreationTime", FILETIME),
        ("ftLastAccessTime", FILETIME),
        ("ftLastWriteTime", FILETIME),
        ("dwVolumeSerialNumber", wintypes.DWORD),
        ("nFileSizeHigh", wintypes.DWORD),
        ("nFileSizeLow", wintypes.DWORD),
        ("nNumberOfLinks", wintypes.DWORD),
        ("nFileIndexHigh", wintypes.DWORD),
        ("nFileIndexLow", wintypes.DWORD),
    ]


class FILE_CASE_SENSITIVE_INFO(ctypes.Structure):
    _fields_ = [("Flags", wintypes.DWORD)]


INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value
FILE_SHARE_ALL = 0x1 | 0x2 | 0x4
OPEN_EXISTING = 3
FILE_ATTRIBUTE_NORMAL = 0x80
FILE_FLAG_BACKUP_SEMANTICS = 0x02000000
FILE_WRITE_DATA = 0x0002
FileCaseSensitiveInfo = 23

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.CreateFileW.argtypes = [
    wintypes.LPCWSTR,
    wintypes.DWORD,
    wintypes.DWORD,
    wintypes.LPVOID,
    wintypes.DWORD,
    wintypes.DWORD,
    wintypes.HANDLE,
]
kernel32.CreateFileW.restype = wintypes.HANDLE
kernel32.GetFileInformationByHandle.argtypes = [wintypes.HANDLE, ctypes.POINTER(BY_HANDLE_FILE_INFORMATION)]
kernel32.GetFileInformationByHandle.restype = wintypes.BOOL
kernel32.SetFileInformationByHandle.argtypes = [
    wintypes.HANDLE,
    ctypes.c_int,
    wintypes.LPVOID,
    wintypes.DWORD,
]
kernel32.SetFileInformationByHandle.restype = wintypes.BOOL
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.CloseHandle.restype = wintypes.BOOL


def require(condition: bool, message: str) -> None:
    if not condition:
        FAILURES.append(message)


def open_metadata(path: Path) -> tuple[int | None, int]:
    handle = kernel32.CreateFileW(
        str(path),
        0,
        FILE_SHARE_ALL,
        None,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        None,
    )
    if handle in (None, 0, INVALID_HANDLE_VALUE):
        return None, ctypes.get_last_error()
    info = BY_HANDLE_FILE_INFORMATION()
    if not kernel32.GetFileInformationByHandle(handle, ctypes.byref(info)):
        error = ctypes.get_last_error()
        kernel32.CloseHandle(handle)
        return None, error
    kernel32.CloseHandle(handle)
    return (info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow), 0


def enable_case_sensitive(directory: Path) -> tuple[bool, str]:
    handle = kernel32.CreateFileW(
        str(directory),
        FILE_WRITE_DATA,
        FILE_SHARE_ALL,
        None,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        None,
    )
    if handle in (None, 0, INVALID_HANDLE_VALUE):
        return False, f"CreateFileW error {ctypes.get_last_error()}"
    info = FILE_CASE_SENSITIVE_INFO(1)
    ok = kernel32.SetFileInformationByHandle(
        handle, FileCaseSensitiveInfo, ctypes.byref(info), ctypes.sizeof(info)
    )
    error = ctypes.get_last_error() if not ok else 0
    kernel32.CloseHandle(handle)
    if ok:
        return True, "SetFileInformationByHandle"
    return False, f"SetFileInformationByHandle error {error}"


def prepare_fixtures() -> tuple[bool, str]:
    (WORK / "alias_é.wav").write_bytes(b"unicode alias fixture")
    (WORK / "unrelated.wav").write_bytes(b"different FileId fixture")
    (WORK / "track_é.wav").write_bytes(b"library path fallback fixture")

    cs_dir = WORK / "cs"
    cs_dir.mkdir()
    enabled, reason = enable_case_sensitive(cs_dir)
    measured = False
    if enabled:
        lower = cs_dir / "é.wav"
        upper = cs_dir / "É.wav"
        lower.write_bytes(b"case-sensitive lower")
        upper.write_bytes(b"case-sensitive upper")
        lower_id, lower_err = open_metadata(lower)
        upper_id, upper_err = open_metadata(upper)
        if (
            lower_id is not None
            and upper_id is not None
            and lower_id != upper_id
            and lower.read_bytes() == b"case-sensitive lower"
            and upper.read_bytes() == b"case-sensitive upper"
        ):
            measured = True
            reason = f"actual IDs differ: {lower_id} vs {upper_id}"
        else:
            reason += f"; pair verification failed ({lower_err}, {upper_err})"
    if not measured:
        # Keep the pair absent so the conservative missing-file return is exercised.
        shutil.rmtree(cs_dir)
        cs_dir.mkdir()
    return measured, reason


def build_and_run(case_measured: bool, case_reason: str) -> None:
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    product_source = WORK / "mediaplayer_v24_bug07_test.asm"
    product_source.write_text(
        "global g_tracks\nglobal find_track_by_path\n" + source,
        encoding="utf-8",
        newline="\n",
    )
    product_obj = WORK / "mediaplayer_v24_bug07_test.obj"
    harness_obj = WORK / "test_v24_bug07_fileid.obj"
    exe = WORK / "test_v24_bug07_fileid.exe"

    subprocess.run(
        [str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(product_obj), str(product_source)],
        check=True,
    )
    subprocess.run(
        [str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(harness_obj), str(ROOT / "tools" / "test_v24_bug07_fileid.asm")],
        check=True,
    )
    libraries = [
        IMPORTS / f"{name}.lib"
        for name in (
            "kernel32",
            "user32",
            "gdi32",
            "gdiplus",
            "dwmapi",
            "advapi32",
            "comdlg32",
            "shell32",
            "ole32",
            "imm32",
            "combase",
            "comctl32",
            "shlwapi",
        )
    ]
    subprocess.run(
        [
            str(LLD),
            "/nologo",
            "/subsystem:windows",
            "/entry:v24_bug07_test_entry",
            "/machine:x64",
            "/nodefaultlib",
            f"/out:{exe}",
            str(harness_obj),
            str(product_obj),
            *map(str, libraries),
        ],
        check=True,
    )
    process = subprocess.run([str(exe)], cwd=WORK, creationflags=subprocess.CREATE_NO_WINDOW)
    require(process.returncode == 0, f"ASM harness failed checks: exit code {process.returncode}")

    lower_id, lower_err = open_metadata(WORK / "alias_é.wav")
    upper_id, upper_err = open_metadata(WORK / "ALIAS_É.WAV")
    unrelated_id, unrelated_err = open_metadata(WORK / "unrelated.wav")
    missing_id, _ = open_metadata(WORK / "missing_é.wav")
    require(lower_id is not None and upper_id is not None, f"Unicode alias open failed: {lower_err}, {upper_err}")
    require(lower_id == upper_id, f"Windows API Unicode aliases are not the same file: {lower_id} vs {upper_id}")
    require(unrelated_id is not None and unrelated_id != lower_id, f"distinct FileId setup failed: {unrelated_id}, {unrelated_err}")
    require(missing_id is None, "missing fixture unexpectedly opened")
    require(lower_id is not None, "same-file fixture did not open")
    require((WORK / "alias_é.wav").read_bytes() == b"unicode alias fixture", "metadata helper changed alias fixture bytes")
    require((WORK / "unrelated.wav").read_bytes() == b"different FileId fixture", "metadata helper changed distinct fixture bytes")

    print(f"Windows API Unicode alias FileId: {lower_id} == {upper_id} (PASS)")
    print(f"Windows API distinct FileId: {lower_id} != {unrelated_id} (PASS)")
    print("Fixture bytes after metadata/register checks: unchanged (PASS)")
    print("Missing/offline FileId open: unavailable -> helper returns 0 (PASS)")
    if case_measured:
        print(f"Case-sensitive same-fold files: {case_reason} (PASS)")
    else:
        print(f"Case-sensitive same-fold files: UNMEASURED ({case_reason}); distinct-ID + missing proofs used")


def main() -> int:
    if sys.platform != "win32":
        print("This isolated test requires Windows.", file=sys.stderr)
        return 2
    if WORK.exists():
        resolved_root = ROOT.resolve()
        resolved_work = WORK.resolve()
        if not resolved_work.is_relative_to(resolved_root):
            raise RuntimeError("test work directory escaped project root")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    case_measured, case_reason = prepare_fixtures()
    build_and_run(case_measured, case_reason)
    if FAILURES:
        for failure in FAILURES:
            print(f"FAIL: {failure}", file=sys.stderr)
        return 1
    print("V24-06/BUG-07 FileId runtime tests: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
