#!/usr/bin/env python3
"""List the MAME set names ArcadePort can port, read from the set tables in the repo.

Used by tools/make_compat.py so the compatibility table reports Windows = yes
for every set the toolkit actually ports. Names and titles only, no ROM data.
"""
import os, re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def supported_sets():
    names = ["offroad", "offroadt", "offroadt2p"]
    for fn in sorted(os.listdir(os.path.join(ROOT, "src", "boards"))):
        if not fn.endswith("_sets.inc"):
            continue
        text = open(os.path.join(ROOT, "src", "boards", fn), encoding="utf-8").read()
        if fn == "pacman_sets.inc":
            text = text[text.index("pm_sets[] = {"):]
        if fn == "frogger_sets.inc":
            # ROM file names such as "frogger.26" are not sets; sets are listed in the set table.
            pass
        for m in re.finditer(r'\{\s*(?:[A-Z0-9_]+(?:\s*\+\s*[0-9]+)?\s*,\s*)?"([a-z0-9_]+)"\s*,\s*(?:"[a-z0-9_]*"|NULL)\s*,\s*"', text):
            names.append(m.group(1))
        if fn == "daytona_sets.inc":
            for m in re.finditer(r'\{\s*"(daytona[a-z0-9]*)"\s*,\s*"daytona"', text):
                names.append(m.group(1))
    cps2 = open(os.path.join(ROOT, "src", "boards", "cps2.c"), encoding="utf-8").read()
    m = re.search(r'set_names\[\] = \{([^}]*)\}', cps2)
    if m:
        names += re.findall(r'"([a-z0-9_]+)"', m.group(1))
    names += re.findall(r'\{\s*"(dd(?:tod|som)[a-z0-9]*)"', cps2)
    out = []
    for n in names:
        if n not in out:
            out.append(n)
    return out

if __name__ == "__main__":
    s = supported_sets()
    print(len(s))
    print(" ".join(s))
