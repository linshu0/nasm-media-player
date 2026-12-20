"""UI probe / inspector for the native MediaPlayer.

Examples:
  python ui_probe.py --launch --actions "wait 800; shot build/initial.png; click 60 155; wait 300; shot build/fav.png; close"
  python ui_probe.py --actions "list"
  python ui_probe.py --actions "cmd 0x1207; wait 300; shot build/panel-hidden.png"
  python ui_probe.py --actions "import \"D:\\Music\\demo.wav\"; wait 500; shot build/imported.png"

Actions are separated by ';':
  wait MS
  click X Y / dclick X Y
  wheel X Y DELTA
  type TEXT
  key CODE
  shot PATH
  screen PATH
  escape
  list
  cmd ID
  dialog CODE
  tbm ID POS
  appcommand CODE
  hotkey ID
  resize W H
  import PATH
  menu KIND (0 file, 1 play, 2 view, 3 help)
  close
"""
import argparse
import ctypes
import os
import re
import struct
import subprocess
import sys
import time
from ctypes import wintypes

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CLASS_NAME = "MediaPlayerWindowClass"
u = ctypes.windll.user32
u.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, ctypes.c_size_t, ctypes.c_size_t]
k = ctypes.windll.kernel32
k.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
k.GlobalAlloc.restype = ctypes.c_void_p
k.GlobalLock.argtypes = [ctypes.c_void_p]
k.GlobalLock.restype = ctypes.c_void_p
k.GlobalUnlock.argtypes = [ctypes.c_void_p]

WM_CLOSE = 0x0010
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101
WM_PASTE = 0x0302
WM_COMMAND = 0x0111
WM_SETTEXT = 0x000C
WM_MOUSEMOVE = 0x0200
WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP = 0x0202
WM_LBUTTONDBLCLK = 0x0203
WM_MOUSEWHEEL = 0x020A


def enum_top_windows(pid):
    out = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def cb(hwnd, _):
        p = wintypes.DWORD()
        u.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid:
            cls = ctypes.create_unicode_buffer(256)
            title = ctypes.create_unicode_buffer(512)
            u.GetClassNameW(hwnd, cls, 256)
            u.GetWindowTextW(hwnd, title, 512)
            out.append((hwnd, cls.value, title.value))
        return True

    u.EnumWindows(cb, 0)
    return out


def find_main(pid):
    for hwnd, cls, _ in enum_top_windows(pid):
        if cls == CLASS_NAME:
            return hwnd
    return None


def find_pid_by_window():
    for hwnd, cls, _ in _all_windows():
        if cls == CLASS_NAME:
            p = wintypes.DWORD()
            u.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
            return p.value
    return None


def _all_windows():
    out = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def cb(hwnd, _):
        cls = ctypes.create_unicode_buffer(256)
        u.GetClassNameW(hwnd, cls, 256)
        out.append((hwnd, cls.value, ""))
        return True

    u.EnumWindows(cb, 0)
    return out


def child_windows(hwnd):
    out = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def cb(ch, _):
        cls = ctypes.create_unicode_buffer(256)
        title = ctypes.create_unicode_buffer(512)
        u.GetClassNameW(ch, cls, 256)
        u.GetWindowTextW(ch, title, 512)
        out.append((ch, cls.value, u.GetDlgCtrlID(ch), title.value))
        return True

    u.EnumChildWindows(hwnd, cb, 0)
    return out


def client_size(hwnd):
    r = wintypes.RECT()
    u.GetClientRect(hwnd, ctypes.byref(r))
    return r.right - r.left, r.bottom - r.top


def post_click(hwnd, x, y, double=False):
    lp = ((y & 0xFFFF) << 16) | (x & 0xFFFF)
    u.PostMessageW(hwnd, WM_LBUTTONDOWN, 1, lp)
    u.PostMessageW(hwnd, WM_LBUTTONUP, 0, lp)
    if double:
        u.PostMessageW(hwnd, WM_LBUTTONDBLCLK, 1, lp)


