#!/usr/bin/env python3
"""F-12 deterministic parser fuzz runner.

The runner extracts the production routines named below from src/ at build time,
links them into a tiny test-only DLL, and executes every case in its own Python
process. No Windows UI, BASS stream, audio device, or user-media directory is used.
"""
from __future__ import annotations

import argparse
import base64
import concurrent.futures
import ctypes
import hashlib
import json
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import time
import traceback
from dataclasses import dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
NASM = Path(r"<NASM_EXE>")
LLD = Path(r"<LLVM_BIN>/lld-link.exe")
KERNEL32 = ROOT / "build" / "imports" / "kernel32.lib"
SEED_DEFAULT = 0xF12D2026

TAGS_FUNCS = [
    "tag_key_match", "tag_mb_to_wide_common", "tag_mb_to_wide",
    "tag_mb_to_wide_len", "tag_utf16_to_wide", "tag_parse_list",
    "tag_parse_id3v2", "tag_size_be24", "tag_unsync_dup",
    "tag_size_be", "tag_size_syncsafe",
]
COVER_FUNCS = [
    "cover_b64_decode", "cover_parse_flac_picture_block",
    "cover_try_ogg_pictures", "cover_try_flac_pictures",
    "cover_parse_id3v2_apic",
]
LYRIC_FUNCS = ["parse_lrc_time_span", "lrc_parse"]
EXPORTS = [
    "f12_tag_id3v2", "f12_apic", "f12_flac_picture", "f12_flac_multi",
    "f12_ogg", "f12_b64", "f12_time_span", "f12_lrc", "f12_list",
    "f12_loaded_info",
]


def extract_routines(path: Path, wanted: list[str]) -> dict[str, str]:
    text = path.read_text(encoding="utf-8-sig").splitlines()
    starts: list[tuple[str, int]] = []
    for i, line in enumerate(text):
        m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):", line)
        if m:
            starts.append((m.group(1), i))
    found: dict[str, str] = {}
    for n, (name, start) in enumerate(starts):
        if name not in wanted:
            continue
        end = starts[n + 1][1] if n + 1 < len(starts) else len(text)
        found[name] = "\n".join(text[start:end]).rstrip() + "\n"
    missing = set(wanted) - set(found)
    if missing:
        raise RuntimeError(f"cannot extract routines from {path}: {sorted(missing)}")
    return found


def source_equ(path: Path) -> str:
    out = []
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if re.match(r"^[A-Z][A-Z0-9_]*\s+equ\s+", line):
            out.append(line)
    return "\n".join(out)


