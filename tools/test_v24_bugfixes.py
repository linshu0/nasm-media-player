#!/usr/bin/env python3
"""V24-02..05 isolated regression checks.

Static assertions cover API/control-flow structure that cannot be exercised
without a desktop session.  A copied product object is then linked to a small
assembly probe that directly calls the production validation helpers and BASS
wrappers with in-memory dependencies.  No window, tray icon, menu, or real BASS
stream is created.
"""

from pathlib import Path
import shutil
import subprocess


ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
WORK = ROOT / "build" / "verify" / "v24-bugfix-test"
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
TIMEOUT = 20


def run(command):
    try:
        result = subprocess.run(
            command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            encoding="utf-8", errors="replace", timeout=TIMEOUT, check=False,
            creationflags=subprocess.CREATE_NO_WINDOW)
    except subprocess.TimeoutExpired as error:
        raise AssertionError(f"timeout after {TIMEOUT}s: {command}") from error
    require(result.returncode == 0,
            f"command failed ({result.returncode}): {command}\n"
            f"stdout: {result.stdout}\nstderr: {result.stderr}")
    return result


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def between(text, start, end, name):
    require(start in text and end in text, f"{name}: missing section marker")
    begin = text.index(start)
    finish = text.index(end, begin)
    require(finish > begin, f"{name}: invalid section order")
    return text[begin:finish]


