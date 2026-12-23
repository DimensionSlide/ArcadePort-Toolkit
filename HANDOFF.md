# Handoff — ArcadePort Toolkit

**Current state (2026-12-23):** **Phase 18 (Daytona USA, Sega Model 2 Original) — Stages 0 & 1 COMPLETE**; Stage 2 (Intel i960KB core + boot) in progress.
**Latest Windows release:** `/workspace/porting-toolkit/releases/arcadeport-windows-phase17.zip` (Phase 17, accepted; do NOT overwrite).

## Phase 18 Hardware Confirmed from MAME 0.276 Source (All BSD-3-Clause)
All reference files in `/workspace/porting-toolkit/phase18/ref/` verified **BSD-3-Clause**:
- **Main CPU:** Intel **i960KB** @ **25 MHz** (`i960.cpp/.h`, Farfetch'd & R. Belmont)
- **Geometry Coprocessor (TGP):** Fujitsu **MB86234** @ **16 MHz** + 2x 32-bit FIFOs (`mb86233.cpp/.h`, Olivier Galibert) + 256 KB lookup tables (`opr-14742a.45`, `opr-14743a.46`)
- **Video:** **496x384** visible (656x424 total, dotclock 32 MHz / 2 = 16 MHz -> **57.524160 Hz**)
  - 2D tilemaps: Sega System 24 Tilemap Generator (`segaic24.cpp/.h`, Olivier Galibert, 4 layers, 8192 palette entries)
  - 3D rasterizer: Sega Model 2 textured/shaded quad rasterizer (`model2_v.cpp`, `model2rd.ipp`, R. Belmont, Olivier Galibert, ElSemi, Angelo Salese)
- **Sound Board:** **Sega Model 1 Sound Board** (`segam1audio.cpp/.h`, R. Belmont) — **M68000 @ 10 MHz** (reuse existing Musashi M68000 in `third_party/musashi/`) + **2x Sega 315-5560 MultiPCM** @ 10 MHz (`multipcm.cpp/.h`, Miguel Angel Horna) + **YM3438** @ 8 MHz, linked to i960 via i8251 UART @ 31.25 kHz MIDI rate. (No SCSP and no DSB MPEG board on original Daytona USA.)
- **I/O Board:** Sega Model 1 I/O Board (`model1io.cpp/.h`, Dirk Best) — Z80 @ 4 MHz + MB8421 2 KB dual-port RAM + 93C45 EEPROM + M6253 ADC (steering, gas, brake).
  - **MISSING DEVICE ROM:** `model1io.zip` (`epr-14869c.25`, `epr-14869b.25`, `epr-14869.25`, 65,536 bytes each) is NOT present in `/workspace/private-roms/`. MAME 0.276 refuses to launch `daytona` without `epr-14869c.25`. ArcadePort can HLE the `dpram` I/O protocol (or run real Z80 if `model1io.zip` is supplied), while MAME side-by-side comparison requires `model1io.zip`.
- **Backup NVRAM:** `backup1` (default all `0xFF`, saved as `.nv`).
- **Out of scope:** `m2comm` (linked cabinet play — single cabinet only) and `drivecpu` (force-feedback motor PCB, disconnected in MAME).

## Phase 18 Supported & Excluded Sets (`src/boards/daytona_sets.inc`)
- **Supported (4 official Sega sets, 100% of ROMs present & CRC+size verified in `daytona.zip`):**
  - `daytona` — Daytona USA (Revision A) (1994, parent, 30/30 ROMs matched)
  - `daytonase` — Daytona USA Special Edition (Revision A) (1994, 30/30 ROMs matched)
  - `daytona93` — Daytona USA (1993, 29/29 ROMs matched)
  - `daytonas` — Daytona USA (With Saturn Adverts) (1994, 29/29 ROMs matched)
- **Excluded (4 Kyle Hodgetts hacks):** `daytonat`, `daytonata`, `daytonam` (also missing `pic.bin` NO GOOD DUMP), `daytonagtx`.

## Phase 18 Stage Plan
- [x] Stage 0: Source & license audit (all BSD-3-Clause), hardware list
- [x] Stage 1: Official 4-set CRC+size table (`tools/gen_model2_sets.py`, `src/boards/daytona_sets.inc`)
- [ ] Stage 2: Pure C99 Intel i960KB CPU core (`src/cpu/i960.c`, `i960_unit` ctest) + Model 2 boot & Work RAM / self-test check
- [ ] Stage 3: MB86234 TGP coprocessor + Model 2 3D rasterizer + System 24 2D tilemaps
- [ ] Stage 4: Sega Model 1 sound board (M68000 + 2x MultiPCM + YM3438 + i8251 UART)
- [ ] Stage 5: Gameplay verification (coin, course, transmission, driving, steering, gas, brake, gears, views)
- [ ] Stage 6: Headless speed >= 57.524 Hz with margin on 1 thread
- [ ] Stage 7: Windows runtime, packcore, Controls (wheel + triggers), .nv, clean first launch
- [ ] Stage 8: Full ctest + packed Linux boot + regressions (simpsons 22/58, mk2 25/50, nbajam 24/45, mk 19/48)
- [ ] Stage 9: Windows release zip `arcadeport-windows-phase18.zip`

---

**Current state (2026-12-23):** **Phase 17 (The Simpsons, Konami GX072) COMPLETE** and pushed on `origin/main`.
**Latest Windows release:** `/workspace/porting-toolkit/releases/arcadeport-windows-phase17.zip` (3,208,127 bytes, SHA-256 `40289c4e95856bf4adf572cd6009ebfd66fff8075b0f38fd4568fd5cd1f45d12`, built-in Windows DLLs only, zero ROM data; earlier phase15/16/16b/16c zips preserved).
**Tests:** `ctest` **32/32 passed** (including `konami_cpu_unit`, `simpsons_board`, `adsp2105_unit`, `midtunit_board`, `zexdoc`, `zexall`). Regressions verified: `mk2` 25/50, `nbajam` 24/45, `mk` 19/48; standalone Linux `TheSimpsons4PlayersWorldSet1` packed and headless-booted cleanly.

## Phase 17 Summary (Konami GX072 — The Simpsons)
- **Supported sets (9/9 official Konami sets in `simpsons.zip`, 0 excluded):**
  - 4-Player (4): `simpsons`, `simpsons4pe`, `simpsons4pe2`, `simpsons4pa`
  - 2-Player (5): `simpsons2p`, `simpsons2p2`, `simpsons2p3`, `simpsons2pa`, `simpsons2pj`
- **Verification vs MAME 0.276:** 22/58 snapshots 0-px exact (15 consecutive exact #29..#43 across coin-up/intro; boot/attract runs a few frames out of step, cause unknown), Work RAM 84.00% at f=1100 / 99.11% at f=2200, stereo audio RMS 2773.9 vs MAME 2756.6 (1.006x), 20 ms envelope corr 0.8829 full / 0.8902 active, 320.2 fps headless.
- **Screenshots:** `/workspace/screenshots-phase17/simpsons_mame_left_ours_right.png` and `/workspace/screenshots-phase17/simpsons_gameplay.png`.
- **Untested:** Windows GUI, real keyboard/gamepads, Windows speaker listening, stages past Stage 1 / boss fights, variants other than `simpsons` and `simpsons2p` played into live gameplay.

---

Baseline: **Phase 7, commit `ce33f47`**; current state: **Phase 7b** (see the end) on `main` of the private repo
`DimensionSlide/ArcadePort-Toolkit`. Read [AGENTS.md](AGENTS.md) first for
rules, layout and build commands. This file is updated when the state
changes; the section "Phase 7b status" at the end says whether the
Kaspersky fix has landed.

> **Phase 16c COMPLETE (2026-12-23):** Midway T-Unit now supports **Mortal Kombat** (`mk`, `mkr4`) and **NBA Jam** (`nbajam`, `nbajamr2`, `nbajamr1`, `nbajamp2`, `nbajamp1`). NBA Jam: 23/23 pre-opponent frames 0-px exact vs MAME 0.276 (24/45 overall; random CPU opponent differs), 99.95% Work RAM match at `f=300`, TeamSelect+Matchup audio 1.10x RMS / 0.777 env corr, 284.6 fps headless, 4P Controls (P1-P4 tabs) + 4 gamepads + per-rev CMOS auto-init, 29/29 `ctest` pass, MK verified still 19/48 exact. ROM-free `arcadeport-windows-phase16c.zip` built (3,072,753 bytes, SHA-256 `f2089c339eb567d594f0bc58f5918793b560d9e1ffe019440be9437562752dbb`). Next: Mortal Kombat II (DCS Audio 2K) or next board family.

## 0. Latest state: Phase 15 (Donkey Kong, Space Invaders, Frogger and Centipede done; Phase 15 complete)

The newest work is in `docs/PROGRESS.md` (top entries). **Supported boards and games now:**
Leland (Super Off-Road, Track-Pak), CPS-2 (Alien vs. Predator x6, D&D Tower of Doom / Shadow over
Mystara), Namco Pac-Man (Pac-Man, Puck Man, Ms. Pac-Man), Namco Galaga (Galaga, Dig Dug), Williams
Gen-1 (Defender, Joust, Robotron: 2084), Atari vector (Asteroids, Tempest, Star Wars), **Taito/Midway Space Invaders (Phase 15: invaders.zip, 6 sets; video 0 px vs MAME in 53 of 53 snapshots, work RAM identical in 581 of 581 frames, new i8080 core; sounds are a synthesis fitted to MAME, UFO-hit/bonus sounds are guesses)**, **Nintendo Donkey Kong (Phase 15: dkong.zip, 5 sets;
video 0 px vs MAME in 32 of 49 level-1 snapshots, barrel/ape timing differs later, cause unknown; effects approximated)** and
**Capcom CPS-1 (Phase 14): sf2 (World 910522) + sf2ug, sf2ce (World 920513) + 8 revisions, sf2hf
(World 921209) + 2 revisions = 14 sets** from `sf2.zip`, `sf2ce.zip`, `sf2hf.zip`. The other
revisions of the original sf2 (US/Japan sf2u*, sf2j*, sf2e ...) are **not supported**.
`src/boards/cps1.c`, `src/audio/ym2151.c`, `src/audio/okim6295.c`, `src/app/cps1_run.c`,
shared `src/boards/m68k_bus.c` (also used by CPS-2; CPS-2 avsp/ddsom re-checked byte-identical).
Known difference: **sf2hf fights differ from MAME (3.5k-52k px of 86,016) and the cause is unknown**
(the 12 MHz clock bug was fixed; title/select/VS now match); sf2 / sf2ce match MAME in the compared
frames. Not run on real Windows 10: Phases 12-14 packages. Build notes for a fresh box: Linux SDL2
dev files come from the user-space toolroot (`source /workspace/porting-toolkit/phase11/env.sh`,
then PKG_CONFIG_PATH=$R/usr/lib/x86_64-linux-gnu/pkgconfig, PKG_CONFIG_SYSROOT_DIR=$R,
CMAKE_C_FLAGS=-I$R/usr/include/x86_64-linux-gnu); for the MinGW build unset PKG_CONFIG_SYSROOT_DIR,
set PKG_CONFIG_PATH to the win-sdl SDL2 mingw pkgconfig dir and use
`/workspace/porting-toolkit/phase10/mingw-toolroot.cmake`. Next: Midway Y/T Unit, The Simpsons (GX) and Daytona USA (Model 2).
**Centipede (Phase 15, done):** Atari Centipede, 4 sets (centiped rev 4, centiped3, centiped2, centiped1). Left out on purpose: the Japan set (different ROM layout, no trackball), the bootlegs (centipdb, centipdb2, caterplr, millpac, magworm, magworma), the Dux hack (centipdd) and the other games of the same driver (Millipede, Warlords, Maze Invaders, Bulls Eye Darts, Multipede). Files: src/boards/centiped.c (+centiped_sets.inc, tools/gen_centiped_sets.py), src/app/centiped_run.c,
tests/test_centiped.c; the shared POKEY gained opt-in pokey_hold_reset() (SKCTL=0 at power-on like MAME; default unchanged). Keys: arrows = trackball, Space or a mouse button = fire, 5 coin, 1 start, P2 R F D G / Q / 6 / 2;
pad: stick or d-pad + A, Back = coin, Start; mouse movement over the window = trackball (0.5 count per pixel). High scores: <exe>.nv next to the exe (EAROM image, saved every second and at exit).
MAME comparison (3000 frames, 60 snapshots every 50; tools outside the repo in /workspace/porting-toolkit/phase15/: run_c.sh, mref_c.lua, genscript_c.py, cmp_c.py, cmpram_c.py, sbs_c.py, audio2.py): with the POKEY RANDOM reads logged by our run (AP_RNDLOG)
replayed in MAME (RNDFILE), 37 of 60 snapshots identical, 898 px differ in total (same at >24 and at zero tolerance), work RAM identical in 2998 of 2999 frames (frame 2 differs in stack bytes 1f2-1f5 only).
Without the replay MAME and this port diverge from frame 2 (0 of 60 snapshots identical, 92,561 px) because two POKEY RANDOM reads in the first two frames differ - cause unknown after several attempts (power-on SKCTL=0 and read-timing fixes
made frame 1 identical). Remaining pixel diffs are sprites at the first scanline / right edge, cause unknown. Audio: gain 3.5 fitted (RMS 0.96-1.05x MAME), brighter than MAME (centroid about 1.25x), cause unknown.
**Frogger (Phase 15, done):** konami Frogger, 4 sets (frogger, froggers1-3); video 0 px vs MAME in 61 of 61 snapshots (also with zero colour tolerance, re-checked in the Centipede session), work RAM identical in 3286 of 3300 frames
(the other 14 differ by 1 in byte 0x3c5, cause unknown); audio RMS 0.94-1.05x MAME, envelope correlation 0.997, but the tone is duller than MAME (one 6 kHz filter vs MAME's netlist filters).
Not tested: a frog reaching a home bay, sets froggers1-3 vs MAME, cocktail/P2, DIPs, Windows exe. Key findings: MAME starts in vblank (frame here = lines 240..263 then 0..239);
8255 reset = control 0x9b; NMI +11 and IRQ +13 T-states are added by the board, not the Z80 core; `z80_t.exact_idx_timing` (exact DD/FD register-form timing) is ON ONLY FOR FROGGER because
turning it on for Donkey Kong lowered its snapshot match (19 -> 12 of 31). Tools used (outside the repo): `/workspace/porting-toolkit/phase15/` (run.sh, ours.sh, cmp3.py for MAME's 3x-wide Frogger snapshots, run_ram.sh +
ramdump_f.lua, bp.lua = MAME debugger breakpoint printing `totalcycles`; test hook `AP_RAMDUMP`), and `/workspace/frogger-work/` (hs.c route search).
**Centipede notes:** not looked at. centiped.zip: 6502 and POKEY cores exist; trackball needs keyboard, pad and mouse control.

Sections 1-4 below are older (Phase 7b) and kept for history.

## 1. Commit history (newest first)

| Commit | Summary |
| --- | --- |
| `ce33f47` | Builder: Region/Version dropdown and per-system compatibility view; Phase 7 progress |
| `2e98822` | packcore: CPS-2 AvP sets, region/version list, compatibility table reader |
| `260ae30` | arcadeport: CPS-2 runtime path (standalone APGX, zip, stereo audio, FPS, .nv) |
| `3720186` | CPS-2 core: 68000/Z80, CPS-2 decryption, QSound HLE, video with MAME sprite/layer priority |
| `bced94f` | Smooth 4:3 resize (WM_SIZING lock), integer scale off by default, shared packcore, Builder GUI |
| `b063d49` | Resizable window, integer scale, .nv saves, BYO-zip standalone packer, static SDL2 |
| `5f38e77` | Window pacing fix, FPS display |
| ... | Earlier Leland / Super Off-Road phases 1-4e (see `docs/PROGRESS.md`) |

## 2. What is implemented

- **Leland / Super Off-Road** (`offroad`, `offroadt`, `offroadt2p`): full
  board with 80186 sound board, resizable 4:3 window, standalone APGX exe
  packer. **Verified by the owner on Windows 10** (phases 4e-6).
- **Capcom CPS-2 / Alien vs. Predator**: core in `src/boards/cps2.c`
  (Musashi 68000, Z80, CPS-2 decryption with the key from the user's zip,
  QSound HLE, CPS-A/B video, 93C46 EEPROM). All six merged regions load
  with MAME CRC checks: `avsp` (Europe), `avspu` (USA), `avspj` (Japan),
  `avspa` (Asia), `avsph` (Hispanic), `avspd` (Phoenix bootleg).
- **Runtime CPS-2 path** (`src/app/cps2_run.c`): plays zips or APGX
  standalone images, stereo audio, FPS overlay, timing log, `.ini`/`.nv`.
- **Region/version selection**: `arcadeport-pack --identify` lists regions;
  `arcadeport-pack <set> <zip> <outdir> <runtime>` picks one. The Builder
  shows a Region/Version dropdown.
- **Compatibility by system** view in the Builder, backed by
  `src/gui/compat.zz` generated by `tools/make_compat.py`.

## 3. What is verified, and where

| Item | Linux / Wine | Windows 10 (owner) |
| --- | --- | --- |
| Leland runtime, standalone exes, 4:3 resize, Builder (phase 6) | yes | **yes** |
| CPS-2 AvP, 6 regions, video vs MAME 0.276 (109/120 snapshots exact, others small animation differences) | yes | **not yet** |
| CPS-2 AvP speed under Wine (~60 FPS) | yes | **not yet** |
| Phase 7 Builder: region dropdown, compatibility view | Wine | **blocked by antivirus** (see 4.1) |
| ctest | 10/10 pass | n/a |

The Phase 7 Windows package sent in chat:
`/workspace/porting-toolkit/releases/arcadeport-windows-phase7.zip`
(`ArcadePort/ArcadePortBuilder.exe` 3,765,760 bytes,
`ArcadePort/arcadeport.exe` 2,514,944 bytes, `ArcadePort/README.txt`).
It was never put on GitHub; the repo had no releases at Phase 7.

## 4. Known caveats and open issues

### 4.1 Kaspersky false positive on `ArcadePortBuilder.exe` (highest priority)

When the owner unzipped the Phase 7 package and started the Builder,
Kaspersky reported `VHO:Trojan-PSW.Win64.Coins.gen`. `VHO` is Kaspersky's
cloud heuristic for new, unsigned files; this is a false positive, but it
stops the owner from testing.

Cause: `src/gui/builder.rc.in` embeds

```
100 10 "@AP_RUNTIME_EXE@"          # the whole arcadeport.exe (2,514,944 bytes) as RT_RCDATA
201 RCDATA "@CMAKE_SOURCE_DIR@/src/gui/compat.zz"   # 382,443-byte compressed blob
```

and neither exe carries a VERSIONINFO resource. An unsigned exe that
carries another exe plus a compressed blob looks like a dropper to
heuristics. `arcadeport.exe` is shipped beside the Builder anyway, so the
embedded copy is unnecessary.

Planned fix (Phase 7b):
1. Remove resources 100 and 201 from `builder.rc.in` (keep the manifest).
2. `builder_win32.c`: `runtime_bytes()` reads `arcadeport.exe` from the
   Builder's own folder (`g_dir`, from `GetModuleFileNameW`), with a clear
   log message if it is missing. `open_compat()` reads `compat.zz` from the
   same folder; if missing, the compatibility box shows a note instead of
   failing.
3. Add VERSIONINFO (CompanyName `DimensionSlide`, ProductName
   `ArcadePort Toolkit`, FileVersion `0.7.1.0`) to both exes.
4. Ship `compat.zz` as a plain file beside the two exes; update README.
5. Rebuild, check PE resources, smoke-test in Wine, publish a ROM-free
   release on GitHub.

Even after that, unsigned MinGW exes can occasionally be flagged. Fallback
for the owner: add the ArcadePort folder to Kaspersky exclusions or submit
the file to Kaspersky OpenTIP.

### 4.2 `docs/PROGRESS.md` ordering

The Phase 7 entry ("2026-12-20 - Phase 7: ...") was appended at the
**bottom** of the file (line ~608), although the header says "Newest
first". It also lacks the Done / What works / What does not work yet /
Next subsections. Move it above Phase 6.

### 4.3 Analyzer still calls the 68000 "planned"

`config/scoring.toml` lists `M68000` under `planned`, so the analyzer and
the Builder's compatibility view can show CPS-2 games as "Maybe" with a
reason like "M68000 is planned and has no translator yet", although the
CPS-2 core runs the 68000 through Musashi. Update the policy (and
regenerate `compat.zz`) once the owner agrees.

### 4.4 Wine dropdown vs CLI

Under Wine the Builder's Region/Version dropdown could not be driven
reliably by automation; region selection was checked through the CLI
(`arcadeport-pack <set> ...`, and the Builder `--port` path for the default
region). Real Windows 10 behaviour of the dropdown is unconfirmed.

### 4.5 Scripted CPS-2 run stops at character select

The scripted-input run used for verification reaches the character select
screen and stops there, so gameplay past that point has not been compared
with MAME. Extend the input script (coin, start, character choice) to
cover in-game frames.

### 4.6 Other notes

- `CMakeLists.txt` still says `project(ArcadePort VERSION 0.1.0)`; the
  Builder manifest says `0.6.0.0`. Version numbers are not consistent.
- The Phase 7 zip's `README.txt` header still says "phase 6".
- avspd is a bootleg ("dead board" path in decryption); treat its results
  with care.

## 5. Next steps (priority order)

1. Apply the Kaspersky fix (4.1), rebuild Linux + Windows, run ctest,
   verify PE resources (no RCDATA 100/201, VERSIONINFO present), smoke-test
   the Builder and a packed game in Wine.
2. Package `arcadeport-windows-phase7b.zip` (ROM-free), fix PROGRESS.md
   ordering, add a Phase 7b entry, update AGENTS.md/HANDOFF.md, push, and
   create GitHub Release `v0.7.1-phase7b`.
3. Owner test on Windows 10: Builder starts without antivirus alert,
   CPS-2 AvP regions play, sound and speed are right.
4. Extend the scripted CPS-2 run past character select and compare
   gameplay frames with MAME.
5. Update the analyzer's 68000 policy and regenerate `compat.zz` (after
   the owner's OK).
6. Only after CPS-2 is confirmed: next board/game, or the first console
   target, as the owner decides.

## Phase 7b status (done, 2026-12-20)

The Kaspersky fix from 4.1 is **completed**:

- `ArcadePortBuilder.exe` no longer embeds `arcadeport.exe` or `compat.zz`.
  It reads both from its own folder; missing files produce clear messages
  ("arcadeport.exe was not found beside ArcadePortBuilder.exe ..." and a
  note in the compatibility box).
- VERSIONINFO 0.7.1.0 (CompanyName `DimensionSlide`, ProductName
  `ArcadePort Toolkit`) on both exes.
- Size of `ArcadePortBuilder.exe`: 3,765,760 -> 869,376 bytes. PE resources
  now: RT_MANIFEST + RT_VERSION only (Phase 7 had RT_RCDATA 100 =
  2,514,944 bytes and RT_RCDATA 201 = 382,443 bytes). `arcadeport.exe`:
  2,514,944 -> 2,515,968 bytes (RT_VERSION added).
- Linux ctest 10/10. Wine 10 clean-folder test: Builder starts, loads
  `compat.zz`, `--port` builds AvP_Europe.exe (avsp.zip) and
  SuperOffRoad.exe (offroad.zip); both have the `APGX` trailer, start from
  the embedded image and draw correct frames.
- Package: `/workspace/porting-toolkit/releases/arcadeport-windows-phase7b.zip`
  with `ArcadePort/ArcadePortBuilder.exe`, `ArcadePort/arcadeport.exe`,
  `ArcadePort/compat.zz`, `ArcadePort/README.txt` (ROM-free), published as
  GitHub Release `v0.7.1-phase7b`.
- `docs/PROGRESS.md`: Phase 7 entry moved above Phase 6, Phase 7b entry at
  the top (fixes 4.2). `docs/WINDOWS.md` Builder section updated.

Still open after 7b:

1. Owner test on Windows 10 with Kaspersky: Builder starts without an
   alert; CPS-2 AvP regions play correctly.
2. Extend the scripted CPS-2 run past character select (4.5).
3. Analyzer 68000 "planned" / Maybe (4.3), after the owner's OK.
4. Wine dropdown vs CLI check on real Windows (4.4).
5. Version strings: Builder manifest still says 0.6.0.0.

## Phase 7b follow-up: static zlib (2026-12-21)

The owner confirmed on Windows 10 that Kaspersky no longer flags
`ArcadePortBuilder.exe`. But `arcadeport.exe` failed with "zlib1.dll was not
found": the MinGW build linked zlib through `libz.dll.a`. Fixed in
`CMakeLists.txt` (`ZLIB_USE_STATIC_LIBS ON` for MinGW). Both exes now import
only Windows system DLLs (checked with `x86_64-w64-mingw32-objdump -p`;
see the DLL check rule in AGENTS.md). Wine smoke test with `WINEPATH=""`
passed. The zip on Release `v0.7.1-phase7b` was replaced with the fixed
build. Next: owner retest on Windows 10.

## Phase 7c status (2026-12-21)

- **CPS-2 video (`src/boards/cps2.c`):** Fixed forward sprite draw order (`0 .. last`, 0-pixel diff vs MAME on AvP title screen `vs.`) and fixed non-power-of-two `GFXRAM_WORDS` (`0x18000`) masking with `% GFXRAM_WORDS`. Note: intro horizontal banding seen in screenshots came from CRT scanlines on non-integer scaling, which can now be toggled in the restored Win32 menu bar; AvP ground shadows on real CPS-2 hardware are 30 Hz flickered dark ovals.
- **Win32 config menu bar (`src/app/cps2_run.c`):** Ported CPS-2 `.exe`s now have the full Win32 top configuration menu bar (`WM_SIZING` 4:3 lock, integer scale, CRT scanlines, controller setup).
- **Drag-and-drop (`src/app/arcadeport.c`):** Fixed `CommandLineToArgvW` UTF-16 path handling and `SDL_DROPFILE` CPS-2 probing so dragging `avsp.zip` onto `arcadeport.exe` or its window launches cleanly.
- **Release:** `arcadeport-windows-phase7c.zip` published on GitHub Release `v0.7.2-phase7c` (ROM-free, static zlib, zero non-Windows DLL imports verified via `objdump -p`).
- **Next:** Owner Windows 10 retest of AvP Stage 1 graphics, menu bar, and drag-and-drop `avsp.zip`.

## Phase 7d status (2026-12-21)

- Owner verified Phase 7c AvP: flawless gameplay on Windows 10.
- New src/app/controls_ui.c/.h: shared binding model (ap_controls, up to
  4 players x 10 actions, keyboard scancode + gamepad code per binding)
  and the Win32 Controls dialog (ap_controls_dialog). Used by arcadeport.c
  (Leland) and cps2_run.c (CPS-2) via Controls > Controls...
  Ini keys: bind_key_p<N>_<action>, bind_pad_p<N>_<action>;
  ap_controls.loaded is 0 until such lines exist, and both runtimes keep
  their old input code while it is 0.
- Gamepad codes: 0 none, 1+button SDL button, 100+2*axis (+1 positive).
- ap_default_window_size(menu_h, &w, &h): first-launch size = half the
  usable screen width, 4:3. CPS-2 stores win_w/win_h on exit.
- Fullscreen: Alt+Enter / Video menu; g_fs_hide (Leland) and c_fs_hide
  (CPS-2) drop the drawn menu bar height to 0 while fullscreen. The top menu
  bar is drawn by SDL inside the client area, not a native Win32 menu, so
  there is no SetMenu involved.
- Unused helpers ap_native_* in controls_ui.c are leftovers for a native
  menu bar and are not called.
- Release: v0.7.3-phase7d. Next: owner test of the dialog on Windows 10;
  then D&D (ddtod/ddsom): 4 players, 4 buttons (enable AP_B4), set tables.

## Phase 8 status (2026-12-21)

- Added CPS-2 D&D: `ddtod` (ids 36..48) and `ddsom` (ids 22..35), 27 sets.
  Tables in `src/boards/cps2.c` (`dd_roms`, `dd_sets`), matched by CRC.
- Per-game `gfx_size` / `zrom_size` (ddsom 0x1800000 / 0x50000).
- 4P/4B input bits per MAME `cps2_4p4b`; Controls model uses 4 players and
  AP_B4 only for D&D (`g_dd` in `cps2_run.c`).
- `cps2_ram16()` reads work RAM (used by local verification tools only).
- No Spell-Pause: implemented in Phase 9 (see below).
- Release `v0.8.0-phase8`, `arcadeport-windows-phase8.zip` (ROM-free).


## Phase 8b status (2026-12-22)

Phase 8b is committed on `main`: fast Central Directory zip identification,
Builder background scan/Port with progress bar and status line, arcadeport
Version Selector for merged zips (also fixes ddtod/ddsom failing to open),
and the missing CPS-2 "Controls..." menu entry. VERSIONINFO 0.8.1.0.
Release zip (ROM-free): `/workspace/porting-toolkit/releases/arcadeport-windows-phase8b.zip`.
Open: optional No Spell-Pause toggle; connected-controller picker per player
in Controls (not requested yet); typed "Load zip" path in the Leland window
still only loads Leland zips.


## Phase 8c status (2026-12-22)