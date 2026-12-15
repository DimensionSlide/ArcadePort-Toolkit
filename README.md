# ArcadePort

Phase 1 of a toolkit that ports MAME arcade games to native builds. The method
is static recompilation of the original CPU program into C. Every hardware
access goes through a board profile, then a target backend. A frame-compare
harness, specified in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), is how a
later phase will prove a port matches MAME.

This tree does not contain ROM data, graphics, sound, or the MAME listxml.
Those stay on the machine that owns them.

What works, what does not, and what comes next is in [docs/PROGRESS.md](docs/PROGRESS.md).

## Build

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The core is C99 and does not call the operating system. `ctest` runs the Z80
unit tests, a synthetic analyzer fixture, a compile-and-run of emitted C, and
Frank Cringle's ZEXDOC and ZEXALL exercisers. The two exercisers take about a
minute each. They live under `third_party/zexall/` and are GPL-2.0 guest
programs, not part of the library.

## Window stub

```sh
./build/arcadeport_window 3
```

Opens a 320x240 logical frame scaled by an integer (here 3, so the window is
960x720) with nearest-neighbor sampling. Escape closes it. `AP_EXIT_FRAMES=N`
presents N frames and exits, which is how the headless smoke test runs. This
is the Windows backend. It uses SDL2 so the same file builds on the host used
to develop it. The Leland map in `include/arcadeport/boards/leland8.h` is a
work in progress and does not draw a game.

## Compatibility analyzer

```sh
python3 tools/analyze.py --fetch --out out --machines offroad,offroadt,dino,avsp
```

`--fetch` downloads `mame0289lx.zip` from the official mamedev 0.289 release
into `~/.cache/arcadeport` and extracts the listxml there. Nothing from that
archive is committed. Pass `--xml` to point at an extract you already have.

Rules are in [config/scoring.toml](config/scoring.toml). A hard failure
(unknown CPU, graphics that fit in neither RAM nor VRAM, translated code that
cannot be paged) is `no`. A soft failure (planned CPU, refresh the target
cannot present, code that has to be paged, custom audio, encryption) is
`maybe`. Otherwise `yes`.

The full run writes `out/compatibility.csv` and one text file per machine
under `out/reports/`. The four examples below are also checked in under
`docs/examples/` so the verdicts are visible without the XML.

### offroad and offroadt

Leland, 1989. Two Z80s at 6 MHz, an Intel 80186 at the 16 MHz pin clock,
320x240, refresh 65.955649 Hz. Graphics ROMs are about 96 KiB. Video RAM is
DRAM behind I/O ports, not a giant ROM set.

| Target | offroad | offroadt |
| --- | --- | --- |
| windows | maybe | maybe |
| ps1 | maybe | maybe |
| saturn | maybe | maybe |
| saturn_4mb | maybe | maybe |
| dreamcast | maybe | maybe |
| n64 | no | no |

Windows is `maybe` only because the 80186 translator does not exist yet. The
PC can pace the simulation at 65.96 Hz. PS1 and Saturn can page the ~10 MiB
of translated code from disc, but they cannot present 65.96 Hz, and the PS1's
33 MIPS budget is past 85% (31.2 MIPS). Dreamcast has room for the code and
the 96 KiB of graphics; it is still `maybe` for the 80186 and the refresh.
N64 is `no` because the translated code does not fit in 8 MiB with no disc to
page from. Track-Pak is the same shape with a larger slave ROM (11.3 MiB
translated instead of 9.8).

### dino

Cadillacs and Dinosaurs, Capcom, 1993, `capcom/cps1.cpp`. 68000 at 12 MHz,
Z80 at 8 MHz, QSound, 384x224 at 59.637405 Hz. Graphics ROM is 4 MiB, QSound
samples 2 MiB.

| Target | Verdict | Why, in short |
| --- | --- | --- |
| windows | maybe | 68000 is planned; QSound needs a model |
| ps1 | no | 4 MiB of graphics fit in neither 1 MiB VRAM nor 2 MiB RAM |
| saturn | no | same graphics limit, and 384x224 is above the comfortable size |
| saturn_4mb | maybe | 4 MiB of graphics fit in the 6 MiB RAM pool, code would be paged |
| dreamcast | maybe | graphics fit in 8 MiB VRAM; code is paged; QSound and 68000 remain |
| n64 | no | translated code does not fit in 8 MiB |

### avsp

Alien vs Predator, Capcom, 1994, `capcom/cps2.cpp`. 68000 at 16 MHz, Z80 at
8 MHz, QSound, 384x224 at 59.637405 Hz. Graphics ROM is 12 MiB. The CPS-2
program ROM is encrypted; a later builder would decrypt the owner's zip at
build time and not store the plaintext in git.

| Target | Verdict | Why, in short |
| --- | --- | --- |
| windows | maybe | 68000 planned, encryption, QSound |
| ps1 | no | 12 MiB of graphics do not fit, and the translated code is past the paging cap |
| saturn | no | same |
| saturn_4mb | no | 12 MiB of graphics do not fit in 6 MiB |
| dreamcast | maybe | graphics fit in RAM but not in 8 MiB VRAM; code paged; encryption and QSound |
| n64 | no | graphics and translated code both exceed 8 MiB |

## Whole-set counts

One run of MAME 0.289 `-listxml`: 50,368 machines, of which 27,119 are
runnable and are not a BIOS, a device, or a mechanical. Every `yes` below is
in that game set. Devices and mechanicals are `no`.

| Target | yes | maybe | no |
| --- | --- | --- | --- |
| windows | 2845 | 7770 | 16504 |
| ps1 | 698 | 6487 | 19934 |
| saturn | 696 | 6559 | 19864 |
| saturn_4mb | 773 | 8301 | 18045 |
| dreamcast | 2277 | 7767 | 17075 |
| n64 | 306 | 6453 | 20360 |

`yes` on Windows is a Z80-only machine whose ROMs fit the budget. `maybe` is
the interesting set for the next CPUs: 68000, 6809, 6502, 80186. The factors
in `config/scoring.toml` are estimates. Change them and re-run; the four
examples will move if the estimates were wrong.

## Roadmap

1. This tree: analyzer, Z80 foundation, hardware-layer header, Leland map, SDL window.
2. Leland CPUs against a RAM trace from the owner's MAME.
3. Leland picture and sound, including the 65.96 Hz scheduler, and the frame-compare harness.
4. 68000 translator, then a CPS board.
5. Builder: owner's zip in, native binary out, cache outside the repo.
6. PS1 (PSn00bSDK), then Dreamcast and Saturn. N64 stays experimental because of 4 KiB TMEM.

The design of each of those is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
