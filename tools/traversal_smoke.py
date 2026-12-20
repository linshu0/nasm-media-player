#!/usr/bin/env python3
"""Reusable, isolated black-box traversal smoke tests for NASM Media Player.

Only Python's standard library is required. Pillow is optional: when available
it is used (through the sibling ui_probe.py) for screenshots and a small
untagged-title visual check.

Examples (run with the Python interpreter that has Pillow if screenshots are
wanted; the bundled DSH Python worked in this project):

  python tools/traversal_smoke.py --source path/to/r3.zip --work D:/tmp/run-001
  python tools/traversal_smoke.py --source r3.zip --work D:/tmp/run-par --jobs 4
  python tools/traversal_smoke.py --source path/to/extracted-r3 --work D:/tmp/run-002 --cases empty,title
  python tools/traversal_smoke.py --source r3.zip --work D:/tmp/run-003 --cases list256 --timeout 120

Safety: the source ZIP/directory is NEVER launched or modified. Every case
gets a fresh copy under --work, containing only runtime files copied from the
trusted package. Runtime .dat files in an extracted source directory are
ignored. No network, system configuration or security-software changes.
All tests still visibly launch the GUI on the current desktop; use a suitable
Windows x64 desktop session. Prefer a clean --work path and keep it as evidence.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import ctypes
import hashlib
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import traceback
import wave
import zipfile
from datetime import datetime
from pathlib import Path

SCRIPT_VERSION = "1.1"
SCRIPT_DIR = Path(__file__).resolve().parent
UI_PROBE_SRC = SCRIPT_DIR / "ui_probe.py"
EXPECTED_R3_EXE_SHA256 = "436bb654bdb1493e298e05195a052cbed14cd1bef8aac5b21ae77cd314c1dab0"
RUNTIME_FILES = [
    "MediaPlayer.exe", "bass.dll", "bassflac.dll", "bass_aac.dll", "bass_fx.dll",
    "assets/fonts/HarmonyOS_Sans_SC_Regular.ttf",
    "assets/fonts/HarmonyOS_Sans_SC_Medium.ttf",
    "assets/fonts/HarmonyOS_Sans_SC_Bold.ttf",
]
CASE_IDS = ["empty", "title", "import_play", "list256", "corrupt_identity"]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write_json(path: Path, value) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def write_wav(path: Path, seconds: float, rate: int = 22050) -> None:
    """Create a small valid synthetic mono PCM16 WAV full of silence."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(1000 if seconds <= 0.2 else rate)
        frames = int(w.getframerate() * seconds)
        w.writeframes(b"\x00\x00" * frames)


def write_library(run_dir: Path, media_paths: list[Path]) -> Path:
    """Write a BOM+UTF-16LE+CRLF library.dat in the sandbox dist only."""
    lib = run_dir / "dist" / "library.dat"
    payload = "\r\n".join(str(p) for p in media_paths) + "\r\n"
    lib.write_bytes(b"\xff\xfe" + payload.encode("utf-16-le"))
    return lib


# ---------------------------------------------------------------------------
# Windows-only cleanup: terminate only processes whose image is inside this run.
# ---------------------------------------------------------------------------
def terminate_processes_in(run_dir: Path) -> list[int]:
    if os.name != "nt":
        return []
    try:
        from ctypes import wintypes
        TH32CS_SNAPPROCESS = 0x00000002
        PROCESS_TERMINATE = 0x0001
        PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
        INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value

        class PROCESSENTRY32W(ctypes.Structure):
            _fields_ = [
                ("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD),
                ("th32ProcessID", wintypes.DWORD), ("th32DefaultHeapID", ctypes.c_void_p),
                ("th32ModuleID", wintypes.DWORD), ("cntThreads", wintypes.DWORD),
                ("th32ParentProcessID", wintypes.DWORD), ("pcPriClassBase", ctypes.c_long),
                ("dwFlags", wintypes.DWORD), ("szExeFile", wintypes.WCHAR * 260),
            ]
        k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
        k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
        k.Process32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
        k.Process32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
        k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        k.OpenProcess.restype = ctypes.c_void_p
        k.QueryFullProcessImageNameW.argtypes = [ctypes.c_void_p, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
        k.TerminateProcess.argtypes = [ctypes.c_void_p, wintypes.UINT]
        k.CloseHandle.argtypes = [ctypes.c_void_p]
        snap = k.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
        if not snap or snap == INVALID_HANDLE_VALUE:
            return []
        prefix = os.path.normcase(str(run_dir.resolve())) + os.sep
        killed = []
        pe = PROCESSENTRY32W()
        pe.dwSize = ctypes.sizeof(PROCESSENTRY32W)
        ok = k.Process32FirstW(snap, ctypes.byref(pe))
        while ok:
            if pe.th32ProcessID not in (0, os.getpid()):
                h = k.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, False, pe.th32ProcessID)
                if h:
                    try:
                        buf = ctypes.create_unicode_buffer(32768)
                        size = wintypes.DWORD(len(buf))
                        if k.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(size)):
                            image = os.path.normcase(os.path.abspath(buf.value))
                            if image.startswith(prefix):
                                if k.TerminateProcess(h, 1):
                                    killed.append(int(pe.th32ProcessID))
                    finally:
                        k.CloseHandle(h)
            ok = k.Process32NextW(snap, ctypes.byref(pe))
        k.CloseHandle(snap)
        return killed
    except Exception:
        return []


