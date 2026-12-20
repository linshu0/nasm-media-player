#!/usr/bin/env python3
"""FEAT-12 no-window production search/filter integration and 256-track timing."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
import time
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat12-integration"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 30
BENCH_ITERATIONS = 500


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_contract() -> None:
    main = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    search = (ROOT / "src" / "search.inc").read_text(encoding="utf-8")
    core = (ROOT / "src" / "search_norm.inc").read_text(encoding="utf-8")
    require(main.index('%include "search_norm.inc"') < main.index('%include "search.inc"'),
            "production build must embed search_norm before search")
    for phrase in ("g_search_match_query", "g_search_match_field",
                   "search_match_prepare_query", "search_match_field",
                   "search_match_contains_ready"):
        require(phrase in search, f"missing production integration symbol {phrase}")
    require("call normalize_to_buffer" in search[search.index("search_match_field:"):],
            "field matcher does not use the readonly core normalizer")
    require("call search_norm_contains" not in search,
            "production must normalize the query once, not call the all-in-one matcher per field")
    track = search[search.index("track_matches_search:"):
                   search.index("filter_view_by_search:")]
    require("call search_match_field" in track and "wcs_contains_ci" not in track,
            "track search still uses the legacy compare path")
    for offset in ("[rax]", "[rax+8]", "[rax+16]", "[rax+64]"):
        require(offset in track, f"track search is missing existing field offset {offset}")
    prepare = search[search.index("search_match_prepare_query:"):
                     search.index("search_match_field:")]
    require("g_search_len]" not in prepare and "g_search_text]" not in prepare,
            "query preparation must not overwrite the raw query buffers")
    require("embedded by production search" in core,
            "core contract comment does not describe its production embedding")
    match_path = search[search.index("search_match_contains_ready:"):
                       search.index("search_paste:")]
    for forbidden in ("CreateWindow", "SetTimer", "GetClipboardData", "CompareStringOrdinal"):
        require(forbidden not in match_path,
                f"new matching path references forbidden mechanism {forbidden}")
    harness = (ROOT / "tools" / "test_v24_feat12_integration.asm").read_text(
        encoding="utf-8")
    require("rebuild_view" in harness and "call rebuild_view" in harness,
            "fixture does not drive the real rebuild/filter chain")
    require(re.search(r"\b(?:CreateWindow|ShowWindow|MessageBox)\b", harness) is None,
            "fixture must not create or show UI")


def run(command: list[str], *, cwd: Path, timeout: int = TIMEOUT,
        no_window: bool = True) -> subprocess.CompletedProcess[str]:
    text = " ".join(str(part) for part in command)
    try:
        return subprocess.run(
            command, cwd=cwd, stdin=subprocess.DEVNULL, capture_output=True,
            text=True, encoding="utf-8", errors="replace", timeout=timeout,
            creationflags=(subprocess.CREATE_NO_WINDOW if no_window else 0),
            check=False,
        )
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"timeout after {timeout}s: {text}") from error


def checked(command: list[str], *, cwd: Path) -> subprocess.CompletedProcess[str]:
    result = run(command, cwd=cwd)
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {' '.join(map(str, command))}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def build_object() -> tuple[Path, Path]:
    app_object = WORK / "mediaplayer.obj"
    harness_object = WORK / "feat12_harness.obj"
    checked([str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
             "-o", str(app_object), str(ROOT / "src" / "mediaplayer.asm")], cwd=WORK)
    checked([str(NASM), "-f", "win64", "-o", str(harness_object),
             str(ROOT / "tools" / "test_v24_feat12_integration.asm")], cwd=WORK)
    return app_object, harness_object


def link_entry(app_object: Path, harness_object: Path, entry: str, name: str) -> Path:
    executable = WORK / name
    libraries = [
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    ]
    checked([str(LLD), "/nologo", "/subsystem:console", f"/entry:{entry}",
             "/machine:x64", "/nodefaultlib", f"/out:{executable}",
             str(app_object), str(harness_object),
             *[str(IMPORTS / f"{lib}.lib") for lib in libraries]], cwd=WORK)
    return executable


def run_executable(executable: Path, *, timed: bool = False
                   ) -> tuple[float, subprocess.CompletedProcess[str]]:
    started = time.perf_counter()
    result = run([str(executable)], cwd=WORK)
    elapsed = time.perf_counter() - started
    require(result.returncode == 0,
            f"{executable.name} failed at stage {result.returncode}: "
            f"stdout={result.stdout!r}, stderr={result.stderr!r}")
    require(result.stdout == "" and result.stderr == "",
            f"{executable.name} emitted unexpected text")
    return elapsed, result


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-12 integration test requires Windows", file=sys.stderr)
        return 2
    remove_work_tree()
    try:
        check_contract()
        WORK.mkdir(parents=True)
        app_object, harness_object = build_object()
        correctness = link_entry(
            app_object, harness_object, "Feat12Entry", "feat12-integration.exe")
        run_executable(correctness)
        benchmark = link_entry(
            app_object, harness_object, "Feat12BenchEntry", "feat12-benchmark.exe")
        elapsed, _ = run_executable(benchmark, timed=True)
    finally:
        remove_work_tree()

    per_rebuild_ms = elapsed * 1000.0 / BENCH_ITERATIONS
    print(
        "FEAT-12 production integration: PASS "
        f"(actual rebuild/filter/sort chain; 256 tracks x {BENCH_ITERATIONS} "
        f"worst-path rebuilds: {elapsed:.3f}s total, {per_rebuild_ms:.3f} ms/rebuild; "
        "mixed zh/en/full-width, case, title/artist/album/path, limits, isolated "
        "surrogates, clear, favorites/queue/history/user playlist, sort/custom sort; "
        "no-window 30s timeout; temporary tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