def make_harness_asm() -> str:
    snippets = []
    for path, names in ((ROOT / "src" / "tags.inc", TAGS_FUNCS),
                        (ROOT / "src" / "cover.inc", COVER_FUNCS),
                        (ROOT / "src" / "lyrics.inc", LYRIC_FUNCS)):
        f = extract_routines(path, names)
        snippets.extend(f[n] for n in names)
    eqs = [source_equ(ROOT / "src" / n) for n in
           ("data.inc", "tags.inc", "cover.inc", "media_text_policy.inc", "lyrics.inc")]
    eq_text = "\n".join(eqs)
    # lyrics.inc sizes the runtime buffer from the model-wide track capacity.
    extras_eq = source_equ(ROOT / "src" / "extras.inc")
    max_tracks = next((x for x in extras_eq.splitlines() if x.startswith("MAX_TRACKS ")), None)
    if not max_tracks:
        raise RuntimeError("cannot extract MAX_TRACKS from extras.inc")
    eq_text += "\n" + max_tracks + "\n"
    # tags.inc constants CP_ACP/MB_ERR_INVALID_CHARS are not EQU lines.
    eq_text += "\nCP_ACP equ 0\nCP_UTF8 equ 65001\nMB_ERR_INVALID_CHARS equ 8\n"
    exports = "\n".join(f"global {x}:function" for x in EXPORTS)
    externs = "\n".join(f"extern __imp_{x}" for x in (
        "MultiByteToWideChar", "IsDBCSLeadByteEx", "GlobalAlloc", "GlobalFree",
        "VirtualAlloc", "VirtualFree"))
    return f"""bits 64
default rel
{externs}
{eq_text}
section .data
tag_key_title  db 'TITLE', 0
tag_key_artist db 'ARTIST', 0
tag_key_album  db 'ALBUM', 0
tag_key_inam   db 'INAM', 0
tag_key_iart   db 'IART', 0
tag_key_iprd   db 'IPRD', 0
ogg_pic_key db 'METADATA_BLOCK_PICTURE', 0
g_pBASS_ChannelGetTags dq f12_bass_tags_stub
g_ogg_tags dq 0
g_flac_records dq 0
g_flac_count dd 0
g_loaded_len dd 0
g_loaded_buf times 128 db 0

section .bss
g_lrc_count resd 1
g_lrc_lines resb 64*16
g_lrc_strings resb 64*512

section .text
{exports}
{''.join(snippets)}
; BASS is replaced by bounded synthetic records supplied by the worker.
f12_bass_tags_stub:
    cmp edx, 2
    je .ogg
    mov eax, edx
    sub eax, BASS_TAG_FLAC_PICTURE
    cmp eax, [rel g_flac_count]
    jae .none
    imul rax, rax, 0x38
    mov rcx, [rel g_flac_records]
    add rax, rcx
    ret
.ogg:
    mov rax, [rel g_ogg_tags]
    ret
.none:
    xor eax, eax
    ret

; Stop immediately after the image byte hand-off boundary. Copy a prefix so the
; worker can distinguish which PICTURE candidate reached the decoder adapter.
cover_load_mem_to_gcover:
    test rcx, rcx
    jz .no
    test edx, edx
    jle .no
    mov eax, edx
    cmp eax, 128
    jle .len_ok
    mov eax, 128
.len_ok:
    mov [rel g_loaded_len], eax
    xor r8d, r8d
    lea r10, [rel g_loaded_buf]
.copy:
    cmp r8d, eax
    jge .yes
    mov r9b, [rcx+r8]
    mov [r10+r8], r9b
    inc r8d
    jmp .copy
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

f12_tag_id3v2:
    jmp tag_parse_id3v2
f12_apic:
    jmp cover_parse_id3v2_apic
f12_b64:
    jmp cover_b64_decode
f12_list:
    jmp tag_parse_list

f12_flac_picture:
    sub rsp, 0x38
    mov [rsp+0x20], r8
    call cover_parse_flac_picture_block
    test rax, rax
    jz .done
    mov r8, [rsp+0x20]
    mov [r8], rax
    mov [r8+8], edx
    mov [r8+16], ecx
    mov eax, 1
.done:
    add rsp, 0x38
    ret

f12_flac_multi:
    mov [rel g_flac_records], rcx
    mov [rel g_flac_count], edx
    xor ecx, ecx
    jmp cover_try_flac_pictures

f12_ogg:
    mov [rel g_ogg_tags], rcx
    xor ecx, ecx
    jmp cover_try_ogg_pictures

f12_time_span:
    mov eax, edx
    lea rdx, [rcx+rax*2]
    jmp parse_lrc_time_span

f12_lrc:
    sub rsp, 0x28
    call lrc_parse
    mov eax, [rel g_lrc_count]
    add rsp, 0x28
    ret

f12_loaded_info:
    mov eax, [rel g_loaded_len]
    test rcx, rcx
    jz .done
    mov edx, eax
    cmp edx, 128
    jle .copy
    mov edx, 128
.copy:
    xor r8d, r8d
    lea r10, [rel g_loaded_buf]
.loop:
    cmp r8d, edx
    jge .done
    mov r9b, [r10+r8]
    mov [rcx+r8], r9b
    inc r8d
    jmp .loop
.done:
    ret
"""


def build_dll(out: Path) -> Path:
    out.mkdir(parents=True, exist_ok=False)
    asm = out / "f12_harness.asm"
    obj = out / "f12_harness.obj"
    dll = out / "f12_harness.dll"
    asm.write_text(make_harness_asm(), encoding="utf-8")
    for exe in (NASM, LLD, KERNEL32):
        if not exe.exists():
            raise FileNotFoundError(exe)
    cmd = [str(NASM), "-f", "win64", "-I", str(ROOT / "src"), "-o", str(obj), str(asm)]
    cp = subprocess.run(cmd, capture_output=True, text=True)
    if cp.returncode:
        raise RuntimeError(f"nasm failed ({cp.returncode})\n{cp.stdout}\n{cp.stderr}")
    cmd = [str(LLD), "/nologo", "/dll", "/noentry", "/machine:x64", "/nodefaultlib",
           f"/out:{dll}", str(obj), str(KERNEL32)]
    cmd += [f"/export:{x}" for x in EXPORTS]
    cp = subprocess.run(cmd, capture_output=True, text=True)
    if cp.returncode:
        raise RuntimeError(f"lld-link failed ({cp.returncode})\n{cp.stdout}\n{cp.stderr}")
    return dll


def syncsafe(n: int) -> bytes:
    return bytes(((n >> 21) & 0x7f, (n >> 14) & 0x7f, (n >> 7) & 0x7f, n & 0x7f))


def id3_frame(fid: bytes, body: bytes, ver: int = 3, flags: int = 0) -> bytes:
    if ver == 2:
        return fid[:3] + len(body).to_bytes(3, "big") + body
    size = syncsafe(len(body)) if ver == 4 else struct.pack(">I", len(body))
    return fid + size + bytes((flags, 0)) + body


