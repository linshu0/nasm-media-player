#!/usr/bin/env python3
"""Lightweight read-only static gate for the NASM MediaPlayer source.

Checks heuristic patterns only; a clean report is not a proof of correctness.
Usage: python tools/static_gate.py
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")

def load_files():
    out = []
    for name in sorted(os.listdir(SRC)):
        if name.endswith((".asm", ".inc")):
            p = os.path.join(SRC, name)
            with open(p, encoding="utf-8", errors="replace") as f:
                out.append((name, f.read().splitlines()))
    return out

def scan_call(files, pattern, check_re, window=8):
    hits = []
    rx = re.compile(pattern)
    for name, lines in files:
        for i, line in enumerate(lines):
            if rx.search(line):
                ctx = "\n".join(lines[i + 1:i + 1 + window])
                if not re.search(check_re, ctx):
                    hits.append((name, i + 1, line.strip()))
    return hits

def main():
    files = load_files()
    problems = []
    problems += [("ReadFile 未检查返回值", h) for h in scan_call(files, r"call \[__imp_ReadFile\]", r"test eax, eax|mov \[rsp\+0x[0-9A-Fa-f]+\], eax")]
    problems += [("WriteFile 未检查返回值", h) for h in scan_call(files, r"call \[__imp_WriteFile\]", r"test eax, eax")]
    # path helpers: report callers that do not check eax in the next 10 lines (informational)
    path_calls = scan_call(files, r"call path_(copy|append)", r"test eax, eax", window=10)
    print("== static gate report ==")
    for title, h in problems:
        print(f"[FAIL] {title}: {h[0]}:{h[1]}: {h[2]}")
    print(f"[INFO] ReadFile/WriteFile 未检查返回值: {len(problems)} 处")
    print(f"[INFO] path_copy/path_append 调用后 10 行内未见 eax 检查: {len(path_calls)} 处（构建路径 helper 允许空路径导致打开失败）")
    # count imports vs direct calls for selected resource APIs
    all_text = "\n".join("\n".join(lines) for _, lines in files)
    for api in ("CreateFileW", "FindFirstFileW", "LoadLibraryW", "CreateFontW"):
        print(f"[INFO] {api}: {len(re.findall(r'call \[__imp_' + api + r'\]', all_text))} 处调用")
    return 1 if problems else 0

if __name__ == "__main__":
    sys.exit(main())
