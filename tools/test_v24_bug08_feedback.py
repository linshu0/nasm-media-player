#!/usr/bin/env python3
"""V24-09/BUG-08 capacity-feedback tests without showing a window."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-bug08-feedback"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def decode_dw_message(source: str, label: str) -> str:
    match = re.search(rf"(?m)^{re.escape(label)}:\s*$", source)
    require(match is not None, f"missing message label: {label}")
    words: list[int] = []
    for line in source[match.end() :].splitlines():
        stripped = line.strip()
        if not stripped:
            continue
        if not stripped.startswith("dw "):
            break
        words.extend(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]+)", stripped))
    terminator = words.index(0) if 0 in words else len(words)
    return "".join(chr(value) for value in words[:terminator])


def check_static_contract() -> None:
    feedback = (ROOT / "src" / "identity_capacity_feedback.inc").read_text(encoding="utf-8")
    harness = (ROOT / "tools" / "test_v24_bug08_feedback.asm").read_text(encoding="utf-8")
    extras = (ROOT / "src" / "extras.inc").read_text(encoding="utf-8")
    library = (ROOT / "src" / "library.inc").read_text(encoding="utf-8")

    require("MessageBox" not in feedback, "pure production helper must not call MessageBox")
    require("__imp_" not in feedback, "pure production helper must not import a UI/console API")
    require("MessageBox" not in harness, "test harness must not reference MessageBox")
    require(
        '%include "identity_capacity_feedback.inc"' in extras,
        "production import module does not include the pure helper",
    )
    require(
        "call identity_capacity_feedback_record_batch" in extras,
        "silent import path does not record capacity failures",
    )
    require(
        "call identity_capacity_feedback_show_batch" in library,
        "batch finish does not display one aggregate warning",
    )
    require(
        library.index("s_import_no_new") < library.index("call identity_capacity_feedback_show_batch"),
        "aggregate capacity warning must remain after the existing no-new prompt",
    )

    full = decode_dw_message(feedback, "s_identity_capacity_full_message")
    exhausted = decode_dw_message(feedback, "s_identity_capacity_exhausted_message")
    both = decode_dw_message(feedback, "s_identity_capacity_both_message")
    for text, subject in ((full, "身份册容量已满"), (exhausted, "编号或代次资源已耗尽")):
        require(subject in text, f"message lacks capacity subject: {subject}")
        for phrase in (
            "仍已加入媒体库",
            "可能仍可正常播放",
            "没有获得稳定 ID",
            "歌单、队列",
            "备份数据目录",
            "清理不活跃旧记录",
            "扩容",
        ):
            require(phrase in text, f"message lacks required explanation: {phrase}")
        for forbidden in ("文件已损坏", "保存失败", "旧数据被覆盖"):
            require(forbidden not in text, f"message makes an unsupported claim: {forbidden}")
    require("部分曲目" in both and "满／耗尽" in both, "mixed batch message is not an aggregate")


def build_and_run() -> None:
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work directory escaped project root")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)

    product_obj = WORK / "mediaplayer_v24_bug08.obj"
    harness_obj = WORK / "test_v24_bug08_feedback.obj"
    subprocess.run(
        [
            str(NASM),
            "-f",
            "win64",
            "-I",
            str(ROOT / "src"),
            "-o",
            str(product_obj),
            str(ROOT / "src" / "mediaplayer.asm"),
        ],
        check=True,
        capture_output=True,
        text=True,
    )
    subprocess.run(
        [
            str(NASM),
            "-f",
            "win64",
            "-I",
            str(ROOT / "src"),
            "-o",
            str(harness_obj),
            str(ROOT / "tools" / "test_v24_bug08_feedback.asm"),
        ],
        check=True,
        capture_output=True,
        text=True,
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

    entries = (
        "v24_bug08_feedback_entry",
        "v24_bug08_full_storage_entry",
        "v24_bug08_exhausted_storage_entry",
    )
    for entry in entries:
        exe = WORK / f"{entry}.exe"
        subprocess.run(
            [
                str(LLD),
                "/nologo",
                "/subsystem:windows",
                f"/entry:{entry}",
                "/machine:x64",
                "/nodefaultlib",
                f"/out:{exe}",
                str(harness_obj),
                str(product_obj),
                *map(str, libraries),
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        process = subprocess.run(
            [str(exe)],
            cwd=WORK,
            creationflags=subprocess.CREATE_NO_WINDOW,
            capture_output=True,
            text=True,
        )
        require(
            process.returncode == 0,
            f"{entry} failed {process.returncode} isolated assertions",
        )

    expected_size = 48 + 1072 * 256
    for prefix in ("full", "exh"):
        actual = WORK / f"{prefix}_actual.dat"
        expected = WORK / f"{prefix}_expect.dat"
        actual_bytes = actual.read_bytes()
        expected_bytes = expected.read_bytes()
        require(len(actual_bytes) == expected_size, f"{prefix} identity file size changed")
        require(actual_bytes == expected_bytes, f"{prefix} old identity file bytes were changed")
        require(not list(WORK.glob(f"{prefix}_actual.dat.tmp")), f"{prefix} left a temp file")


def main() -> int:
    if sys.platform != "win32":
        print("This isolated test requires Windows.", file=sys.stderr)
        return 2
    check_static_contract()
    build_and_run()
    print(
        "V24-09/BUG-08 feedback: PASS (FULL/EXHAUSTED/other classification, "
        "one aggregate counter, unchanged old bytes; no UI API called)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