def id3_tag(ver: int, frames: bytes, flags: int = 0, declared: int | None = None) -> bytes:
    return b"ID3" + bytes((ver, 0, flags)) + syncsafe(len(frames) if declared is None else declared) + frames


def picture(pic_type: int = 3, mime: bytes = b"image/png", desc: bytes = b"",
            image: bytes = b"IMG!", width: int = 1, height: int = 1) -> bytes:
    return (struct.pack(">I", pic_type) + struct.pack(">I", len(mime)) + mime +
            struct.pack(">I", len(desc)) + desc + struct.pack(">IIII", width, height, 24, 0) +
            struct.pack(">I", len(image)) + image)


@dataclass
class Case:
    category: str
    name: str
    target: str
    data: bytes = b""
    records: list[dict] | None = None
    length: int | None = None
    capacity: int | None = None
    charset: str = "utf-8"

    def request(self) -> dict:
        d = {"target": self.target}
        if self.target == "flac_multi":
            d["records"] = [
                {"type": r["type"], "mime": r["mime"], "data": r["data"].hex()}
                for r in (self.records or [])
            ]
        else:
            d["data_b64"] = base64.b64encode(self.data).decode("ascii")
        if self.length is not None:
            d["length"] = self.length
        if self.capacity is not None:
            d["capacity"] = self.capacity
        if self.target == "list":
            d["charset"] = self.charset
        return d


def add_mutations(out: list[Case], prefix: str, target: str, bases: list[bytes],
                  rng: random.Random) -> None:
    # Structured boundaries precede random bit flips. Only one mutation is made
    # per case, so a non-zero exit has a single reproducible input hash.
    offsets = (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 20, -3, -2, -1)
    for bi, base in enumerate(bases):
        out.append(Case(prefix, f"seed-{bi}", target, base))
        for oi, off in enumerate(offsets):
            if not base:
                continue
            idx = off if off >= 0 else len(base) + off
            if not 0 <= idx < len(base):
                continue
            for value in (0, 0x7f, 0x80, 0xff):
                b = bytearray(base); b[idx] = value
                out.append(Case(prefix, f"b{bi}-o{idx}-v{value:02x}", target, bytes(b)))
        for cut in (0, 1, 3, 6, 9, len(base)-1):
            if 0 <= cut <= len(base):
                out.append(Case(prefix, f"b{bi}-cut-{cut}", target, base[:cut]))
        for mi in range(9):
            b = bytearray(base)
            for _ in range(1 + mi % 3):
                idx = rng.randrange(len(b))
                b[idx] ^= 1 << rng.randrange(8)
            out.append(Case(prefix, f"b{bi}-random-{mi}", target, bytes(b)))


