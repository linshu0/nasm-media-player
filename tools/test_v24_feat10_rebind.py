#!/usr/bin/env python3
"""FEAT-10 任意全局媒体热键：无窗口纯状态与静态契约测试。"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
WORK = ROOT / "build" / "verify" / "v24-feat10-rebind"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
IMPORTS = ROOT / "build" / "imports"


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def run(command: list[str]) -> None:
    result = subprocess.run(command, cwd=WORK, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            encoding="utf-8", errors="replace", timeout=25,
                            creationflags=subprocess.CREATE_NO_WINDOW, check=False)
    require(result.returncode == 0,
            f"命令失败 {result.returncode}: {command}\n{result.stdout}\n{result.stderr}")


def static_contracts() -> None:
    pure = (SRC / "hotkey_config.inc").read_text(encoding="utf-8")
    runtime = (SRC / "hotkey_runtime.inc").read_text(encoding="utf-8")
    asm = (SRC / "mediaplayer.asm").read_text(encoding="utf-8")
    settings = (SRC / "settings.inc").read_text(encoding="utf-8")
    data = (SRC / "data.inc").read_text(encoding="utf-8")

    for name in ("hotkey_config_defaults", "hotkey_config_set", "hotkey_config_capture",
                 "hotkey_config_encode", "hotkey_config_decode", "hotkey_transaction_decision"):
        require(name in pure, f"缺少纯逻辑入口 {name}")
    require("__imp_" not in pure and "section .bss" not in pure,
            "hotkey_config.inc 不再是无全局状态的纯逻辑")
    require("MessageBoxW" not in runtime and "CreateWindow" not in runtime,
            "热键运行时引入了消息框或窗口创建")
    for key in ("0xB3", "0xB0", "0xB1", "0xB2"):
        require(key in pure, f"纯默认表缺少 {key}")
    require("HOTKEY_FILE_VERSION     equ 1" in pure and "0x46434B48" in pure,
            "独立配置格式或版本号缺失")

    require("s_hotkeys_file" in runtime and "0x0064, 0x0061, 0x0074" in runtime,
            "独立 hotkeys.dat 文件名缺失")
    require("settings.dat" not in runtime and "g_settings_buf" not in runtime,
            "热键配置误接到 settings.dat 旧布局")
    require("call write_file_atomic" in runtime and "HOTKEY_FILE_SIZE" in runtime,
            "配置保存未复用原子写")
    loader = runtime[runtime.index("hotkey_config_load:"):runtime.index("hotkey_save_candidate:")]
    require(loader.index("call hotkey_config_defaults") < loader.index("call [__imp_CreateFileW]") and
            "call hotkey_config_decode" in loader and
            "mov dword [rel g_hotkey_file_state], 2" in loader and
            "write_file_atomic" not in loader,
            "坏文件/未来版本加载会覆盖文件或未先保留默认值")
    saver = runtime[runtime.index("hotkey_save_candidate:"):runtime.index("hotkey_register_set:")]
    require(saver.index("g_hotkey_file_state]", 0) < saver.index("call write_file_atomic"),
            "被拒绝的配置未在原子写之前封锁")
    require("call hotkey_transaction_decision" in runtime and
            "call hotkey_unregister_records" in runtime and
            "call hotkey_register_set" in runtime,
            "运行时未执行注册失败/保存失败事务回滚")
    require(runtime.index("call hotkey_transaction_decision") <
            runtime.index("call hotkey_unregister_records",
                          runtime.index("media_hotkeys_apply_candidate:")),
            "失败后未先撤销本次新注册")

    require("s_hk_rebind" in settings and "hotkey_capture_begin" in settings and
            "g_set_hotkeys_rebind_rect" in settings,
            "设置页没有可点击的重设快捷键入口")
    require("hotkey_capture_handle_window_key" in asm and
            "WM_SYSKEYDOWN" in asm and "WM_KEYDOWN" in runtime and "VK_ESCAPE" in runtime,
            "窗口过程未接入捕获/Esc 取消")
    require("s_hk_err_duplicate" in runtime and "HOTKEY_SET_DUPLICATE" in runtime,
            "重复绑定没有明确的用户反馈")
    require("build_binding" not in runtime and "s_hk_prompt_fmt" in runtime,
            "设置状态缺少逐动作捕获提示")

    notes = "\n".join(re.findall(r"^    dw .+$", data, re.M))
    generator = (ROOT / "tools" / "gen_data.py").read_text(encoding="utf-8")
    require("当前绑定以设置页为准" not in generator and
            "上一曲 0xB1；播放 / 暂停 0xB3；下一首 0xB0；停止 0xB2" in generator,
            "帮助生成源仍沿用旧默认映射或已移除的绑定展示承诺")
    require(notes.count("dw") > 0, "data.inc 缺少说明字符串")


def build_and_run_core() -> None:
    core = WORK / "hotkey_config.obj"
    harness = WORK / "feat10_rebind_probe.asm"
    harness_obj = WORK / "feat10_rebind_probe.obj"
    exe = WORK / "feat10_rebind_probe.exe"
    harness.write_text(r"""bits 64