class Harness:
    def __init__(self, source: Path, work: Path, expected_exe_sha256: str | None, timeout: int, screenshots: bool):
        self.source = source.resolve()
        self.work = work.resolve()
        self.timeout = timeout
        self.jobs = 1
        self.screenshots = screenshots and importlib.util.find_spec("PIL") is not None
        self.pillow = importlib.util.find_spec("PIL") is not None
        self.expected = expected_exe_sha256.lower() if expected_exe_sha256 else None
        self.payload = self.work / "_runtime_payload"
        self.cases_dir = self.work / "cases"
        self.runtime_info = {}

    def prepare(self):
        if not UI_PROBE_SRC.is_file():
            raise RuntimeError(f"missing sibling helper {UI_PROBE_SRC}")
        if os.name != "nt":
            raise RuntimeError("Windows x64 desktop is required")
        if self.work.exists():
            raise RuntimeError(f"--work must be a new non-existing directory (will not overwrite): {self.work}")
        if self.source.is_dir() and (self.work == self.source or self.source in self.work.parents):
            raise RuntimeError("--work must be outside the source directory; never write the snapshot in place")
        self.work.mkdir(parents=True)
        self.payload.mkdir()
        self.cases_dir.mkdir()
        if self.source.is_file() and zipfile.is_zipfile(self.source):
            self._prepare_zip()
        elif self.source.is_dir():
            self._prepare_dir()
        else:
            raise RuntimeError("--source must be a .zip or an extracted runtime directory")
        missing = [rel for rel in RUNTIME_FILES if not (self.payload / rel).is_file()]
        if missing:
            raise RuntimeError(f"runtime payload missing files: {missing}")
        exe = self.payload / "MediaPlayer.exe"
        h = sha256_file(exe)
        if self.expected and h != self.expected:
            raise RuntimeError(f"EXE hash mismatch: expected {self.expected}, got {h}")
        self.runtime_info.update({
            "payload_sha256": {rel: sha256_file(self.payload / rel) for rel in RUNTIME_FILES},
            "exe_bytes": exe.stat().st_size,
            "exe_sha256": h,
        })

    def _prepare_zip(self):
        sidecar = Path(str(self.source) + ".sha256")
        zsha = sha256_file(self.source)
        self.runtime_info.update({"source_kind": "zip", "source_name": self.source.name, "source_bytes": self.source.stat().st_size, "source_sha256": zsha})
        if sidecar.exists():
            want = sidecar.read_text(encoding="utf-8-sig").strip().split()[0].lower()
            if want != zsha:
                raise RuntimeError(f"source ZIP checksum mismatch: sidecar {want}, actual {zsha}")
            self.runtime_info["sidecar_checksum_verified"] = True
        else:
            self.runtime_info["sidecar_checksum_verified"] = False
        with zipfile.ZipFile(self.source) as z:
            bad = z.testzip()
            if bad:
                raise RuntimeError(f"corrupt ZIP entry: {bad}")
            names = z.namelist()
            for rel in RUNTIME_FILES:
                candidates = [n for n in names if n.replace("\\", "/").endswith("/" + rel) or n.replace("\\", "/") == rel]
                if len(candidates) != 1:
                    raise RuntimeError(f"ZIP must contain exactly one runtime member {rel}; found {candidates}")
                data = z.read(candidates[0])
                dst = self.payload / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                dst.write_bytes(data)
            # Optional integrity listing inside richer development packages.
            sums = [n for n in names if n.replace("\\", "/").endswith("/SHA256SUMS.txt")]
            if len(sums) == 1:
                top = sums[0].rsplit("/", 1)[0] + "/"
                verified = 0
                for line in z.read(sums[0]).decode("utf-8", "replace").splitlines():
                    parts = line.split("  ", 1)
                    if len(parts) != 2:
                        continue
                    h, member = parts
                    if member in names:
                        if sha256_bytes(z.read(member)).lower() != h.lower():
                            raise RuntimeError(f"internal SHA256SUMS mismatch: {member}")
                        verified += 1
                self.runtime_info["internal_sha256_verified"] = verified
        self.runtime_info["zip_entries"] = len(names)
        if len(names) != 8 and len(names) != 15:
            # Accepted known layouts only; other future layouts can still run after review.
            self.runtime_info["zip_entry_count_note"] = "non-r3/minimal-known layout; runtime files still validated"

    def _prepare_dir(self):
        root = self.source
        if not (root / "MediaPlayer.exe").is_file():
            children = [p for p in root.iterdir() if p.is_dir() and (p / "MediaPlayer.exe").is_file()]
            if len(children) == 1:
                root = children[0]
            else:
                raise RuntimeError("--source directory does not contain MediaPlayer.exe")
        out = {"source_kind": "directory", "source_name": root.name, "ignored_data_files": []}
        for p in sorted(root.glob("*.dat")):
            out["ignored_data_files"].append(p.name)
        for rel in RUNTIME_FILES:
            src = root / rel
            if not src.is_file():
                continue
            dst = self.payload / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
        self.runtime_info.update(out)

    def fresh_run(self, case_id: str):
        run = self.cases_dir / case_id
        if run.exists():
            raise RuntimeError(f"case dir already exists: {run}")
        shutil.copytree(self.payload, run / "dist")
        (run / "tools").mkdir(parents=True)
        (run / "media").mkdir()
        (run / "evidence").mkdir()
        shutil.copy2(UI_PROBE_SRC, run / "tools" / "ui_probe.py")
        return run

    def drive(self, run: Path, actions: str, label: str, timeout: int | None = None):
        probe = run / "tools" / "ui_probe.py"
        cmd = [sys.executable, str(probe), "--launch", "--exe", str(run / "dist" / "MediaPlayer.exe"), "--actions", actions]
        env = os.environ.copy()
        env["PYTHONIOENCODING"] = "utf-8"
        env["PYTHONUTF8"] = "1"
        started = time.monotonic()
        status = {"label": label, "command_log": f"evidence/{label}.log", "states": [], "shots": [], "exit": None,
                  "returncode": None, "timed_out": False, "leftover_pids": [], "error": None}
        timed_out = False
        try:
            cp = subprocess.run(cmd, cwd=str(run), env=env, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=timeout or self.timeout, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            out, err, rc = cp.stdout, cp.stderr, cp.returncode
        except subprocess.TimeoutExpired as e:
            timed_out = True
            out = (e.stdout or "") if isinstance(e.stdout, str) else (e.stdout or b"").decode("utf-8", "replace")
            err = (e.stderr or "") if isinstance(e.stderr, str) else (e.stderr or b"").decode("utf-8", "replace")
            rc = None
        status["timed_out"] = timed_out
        status["returncode"] = rc
        status["elapsed_s"] = round(time.monotonic() - started, 2)
        status["leftover_pids"] = terminate_processes_in(run)
        text = out + ("\n--- STDERR ---\n" + err if err else "")
        log = run / status["command_log"]
        log.write_text(f"# {label}\n# exit={rc} timeout={timed_out}\n{text}\n", encoding="utf-8")
        for line in out.splitlines():
            if line.startswith("state "):
                status["states"].append({m.group(1): int(m.group(2)) for m in re.finditer(r"(?<![\w])([a-z_]+)=(-?\d+)", line)})
            elif line.startswith("shot "):
                status["shots"].append(line[5:].strip())
            m = re.search(r"launched process exit:\s*(\S+)", line)
            if m:
                try:
                    status["exit"] = int(m.group(1))
                except ValueError:
                    status["exit"] = m.group(1)
        return status

    def close_clean(self, run: Path, statuses: list[dict]):
        # any leftover after timeout is already terminated in drive()
        return not any(s["leftover_pids"] for s in statuses)

    def run_cases(self, selected: list[str]):
        def run_one(cid: str):
            started = time.monotonic()
            case = {"id": cid, "status": "FAIL", "checks": [], "details": {}, "evidence_dir": ""}
            try:
                if cid == "empty":
                    case = self._case_empty()
                elif cid == "title":
                    case = self._case_title()
                elif cid == "import_play":
                    case = self._case_import_play()
                elif cid == "list256":
                    case = self._case_list256()
                elif cid == "corrupt_identity":
                    case = self._case_corrupt_identity()
                else:
                    case["status"] = "NOT_RUN"
                    case["checks"].append({"ok": False, "detail": f"unknown case {cid}"})
            except Exception as e:
                case["error"] = f"{type(e).__name__}: {e}"
                case["traceback_tail"] = traceback.format_exc()[-2500:]
                case["status"] = "ERROR"
            case["elapsed_s"] = round(time.monotonic() - started, 2)
            print(f"[{case['status']}] {cid} ({case['elapsed_s']}s)")
            return case
        if self.jobs <= 1:
            return [run_one(cid) for cid in selected]
        with concurrent.futures.ThreadPoolExecutor(max_workers=min(self.jobs, len(selected))) as pool:
            futures = [pool.submit(run_one, cid) for cid in selected]
            return [f.result() for f in futures]

    # ------------------------------------------------------------------ cases
    def _case_empty(self):
        run = self.fresh_run("EMPTY")
        shot = "shot evidence/01-empty.png; " if self.screenshots else ""
        # Cancel via the process's own #32770 dialog. Do not use global Esc:
        # it could go to a different concurrently-running sandbox instance.
        actions = f"wait 2300; state; {shot}click 756 244; wait 1500; list; dialog 2; wait 700; state; cmd 0x1202; wait 1500"
        res = self.drive(run, actions, "probe", timeout=max(self.timeout, 30))
        log = (run / "evidence/probe.log").read_text(encoding="utf-8", errors="replace")
        states = res["states"]
        checks = [
            {"ok": res["returncode"] == 0 and not res["timed_out"], "detail": f"ui_probe returncode={res['returncode']} timed_out={res['timed_out']}"},
            {"ok": res["exit"] == 0 and not res["leftover_pids"], "detail": f"app exit={res['exit']} leftover_pids={res['leftover_pids']}"},
            {"ok": len(states) >= 2, "detail": f"state samples={len(states)}"},
        ]
        if len(states) >= 2:
            s0, s1 = states[0], states[-1]
            checks += [
                {"ok": s0.get("magic") == 1413567571 and s0.get("view_count") == 0 and s0.get("track_count") == 0 and s0.get("playing") == 0, "detail": f"initial view_count={s0.get('view_count')} track_count={s0.get('track_count')} playing={s0.get('playing')}"},
                {"ok": "#32770" in log, "detail": "native folder picker #32770 appeared after clicking Import Folder"},
                {"ok": s1.get("view_count") == 0 and s1.get("track_count") == 0 and s1.get("playing") == 0, "detail": f"after cancel view_count={s1.get('view_count')} playing={s1.get('playing')}"},
            ]
        return self._finish("EMPTY", run, checks, {"states": states, "exit": res["exit"]})

    def _case_title(self):
        if not self.pillow:
            return {"id": "TITLE", "status": "NOT_RUN", "checks": [{"ok": False, "detail": "Pillow unavailable; visual title verification not run"}], "details": {}, "evidence_dir": ""}
        run = self.fresh_run("TITLE")
        wav = run / "media" / "风息的离别诗.wav"
        write_wav(wav, 2.0)
        write_library(run, [wav])
        actions = "wait 2500; state; shot evidence/fallback-title.png; cmd 0x1202; wait 1500"
        res = self.drive(run, actions, "probe")
        checks = [
            {"ok": res["returncode"] == 0 and res["exit"] == 0 and not res["leftover_pids"], "detail": f"probe rc={res['returncode']} app exit={res['exit']} leftover={res['leftover_pids']}"},
        ]
        dark = None
        if res["states"]:
            s = res["states"][-1]
            checks.append({"ok": s.get("track_count") == 1 and s.get("view_count") == 1, "detail": f"track_count={s.get('track_count')} view_count={s.get('view_count')}"})
        img_path = run / "evidence" / "fallback-title.png"
        if img_path.exists():
            from PIL import Image
            im = Image.open(img_path).convert("RGB")
            if im.size == (1440, 900):
                # Default r3 compact row: icon ends near x325; title begins near x335.
                crop = im.crop((335, 126, 540, 156))
                # Pillow >= 12 renamed getdata; support both old/new APIs.
                pix = list(crop.get_flattened_data()) if hasattr(crop, "get_flattened_data") else list(crop.getdata())
                lum = [0.2126 * r + 0.7152 * g + 0.0722 * b for r, g, b in pix]
                med = sorted(lum)[len(lum) // 2]
                dark = sum(abs(x - med) > 35 for x in lum)
                checks.append({"ok": dark > 80, "detail": f"untagged filename fallback visible: contrasting title pixels={dark} (threshold>80), median_lum={med:.1f}"})
            else:
                checks.append({"ok": False, "detail": f"unexpected screenshot size {im.size}; expected 1440x900 default-client layout for pixel check"})
        else:
            checks.append({"ok": False, "detail": "fallback-title.png missing"})
        return self._finish("TITLE", run, checks, {"states": res["states"], "title_contrast_pixels": dark, "screenshot": "evidence/fallback-title.png"})

    def _case_import_play(self):
        run = self.fresh_run("IMPORT_PLAY")
        wav = run / "media" / "导入播放测试.wav"
        write_wav(wav, 8.0)
        shot1 = "shot evidence/import-playing.png; " if self.screenshots else ""
        shot2 = "shot evidence/import-paused.png; " if self.screenshots else ""
        actions = (f'wait 2400; state; import "{wav}"; wait 1700; state; {shot1}wait 1800; state; '
                   f'click 722 860; wait 1400; state; {shot2}cmd 0x1202; wait 1500')
        res = self.drive(run, actions, "probe", timeout=max(self.timeout, 35))
        st = res["states"]
        checks = [
            {"ok": res["returncode"] == 0 and not res["timed_out"], "detail": f"ui_probe rc={res['returncode']} timed_out={res['timed_out']}"},
            {"ok": res["exit"] == 0 and not res["leftover_pids"], "detail": f"app exit={res['exit']} leftover={res['leftover_pids']}"},
        ]
        if len(st) >= 4:
            s0, s1, s2, s3 = st[0], st[1], st[2], st[-1]
            checks += [
                {"ok": s0.get("track_count") == 0 and s1.get("track_count") == 1 and s1.get("view_count") == 1, "detail": f"track_count before={s0.get('track_count')} afterImport={s1.get('track_count')} view_count={s1.get('view_count')}"},
                {"ok": s1.get("playing") == 1 and s1.get("pos_tenths", 0) > 0, "detail": f"after import playing={s1.get('playing')} pos_tenths={s1.get('pos_tenths')}"},
                {"ok": s2.get("playing") == 1 and s2.get("pos_tenths", 0) > s1.get("pos_tenths", 0), "detail": f"playback progress {s1.get('pos_tenths')} -> {s2.get('pos_tenths')} tenths, playing={s2.get('playing')}"},
                {"ok": s3.get("playing") == 0, "detail": f"after pause playing={s3.get('playing')} pos_tenths={s3.get('pos_tenths')}"},
            ]
            paused_pos = s3.get("pos_tenths", 0)
        else:
            paused_pos = None
            checks.append({"ok": False, "detail": f"expected >=4 state samples, got {len(st)}"})
        # Relaunch same sandbox and verify persisted track and position.
        res2 = self.drive(run, "wait 2400; state; cmd 0x1202; wait 1500", "probe-restart", timeout=max(self.timeout, 25))
        st2 = res2["states"]
        checks += [{"ok": res2["returncode"] == 0 and res2["exit"] == 0 and not res2["leftover_pids"], "detail": f"restart probe rc={res2['returncode']} app exit={res2['exit']} leftover={res2['leftover_pids']}"}]
        if st2 and paused_pos is not None:
            s = st2[-1]
            checks.append({"ok": s.get("track_count") == 1 and s.get("playing") == 0 and abs(s.get("pos_tenths", -999) - paused_pos) <= 2, "detail": f"restart track_count={s.get('track_count')} playing={s.get('playing')} pos_tenths={s.get('pos_tenths')} paused_pos={paused_pos}"})
        else:
            checks.append({"ok": False, "detail": "no restart state sample"})
        return self._finish("IMPORT_PLAY", run, checks, {"states": st, "restart_states": st2, "paused_pos_tenths": paused_pos})

    def _case_list256(self):
        run = self.fresh_run("LIST256")
        paths = []
        for i in range(256):
            p = run / "media" / f"曲目_{i+1:03d}.wav"
            write_wav(p, 0.12)
            paths.append(p)
        write_library(run, paths)
        shot_mid = "shot evidence/list256-mid.png; " if self.screenshots else ""
        shot_bot = "shot evidence/list256-bottom.png; " if self.screenshots else ""
        wheels_mid = "; ".join(["wheel 620 420 -120"] * 33)
        wheels_rest = "; ".join(["wheel 620 420 -120"] * 58)
        actions = (f"wait 4500; state; {wheels_mid}; wait 500; state; {shot_mid}{wheels_rest}; wait 500; state; "
                   f"wheel 620 420 -120; wait 200; wheel 620 420 -120; wait 500; state; {shot_bot}click 620 151; wait 700; state; cmd 0x1202; wait 1500")
        res = self.drive(run, actions, "probe", timeout=max(self.timeout, 85))
        st = res["states"]
        checks = [
            {"ok": res["returncode"] == 0 and not res["timed_out"], "detail": f"ui_probe rc={res['returncode']} timed_out={res['timed_out']}"},
            {"ok": res["exit"] == 0 and not res["leftover_pids"], "detail": f"app exit={res['exit']} leftover={res['leftover_pids']}"},
            {"ok": len(st) >= 5, "detail": f"state samples={len(st)}"},
        ]
        if len(st) >= 5:
            s0, mid, bot, extra, clicked = st[0], st[1], st[2], st[3], st[4]
            checks += [
                {"ok": s0.get("view_count") == 256 and s0.get("track_count") == 256 and s0.get("scroll") == 0, "detail": f"initial view_count={s0.get('view_count')} track_count={s0.get('track_count')} scroll={s0.get('scroll')}"},
                {"ok": 0 < mid.get("scroll", 0) < bot.get("scroll", 0), "detail": f"scroll after33 wheels={mid.get('scroll')} after91 wheels={bot.get('scroll')}"},
                {"ok": bot.get("scroll") == extra.get("scroll") and bot.get("scroll", 0) > 0, "detail": f"bottom stable: after91={bot.get('scroll')} after extra wheels={extra.get('scroll')}"},
                {"ok": clicked.get("selected") == bot.get("scroll") and clicked.get("view_count") == 256, "detail": f"clicked bottom first row selected={clicked.get('selected')} expected scroll={bot.get('scroll')} view_count={clicked.get('view_count')}"},
            ]
        return self._finish("LIST256", run, checks, {"states": st})

    def _case_corrupt_identity(self):
        """Regression for third-party PER-03 usability observation.

        A damaged identity ledger must be preserved and writes to it skipped,
        but it must not block normal legacy DAT persistence/startup. After the
        old-library fallback the two synthetic tracks must be visible at once,
        with no save-failure modal and a clean exit.
        """
        run = self.fresh_run("CORRUPT_IDENTITY")
        paths = []
        for i in (1, 2):
            p = run / "media" / f"idcor_{i}.wav"
            write_wav(p, 2.0)
            paths.append(p)
        write_library(run, paths)
        first = self.drive(run, "wait 2500; state; cmd 0x1202; wait 1500", "probe-healthy")
        checks = [
            {"ok": first["returncode"] == 0 and first["exit"] == 0 and not first["leftover_pids"], "detail": f"healthy setup rc={first['returncode']} exit={first['exit']} leftover={first['leftover_pids']}"},
        ]
        if first["states"]:
            s = first["states"][-1]
            checks.append({"ok": s.get("view_count") == 2 and s.get("track_count") == 2, "detail": f"healthy view_count={s.get('view_count')} track_count={s.get('track_count')}"})
        ledger = run / "dist" / "track_ids_v1.dat"
        if not ledger.is_file():
            checks.append({"ok": False, "detail": "track_ids_v1.dat was not generated; cannot inject damage"})
            return self._finish("CORRUPT_IDENTITY", run, checks, {"states": first["states"]})
        raw = bytearray(ledger.read_bytes())
        raw[40] ^= 0xFF  # header checksum byte (same fault location as external PER-03)
        ledger.write_bytes(raw)
        corrupt_hash = sha256_file(ledger)
        shot = "shot evidence/corrupt-identity.png; " if self.screenshots else ""
        second = self.drive(run, f"wait 3000; list; state; {shot}cmd 0x1202; wait 1800", "probe-corrupt", timeout=max(self.timeout, 35))
        log = (run / "evidence/probe-corrupt.log").read_text(encoding="utf-8", errors="replace")
        st = second["states"]
        checks += [
            {"ok": second["returncode"] == 0 and not second["timed_out"], "detail": f"corrupt probe rc={second['returncode']} timed_out={second['timed_out']}"},
            {"ok": second["exit"] == 0 and not second["leftover_pids"], "detail": f"corrupt app exit={second['exit']} leftover={second['leftover_pids']}"},
            {"ok": len(st) >= 1, "detail": f"corrupt state samples={len(st)}"},
            {"ok": "#32770" not in log, "detail": "no save-failure/message dialog #32770 during corrupted-identity startup"},
        ]
        if st:
            s = st[-1]
            checks += [
                {"ok": s.get("track_count") == 2 and s.get("view_count") == 2, "detail": f"legacy library visible immediately: view_count={s.get('view_count')} track_count={s.get('track_count')}"},
                {"ok": s.get("playing") == 0, "detail": f"playing={s.get('playing')} (load only, no false playback)"},
            ]
        after_hash = sha256_file(ledger)
        checks.append({"ok": after_hash == corrupt_hash, "detail": f"damaged identity ledger preserved untouched: {after_hash == corrupt_hash}; sha256={after_hash}"})
        return self._finish("CORRUPT_IDENTITY", run, checks, {"healthy_states": first["states"], "corrupt_states": st, "corrupted_ledger_sha256": corrupt_hash})

    @staticmethod
    def _finish(cid: str, run: Path, checks: list[dict], details: dict):
        ok = all(c.get("ok") for c in checks) and len(checks) > 0
        return {"id": cid, "status": "PASS" if ok else "FAIL", "checks": checks, "details": details,
                "evidence_dir": str(run / "evidence")}


def write_reports(work: Path, harness: Harness, results: list[dict], started_at: str, duration: float) -> str:
    passed = sum(r["status"] == "PASS" for r in results)
    failed = sum(r["status"] == "FAIL" for r in results)
    not_run = sum(r["status"] in ("NOT_RUN", "ERROR") for r in results)
    overall = "PASS" if failed == 0 and not_run == 0 else ("FAIL" if failed else "PARTIAL")
    env = {
        "platform": sys.platform,
        "python": sys.version.split()[0],
        "pillow_available": harness is not None and getattr(harness, "pillow", False),
        "screenshots_enabled": harness is not None and getattr(harness, "screenshots", False),
    }
    payload = {
        "schema": "nasm-media-player-traversal-smoke/1.0",
        "script_version": SCRIPT_VERSION,
        "started_local": started_at,
        "duration_s": round(duration, 2),
        "environment": env,
        "source": harness.runtime_info if harness else {},
        "cases_requested": CASE_IDS,
        "summary": {"status": overall, "passed": passed, "failed": failed, "not_run_or_error": not_run, "total": len(results)},
        "results": results,
        "manual_only_remaining": [
            "Windows 10 VM matrix WIN10_VM_TEST_MATRIX.md (NOT_RUN without VM)",
            "drag-and-drop, multi-monitor/DPI, tray/SMTC, all dialog confirm/cancel paths",
            "metadata/lyrics editors, playlist rename/cover/move, EQ/speed/volume/fade listening and stress",
            "corrupt/future/read-only DAT, missing BASS/plugins, permission/very-long-path fault injection",
        ],
        "safety_note": "Only fresh sandbox copies under --work were launched. Source was never modified. Runtime .dat in extracted source directories were intentionally ignored by the runtime whitelist.",
    }
    write_json(work / "report.json", payload)
    lines = [
        "# NASM Media Player 自动遍历测试报告", "",
        f"- 脚本版本：{SCRIPT_VERSION}；开始：{started_at}；耗时：{duration:.1f}s",
        f"- 环境：{json.dumps(env, ensure_ascii=False)}",
        f"- 源类型：{harness.runtime_info.get('source_kind') if harness else 'N/A'}；源名称：{harness.runtime_info.get('source_name') if harness else 'N/A'}",
        f"- EXE SHA-256：`{harness.runtime_info.get('exe_sha256') if harness else 'N/A'}`（{harness.runtime_info.get('exe_bytes') if harness else 'N/A'}字节）",
        f"- 总体判定：**{overall}**（PASS={passed}，FAIL={failed}，NOT_RUN/ERROR={not_run}，总 {len(results)}）", "",
    ]
    if harness:
        lines += ["## 源校验", f"- ZIP/目录：`{harness.source}`", f"- ZIP SHA-256：`{harness.runtime_info.get('source_sha256', 'N/A')}`；sidecar verified={harness.runtime_info.get('sidecar_checksum_verified', 'N/A')}",
                  f"- 从目录导入时被有意排除的 .dat：{harness.runtime_info.get('ignored_data_files', [])}", ""]
    for r in results:
        lines += [f"## {r['id']} — {r['status']} ({r.get('elapsed_s',0)}s)", f"证据目录：`{r.get('evidence_dir','')}`", ""]
        for c in r.get("checks", []):
            lines.append(f"- {'PASS' if c.get('ok') else 'FAIL'}：{c.get('detail','')}")
        if r.get("error"):
            lines += [f"- ERROR：{r['error']}", "```text", r.get("traceback_tail", ""), "```"]
        lines.append("")
    lines += ["## 手工/环境相关项（本脚本不冒充执行）", ""] + [f"- {x}" for x in payload["manual_only_remaining"]] + ["",
              "本报告仅代表当前 Win11 主机和本次隔离副本；失败用例的沙盒与日志原样保留，不在脚本内删除或修改源码。", ""]
    (work / "report.md").write_text("\n".join(lines), encoding="utf-8")
    return overall


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Isolated GUI traversal smoke tests for NASM Media Player r3+ (black-box, safe copies).")
    ap.add_argument("--source", required=True, help="r3 ZIP (preferred, with adjacent .sha256) or extracted runtime directory. Runtime .dat from a directory are ignored.")
    ap.add_argument("--work", default=None, help="NEW non-existing directory for isolated copies/evidence (default: cwd/traversal-run-<timestamp>)")
    ap.add_argument("--cases", default="all", help="Comma-separated: empty,title,import_play,list256,corrupt_identity, or all")
    ap.add_argument("--expected-exe-sha256", default=None, help="Optional required EXE SHA-256; r3 default is checked by size and known hash only when explicitly supplied (or use --expect-r3).")
    ap.add_argument("--expect-r3", action="store_true", help="Require exact known r3 EXE hash 436bb654...1dab0")
    ap.add_argument("--timeout", type=int, default=70, help="Default per-probe timeout seconds (list256 uses >=85). Default 70.")
    ap.add_argument("--jobs", type=int, default=1, help="Parallel sandbox cases (1..6). Each case has its own directory/mutex/process/log. Default 1; --jobs 4/5 were verified on this project.")
    ap.add_argument("--no-screenshots", action="store_true", help="Disable optional Pillow screenshots/visual title check; title becomes NOT_RUN")
    args = ap.parse_args(argv)
    source = Path(args.source)
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    work = Path(args.work) if args.work else (Path.cwd() / f"traversal-run-{stamp}")
    selected = CASE_IDS[:] if args.cases.strip().lower() == "all" else [x.strip() for x in args.cases.split(",") if x.strip()]
    invalid = [x for x in selected if x not in CASE_IDS]
    if invalid:
        print("unknown cases:", invalid)
        return 2
    expected = args.expected_exe_sha256
    if args.expect_r3:
        expected = EXPECTED_R3_EXE_SHA256
    started = datetime.now().astimezone().isoformat(timespec="seconds")
    t0 = time.monotonic()
    if not 1 <= args.jobs <= 6:
        print("--jobs must be between 1 and 6 (this desktop suite)")
        return 2
    h = Harness(source, work, expected, args.timeout, not args.no_screenshots)
    h.jobs = args.jobs
    try:
        h.prepare()
        print("work:", h.work)
        print("runtime exe sha256:", h.runtime_info["exe_sha256"])
        results = h.run_cases(selected)
        overall = write_reports(h.work, h, results, started, time.monotonic() - t0)
        print("report:", h.work / "report.md")
        print("overall:", overall)
        return 0 if overall == "PASS" else 1
    except Exception as e:
        print("SETUP ERROR:", e)
        return 2


if __name__ == "__main__":
    sys.exit(main())
