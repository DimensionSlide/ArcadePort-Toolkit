#!/usr/bin/env python3
"""Build the compact ROM-free compatibility table for ArcadePortBuilder.

Input: compatibility.csv from tools/analyze.py. Output: a deflate-compressed
table (compat.zz) with machine names, clone parents, six verdicts per machine
and one short reason per verdict. No ROM data is included.
"""
import csv, struct, sys, zlib

TARGETS = ("windows", "ps1", "saturn", "saturn_4mb", "dreamcast", "n64")
V = {"yes": 0, "maybe": 1, "no": 2}
LIMIT = 84

def short(reason: str) -> str:
    r = reason.split("; ")[0].strip() if reason else ""
    if len(r) > LIMIT:
        r = r[:LIMIT - 3].rsplit(" ", 1)[0] + "..."
    return r.encode("ascii", "replace").decode("ascii")

def main() -> int:
    src, dst = sys.argv[1], sys.argv[2]
    rows = sorted(csv.DictReader(open(src, encoding="utf-8")), key=lambda r: r["name"])
    pool = bytearray(b"\0")
    offs = {"": 0}
    def put(s: str) -> int:
        if s not in offs:
            offs[s] = len(pool)
            pool.extend(s.encode("ascii", "replace") + b"\0")
        return offs[s]
    recs = bytearray()
    for r in rows:
        recs += struct.pack("<I", put(r["name"]))
        recs += struct.pack("<I", put(r["cloneof"]))
        v = 0
        rs = []
        for i, t in enumerate(TARGETS):
            v |= V.get(r[t], 1) << (2 * i)
            rs.append(put(short(r[t + "_reasons"])))
        recs += struct.pack("<H", v)
        for x in rs:
            recs += struct.pack("<I", x)
    raw = b"APCT" + struct.pack("<II", len(rows), len(pool)) + bytes(pool) + bytes(recs)
    comp = zlib.compress(raw, 9)
    open(dst, "wb").write(comp)
    print(f"{len(rows)} machines, raw {len(raw)} bytes, compressed {len(comp)} bytes")
    return 0

if __name__ == "__main__":
    sys.exit(main())