def post_wheel(hwnd, x, y, delta):
    pt = wintypes.POINT(x, y)
    u.ClientToScreen(hwnd, ctypes.byref(pt))
    lparam = ((pt.y & 0xFFFF) << 16) | (pt.x & 0xFFFF)
    wparam = (delta & 0xFFFF) << 16
    u.PostMessageW(hwnd, WM_MOUSEWHEEL, wparam, lparam)


def import_dialog(pid, path):
    dlg = None
    for hwnd, cls, _ in enum_top_windows(pid):
        if cls == "#32770":
            dlg = hwnd
            break
    if not dlg:
        print("import: no #32770 dialog")
        return False
    edit = None
    for ch, cls, ctrl, _ in child_windows(dlg):
        if cls == "Edit" and ctrl == 1148:
            edit = ch
            break
    if not edit:
        print("import: filename edit 1148 not found")
        return False
    buf = ctypes.create_unicode_buffer(path)
    u.SendMessageW(edit, WM_SETTEXT, 0, ctypes.cast(buf, ctypes.c_void_p))
    time.sleep(0.2)
    button = None
    for ch, cls, ctrl, _ in child_windows(dlg):
        if cls == "Button" and ctrl == 1:
            button = ch
            break
    if button:
        u.SendMessageW(button, 0x00F5, 0, 0)  # BM_CLICK
    else:
        u.PostMessageW(dlg, WM_COMMAND, 1, 0)
    time.sleep(0.7)
    return True


def open_menu(pid, hwnd, kind):
    xs = {0: 150, 1: 188, 2: 226, 3: 262}
    post_click(hwnd, xs[kind], 20)
    time.sleep(0.8)
    menu = None
    for h, cls, _ in enum_top_windows(pid):
        if cls == "#32768":
            menu = h
            break
    print("menu:", "open" if menu else "not found")
    if menu:
        for _ in range(3):
            time.sleep(0.1)
            u.keybd_event(0x1B, 0, 0, 0)
            u.keybd_event(0x1B, 0, 2, 0)
            time.sleep(0.15)
            if not any(cls == "#32768" for _, cls, _ in enum_top_windows(pid)):
                break
        if any(cls == "#32768" for _, cls, _ in enum_top_windows(pid)):
            u.EndMenu()
        still = any(cls == "#32768" for _, cls, _ in enum_top_windows(pid))
        print("menu:", "closed" if not still else "still open")


def do_list(pid, hwnd):
    print("pid", pid, "main", hex(hwnd) if hwnd else None, "client", client_size(hwnd) if hwnd else None)
    for h, cls, title in enum_top_windows(pid):
        print("top", hex(h), cls, repr(title))
    if hwnd:
        for h, cls, ctrl, title in child_windows(hwnd):
            print(" child", hex(h), cls, ctrl, repr(title))


def tokenize_actions(text):
    actions, buf, quote = [], "", False
    for ch in text:
        if ch == '"':
            quote = not quote
            buf += ch
        elif ch == ";" and not quote:
            if buf.strip():
                actions.append(buf.strip())
            buf = ""
        else:
            buf += ch
    if buf.strip():
        actions.append(buf.strip())
    return actions


