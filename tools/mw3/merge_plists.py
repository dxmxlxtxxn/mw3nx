"""Merge the pipeline lists players' games sent with the anonymous performance reports (ev=plist) into the lists the
NSP ships (data/pipelines/<map>.bin).

Each list arrives as one or more form rows: "v=..;g=sp|mp;map=..;ev=plist;lv=..;rs=..;n=..;bytes=..;part=i/c;run=..;
data=<base64url of the zlib-compressed list>;k=<FNV-1a of salt + line>". Rows whose checksum does not match are
dropped, the parts of each (run, map, n) are joined, and every record of every list for a level is merged into one
file: the shipped one (if any) first, then new records, one per distinct record, in the order first seen. Lists of
another format version or record size than the level's file are skipped and reported.

The lists hold pipeline state keys and shader fingerprints: no game data.

usage: python3 -I tools/mw3/merge_plists.py RESPONSES.xlsx|.csv [--out data/pipelines] [--game sp|mp] [--dry-run]
"""
import argparse
import base64
import collections
import csv
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SALT = "mw3nx perf report|1"


def fnv(text):
    h = 2166136261
    for c in text.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return h


def rows(path):
    if path.lower().endswith(".csv"):
        with open(path, newline="", encoding="utf-8") as f:
            for r in csv.reader(f):
                for cell in r:
                    if "ev=plist" in cell:
                        yield cell
        return
    import openpyxl  # only for .xlsx
    wb = openpyxl.load_workbook(path, read_only=True)
    for ws in wb:
        for r in ws.iter_rows(values_only=True):
            for cell in r:
                if isinstance(cell, str) and "ev=plist" in cell:
                    yield cell


def parse(line):
    line = line.strip()
    cut = line.rfind(";k=")
    try:
        if cut < 0 or fnv(SALT + line[:cut]) != int(line[cut + 3:], 16):
            return None
    except ValueError:
        return None  # a damaged checksum
    fields = {}
    for pair in line[:cut].split(";"):
        key, _, value = pair.partition("=")
        fields[key] = value
    return fields


def read_list(path):
    data = open(path, "rb").read()
    magic, version, size, count = struct.unpack("<4I", data[:16])
    if len(data) != 16 + size * count:
        raise ValueError(f"{path}: not a list")
    return magic, version, size, [data[16 + i * size:16 + (i + 1) * size] for i in range(count)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("responses")
    ap.add_argument("--out", default=os.path.join(ROOT, "data", "pipelines"))
    ap.add_argument("--game", choices=["sp", "mp"], help="only this game's lists")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    parts = collections.defaultdict(dict)  # (game, run, map, n) -> {index: (count, fields)}
    bad = 0
    for line in rows(args.responses):
        f = parse(line)
        if not f:
            bad += 1
            continue
        if args.game and f.get("g") != args.game:
            continue
        index, _, count = f.get("part", "1/1").partition("/")
        parts[(f.get("g"), f.get("run"), f["map"], f.get("n"))][int(index)] = (int(count), f)

    lists = collections.defaultdict(list)  # map -> [(game, version, size, records, version_string)]
    incomplete = 0
    for (game, run, level, n), got in parts.items():
        count = next(iter(got.values()))[0]
        if sorted(got) != list(range(1, count + 1)):
            incomplete += 1
            continue
        text = "".join(got[i][1].get("data", "") for i in range(1, count + 1))
        try:
            raw = zlib.decompress(base64.urlsafe_b64decode(text + "=" * (-len(text) % 4)))
        except (ValueError, zlib.error):
            incomplete += 1
            continue
        if len(raw) < 16:
            incomplete += 1
            continue
        magic, version, size, count_records = struct.unpack("<4I", raw[:16])
        if len(raw) != 16 + size * count_records:
            incomplete += 1
            continue
        records = [raw[16 + i * size:16 + (i + 1) * size] for i in range(count_records)]
        lists[level].append((game, magic, version, size, records, got[1][1].get("v", "?")))

    print(f"lists: {sum(len(v) for v in lists.values())} complete, {incomplete} incomplete, {bad} rows with a bad "
          f"checksum")
    for level in sorted(lists):
        path = os.path.join(args.out, level + ".bin")
        if os.path.exists(path):
            magic, version, size, merged = read_list(path)
        else:
            magic, version, size, merged = lists[level][0][1], lists[level][0][2], lists[level][0][3], []
        before = len(merged)
        seen = set(merged)
        skipped = 0
        for game, m, v, s, records, vstring in lists[level]:
            if (m, v, s) != (magic, version, size):
                skipped += 1
                continue
            for r in records:
                if r not in seen:
                    seen.add(r)
                    merged.append(r)
        print(f"  {level}: {len(lists[level])} list(s), {before} -> {len(merged)} records"
              f"{f', {skipped} of another format skipped' if skipped else ''}")
        if not args.dry_run and len(merged) > before:
            os.makedirs(args.out, exist_ok=True)
            with open(path + ".tmp", "wb") as out:
                out.write(struct.pack("<4I", magic, version, size, len(merged)))
                out.write(b"".join(merged))
            os.replace(path + ".tmp", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
