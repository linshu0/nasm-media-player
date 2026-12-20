#!/usr/bin/env python3
"""FEAT-10 finish contracts: help text, editing yield, hotkey registration/UI.

This test builds and launches only a console helper that returns status-table
strings. It never creates a window, menu, message box, or real hotkey.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
WORK = ROOT / "build" / "verify" / "v24-feat10-finish"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"
LIBS = ("kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi")
TIMEOUT = 20


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def between(text: str, start: str, end: str, name: str) -> str:
    require(start in text and end in text, f"{name}: missing section marker")
    begin = text.index(start)
    finish = text.index(end, begin)
    require(finish > begin, f"{name}: invalid section order")
    return text[begin:finish]


def wide_text(source: str, label: str) -> str:
    match = re.search(rf"^{re.escape(label)}:\n((?:    dw .+\n)+)", source, re.M)
    require(match is not None, f"missing wide string {label}")
    units = []
    for line in match.group(1).splitlines():
        units.extend(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]+)", line))
    require(units and units[-1] == 0, f"unterminated wide string {label}")
    require(0 not in units[:-1], f"embedded NUL in {label}")
    return "".join(chr(unit) for unit in units[:-1])


def run(command: list[str]) -> None:
    try:
        result = subprocess.run(
            command, cwd=WORK, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            encoding="utf-8", errors="replace", timeout=TIMEOUT, check=False,
            creationflags=subprocess.CREATE_NO_WINDOW)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"timeout after {TIMEOUT}s: {command}") from error
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {command}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")


def static_checks() -> None:
    asm = (SRC / "mediaplayer.asm").read_text(encoding="utf-8")
    features = (SRC / "features.inc").read_text(encoding="utf-8")
    runtime = (SRC / "hotkey_runtime.inc").read_text(encoding="utf-8")
    pure = (SRC / "hotkey_config.inc").read_text(encoding="utf-8")
    settings = (SRC / "settings.inc").read_text(encoding="utf-8")
    data = (SRC / "data.inc").read_text(encoding="utf-8")

    # Help menu command and existing modal text mechanism, with no new timer.
    require("CMD_SHORTCUTS" in between(features, "CMD_SETTINGS", "CMD_TEST_DUMP", "command id"),
            "shortcut help command is not defined")
    help_menu = between(features, ".help_menu:", ".speed_menu:", "help menu")
    require("CMD_SHORTCUTS" in help_menu and "s_mi_shortcuts" in help_menu and
            "call [__imp_AppendMenuW]" in help_menu,
            "help menu does not expose shortcut notes")
    dispatch = between(features, "handle_menu_command:", ".done:", "menu dispatch")
    require("cmp ecx, CMD_SHORTCUTS" in dispatch and "je .shortcuts" in dispatch,
            "shortcut help command is not dispatched")
    panel = between(features, ".shortcuts:", "call [__imp_MessageBoxW]", "shortcut panel")
    require("lea rdx, [rel s_shortcuts_text]" in panel and
            "lea r8, [rel s_mi_shortcuts]" in panel,
            "shortcut panel does not reuse the existing message box")

    notes = wide_text(data, "s_shortcuts_text")
    for key in ("↑", "↓", "Enter", "Space", "Esc", "Ctrl+F", "Ctrl+A", "F5"):
        require(key in notes, f"shortcut notes omit {key}")
    for action in ("上一首", "播放 / 暂停", "下一首", "停止"):
        require(action in notes, f"shortcut notes omit global action {action}")
    for vk in ("0xB3", "0xB0", "0xB1", "0xB2"):
        require(vk in notes, f"shortcut notes omit registered VK {vk}")
    for phrase in ("只在主窗口有效", "编辑文本时", "让位给文本输入",
                   "可在设置中自定义"):
        require(phrase in notes, f"shortcut notes omit scope statement {phrase}")
    require("当前绑定以设置页为准" not in notes,
            "shortcut notes must not promise a binding list that the stable settings row does not render")
    require("按键固定" not in notes and "不支持自定义绑定" not in notes,
            "shortcut notes still claim media keys are fixed")

    # The dispatch wrapper keeps ordinary main-window keys behind the edit guard;
    # F5 has its own guard because it is checked before the common wrapper.
    keydown = between(asm, ".keydown:", ".char:", "keyboard window procedure")
    gate = between(keydown, ".key_main_gate:", ".key_main_modifiers:", "edit guard")
    require("IsWindowEnabled" in gate and "cmp dword [rel g_search_active], 0" in gate and
            "je .key_main_modifiers" in gate and "cmp r14d, VK_ESCAPE" in gate,
            "editing text does not yield ordinary main-window shortcuts")
    refresh = between(keydown, ".key_refresh:", ".key_refresh_done:", "F5 guard")
    require(refresh.count("cmp dword [rel g_search_active], 0") == 1 and
            "jne .key_refresh_done" in refresh and "IsWindowEnabled" in refresh,
            "F5 is not limited to the non-editing main window")

    # 注册器遍历配置；默认表仍保持用户要求的四个 VK，ID 与动作逐项对应。
    require("0xB3" in pure and "0xB0" in pure and "0xB1" in pure and "0xB2" in pure,
            "default media VKs changed")
    for pattern in ("mov dword [rcx],    0xB1", "mov dword [rcx+8],  0xB3",
                    "mov dword [rcx+16], 0xB0", "mov dword [rcx+24], 0xB2"):
        require(pattern in pure, f"default action/VK mapping is wrong: {pattern}")
    hotkey_dispatch = between(asm, ".hotkey:", ".queryendsession:", "WM_HOTKEY dispatch")
    for ident, label in ((1, ".hk_prev"), (2, ".hk_toggle"), (3, ".hk_next"), (4, ".hk_stop")):
        require(f"cmp eax, {ident}\n    je {label}" in hotkey_dispatch,
                f"WM_HOTKEY id {ident} does not route to {label}")
    actions = between(runtime, "s_hk_action_names:", "s_hk_sep:", "hotkey action order")
    positions = [actions.index(name) for name in ("s_hk_action_prev", "s_hk_action_play",
                                                   "s_hk_action_next", "s_hk_action_stop")]
    require(positions == sorted(positions), "hotkey action name order shifted")
    registrations = between(runtime, "hotkey_register_set:", "hotkey_unregister_records:",
                            "hotkey registration")
    require(registrations.count("call [__imp_RegisterHotKey]") == 1 and
            registrations.count("call [__imp_UnregisterHotKey]") == 1 and
            "cmp eax, HOTKEY_COUNT" in registrations and "jz .rollback" in registrations,
            "hotkey enable does not register four configured keys with full failure rollback")
    init = between(runtime, "media_hotkeys_init:", "hotkey_capture_begin:", "hotkey init")
    require("call hotkey_config_load" in init and "call hotkey_register_set" in init,
            "hotkey init does not load the independent config and register it")
    require(init.index("mov dword [rel g_media_hotkeys_ok], 1") >
            init.index("call hotkey_register_set") and "jz .failed" in init,
            "availability is marked true without a successful full registration")
    shutdown = between(runtime, "media_hotkeys_shutdown:", "media_hotkeys_init:",
                       "hotkey shutdown")
    require("call hotkey_unregister_records" in shutdown and
            "mov dword [rel g_media_hotkeys_ok], 0" in shutdown,
            "disable does not unregister the registered configured set")

    apply = between(settings, "settings_apply_hotkeys:", "open_settings_page:", "hotkey apply")
    disable = apply.index(".disable:")
    require("je .disable" in apply[:disable] and "call media_hotkeys_init" in apply[:disable] and
            "call media_hotkeys_shutdown" in apply[disable:],
            "hotkey apply does not map disabled/enabled to unregister/register")
    click = between(settings, ".check_hotkeys:", ".check_remember:", "hotkey click")
    toggle = click.index("xor dword [rel g_settings_hotkeys], 1")
    applied = click.index("call settings_apply_hotkeys")
    saved = click.index("call settings_save")
    require(toggle < applied < saved,
            "the visible toggle is saved without first changing registrations")

    paint = between(settings, ".card_library_done:", ".card_advanced_done:", "hotkey row")
    require("call media_hotkeys_status_text" in paint and "mov r9, rax" in paint,
            "settings row does not display the live registration state")
    require("media_hotkeys_status_text:" in runtime, "hotkey status marker missing")
    status = runtime[runtime.index("media_hotkeys_status_text:"):]
    require("g_hotkey_capture_active" in status and "s_hk_prompt_fmt" in status and
            "g_hotkey_ui_error" in status,
            "hotkey status does not show capture feedback")
    normal = between(runtime, ".normal:", ".file_error:", "hotkey normal status")
    require("lea rax, [rel s_set_hotkeys_desc_enabled]" in normal and
            "call [__imp_lstrcatW]" not in normal and "call [__imp_wsprintfW]" not in normal,
            "enabled hotkey row must use the immutable status label, not paint-time concatenation")


def run_status_probe() -> None:
    exports = "\n".join((
        "global media_hotkeys_status_text",
        "global g_settings_hotkeys, g_media_hotkeys_ok",
        "global g_hotkey_capture_active, g_hotkey_capture_index, g_hotkey_ui_error",
        "global g_hotkey_cfg, g_hotkey_status_buf, hotkey_config_defaults",
        "global s_set_hotkeys_desc_disabled, s_set_hotkeys_desc_conflict",
        "global s_hk_err_duplicate, s_hk_err_register",
        "global s_set_hotkeys_desc_enabled",
    )) + "\n"
    product = WORK / "mediaplayer_under_test.asm"
    product.write_text(exports + (SRC / "mediaplayer.asm").read_text(encoding="utf-8"),
                       encoding="utf-8")
    product_obj = WORK / "product.obj"
    harness = WORK / "status_probe.asm"
    harness_obj = WORK / "status_probe.obj"
    executable = WORK / "status_probe.exe"
    harness.write_text(r"""bits 64