def build_cases(seed: int) -> list[Case]:
    rng = random.Random(seed)
    c: list[Case] = []

    title3 = id3_frame(b"TIT2", b"\x03Title", 3)
    title4 = id3_frame(b"TIT2", b"\x03Title", 4)
    title2 = id3_frame(b"TT2", b"\x03Title", 2)
    id3_bases = [id3_tag(3, title3), id3_tag(4, title4), id3_tag(2, title2)]
    add_mutations(c, "id3-v2", "id3", id3_bases, rng)
    for ver in (0, 1, 2, 3, 4, 5, 255):
        c.append(Case("id3-v2-explicit", f"version-{ver}", "id3", b"ID3" + bytes((ver, 0, 0)) + syncsafe(0)))
    for size in (0, 1, 127, 128, 0x0fffffff, 0x1000000, 0x1000001):
        c.append(Case("id3-v2-explicit", f"tag-size-{size:x}", "id3",
                      b"ID3\x04\x00\x00" + syncsafe(size)))
    for enc in (0, 2, 3, 4, 255):
        body = bytes((enc,)) + (b"\xc3\x28" if enc == 3 else b"\x00\xd8" if enc == 1 else b"A")
        c.append(Case("id3-v2-explicit", f"text-encoding-{enc}", "id3", id3_tag(4, id3_frame(b"TIT2", body, 4))))
    # Extended-header minimum/boundary and v2.4 DLI/unsync combinations.
    ext23 = struct.pack(">I", 6) + b"\0" * 6
    ext24 = syncsafe(6) + b"\0" * 2
    c.append(Case("id3-v2-explicit", "ext23-valid", "id3", id3_tag(3, ext23 + title3, 0x40)))
    c.append(Case("id3-v2-explicit", "ext24-valid", "id3", id3_tag(4, ext24 + title4, 0x40)))
    for n in (0, 1, 5, 6, 0xffffffff):
        c.append(Case("id3-v2-explicit", f"ext23-size-{n:x}", "id3",
                      id3_tag(3, struct.pack(">I", n) + b"\0" * 6 + title3, 0x40)))
        c.append(Case("id3-v2-explicit", f"ext24-size-{n & 0xfffffff:x}", "id3",
                      id3_tag(4, syncsafe(n & 0xfffffff) + b"\0" * 6 + title4, 0x40)))
    for size in (0, 1, len(title3)-1, len(title3)+1, 0xffffffff):
        fr = bytearray(title3); fr[4:8] = struct.pack(">I", size)
        c.append(Case("id3-v2-explicit", f"frame-size-{size:x}", "id3", id3_tag(3, bytes(fr))))
    for size in (0, 1, len(title4)-1, len(title4)+1, 0x0fffffff):
        fr = bytearray(title4); fr[4:8] = syncsafe(size)
        c.append(Case("id3-v2-explicit", f"v4-frame-size-{size:x}", "id3", id3_tag(4, bytes(fr))))
    unsync_frame = bytearray(id3_frame(b"TIT2", b"\x03A\xff\x00B", 4, 2))
    dli = b"\0\0\0\x04\x03A\xff\x00B"
    c.append(Case("id3-v2-explicit", "v4-dli-unsync", "id3", id3_tag(4, id3_frame(b"TIT2", dli, 4, 3))))
    c.append(Case("id3-v2-explicit", "whole-unsync", "id3", id3_tag(3, b"TIT2\0\0\0\x05\0\0\x03A\xff\x00B", 0x80)))

    apic_body3 = b"\x00image/jpeg\0\x03\0IMG!"
    apic3 = id3_tag(3, id3_frame(b"APIC", apic_body3, 3))
    apic4_body = b"\x03image/png\0\x03\0IMG2"
    apic4 = id3_tag(4, id3_frame(b"APIC", apic4_body + b"", 4))
    add_mutations(c, "cover-id3", "apic", [apic3, apic4], rng)
    for enc in (0, 1, 2, 3, 255):
        body = bytes((enc,)) + b"x\0\3\0Z"
        c.append(Case("cover-id3-explicit", f"apic-encoding-{enc}", "apic", id3_tag(4, id3_frame(b"APIC", body, 4))))
    c.append(Case("cover-id3-explicit", "apic-missing-mime-nul", "apic", id3_tag(4, id3_frame(b"APIC", b"\3image/png", 4))))
    c.append(Case("cover-id3-explicit", "apic-empty-image", "apic", id3_tag(4, id3_frame(b"APIC", b"\3image/png\0\3\0", 4))))

    pic_bases = [picture(), picture(3, b"image/jpeg", b"\0", b"\xff\xd8\xff")]
    add_mutations(c, "flac-picture", "flac", pic_bases, rng)
    for n in (0, 1, 0x7fffffff, 0xffffff, 0x1000000, 0x1000001, 0xffffffff):
        b = bytearray(picture()); b[4:8] = struct.pack(">I", n)
        c.append(Case("flac-explicit", f"mime-len-{n:x}", "flac", bytes(b), length=len(b)))
        b = bytearray(picture()); b[8+len(b'image/png'):12+len(b'image/png')] = struct.pack(">I", n)
        c.append(Case("flac-explicit", f"desc-len-{n:x}", "flac", bytes(b), length=len(b)))
        b = bytearray(picture()); b[-8:-4] = struct.pack(">I", n)
        c.append(Case("flac-explicit", f"image-len-{n:x}", "flac", bytes(b), length=len(b)))
    for size in (0, 1, 31, 32, 33):
        c.append(Case("flac-explicit", f"block-size-{size}", "flac", picture()[:size], length=size))
    for typ in (0, 3, 3, 20, 0xffffffff):
        c.append(Case("flac-explicit", f"type-{typ:x}", "flac", picture(typ), length=len(picture(typ))))
    # BASS metadata records plus multiple pictures: URL, wrong type, then front cover.
    recs = [
        {"type": 3, "mime": "-->url", "data": b"SKIPULL"},
        {"type": 4, "mime": "image/png", "data": b"BACK"},
        {"type": 3, "mime": "image/png", "data": b"FRONT"},
    ]
    for count in range(0, len(recs) + 1):
        c.append(Case("flac-multi", f"records-{count}", "flac_multi", records=recs[:count]))
    for size in (2, 8, 16):
        many = recs + [{"type": 4, "mime": "image/png", "data": bytes((65 + i,))} for i in range(size)]
        c.append(Case("flac-multi", f"many-{len(many)}", "flac_multi", records=many))
    c.append(Case("flac-multi", "null-data", "flac_multi", records=[{"type": 3, "mime": "image/png", "data": b""}]))

    b64_bases = [b"SU1H", b"SU1HRA==", base64.b64encode(b"IMG!\xff\x00" * 9)]
    add_mutations(c, "ogg-base64", "b64", b64_bases, rng)
    for raw in (b"", b"A", b"AA", b"AAA", b"A===", b"====", b"AA=A", b"SGVsbG8=", b"SGV sbG8=", b"SGV\x00sbG8="):
        c.append(Case("ogg-explicit", "b64-" + raw.hex()[:20], "b64", raw, length=len(raw), capacity=64))
    for cap in (0, 1, 2, 3, 64, 0x1000008):
        c.append(Case("ogg-explicit", f"b64-cap-{cap:x}", "b64", b"SU1H", length=4, capacity=cap))

    def ogg_pic(ptype: int, image: bytes = b"OGG!") -> bytes:
        return b"METADATA_BLOCK_PICTURE=" + base64.b64encode(picture(ptype, image=image))
    ogg_bases = [ogg_pic(3) + b"\0\0", b"TITLE=A\0" + ogg_pic(4, b"BACK") + b"\0" + ogg_pic(3, b"FRONT") + b"\0\0"]
    add_mutations(c, "ogg-comment", "ogg", ogg_bases, rng)
    for raw in (b"METADATA_BLOCK_PICTURE=\0\0", b"metadata_block_picture=QQ==\0\0",
                b"METADATA_BLOCK_PICTURE=!!!!\0\0", b"METADATA_BLOCK_PICTURE=" + base64.b64encode(picture()[:-1]) + b"\0\0",
                ogg_pic(3) + b"\0", ogg_pic(3) + b"\0\0" + b"METADATA_BLOCK_PICTURE=" + base64.b64encode(picture()) + b"\0\0"):
        c.append(Case("ogg-explicit", "comment-" + hashlib.sha256(raw).hexdigest()[:8], "ogg", raw))
    # Normal Vorbis comment value parsing (UTF-8 text, not picture payload).
    for raw in (b"TITLE=A\0\0", b"artist=\xc3\x28\0\0", b"TITLE=" + b"A" * 300 + b"\0\0", b"TITLE=" + (b"A" * 40 + b"\0") * 4 + b"\0"):
        c.append(Case("ogg-text", "list-" + hashlib.sha256(raw).hexdigest()[:8], "list", raw, charset="utf-8"))

    for text in ("", "0:0", "00:00", "00:00.0", "00:00.00", "59:59.99", "60:00.1",
                 "999999999999999999:0", "999999999:59.9", "0:9999999999.9", "0:0.999",
                 "1:60", "1:59:9", "-1:00", "1:-1", "x:00", "00:xx", "00:00."):
        raw = text.encode("utf-16le")
        c.append(Case("lrc-time", text or "empty", "time_span", raw, length=len(text)))
    for digits in (1, 2, 9, 10, 11, 19, 20, 40, 80):
        for kind, text in (("min", "9" * digits + ":00"), ("sec", "00:" + "9" * digits),
                           ("frac", "00:00." + "9" * digits)):
            raw = text.encode("utf-16le")
            c.append(Case("lrc-time-digits", f"{kind}-{digits}", "time_span", raw, length=len(text)))

    lrc_texts = ["[00:01.23]line", "[0:0]A\n[999999999:59.9]B", "[00:01.00][00:02.00]same",
                 "bad", "[00:01.00]" + chr(0xd800), "\ufeff[00:01.00]BOM",
                 "[00:01.00]" + "A" * 300, ("[00:01.00]" + "A\n") * 70]
    for i, text in enumerate(lrc_texts):
        raw = text.encode("utf-16le", "surrogatepass") + b"\0\0"
        c.append(Case("lrc-parse", f"text-{i}", "lrc", raw))
    for cut in (0, 2, 10, 20):
        raw = ("[00:01.00]no-terminator").encode("utf-16le")
        c.append(Case("lrc-parse", f"unterminated-cut-{cut}", "lrc", raw[:max(0, len(raw)-cut)]))

    # Guarantee stable case names without erasing meaningful duplicates.
    seen: dict[str, int] = {}
    for case in c:
        key = case.category + "/" + case.name
        seen[key] = seen.get(key, 0) + 1
        if seen[key] > 1:
            case.name += f"-{seen[key]}"
    return c