def split_tokens(action):
    return [m.group(1) if m.group(1) is not None else m.group(2)
            for m in re.finditer(r'"([^"]*)"|(\S+)', action)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pid", type=int)
    ap.add_argument("--exe", default=os.path.join(ROOT, "dist", "MediaPlayer.exe"))
    ap.add_argument("--arg")
    ap.add_argument("--launch", action="store_true")
    ap.add_argument("--actions", default="list")
    args = ap.parse_args()

    pid = args.pid
    launched = None
    if args.launch:
        cmd = [args.exe]
        if args.arg:
            cmd.append(args.arg)
        p = subprocess.Popen(cmd, cwd=ROOT)
        launched = p
        pid = p.pid
        time.sleep(1.0)
    if not pid:
        pid = find_pid_by_window()
    if not pid:
        print("no MediaPlayer window found")
        return 2

    hwnd = find_main(pid)
    print("pid", pid, "hwnd", hex(hwnd) if hwnd else None)

    for action in tokenize_actions(args.actions):
        t = split_tokens(action)
        if not t:
            continue
        op = t[0]
        if op == "wait":
            time.sleep(int(t[1]) / 1000.0)
        elif op in ("click", "dclick"):
            post_click(hwnd, int(t[1]), int(t[2]), op == "dclick")
            time.sleep(0.25)
        elif op == "wheel":
            post_wheel(hwnd, int(t[1]), int(t[2]), int(t[3]))
            time.sleep(0.25)
        elif op == "type":
            text = " ".join(t[1:])
            for ch in text:
                u.PostMessageW(hwnd, 0x0102, ord(ch), 0)
                time.sleep(0.03)
            time.sleep(0.2)
        elif op == "key":
            u.PostMessageW(hwnd, 0x0102, int(t[1], 0), 0)
            time.sleep(0.2)
        elif op == "shot":
            from PIL import ImageGrab
            path = t[1]
            if not os.path.isabs(path):
                path = os.path.join(ROOT, path)
            ImageGrab.grab(window=hwnd).save(path)
            print("shot", path)
        elif op == "screen":
            from PIL import ImageGrab
            path = t[1]
            if not os.path.isabs(path):
                path = os.path.join(ROOT, path)
            ImageGrab.grab().save(path)
            print("screen", path)
        elif op == "escape":
            u.keybd_event(0x1B, 0, 0, 0)
            u.keybd_event(0x1B, 0, 2, 0)
            time.sleep(0.2)
        elif op == "cmd":
            u.PostMessageW(hwnd, WM_COMMAND, int(t[1], 0), 0)
            time.sleep(0.3)
        elif op == "rawmsg":
            u.PostMessageW(hwnd, int(t[1], 0), int(t[2], 0), int(t[3], 0))
            time.sleep(0.3)
        elif op == "dialog":
            code = int(t[1], 0)
            dlg = None
            deadline = time.time() + 2.0
            while time.time() < deadline and dlg is None:
                for h, cls, _ in enum_top_windows(pid):
                    if cls == "#32770":
                        dlg = h
                        break
                if dlg is None:
                    time.sleep(0.1)
            if dlg:
                u.PostMessageW(dlg, WM_COMMAND, code, 0)
                time.sleep(0.4)
        elif op == "setdlg":
            ctrl_id = int(t[1], 0)
            text = " ".join(t[2:])
            dlg = None
            deadline = time.time() + 2.0
            while time.time() < deadline and dlg is None:
                for h, cls, _ in enum_top_windows(pid):
                    if cls == "#32770":
                        dlg = h
                        break
                if dlg is None:
                    time.sleep(0.1)
            if dlg:
                ctl = u.GetDlgItem(dlg, ctrl_id)
                if ctl:
                    buf = ctypes.create_unicode_buffer(text)
                    u.SendMessageW(ctl, WM_SETTEXT, 0, ctypes.cast(buf, ctypes.c_void_p))
                    time.sleep(0.1)
                else:
                    print(f"setdlg: control {ctrl_id} not found")
            else:
                print("setdlg: no dialog")
        elif op == "getdlg":
            ctrl_id = int(t[1], 0)
            dlg = None
            for h, cls, _ in enum_top_windows(pid):
                if cls == "#32770":
                    dlg = h
                    break
            if not dlg:
                print("getdlg: no dialog")
                continue
            ctl = u.GetDlgItem(dlg, ctrl_id)
            if not ctl:
                print(f"getdlg: control {ctrl_id} not found")
                continue
            buf = ctypes.create_unicode_buffer(16384)
            u.SendMessageW(ctl, 0x000D, 16384, ctypes.cast(buf, ctypes.c_void_p))
            print("dlgtext:", repr(buf.value))
        elif op == "tbm":
            ctrl_id = int(t[1], 0)
            pos = int(t[2], 0)
            dlg = None
            deadline = time.time() + 2.0
            while time.time() < deadline and dlg is None:
                for h, cls, _ in enum_top_windows(pid):
                    if cls == "#32770":
                        dlg = h
                        break
                if dlg is None:
                    time.sleep(0.1)
            if not dlg:
                print("tbm: no dialog")
            else:
                ctl = u.GetDlgItem(dlg, ctrl_id)
                if not ctl:
                    print(f"tbm: control {ctrl_id} not found")
                else:
                    u.SendMessageW(ctl, 0x0405, 1, pos)
                    u.SendMessageW(dlg, 0x0114, 0, 0)
                    time.sleep(0.15)
        elif op == "filedlg":
            path = t[1]
            if not os.path.isabs(path):
                path = os.path.join(ROOT, path)
            import_dialog(pid, path)
        elif op == "drop":
            path = t[1]
            if not os.path.isabs(path):
                path = os.path.join(ROOT, path)
            data = path.encode("utf-16-le") + b"\x00\x00\x00\x00"
            header = struct.pack("<IiiII", 20, 0, 0, 0, 1)
            size = 20 + len(data)
            hmem = k.GlobalAlloc(0x42, size)
            ptr = k.GlobalLock(hmem)
            ctypes.memmove(ptr, header, 20)
            ctypes.memmove(ptr + 20, data, len(data))
            k.GlobalUnlock(hmem)
            u.PostMessageW(hwnd, 0x0233, hmem, 0)
            time.sleep(0.8)
        elif op == "appcommand":
            code = int(t[1], 0)
            u.PostMessageW(hwnd, 0x0319, 0, code << 16)
            time.sleep(0.3)
        elif op == "hotkey":
            u.PostMessageW(hwnd, 0x0312, int(t[1], 0), 0)
            time.sleep(0.3)
        elif op == "vk":
            code = int(t[1], 0)
            count = int(t[2], 0) if len(t) > 2 else 1
            for _ in range(count):
                u.PostMessageW(hwnd, WM_KEYDOWN, code, 0x000F0001)
            u.PostMessageW(hwnd, WM_KEYUP, code, 0xC00F0001)
            time.sleep(0.3)
        elif op == "paste":
            u.PostMessageW(hwnd, WM_PASTE, 0, 0)
            time.sleep(0.3)
        elif op == "ctrlv":
            u.SetForegroundWindow(hwnd)
            time.sleep(0.2)
            u.keybd_event(0x11, 0, 0, 0)
            u.keybd_event(0x56, 0, 0, 0)
            u.keybd_event(0x56, 0, 2, 0)
            u.keybd_event(0x11, 0, 2, 0)
            time.sleep(0.4)
        elif op == "focus":
            u.SetForegroundWindow(hwnd)
            time.sleep(0.2)
        elif op == "state":
            state_path = os.path.join(os.path.dirname(os.path.abspath(args.exe)), "state.bin")
            # 不批量删除状态文件，等待程序覆盖写出新时间戳
            before = os.stat(state_path).st_mtime_ns if os.path.exists(state_path) else -1
            u.PostMessageW(hwnd, WM_COMMAND, 0x1F00, 0)
            deadline = time.monotonic() + 2.5
            data = None
            while time.monotonic() < deadline:
                try:
                    if os.stat(state_path).st_mtime_ns > before:
                        data = open(state_path, "rb").read()
                        break
                except FileNotFoundError:
                    pass
                time.sleep(0.02)
            if data is None:
                print("state: no dump")
                continue
            vals = struct.unpack_from("<32I", data, 0)
            names = ["magic","ver","view","view_count","current","selected","playing",
                     "pos_tenths","track_count","repeat","theme","hotkeys","seek",
                     "remember","resume","search_len","search_active","panel_tab",
                     "scroll","sort","muted","right_hidden","sidebar_hidden",
                     "last_track","last_pos","right_w","center_w","player_y",
                     "volume","lrc_count","lrc_custom","tray"]
            search = data[128:].decode("utf-16-le", "ignore").split("\x00", 1)[0]
            extra = struct.unpack_from("<46I", data, 256) if len(data) >= 440 else (0,) * 46
            prompt = data[512:].decode("utf-16-le", "ignore").split("\x00", 1)[0] if len(data) > 512 else ""
            track_path = data[1536:].decode("utf-16-le", "ignore").split("\x00", 1)[0] if len(data) > 1536 else ""
            print("state " + " ".join(f"{n}={v}" for n, v in zip(names, vals))
                  + f" queue={extra[0]} order_desc={extra[1]} playlists={extra[2]} speed={extra[3]} ab_a={extra[4]} ab_b={extra[5]} ab_track={extra[6]} eq={extra[7]} fx_ok={extra[8]} fx_handle={extra[9]} col_artist={extra[10]} col_album={extra[11]} col_duration={extra[12]} col_format={extra[13]} center_x={extra[14]} hist_count={extra[15]} ui_scale={extra[16]} density={extra[17]} row_h={extra[18]} row_pad={extra[19]} set_mask={extra[20]} set_head_mask={extra[21]} fade_enabled={extra[22]} fade_active={extra[23]} fade_target={extra[24]} fade_vol={extra[25]} fade_pending={extra[26]} desktop_lyrics={extra[27]} smtc={extra[28]} smtc_buttons={extra[29]} smtc_last_button={extra[30]} smtc_button_count={extra[31]} last_hotkey={extra[32]} hotkey_count={extra[33]} last_appcmd={extra[34]} appcmd_count={extra[35]} last_media_cmd={extra[36]} media_cmd_count={extra[37]} dpi={extra[38]} saved_dpi={extra[39]} phys_w={extra[40]} phys_h={extra[41]} multi={extra[42]} multi_count={extra[43]} stream_tempo={extra[44]} stream_base_freq={extra[45]} cover_ok={struct.unpack_from('<I', data, 440)[0] if len(data) >= 444 else 0} file_missing={struct.unpack_from('<I', data, 444)[0] if len(data) >= 448 else 0} file_unavail={struct.unpack_from('<I', data, 448)[0] if len(data) >= 452 else 0} search={search!r} prompt={prompt!r} track_path={track_path!r}")
        elif op == "drag":
            x1, y1, x2, y2 = map(int, t[1:5])
            lp1 = ((y1 & 0xFFFF) << 16) | (x1 & 0xFFFF)
            lp2 = ((y2 & 0xFFFF) << 16) | (x2 & 0xFFFF)
            u.PostMessageW(hwnd, WM_LBUTTONDOWN, 1, lp1)
            time.sleep(0.15)
            u.PostMessageW(hwnd, WM_MOUSEMOVE, 1, lp2)
            time.sleep(0.15)
            u.PostMessageW(hwnd, WM_LBUTTONUP, 0, lp2)
            time.sleep(0.25)
        elif op == "resize":
            u.SetWindowPos(hwnd, 0, 0, 0, int(t[1]), int(t[2]), 0x0002 | 0x0004)
            time.sleep(0.3)
        elif op == "close":
            u.PostMessageW(hwnd, WM_CLOSE, 0, 0)
            time.sleep(0.4)
        elif op == "import":
            # toolbar 导入 now opens a menu; invoke the file dialog command directly
            u.PostMessageW(hwnd, WM_COMMAND, 0x1201, 0)
            time.sleep(0.9)
            paths = t[1:]
            if len(paths) == 1:
                dialog_text = paths[0]
            else:
                dialog_text = " ".join(f'"{p}"' for p in paths)
            ok = import_dialog(pid, dialog_text)
            print("import", "ok" if ok else "failed")
        elif op == "menu":
            open_menu(pid, hwnd, int(t[1]))
        elif op == "list":
            do_list(pid, hwnd)
        elif op == "listdlg":
            dlg = None
            for h, cls, title in enum_top_windows(pid):
                if cls == "#32770":
                    dlg = h
                    break
            if not dlg:
                print("listdlg: no dialog")
                continue
            print("dialog", hex(dlg))
            for ch, cls, ctrl, title in child_windows(dlg):
                print(" child", hex(ch), cls, ctrl, repr(title))
        else:
            print("unknown action", op)
    if launched is not None:
        print("launched process exit:", launched.poll())
    return 0


if __name__ == "__main__":
    sys.exit(main())
