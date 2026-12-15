#!/usr/bin/env python3
"""Score a few synthetic machines against the committed rules."""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from analyze import Cpu, Display, Machine, load_rules, score_machine  # noqa: E402


def machine(**kwargs) -> Machine:
    base = dict(
        name="synthetic",
        description="synthetic",
        sourcefile="synthetic/board.cpp",
        runnable=True,
    )
    base.update(kwargs)
    return Machine(**base)


def main() -> int:
    rules = load_rules(ROOT / "config" / "scoring.toml")
    tiny = machine(
        cpus=[Cpu("Zilog Z80", 3_000_000, "Z80", "maincpu")],
        displays=[Display(224, 288, 60.606060, "raster")],
        regions={"maincpu": 16384, "gfx": 8192},
        players="1",
    )
    scores = score_machine(tiny, rules)
    if scores["windows"][0] != "yes":
        print("tiny Z80 should be yes on windows:", scores["windows"])
        return 1
    if scores["ps1"][0] == "no":
        print("tiny Z80 should not be a hard no on ps1:", scores["ps1"])
        return 1

    huge = machine(
        name="huge",
        cpus=[
            Cpu("Motorola MC68000", 12_000_000, "M68000", "maincpu"),
            Cpu("Zilog Z80", 8_000_000, "Z80", "audiocpu"),
        ],
        displays=[Display(384, 224, 59.637405, "raster")],
        regions={"maincpu": 1_500_000, "gfx": 12_000_000, "audiocpu": 65536},
        sourcefile="capcom/cps2.cpp",
    )
    scores = score_machine(huge, rules)
    if scores["ps1"][0] != "no":
        print("huge graphics should be no on ps1:", scores["ps1"])
        return 1
    if "encrypt" not in scores["windows"][1]:
        print("cps2 driver trait missing:", scores["windows"])
        return 1
    if scores["windows"][0] == "yes":
        print("planned 68000 should not be yes:", scores["windows"])
        return 1

    mech = machine(name="mech", ismechanical=True)
    if score_machine(mech, rules)["dreamcast"][0] != "no":
        print("mechanical should be no")
        return 1
    print("analyze fixture: ok")
    for name, (verdict, reason) in score_machine(tiny, rules).items():
        print(f"  tiny {name}: {verdict}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