def alloc_guarded(data: bytes) -> tuple[int, int, int]:
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.VirtualAlloc.restype = ctypes.c_void_p
    k32.VirtualAlloc.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
    k32.VirtualProtect.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32)]
    page = 4096
    pages = max(1, (len(data) + page - 1) // page)
    total = (pages + 1) * page
    base = k32.VirtualAlloc(None, total, 0x3000, 4)
    if not base:
        raise OSError(f"VirtualAlloc failed: {ctypes.get_last_error()}")
    old = ctypes.c_uint32()
    if not k32.VirtualProtect(base + pages * page, page, 1, ctypes.byref(old)):
        raise OSError(f"VirtualProtect failed: {ctypes.get_last_error()}")
    ptr = base + pages * page - len(data)
    if data:
        ctypes.memmove(ptr, data, len(data))
    return base, ptr, total


def semantic_checks(rows: list[dict]) -> list[dict]:
    by_key = {(r["category"], r["name"]): r for r in rows}

    def value(category: str, name: str, *path):
        row = by_key[(category, name)]
        cur = row.get("outcome", {})
        for part in path:
            cur = cur[part]
        return row.get("status"), cur

    probes = [
        ("id3-valid", value("id3-v2", "seed-0", "fields") == ("passed", ["Title", "", ""]),
         "ID3v2.3 TIT2 UTF-8 decodes to Title"),
        ("id3-bad-utf8", value("id3-v2-explicit", "text-encoding-3", "fields") == ("passed", ["", "", ""]),
         "bad UTF-8 is not committed"),
        ("id3-cover", value("cover-id3", "seed-0", "image", "prefix") == ("passed", "494d4721"),
         "ID3 APIC reaches decoder adapter with IMG!"),
        ("flac-picture", value("flac-picture", "seed-0", "image_type") == ("passed", 3),
         "PICTURE type 3 parses"),
        ("flac-length-reject", value("flac-explicit", "image-len-1000001", "returned") == ("passed", 0),
         "oversize PICTURE image length is rejected"),
        ("flac-multiple-front", value("flac-multi", "records-3", "image", "prefix") == ("passed", "46524f4e54"),
         "front image selected after URL/wrong type"),
        ("base64-valid", value("ogg-base64", "seed-0", "output") == ("passed", "494d47"),
         "strict base64 decodes SU1H to IMG"),
        ("ogg-picture", value("ogg-comment", "seed-0", "image", "prefix") == ("passed", "4f474721"),
         "Vorbis comment PICTURE reaches decoder adapter"),
        ("lrc-huge-minutes", value("lrc-time", "999999999999999999:0", "returned") == ("passed", -1),
         "large minute text is rejected without wrap"),
        ("lrc-huge-seconds", value("lrc-time", "0:9999999999.9", "returned") == ("passed", -1),
         "large second text is rejected without wrap"),
        ("lrc-80-digits", value("lrc-time-digits", "min-80", "returned") == ("passed", -1),
         "80-digit minute field cannot wrap through 64 bits"),
    ]
    return [{"name": n, "passed": bool(ok), "expectation": e} for n, ok, e in probes]


def alloc_output_page(size: int) -> tuple[int, int]:
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.VirtualAlloc.restype = ctypes.c_void_p
    k32.VirtualAlloc.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.c_uint32]
    k32.VirtualProtect.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32)]
    size = max(1, size)
    pages = (size + 4095) // 4096
    base = k32.VirtualAlloc(None, (pages + 1) * 4096, 0x3000, 4)
    if not base:
        raise OSError("VirtualAlloc output failed")
    old = ctypes.c_uint32()
    k32.VirtualProtect(base + pages * 4096, 4096, 1, ctypes.byref(old))
    return base, base


