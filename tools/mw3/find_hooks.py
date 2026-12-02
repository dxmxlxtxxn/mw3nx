"""Finds, in a dumped MW3 TU24 image (multiplayer or campaign), the functions and data mw3nx hooks, by the patterns
docs/MW3.md records for the multiplayer. Prints candidates with their evidence: each still wants a look.

usage: python -I tools/mw3/find_hooks.py <image.bin>
"""
import bisect
import json
import re
import struct
import sys

import capstone

BASE = 0x82000000
img = sys.argv[1]
d = open(img, "rb").read()
secs = {s["name"]: (int(s["address"], 16), s["size"]) for s in
        json.load(open(img.replace(".image.bin", ".summary.json")))["sections"]}
t0, tl = secs[".text"]
p0, pl = secs[".pdata"]
words = struct.unpack(f">{tl // 4}I", d[t0 - BASE:t0 - BASE + tl // 4 * 4])
funcs = []
for o in range(p0 - BASE, p0 - BASE + pl, 8):
    s, info = struct.unpack(">II", d[o:o + 8])
    if s:
        funcs.append((s, ((info >> 8) & 0x3FFFFF) * 4))
funcs.sort()
starts = [f[0] for f in funcs]
md = capstone.Cs(capstone.CS_ARCH_PPC, capstone.CS_MODE_32 | capstone.CS_MODE_BIG_ENDIAN)
md.skipdata = True


def owner(ea):
    i = bisect.bisect_right(starts, ea) - 1
    return funcs[i][0] if i >= 0 else 0


def text(s, n):
    return [f"{i.mnemonic} {i.op_str}" for i in md.disasm(d[s - BASE:s - BASE + n], s)]


def w(ea):
    return words[(ea - t0) // 4]


def bl_target(i):
    v = words[i]
    off = v & 0x3FFFFFC
    if off & 0x2000000:
        off -= 0x4000000
    return t0 + 4 * i + off


def callers(target):
    return [t0 + 4 * i for i, v in enumerate(words) if v >> 26 == 18 and v & 3 == 1 and bl_target(i) == target]


out = {}
# GPU hang handler: ori rX,rX,3 then stb rX,0x2B3D(rY).
for i, v in enumerate(words):
    if v >> 26 == 24 and v & 0xFFFF == 3:
        for j in range(i + 1, i + 4):
            u = words[j]
            if u >> 26 == 38 and u & 0xFFFF == 0x2B3D:
                out.setdefault("gpu_hang", set()).add(owner(t0 + 4 * j))
# Video setup: li 0x400/0x258/0x500/0x2D0 in one function.
lis = {}
for i, v in enumerate(words):
    if v >> 26 == 14 and (v >> 16) & 31 == 0 and v & 0xFFFF in (0x400, 0x258, 0x500, 0x2D0):
        lis.setdefault(owner(t0 + 4 * i), set()).add(v & 0xFFFF)
out["video_setup"] = {f for f, s in lis.items() if len(s) == 4}
# Cull, code mesh reserve, skin kernels, DB read: by shape.
for s, n in funcs:
    if n == 1000:
        t = " ; ".join(text(s, n))
        if all(k in t for k in ("0x18(r", "0x1e(r", "0x1a(r", "0x24(r", "0x1c(r")) and "(r13)" in t:
            out.setdefault("cull", set()).add(s)
    if 0x60 <= n <= 0x140:
        t = " ; ".join(text(s, n))
        if all(k in t for k in ("lwz r11, 4(r3)", "lwz r10, 0x28(r3)", "0x2c(r3)", "0x30(r3)", "0x14(r3)")):
            out.setdefault("code_mesh_reserve", set()).add(s)
    if 0x140 <= n <= 0x300:
        t = text(s, 12)
        if len(t) > 2 and t[2] == "slwi r11, r5, 5":
            out.setdefault("skin_1_4_bones", set()).add(s)
        if len(t) > 2 and t[2] == "mullw r11, r4, r6":
            out.setdefault("skin_groups", set()).add(s)
    if 0x80 <= n <= 0x100:
        t = " ; ".join(text(s, n))
        if "stw r3, 0x3c(r31)" in t and "stw r4, 0x40(r31)" in t and "li r4, 2" in t and "addi r3, r31, 0x30" in t:
            out.setdefault("db_read", set()).add(s)
# Frame mesh: the index (0x4800) and vertex (0x2100) reserves compare their sums; the begin is just before them.
for i, v in enumerate(words):
    if v >> 26 == 10 and v & 0xFFFF in (0x4800, 0x2100):
        out.setdefault("frame_mesh_reserve_%x" % (v & 0xFFFF), set()).add(t0 + 4 * i)
# Dvar_RegisterNew: mulli rX,rY,0x44 and cmpwi 0x1000 in one function.
for s, n in funcs:
    if 0x100 <= n <= 0x400:
        t = " ; ".join(text(s, n))
        if "mulli r9, r11, 0x44" in t and "cmpwi cr6, r11, 0x1000" in t:
            out.setdefault("dvar_register_new", set()).add(s)
# The streaming retry: bl A; li r3,0x32; bl Sleep; bl B.
for i in range(1, len(words) - 2):
    if words[i] == 0x38600032 and words[i - 1] >> 26 == 18 and words[i + 1] >> 26 == 18 and words[i + 1] & 1:
        sl = bl_target(i + 1)
        if w(sl) >> 26 == 18 and not w(sl) & 1:  # the wrapper is one branch (b Sleep)
            out.setdefault("sleep_wrapper", set()).add(sl)
            out.setdefault("sleep_50_return", set()).add(t0 + 4 * (i + 2))
# Strings and data.
for name in (b"sv_running", b"cl_ingame", b"mapname"):
    m = re.search(re.escape(name + b"\0"), d)
    out.setdefault("string_" + name.decode(), set()).add(BASE + m.start() if m else 0)
for k in sorted(out):
    print(f"{k:24} " + " ".join(f"{x:08X}" for x in sorted(out[k])))
