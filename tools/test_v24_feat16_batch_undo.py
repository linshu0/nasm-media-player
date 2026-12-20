#!/usr/bin/env python3
"""FEAT-16 windowless pure-model and real persistence integration tests."""
from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat16-batch-undo"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 20


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def run(args: list[str | Path], cwd: Path) -> subprocess.CompletedProcess[str]:
    try:
        result = subprocess.run(
            [str(x) for x in args], cwd=cwd, capture_output=True, text=True,
            encoding="utf-8", errors="replace", creationflags=subprocess.CREATE_NO_WINDOW,
            timeout=TIMEOUT, check=False,
        )
    except subprocess.TimeoutExpired as exc:
        raise AssertionError(f"timeout after {TIMEOUT}s: {args}") from exc
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {args}\n{result.stdout}\n{result.stderr}")
    return result


def test_model() -> None:
    model = (ROOT / "src" / "batch_undo.inc").read_text(encoding="utf-8")
    for forbidden in ("CreateFile", "WriteFile", "MessageBox", "identity_runtime"):
        require(forbidden not in model, f"pure model references {forbidden}")
    require("call " not in model and "extern " not in model,
            "pure model must not call runtime services")
    obj = WORK / "model.obj"
    exe = WORK / "model.exe"
    run([NASM, "-f", "win64", "-I", ROOT / "src", "-o", obj,
         ROOT / "tools" / "test_v24_feat16_batch_model.asm"], WORK)
    run([LLD, "/nologo", "/subsystem:console", "/entry:Entry", "/machine:x64",
         "/nodefaultlib", f"/out:{exe}", obj, IMPORTS / "kernel32.lib"], WORK)
    result = run([exe], WORK)
    require(result.stdout == "" and result.stderr == "", "pure model emitted output")


def test_integration() -> None:
    batch = (ROOT / "src" / "batch.inc").read_text(encoding="utf-8")
    require("DeleteFile" not in batch and "MessageBoxW" not in batch
            and "notify_save_failure" not in batch,
            "batch paths must not delete media or use blocking save dialogs")
    obj = WORK / "integration.obj"
    exe = WORK / "integration.exe"
    fixture = WORK / "fixture"
    fixture.mkdir()
    run([NASM, "-f", "win64", "-I", ROOT / "src", "-o", obj,
         ROOT / "tools" / "test_v24_feat16_integration.asm"], WORK)
    libs = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
    )
    run([LLD, "/nologo", "/subsystem:windows", "/entry:feat16_integration_entry",
         "/machine:x64", "/nodefaultlib", f"/out:{exe}", obj,
         *(IMPORTS / f"{name}.lib" for name in libs)], WORK)
    result = run([exe, fixture], fixture)
    require(result.stdout == "" and result.stderr == "", "integration emitted output")
    require((fixture / "queue.dat").is_file() and (fixture / "playlists.dat").is_file()
            and (fixture / "batch_favorites_v1.dat").is_file(),
            "real persistence files were not created")
    require(not list(fixture.rglob("*.tmp")), "temporary save file left behind")
    require(not list(fixture.glob("feat16-*")), "batch operation touched media files")


def main() -> int:
    if sys.platform != "win32":
        return 2
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "unsafe work path")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        test_model()
        test_integration()
    finally:
        shutil.rmtree(WORK)
    print("FEAT-16 batch feedback/undo: PASS (pure model + real temp persistence; no visible window)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
