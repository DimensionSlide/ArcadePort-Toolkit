#!/usr/bin/env python3
"""Score MAME machines against ArcadePort targets.

Reads an official MAME -listxml (default: the 0.289 lx archive) from a cache
outside the repository. Does not write the XML back into the tree.
"""

from __future__ import annotations

import argparse
import csv
import sys
import tomllib
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from dataclasses import dataclass, field
from pathlib import Path

LISTXML_URL = "https://github.com/mamedev/mame/releases/download/mame0289/mame0289lx.zip"
LISTXML_NAME = "mame0289.xml"
TARGET_ORDER = ("windows", "ps1", "saturn", "saturn_4mb", "dreamcast", "n64")


@dataclass
class Cpu:
    name: str
    clock: int
    family: str
    tag: str


@dataclass
class Audio:
    name: str
    clock: int


@dataclass
class Display:
    width: int
    height: int
    refresh: float | None
    kind: str


@dataclass
class Machine:
    name: str
    description: str = ""
    year: str = ""
    manufacturer: str = ""
    sourcefile: str = ""
    cloneof: str = ""
    romof: str = ""
    isbios: bool = False
    isdevice: bool = False
    ismechanical: bool = False
    runnable: bool = True
    players: str = ""
    cpus: list[Cpu] = field(default_factory=list)
    audio: list[Audio] = field(default_factory=list)
    displays: list[Display] = field(default_factory=list)
    regions: dict[str, int] = field(default_factory=dict)
    ram_bytes: int | None = None
    emulation: str = ""


def parse_bool(value: str | None, default: bool = False) -> bool:
    if value is None:
        return default
    return value == "yes"


def cpu_family(name: str, rules: dict) -> str:
    folded = name.lower().replace(" ", "").replace("-", "").replace("_", "")
    for needle in rules["policy"].get("protection_substrings", []):
        if needle.lower().replace(" ", "") in folded:
            return "MCU"
    if "z80" in folded:
        return "Z80"
    if "80186" in folded or "80188" in folded:
        return "I80186"
    if "8086" in folded or "8088" in folded or "v30" in folded or "v20" in folded:
        return "I8086"
    if "68000" in folded or "68010" in folded:
        return "M68000"
    if "6809" in folded:
        return "M6809"
    if "65c02" in folded or "6502" in folded:
        return "M6502"
    return "OTHER"


def classify_region(name: str) -> str:
    n = name.lower()
    if any(s in n for s in ("gfx", "sprite", "tile", "char", "obj")):
        return "gfx"
    if "cpu" in n or "master" in n or "slave" in n or "program" in n:
        return "code"
    if any(s in n for s in ("qsound", "pcm", "oki", "sample", "sound", "audio")):
        return "audio"
    return "other"


def load_rules(path: Path) -> dict:
    with path.open("rb") as fh:
        rules = tomllib.load(fh)
    targets = rules["targets"]
    pending = True
    while pending:
        pending = False
        for name, spec in list(targets.items()):
            parent_name = spec.get("inherits")
            if not parent_name:
                continue
            parent = targets[parent_name]
            if parent.get("inherits"):
                pending = True
                continue
            merged = dict(parent)
            merged.update({k: v for k, v in spec.items() if k != "inherits"})
            targets[name] = merged
    rules["supported"] = set(rules["policy"]["supported"])
    rules["planned"] = set(rules["policy"]["planned"])
    return rules


def _int(text: str | None, base: int, default: int = 0) -> int:
    if text is None or text == "":
        return default
    try:
        return int(text, base)
    except ValueError:
        return default


