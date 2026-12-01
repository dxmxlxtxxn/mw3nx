"""MW3 (TU24) cross-reference helper over a dumped image (tools/xexdump), sections from its summary.json.

usage: python -I tools/mw3/xref.py <image.bin> --string <exact text>   address(es) of a C string and the code using it
       python -I tools/mw3/xref.py <image.bin> 0x8xxxxxxx [...]         code that builds these addresses (lis + lo16)
       python -I tools/mw3/xref.py <image.bin> --calls 0x82xxxxxx       bl call sites of a function
Each code hit names the function that contains it (from .pdata).
"""
import argparse, bisect, json, os, struct

BASE = 0x82000000
ap = argparse.ArgumentParser()
ap.add_argument("image"); ap.add_argument("addrs", nargs="*")
ap.add_argument("--string"); ap.add_argument("--calls")
a = ap.parse_args()
data = open(a.image, "rb").read()
summ = json.load(open(a.image.replace(".image.bin", ".summary.json")))
secs = {s["name"]: (int(s["address"], 16), s["size"]) for s in summ["sections"]}
t0, tl = secs[".text"]
p0, pl = secs[".pdata"]
funcs = []
for off in range(p0 - BASE, p0 - BASE + pl, 8):
    start, info = struct.unpack(">II", data[off:off + 8])
    if start: funcs.append((start, start + ((info >> 8) & 0x3FFFFF) * 4))
funcs.sort(); starts = [f[0] for f in funcs]
def owner(ea):
    i = bisect.bisect_right(starts, ea) - 1
    return f"sub_{funcs[i][0]:08X}" if i >= 0 and funcs[i][0] <= ea < funcs[i][1] else "?"
words = struct.unpack(f">{tl // 4}I", data[t0 - BASE:t0 - BASE + tl // 4 * 4])
LO = {14: "addi", 24: "ori", 32: "lwz", 34: "lbz", 36: "stw", 38: "stb", 40: "lhz", 44: "sth", 48: "lfs", 50: "lfd",
      52: "stfs", 54: "stfd", 58: "ld", 62: "std", 31: "?"}
def refs(target):
    hi = (target + 0x8000) >> 16 & 0xFFFF; lo = target & 0xFFFF
    out = []
    for i, w in enumerate(words):
        if w >> 26 == 15 and (w >> 16) & 31 == 0 and w & 0xFFFF == hi:  # lis rD, hi
            rd = (w >> 21) & 31
            for j in range(i + 1, min(i + 16, len(words))):
                v = words[j]; op = v >> 26
                if op in LO and op != 31 and (v >> 16) & 31 == rd and v & 0xFFFF == lo:
                    ea = t0 + 4 * j; out.append((ea, LO[op], owner(ea))); break
    return out
def show(target):
    for ea, op, fn in refs(target): print(f"  {ea:08X} {op:5} in {fn}")
if a.string:
    needle = a.string.encode() + b"\0"
    pos = data.find(needle)
    while pos >= 0:
        if pos == 0 or data[pos - 1] == 0:
            addr = BASE + pos; print(f"string {a.string!r} at {addr:08X}"); show(addr)
        pos = data.find(needle, pos + 1)
for s in a.addrs:
    t = int(s, 16); print(f"refs to {t:08X}"); show(t)
if a.calls:
    t = int(a.calls, 16)
    for i, w in enumerate(words):
        if w >> 26 == 18 and w & 3 == 1:
            off = w & 0x3FFFFFC
            if off & 0x2000000: off -= 0x4000000
            ea = t0 + 4 * i
            if ea + off == t: print(f"  bl at {ea:08X} in {owner(ea)}")
