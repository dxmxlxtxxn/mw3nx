"""Every MW3 (IW5, Xbox 360) script out of zones, as gsc-tool .gscbin files under their path names.

A ScriptFile asset in a zone: name ptr (-1), compressedLen, len, bytecodeLen, buffer ptr (-1), bytecode ptr (-1), then
the name, the zlib'd source buffer and the bytecode inline. On the console most names are token ids ("6"): gsc-tool's
own table for iw5 Xbox 360 (src/gsc/engine/iw5_xb_token.cpp: { 0x0006, "common_scripts/utility" }) gives their paths.
Later zones win (pass patch_mp after common_mp). Output: <out>/<path>.gscbin, gsc-tool's format (magic "GSC\\0",
compressedLen, len, bytecodeLen as little-endian u32 for the Xbox 360, buffer, bytecode).

usage: python -I extract_scripts.py <iw5_xb_token.cpp> <out dir> <zone>...
"""
import os
import re
import struct
import sys

ASSET = re.compile(re.escape(b"\xff\xff\xff\xff") + rb"(.{12})" + re.escape(b"\xff" * 8) + rb"([\x20-\x7e]{1,128})\0",
                   re.S)


def main():
    table, out, zones = sys.argv[1], sys.argv[2], sys.argv[3:]
    tokens = {int(i, 16): n for i, n in re.findall(r'\{\s*0x([0-9A-Fa-f]+),\s*"([^"]+)"\s*\}', open(table).read())}
    found = {}
    for path in zones:
        z = open(path, "rb").read()
        for m in ASSET.finditer(z):
            clen, ln, blen = struct.unpack(">III", m.group(1))
            if not (0 < clen < 1 << 24 and 0 < ln < 1 << 26 and 0 < blen < 1 << 24):
                continue
            name = m.group(2).decode()
            if name.isdigit():
                name = tokens.get(int(name), name)
            body = m.end()
            found[name] = (clen, ln, blen, z[body:body + clen], z[body + clen:body + clen + blen])
    for name, (clen, ln, blen, buf, code) in sorted(found.items()):
        dst = os.path.join(out, name + ".gscbin")
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(b"GSC\0" + struct.pack("<III", clen, ln, blen) + buf + code)
    unnamed = sum(1 for n in found if n.isdigit())
    print(f"{len(found)} scripts ({unnamed} without a name in the table)")


if __name__ == "__main__":
    main()
