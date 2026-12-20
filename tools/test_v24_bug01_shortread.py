#!/usr/bin/env python3
"""BUG-01/V24-01 isolated ReadFile count-fault fixture.

Only build/verify/v24-bug01-shortread-fixture is removed and populated.  Every
child process is captured and has a hard 20 second timeout.  A detected file
lock is inspected after one second and retried exactly once.
"""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-bug01-shortread-fixture"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 20
CREATE_NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000)


class StageFailure(RuntimeError):
    pass


def _locked(error: BaseException | None, stderr: str = "") -> bool:
    if isinstance(error, OSError) and getattr(error, "winerror", None) in (32, 33):
        return True
    text = stderr.lower()
    return any(token in text for token in (
        "sharing violation", "being used by another process", "file is locked",
        "used by another process", "cannot access the file", "access is denied",
    ))


def _show_failure(stage: str, proc: subprocess.CompletedProcess[str] | None,
                  error: BaseException | None = None) -> str:
    detail = [f"[{stage}] FAILED"]
    if error is not None:
        detail.append(f"{type(error).__name__}: {error}")
    if proc is not None:
        detail.append(f"exit={proc.returncode}")
        if proc.stdout:
            detail.append("stdout:\n" + proc.stdout.rstrip())
        if proc.stderr:
            detail.append("stderr:\n" + proc.stderr.rstrip())
    return "\n".join(detail)


def run_step(stage: str, argv: list[str], cwd: Path = ROOT) -> None:
    for attempt in (1, 2):
        proc: subprocess.CompletedProcess[str] | None = None
        error: BaseException | None = None
        try:
            proc = subprocess.run(
                argv,
                cwd=cwd,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=TIMEOUT,
                creationflags=CREATE_NO_WINDOW,
                check=False,
            )
            if proc.returncode == 0:
                return
        except subprocess.TimeoutExpired as exc:
            raise StageFailure(
                f"[{stage}] FAILED: hard timeout after {TIMEOUT}s"
            ) from exc
        except OSError as exc:
            error = exc

        stderr = proc.stderr if proc is not None else ""
        if attempt == 1 and _locked(error, stderr):
            print(f"[{stage}] file lock detected; waiting 1s for one retry",
                  file=sys.stderr)
            time.sleep(1)
            continue
        raise StageFailure(_show_failure(stage, proc, error))


def prepare_work() -> None:
    parent = (ROOT / "build" / "verify").resolve()
    target = WORK.resolve()
    if parent not in target.parents:
        raise StageFailure(f"[prepare] refusing path outside verify: {target}")
    if target.exists():
        try:
            shutil.rmtree(target)
        except OSError as exc:
            if not _locked(exc):
                raise StageFailure(f"[prepare] cannot clear own verify directory: {exc}")
            print("[prepare] file lock detected while clearing; waiting 1s for one retry",
                  file=sys.stderr)
            time.sleep(1)
            try:
                shutil.rmtree(target)
            except OSError as retry_exc:
                raise StageFailure(
                    f"[prepare] FAILED after one lock retry: {retry_exc}"
                ) from retry_exc
    target.mkdir(parents=True, exist_ok=False)


def main() -> int:
    prepare_work()
    product_obj = WORK / "mediaplayer_v24_bug01.obj"
    fixture_obj = WORK / "v24_bug01_shortread_test.obj"
    exe = WORK / "v24_bug01_shortread_test.exe"

    run_step("assemble product", [
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(product_obj), str(ROOT / "src" / "mediaplayer.asm"),
    ])
    run_step("assemble fixture", [
        str(NASM), "-f", "win64", "-I", str(ROOT / "src"),
        "-o", str(fixture_obj), str(ROOT / "tools" / "v24_bug01_shortread_test.asm"),
    ])

    library_names = (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32",
        "shlwapi",
    )
    libraries = [str(IMPORTS / f"{name}.lib") for name in library_names]
    run_step("link fixture", [
        str(LLD), "/nologo", "/subsystem:windows",
        "/entry:v24_bug01_shortread_entry", "/machine:x64", "/nodefaultlib",
        f"/out:{exe}", str(fixture_obj), str(product_obj), *libraries,
    ])
    run_step("run isolated fixture", [str(exe), str(WORK)], cwd=WORK)

    stale = sorted(p.name for p in WORK.iterdir() if p.name.endswith(".tmp"))
    if stale:
        raise StageFailure(f"[verify artifacts] FAILED: leftover tmp files: {stale}")
    print("V24 BUG-01 short-read fixture: PASS")
    print("normal count load; TRUE short read; FALSE/EOF; corrupt; MAX+1; IAT restored")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except StageFailure as exc:
        print(str(exc), file=sys.stderr)
        raise SystemExit(1)