def read_utf16(ptr: int, limit_chars: int = 260) -> str:
    raw = ctypes.string_at(ptr, limit_chars * 2)
    end = 0
    while end + 1 < len(raw) and raw[end:end+2] != b"\0\0":
        end += 2
    return raw[:end].decode("utf-16le", "surrogatepass")


def loaded(dll) -> dict:
    b = ctypes.create_string_buffer(128)
    n = dll.f12_loaded_info(b)
    return {"len": n, "prefix": b.raw[:min(n, 128)].hex()}


def worker(dll_path: Path, req_path: Path) -> None:
    dll = ctypes.CDLL(str(dll_path))
    req = json.loads(req_path.read_text(encoding="utf-8"))
    target = req["target"]
    data = base64.b64decode(req.get("data_b64", ""))
    result: dict = {"target": target}
    if target == "flac_multi":
        records = req["records"]
        arr = ctypes.create_string_buffer(0x38 * max(1, len(records)))
        keep = []
        for i, rec in enumerate(records):
            mime = ctypes.create_string_buffer(rec["mime"].encode("ascii") + b"\0")
            pic = ctypes.create_string_buffer(bytes.fromhex(rec["data"]) if rec["data"] else b"\0")
            keep.extend((mime, pic))
            base_i = i * 0x38
            ctypes.c_uint32.from_buffer(arr, base_i).value = rec["type"]
            ctypes.c_uint64.from_buffer(arr, base_i + 8).value = ctypes.addressof(mime)
            ctypes.c_size_t.from_buffer(arr, base_i + 0x28).value = len(bytes.fromhex(rec["data"]))
            ctypes.c_uint64.from_buffer(arr, base_i + 0x30).value = ctypes.addressof(pic)
        dll.f12_flac_multi.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        rc = dll.f12_flac_multi(arr, len(records))
        result.update(returned=int(rc), image=loaded(dll))
    else:
        base, ptr, total = alloc_guarded(data)
        if target == "id3":
            bufs = [ctypes.create_string_buffer(520) for _ in range(3)]
            rec = (ctypes.c_void_p * 3)(*[ctypes.addressof(x) for x in bufs])
            dll.f12_tag_id3v2(ctypes.c_void_p(ptr), rec)
            result["fields"] = [read_utf16(ctypes.addressof(x)) for x in bufs]
        elif target == "apic":
            rc = dll.f12_apic(ctypes.c_void_p(ptr)); result.update(returned=int(rc), image=loaded(dll))
        elif target == "flac":
            out = (ctypes.c_uint64 * 3)()
            dll.f12_flac_picture.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p]
            rc = dll.f12_flac_picture(ptr, req.get("length", len(data)), out)
            result.update(returned=int(rc), image_len=int(out[1]), image_type=int(out[2]))
        elif target == "ogg":
            dll.f12_ogg.argtypes = [ctypes.c_void_p]
            rc = dll.f12_ogg(ptr); result.update(returned=int(rc), image=loaded(dll))
        elif target == "b64":
            length = req.get("length", len(data))
            cap = req.get("capacity", max(1, length * 2))
            obase, optr = alloc_output_page(cap)
            rc = dll.f12_b64(ctypes.c_void_p(ptr), length, ctypes.c_void_p(optr), cap)
            result["returned"] = int(rc)
            if rc > 0:
                result["output"] = ctypes.string_at(optr, min(rc, cap)).hex()
        elif target == "time_span":
            dll.f12_time_span.restype = ctypes.c_int32
            rc = dll.f12_time_span(ctypes.c_void_p(ptr), req["length"])
            # ctypes c_int exposes the signed 32-bit production result.
            result["returned"] = int(rc)
        elif target == "lrc":
            dll.f12_lrc.restype = ctypes.c_uint32
            rc = dll.f12_lrc(ctypes.c_void_p(ptr), 1000)
            result["returned_lines"] = int(rc)
        elif target == "list":
            bufs = [ctypes.create_string_buffer(520) for _ in range(3)]
            rec = (ctypes.c_void_p * 3)(*[ctypes.addressof(x) for x in bufs])
            dll.f12_list(ctypes.c_void_p(ptr), rec, 65001 if req["charset"] == "utf-8" else 0)
            result["fields"] = [read_utf16(ctypes.addressof(x)) for x in bufs]
        else:
            raise ValueError(target)
    print(json.dumps(result, ensure_ascii=True, separators=(",", ":")))