default rel
extern media_hotkeys_status_text
extern hotkey_config_defaults
extern g_settings_hotkeys, g_media_hotkeys_ok
extern g_hotkey_capture_active, g_hotkey_capture_index, g_hotkey_ui_error
extern g_hotkey_cfg, g_hotkey_status_buf
extern s_set_hotkeys_desc_disabled, s_set_hotkeys_desc_conflict
extern s_hk_err_duplicate, s_hk_err_register
extern s_set_hotkeys_desc_enabled
extern __imp_ExitProcess
global feat10_finish_entry
section .bss
fail_count: resd 1
section .text
feat10_finish_entry:
    sub rsp, 0x28
    mov dword [rel g_hotkey_capture_active], 0
    mov dword [rel g_hotkey_ui_error], 0
    lea rcx, [rel g_hotkey_cfg]
    call hotkey_config_defaults
    mov dword [rel g_settings_hotkeys], 0
    mov dword [rel g_media_hotkeys_ok], 0
    call media_hotkeys_status_text
    lea rdx, [rel s_set_hotkeys_desc_disabled]
    cmp rax, rdx
    je .case_two
    inc dword [rel fail_count]
.case_two:
    mov dword [rel g_settings_hotkeys], 1
    mov dword [rel g_media_hotkeys_ok], 0
    call media_hotkeys_status_text
    lea rdx, [rel s_set_hotkeys_desc_conflict]
    cmp rax, rdx
    je .case_four
    inc dword [rel fail_count]