def static_checks():
    extras = (SRC / "extras.inc").read_text(encoding="utf-8")
    dpi = (SRC / "dpi.inc").read_text(encoding="utf-8")
    tray = (SRC / "tray.inc").read_text(encoding="utf-8")
    all_source = "\n".join(
        p.read_text(encoding="utf-8", errors="replace")
        for p in sorted(SRC.iterdir())
        if p.suffix.lower() in (".asm", ".inc")
    )

    # V24-02: the only queried-buffer call is in handle_dropfiles; the other
    # DragQueryFileW call is its count-only query.
    queries = all_source.count("call [__imp_DragQueryFileW]")
    require(queries == 2, f"V24-02: unexpected DragQueryFileW call count {queries}")
    drop = between(extras, "handle_dropfiles:", "; rcx = NUL-terminated file path.", "V24-02")
    second = drop.find("call [__imp_DragQueryFileW]")
    second = drop.find("call [__imp_DragQueryFileW]", second + 1)
    require(second > 0, "V24-02: path query call missing")
    require(drop.rfind("mov word [rel g_open_path], 0", 0, second) >= 0,
            "V24-02: output head is not cleared before query")
    require("mov word [rel g_open_path+32766], 0" in drop[:second],
            "V24-02: output tail sentinel is not cleared before query")
    check_pos = drop.find("call drag_query_result_valid", second)
    attr_pos = drop.find("call [__imp_GetFileAttributesW]", second)
    require(0 < check_pos < attr_pos,
            "V24-02: query length/termination is not checked before attributes")
    check = drop[check_pos:attr_pos]
    require("test eax, eax" in check and "jz .next" in check,
            "V24-02: invalid path does not skip the current item")
    require(drop.count("call [__imp_DragFinish]") == 2 and ".next:" in drop,
            "V24-02: finish paths no longer cover invalid items")

    # V24-03: failures converge on one rollback routine; history is written
    # only after ChannelPlay succeeds in the helpers reachable from extras.
    apply = between(extras, "bass_apply_playing:", "track_selected:", "V24-03 apply")
    require("call bass_playback_fail" in apply,
            "V24-03: bass_apply_playing has no rollback on failure")
    # FEAT-07 renamed the rollback target to .play_failed and added error-code
    # capture before converging on bass_playback_fail; both labels are valid.
    require("test eax, eax" in apply and ("jz .fail" in apply or "jz .play_failed" in apply),
            "V24-03: existing-stream ChannelPlay result is ignored")
    fail = between(extras, "bass_playback_fail:", "bass_apply_playing:", "V24-03 rollback")
    require(fail.index("mov dword [rel g_playing], 0") < fail.index("call bass_release_stream"),
            "V24-03: playing state must clear before Timer resynchronization")
    require("g_pos_tenths" not in fail,
            "V24-03: playback failure must retain the user's track position")
    start = between(extras, "bass_start_current:", "; BASS 播放启动失败", "V24-03 start")
    channel = start.index("call [rel g_pBASS_ChannelPlay]")
    require("test eax, eax" in start[channel:] and
            ("jz .fail" in start[channel:] or "jz .play_failed" in start[channel:]),
            "V24-03: stream start does not check ChannelPlay")
    if "call history_record_current" in start:
        require(channel < start.index("call history_record_current"),
                "V24-03: stream start records history before successful playback")
    imported = between(extras, ".explicit_continue:", ".stored_path_fail:", "V24-03 import")
    channel = imported.index("call [rel g_pBASS_ChannelPlay]")
    require("jz .playback_failed" in imported[channel:] or
            "jz .playback_play_failed" in imported[channel:],
            "V24-03: import does not roll back failed ChannelPlay")
    require(channel < imported.index("call history_record_current"),
            "V24-03: import records history before successful playback")
    init = between(extras, "bass_init:", "bass_shutdown:", "V24-03 init")
    require("call bass_playback_fail" in init and "g_fade_active" in init,
            "V24-03: failed initialization does not clear stale host playback")

    # V24-04: both modern APIs must fall through on failure, and GDI handles
    # must be released before validity decides the next step.
    aware = between(dpi, "dpi_enable_awareness:", "dpi_value_valid:", "V24-04 awareness")
    context_call = aware.index("mov rcx, -4")
    context_test = aware.index("test eax, eax", context_call)
    require("jz .try_shcore" in aware[context_test:context_test + 80],
            "V24-04: context API failure does not continue fallback")
    shcore_test = aware.index("test eax, eax", aware.index("mov ecx, 2"))
    require("jns .success" in aware[shcore_test:shcore_test + 80],
            "V24-04: SetProcessDpiAwareness HRESULT sign is not checked")
    require(aware.index(".fallback_legacy:") > shcore_test,
            "V24-04: legacy awareness fallback was removed")
    require(aware.count("call [__imp_FreeLibrary]") >= 2 and
            aware.count("mov qword [rsp+0x28], 0") >= 1 and
            aware.count("mov qword [rsp+0x20], 0") >= 1,
            "V24-04: dynamically loaded module handles are not cleared/freed")
    init_dpi = between(dpi, "dpi_init:", "dpi_refresh_window:", "V24-04 init")
    system = between(init_dpi, ".resolve_done:", ".fallback_dpi:", "V24-04 system DPI")
    require("call dpi_value_valid" in system and "jz .fallback_dpi" in system,
            "V24-04: invalid GetDpiForSystem result skips GDI fallback")
    gdi = between(init_dpi, ".fallback_dpi:", ".check_env:", "V24-04 GDI DPI")
    release = gdi.index("call [__imp_ReleaseDC]")
    validate = gdi.index("call dpi_value_valid")
    require(release < validate and "jz .check_env" in gdi[validate:],
            "V24-04: GDI result is not validated after releasing the DC")
    require("mov [rel g_dpi], eax" in gdi[validate:],
            "V24-04: valid GDI DPI is not committed")
    env = between(init_dpi, ".check_env:", ".done:", "V24-04 override")
    require("mov dword [rel g_dpi_override], 1" in env,
            "V24-04: environment override semantics were removed")

    # V24-05: coordinates are initialized, BOOL is checked, and the created
    # menu has a common destruction path on both cursor outcomes.
    callback = between(tray, "tray_callback:", ".show:", "V24-05")
    cursor = callback.index("call [__imp_GetCursorPos]")
    require(callback.rfind("mov qword [rsp+0x38], 0", 0, cursor) >= 0,
            "V24-05: POINT storage is not initialized before GetCursorPos")
    after = callback[cursor:]
    require("mov ecx, eax" in after and "call tray_cursor_ok" in after and
            "jz .destroy_menu" in after,
            "V24-05: GetCursorPos BOOL is not checked")
    branch = after.index("jz .destroy_menu")
    popup = after.index("call [__imp_TrackPopupMenuEx]")
    require(popup > branch, "V24-05: TrackPopupMenuEx precedes the cursor check")
    append_positions = []
    offset = 0
    while True:
        found = callback.find("call [__imp_AppendMenuW]", offset)
        if found < 0:
            break
        append_positions.append(found)
        offset = found + 1
    # The sleep submenu added eight checked tray entries; all 15 calls still
    # share the checked failure path below.
    require(len(append_positions) == 15, "V24-05: unexpected menu append count")
    for pos in append_positions:
        tail = callback[pos:pos + 120]
        require("test eax, eax" in tail and "jz .destroy_menu" in tail,
                "V24-05: an AppendMenuW failure can leak the created menu")
    destroy = after.index(".destroy_menu:")
    submenu_destroy = after.index("call [__imp_DestroyMenu]", destroy)
    top_destroy = after.index("call [__imp_DestroyMenu]", submenu_destroy + 1)
    require(after.count("call [__imp_DestroyMenu]") == 2 and
            destroy < submenu_destroy and
            ".destroy_top_menu:" in after[submenu_destroy:top_destroy],
            "V24-05: submenu and top menu destruction are not shared by all exit paths")


