#!/usr/bin/env python3
"""Isolated static-contract and pure-memory FEAT-12 normalization test."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat12-search-norm"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = (ROOT / "src" / "search_norm.inc").read_text(
        encoding="utf-8", errors="strict"
    )
    require("bits 64" in source and "default rel" in source,
            "module must be relative-addressed Windows x64 NASM")
    require(re.search(r"^section\s+\.text\s*$", source, re.M) is not None,
            "module missing .text section")
    require(re.search(r"^section\s+\.(?:bss|data|rdata)\s*$", source, re.M)
            is None, "standalone core must retain no module-global storage")
    for api in ("normalize_to_buffer", "search_norm_contains"):
        require(re.search(rf"^global\s+{api}\s*$", source, re.M) is not None,
                f"missing public symbol {api}")
    for symbol in (
        "SEARCH_NORM_CAP_UNITS 1024",
        "SEARCH_NORM_OK        1",
        "SEARCH_NORM_EMPTY     0",
        "SEARCH_NORM_TRUNCATED 2",
        "SEARCH_NORM_INVALID  -1",
    ):
        require(symbol in source, f"missing contract constant {symbol}")
    require(re.search(r"^\s*extern\b", source, re.M | re.I) is None,
            "core must not declare external symbols")
    instructions = "\n".join(line.split(";", 1)[0] for line in source.splitlines())
    require(re.search(r"\bcall\s+\[", instructions, re.I) is None,
            "core must not make indirect external calls")
    calls = re.findall(r"\bcall\s+([A-Za-z_][A-Za-z0-9_]*)", instructions, re.I)
    require(all(name == "normalize_to_buffer" for name in calls),
            "contains may only call the internal normalizer")
    for phrase in ("NFC/NFKC", "case folding", "Surrogate pairs", "embedded by production search"):
        require(phrase in source, f"source contract missing explanation: {phrase}")
    for forbidden in (
        "CreateFile", "ReadFile", "WriteFile", "MessageBox", "CreateWindow",
        "SetTimer", "GetClipboardData", "CompareStringOrdinal",
    ):
        require(forbidden not in source, f"core references forbidden API {forbidden}")

    harness = (ROOT / "tools" / "test_v24_feat12_search_norm.asm").read_text(
        encoding="utf-8", errors="strict"
    )
    for marker in (
        "mixed_input", "emoji_input", "isolated_high", "isolated_low",
        "long_input", "cap_zero", "cap_one", "source_copy", "same_buffer",
    ):
        require(marker in harness, f"assembly harness missing case {marker}")
    require("NFC/NFKC" in harness,
            "harness must document that general Unicode normalization is excluded")
    require(re.search(r"\b(?:CreateFile|MessageBox|GetClipboardData)\b", harness)
            is None, "harness must not use I/O or UI services")
    require(re.search(r"\bsleep\s*\(", (Path(__file__).read_text(encoding="utf-8")),
                      re.I) is None, "runner must not sleep")


def run_checked(command: list[str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
    command_text = " ".join(str(part) for part in command)
    try:
        result = subprocess.run(
            command,
            cwd=cwd,
            creationflags=subprocess.CREATE_NO_WINDOW,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=TIMEOUT,
            check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"timeout after {TIMEOUT}s: {command_text}") from error
    require(
        result.returncode == 0,
        f"command failed ({result.returncode}): {command_text}\n"
        f"stdout: {result.stdout}\nstderr: {result.stderr}",
    )
    return result


def build_and_run() -> None:
    module_obj = WORK / "search_norm.obj"
    harness_obj = WORK / "test_v24_feat12_search_norm.obj"
    executable = WORK / "test_v24_feat12_search_norm.exe"

    run_checked(
        [str(NASM), "-f", "win64", "-o", str(module_obj),
         str(ROOT / "src" / "search_norm.inc")],
        cwd=WORK,
    )
    run_checked(
        [str(NASM), "-f", "win64", "-o", str(harness_obj),
         str(ROOT / "tools" / "test_v24_feat12_search_norm.asm")],
        cwd=WORK,
    )
    run_checked(
        [str(LLD), "/nologo", "/subsystem:console", "/entry:Entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}",
         str(module_obj), str(harness_obj), str(IMPORTS / "kernel32.lib")],
        cwd=WORK,
    )
    result = run_checked([str(executable)], cwd=WORK)
    require(result.stdout == "" and result.stderr == "",
            "isolated executable emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-12 search normalization test requires Windows", file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-12 search-norm: PASS (narrow UTF-16 search rules; no general "
        "NFC/NFKC/casefold; ASCII/full-width case and U+3000; preserved "
        "Chinese/other Unicode/surrogate pairs; invalid isolation; bounded "
        "prefix/termination/length; cap 0/1024 and 1140-unit truncation; "
        "contains and empty needle; source immutability; no-window timeout 15s; "
        "temporary work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