.case_four:
    mov dword [rel g_settings_hotkeys], 1
    mov dword [rel g_media_hotkeys_ok], 1
    call media_hotkeys_status_text
    lea rdx, [rel s_set_hotkeys_desc_enabled]
    cmp rax, rdx
    je .case_prompt
.finish_fail:
    inc dword [rel fail_count]
.case_prompt:
    mov dword [rel g_hotkey_capture_active], 1
    mov dword [rel g_hotkey_capture_index], 1
    mov dword [rel g_hotkey_ui_error], 0
    call media_hotkeys_status_text
    lea rdx, [rel g_hotkey_status_buf]
    cmp rax, rdx
    je .case_duplicate
    inc dword [rel fail_count]
.case_duplicate:
    mov dword [rel g_hotkey_ui_error], 4
    call media_hotkeys_status_text
    lea rdx, [rel s_hk_err_duplicate]
    cmp rax, rdx
    je .case_register
    inc dword [rel fail_count]
.case_register:
    mov dword [rel g_hotkey_capture_active], 0
    mov dword [rel g_hotkey_ui_error], 1
    call media_hotkeys_status_text
    lea rdx, [rel s_hk_err_register]
    cmp rax, rdx
    je .done
    inc dword [rel fail_count]
.done:
    mov ecx, [rel fail_count]
    call [__imp_ExitProcess]
""", encoding="utf-8")
    run([str(NASM), "-f", "win64", "-I", str(SRC), "-o", str(product_obj), str(product)])
    run([str(NASM), "-f", "win64", "-o", str(harness_obj), str(harness)])
    run([str(LLD), "/nologo", "/subsystem:console", "/entry:feat10_finish_entry",
         "/machine:x64", "/nodefaultlib", f"/out:{executable}", str(harness_obj),
         str(product_obj), *[str(IMPORTS / f"{name}.lib") for name in LIBS]])
    run([str(executable)])


def main() -> int:
    require(sys.platform == "win32", "FEAT-10 finish test requires Windows")
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        static_checks()
        run_status_probe()
    finally:
        if WORK.exists():
            require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
            shutil.rmtree(WORK)
    print("FEAT-10 finish: PASS (static help/edit/switch contracts + no-window status helper)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
