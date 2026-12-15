#!/usr/bin/env python3
"""Run a sample of the MIT-licensed SingleStepTests 8086 v1 suite.

The gzipped JSON is fetched into the cache on demand and is not committed.
Opcodes whose 8086 encoding is not the 80186 instruction (the 60-6F, C0, C1,
C8, C9 aliases, plus PUSH SP) are skipped and reported.
"""

from __future__ import annotations

import argparse
import ctypes
import gzip
import json
import sys
import urllib.request
from collections import defaultdict
from pathlib import Path

BASE = "https://raw.githubusercontent.com/SingleStepTests/8086/main/v1/{name}"
SKIP = {
    "54",  # 8086 pushes the post-decrement SP; the 80186 pushes the original
    "60", "61", "62", "63", "64", "65", "66", "67",
    "68", "69", "6A", "6B", "6C", "6D", "6E", "6F",
    "C0", "C1", "C8", "C9",
    "D8", "D9", "DA", "DB", "DC", "DD", "DE", "DF",  # ESC / FPU
    "F1",
}

REG_FIELDS = [
    ("ax", "ax"), ("cx", "cx"), ("dx", "dx"), ("bx", "bx"),
    ("sp", "sp"), ("bp", "bp"), ("si", "si"), ("di", "di"),
    ("es", "es"), ("cs", "cs"), ("ss", "ss"), ("ds", "ds"),
    ("ip", "ip"), ("flags", "flags"),
]


class I186(ctypes.Structure):
    _fields_ = [
        ("ax", ctypes.c_uint16), ("cx", ctypes.c_uint16),
        ("dx", ctypes.c_uint16), ("bx", ctypes.c_uint16),
        ("sp", ctypes.c_uint16), ("bp", ctypes.c_uint16),
        ("si", ctypes.c_uint16), ("di", ctypes.c_uint16),
        ("es", ctypes.c_uint16), ("cs", ctypes.c_uint16),
        ("ss", ctypes.c_uint16), ("ds", ctypes.c_uint16),
        ("ip", ctypes.c_uint16), ("flags", ctypes.c_uint16),
        ("halted", ctypes.c_uint8),
        ("_pad", ctypes.c_uint8 * 3),
        ("bus", ctypes.c_void_p),
    ]


def group_of(opcode: str) -> str:
    base, _, sub = opcode.partition(".")
    n = int(base, 16)
    if n in (0xF6, 0xF7) and sub in "4567":
        return "mul-div"
    if n in (0xD0, 0xD1, 0xD2, 0xD3):
        return "shift"
    if n in (0x80, 0x81, 0x82, 0x83):
        return "alu-imm"
    if n in (0xFE, 0xFF):
        return "inc-call-push"
    if n in range(0x60, 0x70) or n in (0xC0, 0xC1, 0xC8, 0xC9):
        return "80186-only"
    if n < 0x40:
        return "alu"
    if n < 0x50:
        return "inc-dec"
    if n < 0x60:
        return "push-pop"
    if n < 0x80:
        return "jcc"
    if n < 0x90:
        return "mov-group"
    if n < 0xA0:
        return "convert-flags"
    if n < 0xB0:
        return "string-moffs"
    if n < 0xC0:
        return "mov-imm"
    if n < 0xD0:
        return "control"
    if n < 0xE0:
        return "shift-bcd"
    if n < 0xF0:
        return "loop-io-branch"
    return "group-f"


def load_lib(path: Path):
    lib = ctypes.CDLL(str(path))
    lib.i186_reset.argtypes = [ctypes.POINTER(I186)]
    lib.i186_step.argtypes = [ctypes.POINTER(I186)]
    lib.i186_bind_flat.argtypes = [ctypes.POINTER(I186)]
    lib.i186_flat_mem = (ctypes.c_uint8 * (1 << 20)).in_dll(lib, "i186_flat_mem")
    return lib


GROUPS = {"80", "81", "82", "83", "D0", "D1", "D2", "D3", "F6", "F7", "FE", "FF"}


def expand(opcodes: list[str]) -> list[str]:
    out = []
    for op in opcodes:
        if op in GROUPS:
            out.extend(f"{op}.{i}" for i in range(8))
        else:
            out.append(op)
    return out


def fetch(op: str, cache: Path) -> list:
    dest = cache / f"{op}.json.gz"
    if not dest.exists() or dest.stat().st_size < 100:
        dest.parent.mkdir(parents=True, exist_ok=True)
        urllib.request.urlretrieve(BASE.format(name=f"{op}.json.gz"), dest)
    with gzip.open(dest, "rt", encoding="utf-8") as fh:
        return json.load(fh)


def run_one(lib, cpu, mem, test) -> str | None:
    ctypes.memset(mem, 0, 1 << 20)
    init = test["initial"]
    for name, field in REG_FIELDS:
        setattr(cpu, field, int(init["regs"][name]) & 0xFFFF)
    cpu.halted = 0
    for addr, val in init["ram"]:
        mem[int(addr) & 0xFFFFF] = int(val) & 0xFF
    lib.i186_bind_flat(ctypes.byref(cpu))
    lib.i186_step(ctypes.byref(cpu))
    final = test["final"]
    for name, value in final.get("regs", {}).items():
        got = getattr(cpu, name)
        if got != (int(value) & 0xFFFF):
            return f"{name} got {got:04x} want {int(value) & 0xFFFF:04x}"
    for addr, val in final.get("ram", []):
        got = mem[int(addr) & 0xFFFFF]
        if got != (int(val) & 0xFF):
            return f"ram[{int(addr):05x}] got {got:02x} want {int(val) & 0xFF:02x}"
    return None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--lib", type=Path, required=True)
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache" / "arcadeport" / "8086-v1")
    parser.add_argument("--per-opcode", type=int, default=8)
    parser.add_argument("--opcodes", help="comma-separated hex opcodes, default all with a v1 file")
    args = parser.parse_args()
    lib = load_lib(args.lib)
    cpu = I186()
    mem = lib.i186_flat_mem
    if args.opcodes:
        opcodes = expand([p.strip().upper() for p in args.opcodes.split(",") if p.strip()])
    else:
        opcodes = expand([f"{i:02X}" for i in range(256)])
    groups = defaultdict(lambda: [0, 0])
    skipped = []
    failures = []
    for op in opcodes:
        if op in SKIP:
            skipped.append(op)
            continue
        try:
            tests = fetch(op, args.cache)
        except Exception as exc:  # noqa: BLE001
            skipped.append(f"{op} ({exc.__class__.__name__})")
            continue
        take = tests[: args.per_opcode]
        for test in take:
            err = run_one(lib, cpu, mem, test)
            g = group_of(op)
            groups[g][1] += 1
            if err:
                groups[g][0] += 1
                if len(failures) < 12:
                    failures.append(f"{op} {test.get('name', '')}: {err}")
    print("opcode group        fail/ran")
    total_f = total_n = 0
    for name in sorted(groups):
        f, n = groups[name]
        total_f += f
        total_n += n
        print(f"  {name:<18} {f}/{n}")
    print(f"total                {total_f}/{total_n}")
    print(f"skipped opcodes      {len(skipped)}: {', '.join(skipped)}")
    if failures:
        print("first failures:")
        for line in failures:
            print(" ", line)
    return 1 if total_f else 0


if __name__ == "__main__":
    raise SystemExit(main())
