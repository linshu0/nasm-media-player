#!/usr/bin/env python3
"""No-window FEAT-05 production virtual-view integration contract."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / "build" / "verify" / "v24-feat05-virtual-prod"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
TIMEOUT = 15


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def check_source_contract() -> None:
    source = ROOT / "src"
    media = (source / "mediaplayer.asm").read_text(encoding="utf-8")
    extras = (source / "extras.inc").read_text(encoding="utf-8")
    adapter = (source / "virtual_view_prod.inc").read_text(encoding="utf-8")

    require("MAX_TRACKS  equ 256" in extras,
            "production capacity must remain MAX_TRACKS=256")
    require("%include \"virtual_view.inc\"" in media,
            "production executable does not include the virtual-view model")
    require("%define VV_PRODUCTION_LINKED" in media and
            "%include \"virtual_view_prod.inc\"" in media,
            "production executable does not include its virtual-view adapter")

    calls = {
        "view_clamp_scroll": "vv_clamp_scroll",
        "view_window_count": "vv_window_end",
        "view_hit_slot": "vv_hit_test",
        "view_scroll_step": "vv_scroll_step",
        "view_ensure_visible": "vv_ensure_visible",
    }
    for helper, model_api in calls.items():
        require(re.search(rf"^global\s+{helper}\s*$", adapter, re.M) is not None,
                f"missing production helper {helper}")
        require(re.search(rf"\b(?:jmp|call)\s+{model_api}\s*$", adapter, re.M) is not None,
                f"{helper} does not call {model_api}")

    for name in ("g_view_count", "g_visible_rows", "g_scroll_top", "resb", "resd"):
        require(name not in adapter,
                f"production adapter must stay stateless and ignore {name}")
    require(re.search(r"^section\s+\.(?:data|bss)\s*$", adapter, re.M) is None,
            "virtual-view production adapter must not allocate row storage")

    production_calls = (
        (media, "call view_clamp_scroll", "layout scroll clamp"),
        (media, "call view_window_count", "visible-window calculation"),
        (media, "call view_hit_slot", "list hit test"),
        (media, "call view_ensure_visible", "selected-row visibility"),
        (extras, "call view_scroll_step", "wheel scroll step"),
    )
    for text, call, purpose in production_calls:
        require(call in text, f"production {purpose} is not connected via {call}")

    model_test = ROOT / "tools" / "test_v24_feat05_virtual_view.py"
    require(model_test.is_file(), "existing FEAT-05 model test is missing")
    runner = Path(__file__).read_text(encoding="utf-8")
    require("time." + "sleep" not in runner,
            "runner must not rely on elapsed sleep")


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
    model_obj = WORK / "virtual_view.obj"
    adapter_obj = WORK / "virtual_view_prod.obj"
    harness_obj = WORK / "test_v24_feat05_virtual_prod.obj"
    executable = WORK / "test_v24_feat05_virtual_prod.exe"

    for source_file, object_file in (
        (ROOT / "src" / "virtual_view.inc", model_obj),
        (ROOT / "src" / "virtual_view_prod.inc", adapter_obj),
        (ROOT / "tools" / "test_v24_feat05_virtual_prod.asm", harness_obj),
    ):
        run_checked(
            [str(NASM), "-f", "win64", "-o", str(object_file), str(source_file)],
            cwd=WORK,
        )

    run_checked(
        [str(LLD), "/nologo", "/subsystem:windows", "/entry:Entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}",
         str(model_obj), str(adapter_obj), str(harness_obj),
         str(IMPORTS / "kernel32.lib")],
        cwd=WORK,
    )
    result = run_checked([str(executable)], cwd=WORK)
    require(result.stdout == "" and result.stderr == "",
            "production contract executable emitted unexpected output")


def remove_work_tree() -> None:
    if not WORK.exists():
        return
    require(WORK.resolve().is_relative_to(ROOT.resolve()),
            "refusing to remove a work path outside the project")
    shutil.rmtree(WORK)


def main() -> int:
    if sys.platform != "win32":
        print("FEAT-05 production integration test requires Windows",
              file=sys.stderr)
        return 2

    remove_work_tree()
    try:
        check_source_contract()
        WORK.mkdir(parents=True)
        build_and_run()
    finally:
        remove_work_tree()

    print(
        "FEAT-05 virtual-view production: PASS (totals 0/256, old/new mapping "
        "equivalence for clamp/window/hit/wheel/ensure-visible, clamped and "
        "invalid boundaries; no-window timeout 15s; work tree removed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
