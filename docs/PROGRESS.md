# Progress

Newest first. Each entry is a date, what was done, what works, what does not
work yet, and what is next.

## 2026-12-14 — Phase 1

### Done

- Wrote the pipeline design in `docs/ARCHITECTURE.md`: translators, board
  profiles, the hardware layer, target backends, the frame-compare harness,
  the builder, refresh handling, and the roadmap.
- Added `tools/analyze.py` and `config/scoring.toml`. It reads the official
  MAME 0.289 `-listxml` from a cache outside the repo and scores windows,
  ps1, saturn, saturn_4mb, dreamcast, and n64.
- Added a Z80 decoder, interpreter, and C emitter that share one flag
  implementation, plus the hardware-layer header and a Leland 8-bit map
  skeleton.
- Added an SDL2 window stub that presents a 320x240 frame with integer
  scaling.
- Ran the analyzer on the real 0.289 listxml (50,368 machines, 27,119 of
  them runnable games that are not a BIOS, a device, or mechanical).

### What works

- ZEXDOC and ZEXALL both pass: 5,764,110,189 instructions each, about 87
  seconds, ending in `Tests complete`. `ctest` is 5/5: Z80 unit tests, the
  analyzer fixture, the emitted-C round trip, ZEXDOC, and ZEXALL.
- The window stub opens at 960x720, which is 320x240 at scale 3, and draws
  a frame through the hardware-layer `present` call.
- Analyzer verdicts for the four example games:

  | Game | windows | ps1 | saturn | saturn_4mb | dreamcast | n64 |
  | --- | --- | --- | --- | --- | --- | --- |
  | offroad | maybe | maybe | maybe | maybe | maybe | no |
  | offroadt | maybe | maybe | maybe | maybe | maybe | no |
  | dino | maybe | no | no | maybe | maybe | no |
  | avsp | maybe | no | no | no | maybe | no |

- Games-only counts: windows 2845 yes / 7770 maybe / 16504 no; ps1 698 /
  6487 / 19934; saturn 696 / 6559 / 19864; saturn_4mb 773 / 8301 / 18045;
  dreamcast 2277 / 7767 / 17075; n64 306 / 6453 / 20360.

### What does not work yet

- There is no 80186 translator. That is why offroad and offroadt stay
  `maybe` on Windows even though the machine is otherwise a small Z80 board.
  The sound CPU is an Intel 80186 at the 16 MHz pin clock.
- No game boots. The Leland map is a documented skeleton, not a bus
  implementation. There is no picture, no sound, and no frame-compare run.
- The 68000 translator is not started, so dino and avsp cannot move off
  `maybe` on a machine that otherwise has the RAM.
- GitHub: `DimensionSlide/ArcadePort-Toolkit` was not created. `gh` is not
  logged in, this environment's git credentials do not cover github.com, and
  the GitHub tools here are read-only (`scm_repo_not_accessible` for that
  repo). The work is in this unpublished draft, packed as a bundle so
  another machine can push it.

### Next

- Push the bundle to the private GitHub repository from a machine that can
  authenticate as DimensionSlide.
- Phase 2: bind the Off Road memory map, and add the 80186 translator (or a
  temporary interpreter behind the same bus) so a RAM trace can run from the
  owner's own zip.
