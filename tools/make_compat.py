#!/usr/bin/env python3
"""Build the compact ROM-free compatibility table for ArcadePortBuilder.

Input: compatibility.csv from tools/analyze.py. Output: a deflate-compressed
table (compat.zz) with machine names, clone parents, six verdicts per machine
and one short reason per verdict. No ROM data is included.
"""
import csv, struct, sys, zlib

sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from compat_supported import supported_sets

PORTED_REASON = "ported by ArcadePort: runs on Windows as a standalone exe"

TARGETS = ("windows", "ps1", "saturn", "saturn_4mb", "dreamcast", "n64")
V = {"yes": 0, "maybe": 1, "no": 2}
LIMIT = 84

def short(reason: str) -> str:
    r = reason.split("; ")[0].strip() if reason else ""
    if len(r) > LIMIT:
        r = r[:LIMIT - 3].rsplit(" ", 1)[0] + "..."
    return r.encode("ascii", "replace").decode("ascii")

def read_zz(path: str):
    """Decode an existing compat.zz back into analyzer-style rows."""
    raw = zlib.decompress(open(path, "rb").read())
    assert raw[:4] == b"APCT"
    n, pl = struct.unpack("<II", raw[4:12])
    pool = raw[12:12 + pl]
    recs = raw[12 + pl:]
    def s(o):
        return pool[o:pool.index(b"\0", o)].decode("ascii", "replace")
    names = ("yes", "maybe", "no")
    rows = []
    for i in range(n):
        r = recs[i * 34:(i + 1) * 34]
        no, co = struct.unpack("<II", r[:8])
        v = struct.unpack("<H", r[8:10])[0]
        rs = struct.unpack("<6I", r[10:34])
        row = {"name": s(no), "cloneof": s(co)}
        for k, t in enumerate(TARGETS):
            row[t] = names[(v >> (2 * k)) & 3]
            row[t + "_reasons"] = s(rs[k])
        rows.append(row)
    return rows

def mark_ported(rows) -> int:
    """Phase 20: sets the toolkit ports are Windows = yes, whatever the analyzer guessed."""
    ported = set(supported_sets())
    hit = 0
    for r in rows:
        if r["name"] in ported:
            hit += 1
            if r["windows"] != "yes" or r["windows_reasons"] != PORTED_REASON:
                r["windows"] = "yes"
                r["windows_reasons"] = PORTED_REASON
    return hit

def encode(rows) -> bytes:
    rows = sorted(rows, key=lambda r: r["name"])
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
    print(f"{len(rows)} machines, raw {len(raw)} bytes, compressed {len(comp)} bytes")
    return comp

def main() -> int:
    if len(sys.argv) == 4 and sys.argv[1] == "--update-zz":
        rows = read_zz(sys.argv[2])
        hit = mark_ported(rows)
        open(sys.argv[3], "wb").write(encode(rows))
        print(f"{hit} ported sets marked Windows = yes")
        return 0
    if len(sys.argv) != 3:
        print("usage: make_compat.py compatibility.csv compat.zz | make_compat.py --update-zz in.zz out.zz")
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    rows = list(csv.DictReader(open(src, encoding="utf-8")))
    mark_ported(rows)
    open(dst, "wb").write(encode(rows))
    return 0

if __name__ == "__main__":
    sys.exit(main())