def parse_machine(el: ET.Element, rules: dict) -> Machine:
    m = Machine(
        name=el.get("name") or "",
        description=(el.findtext("description") or "").strip(),
        year=(el.findtext("year") or "").strip(),
        manufacturer=(el.findtext("manufacturer") or "").strip(),
        sourcefile=el.get("sourcefile") or "",
        cloneof=el.get("cloneof") or "",
        romof=el.get("romof") or "",
        isbios=parse_bool(el.get("isbios")),
        isdevice=parse_bool(el.get("isdevice")),
        ismechanical=parse_bool(el.get("ismechanical")),
        runnable=parse_bool(el.get("runnable"), True),
    )
    for chip in el.findall("chip"):
        kind = chip.get("type") or ""
        name = chip.get("name") or ""
        clock = _int(chip.get("clock"), 10, 0)
        if kind == "cpu":
            m.cpus.append(Cpu(name, clock, cpu_family(name, rules), chip.get("tag") or ""))
        elif kind == "audio":
            m.audio.append(Audio(name, clock))
    for disp in el.findall("display"):
        refresh = disp.get("refresh")
        m.displays.append(
            Display(
                width=_int(disp.get("width"), 10, 0),
                height=_int(disp.get("height"), 10, 0),
                refresh=float(refresh) if refresh else None,
                kind=disp.get("type") or "",
            )
        )
    inp = el.find("input")
    if inp is not None and inp.get("players"):
        m.players = inp.get("players") or ""
    regions: dict[str, int] = {}
    for rom in el.findall("rom"):
        region = rom.get("region") or "?"
        regions[region] = regions.get(region, 0) + _int(rom.get("size"), 10, 0)
    m.regions = regions
    defaults = []
    others = []
    for ram in el.findall("ramoption"):
        size = _int((ram.text or "").strip(), 10, 0)
        if size <= 0:
            continue
        if ram.get("default") == "yes":
            defaults.append(size)
        else:
            others.append(size)
    if defaults:
        m.ram_bytes = min(defaults)
    elif others:
        m.ram_bytes = min(others)
    driver = el.find("driver")
    if driver is not None:
        m.emulation = driver.get("emulation") or ""
    return m


def iter_machines(xml_path: Path, rules: dict):
    for _event, el in ET.iterparse(xml_path, events=("end",)):
        if el.tag != "machine":
            continue
        yield parse_machine(el, rules)
        el.clear()


def resolve_regions(name: str, machines: dict[str, Machine], seen: set[str] | None = None) -> dict[str, int]:
    if seen is None:
        seen = set()
    if name in seen or name not in machines:
        return {}
    seen.add(name)
    m = machines[name]
    regions = dict(m.regions)
    parent = m.romof
    if parent:
        for key, value in resolve_regions(parent, machines, seen).items():
            regions.setdefault(key, value)
    return regions


def fmt_bytes(n: float) -> str:
    n = int(n)
    if n >= 1024 * 1024:
        return f"{n / 1048576:.2f} MiB"
    if n >= 1024:
        return f"{n / 1024:.1f} KiB"
    return f"{n} B"


def audio_class(name: str, rules: dict) -> str:
    folded = name.lower()
    audio = rules["audio"]
    if any(s in folded for s in audio["ignore_substrings"]):
        return "ignore"
    if any(s in folded for s in audio["custom_substrings"]):
        return "custom"
    if any(s in folded for s in audio["standard_substrings"]):
        return "standard"
    return "unknown"


def work_ram(m: Machine, families: list[str]) -> int:
    if m.ram_bytes:
        return m.ram_bytes
    if any(f in ("M68000", "I80186", "I8086") for f in families):
        return 512 * 1024
    if families and all(f in ("Z80", "M6809", "M6502", "MCU") for f in families):
        return 64 * 1024 * max(1, len(families))
    return 256 * 1024


def expansion_for(region: str, families: list[str], rules: dict) -> float:
    table = rules["expansion"]
    n = region.lower()
    if any(s in n for s in ("audio", "sound")) and len(families) > 1:
        for fam in reversed(families):
            if fam != families[0]:
                return float(table.get(fam, table["default"]))
    if "slave" in n and "Z80" in families:
        return float(table.get("Z80", table["default"]))
    primary = families[0] if families else "default"
    return float(table.get(primary, table["default"]))


