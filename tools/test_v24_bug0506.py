#!/usr/bin/env python3
"""Isolated assertions for BUG-05/06 using the real product assembly."""

from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
WORK = ROOT / "build" / "verify" / "v24-bug0506"


def run(args: list[str | Path]) -> None:
    result = subprocess.run([str(arg) for arg in args], check=False)
    if result.returncode != 0:
        raise RuntimeError(f"command failed ({result.returncode}): {args[0]}")


def main() -> int:
    WORK.mkdir(parents=True, exist_ok=True)
    product = WORK / "mediaplayer_under_test.asm"
    exports = (
        "global module_path_validate, load_fonts, reload_ui_fonts\n"
        "global font_remove_builtin_loaded, font_shutdown\n"
        "global g_path_buf, g_settings_ui_scale\n"
        "global g_builtin_font_regular_loaded\n"
        "global g_builtin_font_medium_loaded\n"
        "global g_builtin_font_bold_loaded\n"
    )
    source = (ROOT / "src" / "mediaplayer.asm").read_text(encoding="utf-8")
    product.write_text(exports + source, encoding="utf-8")

    product_obj = WORK / "mediaplayer_under_test.obj"
    harness_obj = WORK / "v24_bug0506_test.obj"
    executable = WORK / "v24_bug0506_test.exe"
    link_map = WORK / "v24_bug0506_test.map"
    run([NASM, "-f", "win64", "-I", ROOT / "src", "-o", product_obj, product])
    run([NASM, "-f", "win64", "-o", harness_obj, ROOT / "tools" / "v24_bug0506_test.asm"])

    imports = ROOT / "build" / "imports"
    libraries = [
        imports / f"{name}.lib"
        for name in (
            "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
            "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi",
        )
    ]
    run([
        LLD, "/nologo", "/subsystem:console", "/entry:test_entry", "/machine:x64",
        "/nodefaultlib", f"/out:{executable}", harness_obj, product_obj, *libraries,
        f"/map:{link_map}",
    ])
    result = subprocess.run([str(executable)], check=False, timeout=30)
    if result.returncode != 0:
        raise RuntimeError(f"V24 BUG-05/06 assertions failed: {result.returncode}")
    print("V24 BUG-05/06 isolated assertions: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
