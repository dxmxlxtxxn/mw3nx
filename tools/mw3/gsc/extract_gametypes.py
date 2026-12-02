"""MW3 (IW5, Xbox 360) gametype scripts out of zones, as gsc-tool .gscbin files (magic "GSC\\0", then compressedLen,
len, bytecodeLen as little-endian u32 for Xbox 360, the zlib'd source buffer, the bytecode).

In a zone a ScriptFile asset is: name ptr (-1), compressedLen, len, bytecodeLen, buffer ptr (-1), bytecode ptr (-1),
then the name, the compressed buffer and the bytecode inline. Only gametype scripts keep their names on the console
(the rest are numbered), so this takes maps/mp/gametypes/*. Later zones win (pass patch_mp after common_mp).

usage: python -I extract_gametypes.py <out dir> <zone>...
"""
import os
import re
import struct
import sys

NAME = re.compile(rb"maps/mp/gametypes/[a-z0-9_]+\0")


def main():
    out = sys.argv[1]
    found = {}
    for path in sys.argv[2:]:
        z = open(path, "rb").read()
        for m in NAME.finditer(z):
            s = m.start()
            ptr, clen, ln, blen, bptr, bcptr = struct.unpack_from(">IIIIII", z, s - 24)
            if ptr != 0xFFFFFFFF or bptr != 0xFFFFFFFF or bcptr != 0xFFFFFFFF or not (0 < clen < 1 << 24):
                continue
            name = m.group()[:-1].decode()
            body = m.end()
            buf = z[body:body + clen]
            code = z[body + clen:body + clen + blen]
            found[name] = (clen, ln, blen, buf, code, os.path.basename(path))
    for name, (clen, ln, blen, buf, code, zone) in sorted(found.items()):
        dst = os.path.join(out, name + ".gscbin")
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f:
            f.write(b"GSC\0" + struct.pack("<III", clen, ln, blen) + buf + code)
        print(f"{name} ({zone})")


if __name__ == "__main__":
    main()