def score_machine(m: Machine, rules: dict, regions: dict[str, int] | None = None) -> dict[str, tuple[str, str]]:
    regions = m.regions if regions is None else regions
    policy = rules["policy"]
    families = [c.family for c in m.cpus]
    code_bytes = 0
    gfx_bytes = 0
    audio_bytes = 0
    other_bytes = 0
    expanded = 0.0
    for name, size in regions.items():
        kind = classify_region(name)
        if kind == "code":
            code_bytes += size
            expanded += size * expansion_for(name, families, rules)
        elif kind == "gfx":
            gfx_bytes += size
        elif kind == "audio":
            audio_bytes += size
        else:
            other_bytes += size
    out: dict[str, tuple[str, str]] = {}
    for target_name in TARGET_ORDER:
        target = rules["targets"][target_name]
        hard: list[str] = []
        soft: list[str] = []
        notes: list[str] = []
        if m.isdevice or m.isbios:
            out[target_name] = ("no", "BIOS or device, not a runnable game")
            continue
        if m.ismechanical:
            out[target_name] = ("no", "mechanical machine; the mechanism is not part of a software port")
            continue
        if not m.runnable:
            out[target_name] = ("no", "machine is marked not runnable")
            continue
        if not m.cpus:
            hard.append("no CPU to recompile")
        for cpu in m.cpus:
            if cpu.family in rules["supported"]:
                continue
            if cpu.family in rules["planned"]:
                soft.append(f"{cpu.name} is planned and has no translator yet")
            elif cpu.family == "MCU":
                soft.append(f"{cpu.name} looks like a protection MCU and has no translator yet")
            else:
                hard.append(f"{cpu.name} is outside the translator plan")
        demand = 0.0
        for cpu in m.cpus:
            cost = float(rules["cpu_cost"].get(cpu.family, rules["cpu_cost"]["default"]))
            demand += (cpu.clock / 1_000_000.0) * cost
        budget = float(target["cpu_mips"])
        if demand > budget * float(policy["cpu_hard_ratio"]):
            hard.append(
                f"CPU demand {demand:.1f} MIPS is over {policy['cpu_hard_ratio']}x the {budget:.0f} MIPS budget"
            )
        elif demand > budget * float(policy["cpu_soft_ratio"]):
            soft.append(
                f"CPU demand {demand:.1f} MIPS exceeds {policy['cpu_soft_ratio']:.0%} of the {budget:.0f} MIPS budget"
            )
        else:
            notes.append(f"CPU demand {demand:.1f} MIPS fits in {budget:.0f}")
        width = m.displays[0].width if m.displays else 0
        height = m.displays[0].height if m.displays else 0
        refresh = m.displays[0].refresh if m.displays else None
        bpp = int(target["framebuffer_bpp"])
        buffers = 2 if target.get("double_buffer", True) else 1
        fb = width * height * bpp * buffers
        if len(m.displays) > 1:
            soft.append(f"{len(m.displays)} displays")
        if width and height:
            if width > int(target["max_width"]) or height > int(target["max_height"]):
                hard.append(f"{width}x{height} exceeds {target['max_width']}x{target['max_height']}")
            elif width > int(target["comfortable_width"]) or height > int(target["comfortable_height"]):
                soft.append(
                    f"{width}x{height} is above the comfortable {target['comfortable_width']}x{target['comfortable_height']}"
                )
            else:
                notes.append(f"{width}x{height} fits")
        if refresh is not None:
            delta = abs(refresh - float(policy["refresh_hz"]))
            if delta > float(policy["refresh_tolerance_hz"]):
                text = f"refresh {refresh:.2f} Hz is {delta:.2f} Hz away from {policy['refresh_hz']:.0f} Hz"
                if target.get("refresh_locked", True):
                    soft.append(text + "; this target presents at a fixed rate")
                else:
                    notes.append(text + "; the host can pace the simulation at the original rate")
            else:
                notes.append(f"refresh {refresh:.2f} Hz is within {policy['refresh_tolerance_hz']} Hz of 60")
        ram = int(target["ram"])
        vram = int(target["vram"])
        usable = int(ram * float(target.get("usable_ram_fraction", policy["usable_ram_default"])))
        work = work_ram(m, families)
        if fb <= vram:
            vram_left = vram - fb
            ram_fixed = work
        else:
            vram_left = vram
            ram_fixed = work + fb
        if gfx_bytes <= vram_left:
            notes.append(f"graphics {fmt_bytes(gfx_bytes)} fit in VRAM")
        elif gfx_bytes <= usable:
            soft.append(f"graphics {fmt_bytes(gfx_bytes)} exceed VRAM {fmt_bytes(vram)} but fit in RAM")
        else:
            hard.append(
                f"graphics {fmt_bytes(gfx_bytes)} fit in neither VRAM {fmt_bytes(vram)} nor RAM {fmt_bytes(ram)}"
            )
        if target.get("tmem_forces_maybe") and gfx_bytes > int(target.get("tmem", 0)):
            soft.append(f"textures must be sliced into {fmt_bytes(target.get('tmem', 0))} TMEM tiles")
        resident = ram_fixed + (0 if gfx_bytes <= vram_left else min(gfx_bytes, usable))
        if expanded + resident <= usable:
            notes.append(f"translated code {fmt_bytes(expanded)} fits with the working set")
        elif target.get("has_disc") and expanded <= int(policy["code_page_limit_bytes"]) and expanded <= ram * float(policy["code_hard_ratio"]):
            soft.append(
                f"translated code {fmt_bytes(expanded)} does not fit in {fmt_bytes(usable)} usable RAM and would be paged from disc"
            )
        else:
            hard.append(
                f"translated code {fmt_bytes(expanded)} does not fit in {fmt_bytes(ram)} RAM"
            )
        spu = int(target.get("spu_ram") or 0)
        if spu > 0 and audio_bytes > spu:
            if target.get("has_disc") or audio_bytes <= usable:
                soft.append(f"audio ROM {fmt_bytes(audio_bytes)} exceeds SPU RAM {fmt_bytes(spu)}")
            else:
                hard.append(f"audio ROM {fmt_bytes(audio_bytes)} exceeds SPU RAM {fmt_bytes(spu)}")
        driver = rules.get("drivers", {}).get(m.sourcefile, {})
        if driver.get("encryption"):
            soft.append(driver.get("note") or "program ROMs are encrypted")
        for chip in m.audio:
            kind = audio_class(chip.name, rules)
            if kind == "custom":
                soft.append(f"custom audio {chip.name} needs a hardware model")
            elif kind == "unknown":
                soft.append(f"unclassified audio {chip.name} needs a hardware model")
        if hard:
            out[target_name] = ("no", "; ".join(hard + soft))
        elif soft:
            out[target_name] = ("maybe", "; ".join(soft))
        else:
            out[target_name] = ("yes", "; ".join(notes) or "within the configured budgets")
    return out