default rel
extern hotkey_config_defaults, hotkey_config_set, hotkey_config_capture
extern hotkey_config_encode, hotkey_config_decode, hotkey_transaction_decision
extern hotkey_config_commit_result
extern __imp_ExitProcess
global feat10_rebind_entry
section .bss
fails: resd 1
cfg_a: resd 8
cfg_b: resd 8
saved_cfg: resd 8
encoded: resb 56
section .text
feat10_rebind_entry:
    sub rsp, 0x28
    mov dword [rel fails], 0

    lea rcx, [rel cfg_a]
    call hotkey_config_defaults
    cmp dword [rel cfg_a], 0xB1
    jne .bad_default
    cmp dword [rel cfg_a+8], 0xB3
    jne .bad_default
    cmp dword [rel cfg_a+16], 0xB0
    jne .bad_default
    cmp dword [rel cfg_a+24], 0xB2
    jne .bad_default
    cmp dword [rel cfg_a+4], 0
    jne .bad_default
    jmp .roundtrip
.bad_default:
    inc dword [rel fails]

.roundtrip:
    lea rcx, [rel cfg_a]
    lea rdx, [rel encoded]
    call hotkey_config_encode
    cmp eax, 1
    jne .bad_roundtrip
    lea rcx, [rel encoded]
    mov edx, 56
    lea r8, [rel cfg_b]
    call hotkey_config_decode
    test eax, eax
    jnz .bad_roundtrip
    mov rax, [rel cfg_a]
    cmp rax, [rel cfg_b]
    jne .bad_roundtrip
    mov rax, [rel cfg_a+24]
    cmp rax, [rel cfg_b+24]
    je .corrupt
.bad_roundtrip:
    inc dword [rel fails]

.corrupt:
    xor byte [rel encoded+20], 0xFF
    lea rcx, [rel cfg_b]
    lea rdx, [rel saved_cfg]
    mov rax, [rcx]
    mov [rdx], rax
    mov rax, [rcx+24]
    mov [rdx+24], rax
    lea rcx, [rel encoded]
    mov edx, 56
    lea r8, [rel cfg_b]
    call hotkey_config_decode
    cmp eax, 1
    jne .bad_corrupt
    mov rax, [rel cfg_b]
    cmp rax, [rel saved_cfg]
    jne .bad_corrupt
    jmp .future
.bad_corrupt:
    inc dword [rel fails]

.future:
    lea rcx, [rel cfg_a]
    lea rdx, [rel encoded]
    call hotkey_config_encode
    mov dword [rel encoded+4], 2
    lea rcx, [rel encoded]
    mov edx, 56
    lea r8, [rel cfg_b]
    call hotkey_config_decode
    cmp eax, 2
    jne .bad_future
    mov rax, [rel cfg_b]
    cmp rax, [rel saved_cfg]
    je .conflict