def run_cases(args) -> int:
    started = time.monotonic()
    out = Path(args.out).resolve()
    if out.exists() and any(out.iterdir()):
        raise RuntimeError(f"output already exists and is non-empty; refusing overwrite: {out}")
    out.mkdir(parents=True, exist_ok=True)
    dll = build_dll(out / "harness")
    cases = build_cases(args.seed)
    sample_dir = out / "samples"; sample_dir.mkdir()
    crash_dir = out / "crashes"; crash_dir.mkdir()
    result_rows = []
    timeout_count = crash_count = failed_count = passed_count = 0
    deadline = started + args.budget_seconds

    def execute(item):
        idx, case, slug, req_path, row = item
        flags = 0x08000000 if os.name == "nt" else 0
        proc = subprocess.Popen([sys.executable, str(Path(__file__).resolve()), "--worker", str(dll),
                                 str(req_path)], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, creationflags=flags)
        se = ""
        try:
            so, se = proc.communicate(timeout=args.case_timeout)
            rc = proc.returncode
            row["exit"] = rc
            if rc == 0:
                try:
                    row["outcome"] = json.loads(so.strip().splitlines()[-1])
                    row["status"] = "passed"
                except Exception:
                    row["status"] = "failed"; row["stderr"] = se
            elif rc >= 0xC0000000 or rc < 0 or "access violation" in se.lower():
                row["status"] = "crash"; row["stderr"] = se
            else:
                row["status"] = "failed"; row["stderr"] = se
        except subprocess.TimeoutExpired:
            proc.kill(); so, se = proc.communicate()
            row.update(status="timeout", exit=proc.returncode, stderr=se)
        if row["status"] in ("crash", "failed") or se:
            (crash_dir / (slug + ".txt")).write_text(
                f"command: {sys.executable} {Path(__file__).resolve()} --worker {dll} {req_path}\n"
                f"exit: {row.get('exit')}\nstatus: {row.get('status')}\n{se}", encoding="utf-8")
        return row

    entries = []
    for idx, case in enumerate(cases):
        slug = f"{idx:04d}-{case.category}-{case.name}"
        slug = re.sub(r"[^A-Za-z0-9_.-]+", "_", slug)[:150]
        req_path = sample_dir / (slug + ".json")
        req = case.request()
        req_path.write_text(json.dumps(req, ensure_ascii=True, separators=(",", ":")), encoding="utf-8")
        row = {"id": idx, "category": case.category, "name": case.name, "target": case.target,
               "sample": str(req_path), "sha256": hashlib.sha256(req_path.read_bytes()).hexdigest()}
        entries.append((idx, case, slug, req_path, row))
    with (out / "results.jsonl").open("w", encoding="utf-8") as jf:
        for start in range(0, len(entries), args.workers):
            chunk = entries[start:start + args.workers]
            if time.monotonic() >= deadline:
                rows = []
                for _, _, _, _, row in chunk:
                    row["status"] = "skipped_budget"; rows.append(row)
            else:
                with concurrent.futures.ThreadPoolExecutor(max_workers=len(chunk)) as pool:
                    rows = list(pool.map(execute, chunk))
            for row in rows:
                status = row["status"]
                passed_count += status == "passed"; failed_count += status == "failed"
                timeout_count += status == "timeout"; crash_count += status == "crash"
                jf.write(json.dumps(row, ensure_ascii=True, separators=(",", ":")) + "\n")
            done = min(start + len(chunk), len(entries))
            if done % 100 < args.workers or done == len(entries):
                print(f"progress {done}/{len(cases)} elapsed={time.monotonic()-started:.1f}s", flush=True)
    summary = {
        "seed": args.seed, "seed_hex": f"0x{args.seed:08x}", "case_timeout_s": args.case_timeout,
        "budget_s": args.budget_seconds, "elapsed_s": round(time.monotonic() - started, 3),
        "cases": len(cases), "passed": passed_count, "failed": failed_count,
        "timeout": timeout_count, "crash": crash_count,
        "skipped_budget": len(cases) - len([x for x in result_rows]) if result_rows else 0,
        "by_category": {}, "by_status_category": {},
    }
    # Re-read JSONL to keep this summary independent of process-memory bookkeeping.
    rows = [json.loads(x) for x in (out / "results.jsonl").read_text(encoding="utf-8").splitlines()]
    summary["skipped_budget"] = sum(x["status"] == "skipped_budget" for x in rows)
    for row in rows:
        cat = row["category"]
        summary["by_category"][cat] = summary["by_category"].get(cat, 0) + 1
        k = row["status"] + ":" + cat
        summary["by_status_category"][k] = summary["by_status_category"].get(k, 0) + 1
    summary["semantic_checks"] = semantic_checks(rows)
    summary["checks_passed"] = sum(x["passed"] for x in summary["semantic_checks"])
    summary["checks_total"] = len(summary["semantic_checks"])
    summary["normal_entry_uncovered"] = {
        "MP4 atom size/nesting/truncation": "BASS parses container; project has no MP4 atom parser. Project-side binary payload handoff is only cover_load_mem_to_gcover (GDI+), which was stubbed out.",
        "FLAC metadata block headers and STREAMINFO": "BASS parses container; project receives BASS_TAG_FLAC_PICTURE records and parses PICTURE payloads.",
        "Ogg page/CRC/lacing and Vorbis packet extraction": "BASS parses container; project parses the BASS NUL-separated comment list.",
        "embedded image decode": "GDI+ decoding intentionally excluded from parser fuzz; no image/audio is opened or rendered.",
    }
    (out / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(summary, ensure_ascii=False))
    return 0 if (not failed_count and not timeout_count and not summary["skipped_budget"]
                 and summary["checks_passed"] == summary["checks_total"]) else 2


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--worker", nargs=2, metavar=("DLL", "REQUEST"))
    ap.add_argument("--out", default=str(ROOT / "build" / "verify" / f"ai-fix-f12-parser-fuzz-{int(time.time())}"))
    ap.add_argument("--seed", type=lambda x: int(x, 0), default=SEED_DEFAULT)
    ap.add_argument("--case-timeout", type=float, default=0.75)
    ap.add_argument("--budget-seconds", type=float, default=110)
    ap.add_argument("--workers", type=int, default=8)
    ap.add_argument("--verify-results", metavar="RESULTS_JSONL")
    args = ap.parse_args()
    if args.worker:
        worker(Path(args.worker[0]), Path(args.worker[1]))
        return 0
    if args.verify_results:
        results = Path(args.verify_results).resolve()
        rows = [json.loads(x) for x in results.read_text(encoding="utf-8").splitlines()]
        checks = semantic_checks(rows)
        target = results.parent / "verification.json"
        if target.exists():
            raise RuntimeError(f"refusing to overwrite {target}")
        target.write_text(json.dumps(checks, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(json.dumps({"checks_passed": sum(x["passed"] for x in checks), "checks_total": len(checks)}))
        return 0 if all(x["passed"] for x in checks) else 2
    try:
        return run_cases(args)
    except Exception:
        traceback.print_exc()
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