def ensure_xml(cache: Path, url: str) -> Path:
    cache.mkdir(parents=True, exist_ok=True)
    xml_path = cache / LISTXML_NAME
    if xml_path.exists() and xml_path.stat().st_size > 1_000_000:
        return xml_path
    zip_path = cache / "mame0289lx.zip"
    if not zip_path.exists():
        print(f"fetching {url}", file=sys.stderr)
        urllib.request.urlretrieve(url, zip_path)
    print(f"extracting {zip_path}", file=sys.stderr)
    with zipfile.ZipFile(zip_path) as zf:
        member = LISTXML_NAME if LISTXML_NAME in zf.namelist() else zf.namelist()[0]
        with zf.open(member) as src, xml_path.open("wb") as dst:
            while True:
                chunk = src.read(1 << 20)
                if not chunk:
                    break
                dst.write(chunk)
    return xml_path


def report_text(m: Machine, scores: dict[str, tuple[str, str]], regions: dict[str, int]) -> str:
    lines = [
        f"{m.name}  {m.description}",
        f"year: {m.year}    manufacturer: {m.manufacturer}",
        f"source: {m.sourcefile}    cloneof: {m.cloneof or '-'}    players: {m.players or '-'}",
        "cpus:",
    ]
    for cpu in m.cpus:
        lines.append(f"  {cpu.name}  {cpu.clock} Hz  tag={cpu.tag}  family={cpu.family}")
    if m.audio:
        seen = []
        for a in m.audio:
            if a.name not in seen:
                seen.append(a.name)
        lines.append("audio: " + ", ".join(seen))
    for disp in m.displays:
        refresh = f"{disp.refresh:.6f} Hz" if disp.refresh is not None else "n/a"
        lines.append(f"display: {disp.width}x{disp.height} {disp.kind} {refresh}")
    if regions:
        lines.append("rom regions:")
        for name, size in sorted(regions.items()):
            lines.append(f"  {name}: {size} bytes ({classify_region(name)})")
    lines.append("scores:")
    for target in TARGET_ORDER:
        verdict, reason = scores[target]
        lines.append(f"  {target}: {verdict}")
        lines.append(f"    {reason}")
    return "\n".join(lines) + "\n"


def write_csv(path: Path, rows: list[dict]) -> None:
    fields = [
        "name", "description", "year", "manufacturer", "sourcefile", "cloneof",
        "players", "width", "height", "refresh_hz", "cpus", "audio",
        "rom_bytes", "code_bytes", "gfx_bytes", "audio_bytes",
    ]
    for target in TARGET_ORDER:
        fields.append(target)
        fields.append(f"{target}_reasons")
    with path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)