.bad_future:
    inc dword [rel fails]

.conflict:
    lea rcx, [rel cfg_a]
    call hotkey_config_defaults
    lea rcx, [rel cfg_a]
    mov edx, 1
    mov r8d, 0x50
    mov r9d, 15
    call hotkey_config_capture
    test eax, eax
    jnz .bad_duplicate
    lea rcx, [rel cfg_a]
    mov edx, 2
    mov r8d, 0x50
    mov r9d, 0xFFFF
    call hotkey_config_capture
    cmp eax, 2
    jne .bad_duplicate
    cmp dword [rel cfg_a+16], 0xB0
    jne .bad_duplicate
    lea rcx, [rel cfg_a]
    mov edx, 2
    mov r8d, 0x50
    mov r9d, 2
    call hotkey_config_capture
    test eax, eax
    jnz .bad_duplicate
    cmp dword [rel cfg_a+20], 2
    jne .bad_duplicate
    jmp .invalid
.bad_duplicate:
    inc dword [rel fails]

.invalid:
    lea rcx, [rel cfg_a]
    mov edx, 0
    mov r8d, 1
    mov r9d, 0
    call hotkey_config_capture
    cmp eax, 1
    jne .bad_invalid
    lea rcx, [rel cfg_a]
    mov edx, 0
    mov r8d, 0x10
    xor r9d, r9d
    call hotkey_config_capture
    cmp eax, 1
    jne .bad_invalid
    cmp dword [rel cfg_a], 0xB1
    je .decisions
.bad_invalid:
    inc dword [rel fails]

.decisions:
    mov ecx, 1
    mov edx, 1
    mov r8d, 1
    call hotkey_transaction_decision
    test eax, eax
    jnz .bad_decisions
    xor ecx, ecx
    xor edx, edx
    mov r8d, 1
    call hotkey_transaction_decision
    cmp eax, 1
    jne .bad_decisions
    mov ecx, 1
    xor edx, edx
    mov r8d, 1
    call hotkey_transaction_decision
    cmp eax, 2
    jne .bad_decisions
    lea rcx, [rel cfg_a]
    lea rdx, [rel cfg_b]
    mov r8d, 2
    call hotkey_config_commit_result
    test eax, eax
    jnz .bad_decisions
    cmp dword [rel cfg_a], 0xB1
    jne .bad_decisions
    lea rcx, [rel cfg_a]
    lea rdx, [rel cfg_b]
    xor r8d, r8d
    call hotkey_config_commit_result
    cmp eax, 1
    jne .bad_decisions
    mov eax, [rel cfg_b]
    cmp eax, [rel cfg_a]
    jne .bad_decisions
    jmp .exit
.bad_decisions:
    inc dword [rel fails]
.exit:
    mov ecx, [rel fails]
    call [__imp_ExitProcess]
""", encoding="utf-8")
    run([str(NASM), "-f", "win64", "-I", str(SRC), "-o", str(core), str(SRC / "hotkey_config.inc")])
    run([str(NASM), "-f", "win64", "-o", str(harness_obj), str(harness)])
    run([str(LLD), "/nologo", "/subsystem:console", "/entry:feat10_rebind_entry",
         "/machine:x64", "/nodefaultlib", f"/out:{exe}", str(harness_obj), str(core),
         str(IMPORTS / "kernel32.lib")])
    run([str(exe)])


def main() -> int:
    require(sys.platform == "win32", "此无窗口测试需要 Windows")
    if WORK.exists():
        require(WORK.resolve().is_relative_to(ROOT.resolve()), "工作目录越界")
        shutil.rmtree(WORK)
    WORK.mkdir(parents=True)
    try:
        static_contracts()
        build_and_run_core()
    finally:
        if WORK.exists():
            shutil.rmtree(WORK)
    print("FEAT-10 rebind: PASS (默认/往返/损坏/未来版本/重复/非法/事务决策 + 静态UI与持久化契约)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
