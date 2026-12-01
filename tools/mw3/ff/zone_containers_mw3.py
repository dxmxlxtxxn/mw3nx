"""Every shader of MW3 (IW5, Xbox 360) zones as tools/xenosrecomp's mw2_hlsl input, as tools/mw2shaders/zone_containers.cpp
writes them for MW2: the D3D container (0x102A11xx, container[+4] bytes) followed by the physical part
(container[+8] bytes), named <ps|vs>_<xxh3_64 of the blob>.bin.

MW3 streams them as MW2 does: the physical part, then the load def's cached part (the D3D object), whose container
header sits at +40 in a pixel shader's and at +872 in a vertex shader's. Without an IW5 zone walker, the zone is
scanned for container tags and each is taken only when that layout holds exactly: the object's leading bytes (40 /
872) are all zero (pointers and runtime fields, cleared in a zone) and the physical part ends right where the object
begins. Anything else is counted as unreadable.

usage: python -I zone_containers_mw3.py <out dir> <zone>...
"""
import os
import re
import struct
import sys

import xxhash

TAG = re.compile(re.escape(bytes.fromhex("102a11")))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    written = set()
    for path in sys.argv[2:]:
        z = open(path, "rb").read()
        found = fresh = bad = 0
        for m in TAG.finditer(z):
            h = m.start()
            kind = z[h + 3]
            if kind not in (0, 1) or h + 12 > len(z):
                continue
            pixel = kind == 0
            lead = 40 if pixel else 872
            cs, ps = struct.unpack_from(">II", z, h + 4)
            obj = h - lead
            if not (12 <= cs < 0x10000 and 0 < ps < 0x100000) or obj - ps < 0 or h + cs > len(z):
                bad += 1
                continue
            if any(z[obj:h]):
                bad += 1
                continue
            blob = z[h:h + cs] + z[obj - ps:obj]
            found += 1
            hsh = xxhash.xxh3_64_intdigest(blob)
            if hsh in written:
                continue
            written.add(hsh)
            fresh += 1
            with open(os.path.join(out, f"{'ps' if pixel else 'vs'}_{hsh:016x}.bin"), "wb") as f:
                f.write(blob)
        print(f"{os.path.basename(path)}: {found} shaders, {fresh} new, {bad} unreadable")
    print(f"{len(written)} distinct containers")


if __name__ == "__main__":
    main()