def row_for(m: Machine, scores: dict[str, tuple[str, str]], regions: dict[str, int]) -> dict:
    code = gfx = audio = 0
    for name, size in regions.items():
        kind = classify_region(name)
        if kind == "code":
            code += size
        elif kind == "gfx":
            gfx += size
        elif kind == "audio":
            audio += size
    disp = m.displays[0] if m.displays else None
    row = {
        "name": m.name,
        "description": m.description,
        "year": m.year,
        "manufacturer": m.manufacturer,
        "sourcefile": m.sourcefile,
        "cloneof": m.cloneof,
        "players": m.players,
        "width": disp.width if disp else "",
        "height": disp.height if disp else "",
        "refresh_hz": f"{disp.refresh:.6f}" if disp and disp.refresh is not None else "",
        "cpus": "; ".join(f"{c.name}@{c.clock}" for c in m.cpus),
        "audio": "; ".join(a.name for a in m.audio),
        "rom_bytes": sum(regions.values()),
        "code_bytes": code,
        "gfx_bytes": gfx,
        "audio_bytes": audio,
    }
    for target in TARGET_ORDER:
        verdict, reason = scores[target]
        row[target] = verdict
        row[f"{target}_reasons"] = reason
    return row


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Score MAME machines for ArcadePort targets")
    parser.add_argument("--xml", type=Path, help="path to an extracted listxml")
    parser.add_argument("--fetch", action="store_true", help="download mame0289lx.zip into the cache if needed")
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache" / "arcadeport")
    parser.add_argument("--rules", type=Path, default=Path(__file__).resolve().parents[1] / "config" / "scoring.toml")
    parser.add_argument("--out", type=Path, default=Path("out"))
    parser.add_argument("--machines", help="comma-separated names to print in full")
    parser.add_argument("--url", default=LISTXML_URL)
    args = parser.parse_args(argv)
    rules = load_rules(args.rules)
    if args.xml:
        xml_path = args.xml
    else:
        xml_path = ensure_xml(args.cache, args.url)
    if not xml_path.exists():
        print(f"listxml not found: {xml_path}", file=sys.stderr)
        return 1
    wanted = {n.strip() for n in args.machines.split(",")} if args.machines else set()
    print(f"reading {xml_path}", file=sys.stderr)
    machines = {m.name: m for m in iter_machines(xml_path, rules)}
    args.out.mkdir(parents=True, exist_ok=True)
    reports = args.out / "reports"
    reports.mkdir(exist_ok=True)
    rows = []
    counts = {t: {"yes": 0, "maybe": 0, "no": 0} for t in TARGET_ORDER}
    game_counts = {t: {"yes": 0, "maybe": 0, "no": 0} for t in TARGET_ORDER}
    highlighted = []
    game_total = 0
    for name, machine in machines.items():
        regions = resolve_regions(name, machines)
        scores = score_machine(machine, rules, regions)
        is_game = machine.runnable and not machine.isbios and not machine.isdevice and not machine.ismechanical
        if is_game:
            game_total += 1
        for target, (verdict, _reason) in scores.items():
            counts[target][verdict] += 1
            if is_game:
                game_counts[target][verdict] += 1
        rows.append(row_for(machine, scores, regions))
        text = report_text(machine, scores, regions)
        (reports / f"{name}.txt").write_text(text, encoding="utf-8")
        if name in wanted:
            highlighted.append(text)
    csv_path = args.out / "compatibility.csv"
    write_csv(csv_path, rows)
    summary = [
        f"machines: {len(machines)}",
        f"games: {game_total} (runnable, not bios, not device, not mechanical)",
        f"rules: {args.rules}",
        f"xml: {xml_path}",
        "",
        "all machines:",
    ]
    for target in TARGET_ORDER:
        c = counts[target]
        summary.append(f"  {target}: yes={c['yes']} maybe={c['maybe']} no={c['no']}")
    summary.append("")
    summary.append("games only:")
    for target in TARGET_ORDER:
        c = game_counts[target]
        summary.append(f"  {target}: yes={c['yes']} maybe={c['maybe']} no={c['no']}")
    summary_text = "\n".join(summary) + "\n"
    (args.out / "summary.txt").write_text(summary_text, encoding="utf-8")
    sys.stdout.write(summary_text)
    if highlighted:
        sys.stdout.write("\n")
        sys.stdout.write("\n".join(highlighted))
    print(f"wrote {csv_path}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