def run_probe():
    if WORK.exists():
        for child in WORK.iterdir():
            if child.is_file():
                child.unlink()
    WORK.mkdir(parents=True, exist_ok=True)

    exports = "\n".join((
        "global drag_query_result_valid, dpi_value_valid, tray_cursor_ok",
        "global bass_apply_playing, bass_start_current, timer_desired_interval",
        "global g_playing, g_pos_tenths, g_bass_ok, g_bass_stream",
        "global g_fade_active, g_fade_enabled, g_fade_vol, g_fade_target",
        "global g_fade_pause_pending, g_muted, g_volume",
        "global g_timer_interval, g_timer_elapsed, g_timer_shutdown, g_hwnd",
        "global g_queue_dirty, g_desktop_lyrics_enabled, g_smtc_inited",
        "global g_pBASS_ChannelPlay, g_pBASS_ChannelSetAttribute, g_pBASS_StreamFree",
    )) + "\n"
    product_asm = WORK / "mediaplayer_v24_under_test.asm"
    product_asm.write_text(exports + (SRC / "mediaplayer.asm").read_text(encoding="utf-8"),
                           encoding="utf-8")
    product_obj = WORK / "mediaplayer_v24_under_test.obj"
    probe_obj = WORK / "v24_bugfix_probe.obj"
    exe = WORK / "v24_bugfix_probe.exe"

    run([str(NASM), "-f", "win64", "-I", str(SRC), "-o", str(product_obj),
         str(product_asm)])
    run([str(NASM), "-f", "win64", "-o", str(probe_obj),
         str(ROOT / "tools" / "v24_bugfix_probe.asm")])
    libs = [str(ROOT / "build" / "imports" / f"{name}.lib") for name in (
        "kernel32", "user32", "gdi32", "gdiplus", "dwmapi", "advapi32",
        "comdlg32", "shell32", "ole32", "imm32", "combase", "comctl32", "shlwapi")]
    run([str(LLD), "/nologo", "/subsystem:console", "/entry:v24_probe_entry",
         "/machine:x64", "/nodefaultlib", f"/out:{exe}",
         str(probe_obj), str(product_obj), *libs])
    run([str(exe)])


def main():
    static_checks()
    try:
        run_probe()
    finally:
        if WORK.exists():
            require(WORK.resolve().is_relative_to(ROOT.resolve()), "work tree escaped project")
            shutil.rmtree(WORK)
    print("V24-02..05 isolated tests: PASS (static contracts + production probe)")


if __name__ == "__main__":
    main()
