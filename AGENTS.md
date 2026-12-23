# AGENTS.md — instructions for AI agents working on ArcadePort

Read this file first, then [HANDOFF.md](HANDOFF.md) (current state, open
issues, next steps), then [docs/PROGRESS.md](docs/PROGRESS.md) (dated log,
newest first). Everything below was checked against the repository at
commit `ce33f47` (Phase 7) unless a later section says otherwise. Since
Phase 7b the Builder no longer embeds other files (see section 7).

## 1. What this project is

ArcadePort is a **Windows-first arcade porting toolkit** maintained for the
owner. The long-term design (see `docs/ARCHITECTURE.md`) is static
recompilation of arcade CPU code plus per-board hardware layers. The part
that works today is different and must be described honestly:

- **Runtime `arcadeport`** (`src/app/arcadeport.c`, `src/app/cps2_run.c`):
  an SDL2 program that **interprets / emulates** board families from
  the owner's own MAME zip. **Supported games (Phase 15):** Leland (Super Off-Road,
  Track-Pak), Capcom CPS-2 (Alien vs. Predator, six regions; D&D Tower of Doom /
  Shadow over Mystara), Namco Pac-Man (Pac-Man, Puck Man, Ms. Pac-Man), Namco Galaga
  (Galaga, Dig Dug), Williams Gen-1 (Defender, Joust, Robotron: 2084), Atari vector
  (Asteroids, Tempest, Star Wars), Nintendo Donkey Kong (dkong, Phase 15), Taito/Midway Space Invaders (invaders, Phase 15), Konami Frogger (frogger, Phase 15), Atari Centipede (centiped, Phase 15) and Capcom CPS-1 (Street Fighter II sf2 / sf2ce / sf2hf,
  14 sets; the other US/Japan revisions of the original sf2 are unsupported; sf2hf fights
  differ from MAME for an unknown reason). A packed exe is "an
  embedded ROM payload run by the same interpreter", **not** a static
  recompilation.
- **Bring your own ROMs (BYO).** The user supplies MAME zips. For CPS-2 the
  decryption key comes from that zip too; the QSound DSP tables come from
  the user's own `qsound.zip` (`dl-1425.bin`) if it sits next to the exe.
- **Static SDL2 runtime.** On Windows, `-DARCADEPORT_STATIC_SDL2=ON` links
  SDL2, libgcc and winpthread into `arcadeport.exe` (about 2.5 MB in
  Phase 7). No `SDL2.dll` has to be shipped.
- **`APGX` standalone packer.** `arcadeport-pack` (CLI) and the Builder
  copy the clean runtime and append the verified game image: an `APG1`
  block (machine id, ROM regions, EEPROM/key) plus an 8-byte trailer
  (uint32 LE block size + `APGX`). At start the runtime finds the trailer
  at the end of its own file and boots straight into the game.
- **`ArcadePortBuilder.exe`** (`src/gui/builder_win32.c`): a native Win32
  GUI (common controls v6, Segoe UI, DPI aware, Unicode). Drop a zip or
  Browse, see the game / board / ROM check, pick a Region/Version from a
  dropdown, pick the output folder and file name, press Port, then Open
  output folder or Play. Since Phase 7b it embeds nothing: Port reads
  `arcadeport.exe` and the compatibility view reads `compat.zz`, both from
  the Builder's own folder. Section "5. Compatibility by system" shows the
  analyzer's Yes/Maybe/No per target. CLI form:
  `ArcadePortBuilder.exe <zip> [--out <folder>] --port`.
- Later targets (PlayStation, Saturn, Dreamcast, N64) are shown as
  "coming soon" and are not implemented.

## 2. Hard rules (legal, privacy, git)

1. **BYO ROMs only.** Never commit or upload copyrighted ROMs, BIOSes,
   `.key` files, MAME data (listxml, snapshots used as reference, MAME
   source), or ported standalone game `.exe`s, neither to git nor to a
   GitHub Release. `.gitignore` already excludes `*.zip`, `*.rom`, `*.chd`,
   `*.7z`, `*.exe`, `*.xml`, `packed/`, `*.gamebin`, `*.nv`, `private-builds/`.
   On the build box the owner's private zips live in
   `/workspace/private-roms/` (`avsp.zip`, `offroad.zip`, `offroadt.zip`,
   `qsound.zip`), outside the repo.
2. **Release zips** contain only ROM-free toolkit binaries and docs.
3. **Commit identity:** `DimensionSlide <366186181+DimensionSlide@users.noreply.github.com>`.
   Check `git config user.name` and `git config user.email` before every
   commit; fix locally (`git config user.name/user.email`) if needed.
4. **No real names or personal emails** anywhere: source, docs, `AGENTS.md`,
   `HANDOFF.md`, `docs/PROGRESS.md`, VERSIONINFO, commit messages, README,
   release notes. Write `DimensionSlide` or "the owner".
5. **No force-push, no history rewrites** (`push --force`, rebase of pushed
   commits, filter-repo). Add new commits.
6. **Keep the repository private** until the owner approves making it
   public. Never change visibility.
7. Keep runs lean: no endless "until it matches" loops, no parallel
   prototype swarms. Propose a debug/tweak helper before adding it; never
   add one unasked.

## 3. Repository layout and architecture map

```
CMakeLists.txt              all targets (C99, -Wall -Wextra)
cmake/mingw-w64.cmake       toolchain file for x86_64-w64-mingw32 cross build
config/scoring.toml         analyzer rules (supported/planned CPUs, budgets)
docs/ARCHITECTURE.md        long-term design and roadmap
docs/WINDOWS.md             Windows build, window, Builder, packer, headless runs
docs/PROGRESS.md            dated progress log, newest first
docs/examples/*.txt         analyzer reports for avsp, dino, offroad, offroadt
include/arcadeport/         public headers (packcore.h, boards/*.h, z80.h, i186.h ...)
src/app/arcadeport.c        SDL2 runtime: window, menus, 4:3 resize, FPS, ini, CLI, Leland loop
src/app/cps2_run.c          CPS-2 path of the runtime (stereo audio, qsound.zip lookup, APGX)
src/app/pacman_run.c        Namco Pac-Man board path of the runtime (portrait window, menus, mono audio, APGX)
src/app/galaga_run.c        Namco Galaga board path of the runtime (Galaga, Dig Dug; same window, menus, controls)
src/app/packcore.c          shared zip identification (CRC), region list, packing, compat reader
src/app/pack.c              arcadeport-pack CLI
src/gui/builder_win32.c     ArcadePortBuilder.exe (Win32 GUI)
src/gui/builder.rc.in       Builder resources (configured into <build>/builder.rc)
src/gui/builder.manifest    common controls v6, DPI awareness
src/gui/compat.zz           compressed compatibility table (from tools/make_compat.py)
src/boards/leland.c         Leland board: 2x Z80, video, inputs, 93C46, zip loader
src/boards/leland_snd.c     Leland 80186 sound board
src/boards/leland_zip.c     zip/CRC helpers used by the loaders
src/boards/eeprom93.c       93C46 EEPROM
src/boards/ay8910.c         AY-3-8910 PSG
src/boards/pacman.c         Namco Pac-Man board: Pac-Man, Puck Man, Ms. Pac-Man families (pacman_sets.inc = generated set table)
src/boards/williams.c       Williams Gen-1 board (Phase 12): Defender, Joust, Robotron: 2084 (williams_sets.inc = generated set table)
src/cpu/m6809.c, m6800.c    original MC6809E / MC6808 interpreters (include/arcadeport/m6809.h, m6800.h)
src/app/williams_run.c      Williams board path of the runtime (landscape window, menus, CMOS .nv, mono audio, APGX)
src/boards/galaga.c         Namco Galaga triple-Z80 board: Galaga and Dig Dug (galaga_sets.inc = generated set table; 06XX/51XX/53XX/54XX as HLE)
src/audio/namco_wsg.c       Namco WSG 3-voice sound chip (standalone, reusable)
src/boards/cps1.c           Capcom CPS-1 board (Phase 14): sf2, sf2ce, sf2hf + revisions (14 sets, cps1_sets.inc generated by tools/gen_cps1_sets.py; per-set 68000 clock)
src/boards/m68k_bus.c       Musashi bus glue shared by CPS-1 and CPS-2
src/audio/ym2151.c, okim6295.c   YM2151 FM and OKI MSM6295 ADPCM (CPS-1)
src/app/cps1_run.c          CPS-1 path of the runtime (six-button controls for two players)
src/boards/dkong.c          Nintendo Donkey Kong board (Phase 15): Z80, 8257 sprite DMA, 8035 sound CPU + DAC (dkong_sets.inc generated by tools/gen_dkong_sets.py)
src/boards/invaders.c      Taito/Midway Space Invaders board (Phase 15): 8080 (src/cpu/i8080.c), shift register, 1bpp video, fitted discrete-sound synthesis (invaders_sets.inc generated by tools/gen_invaders_sets.py)
src/cpu/i8048.c             original MCS-48 (8035) interpreter
src/app/dkong_run.c         Donkey Kong path of the runtime (jump button, portrait window)
src/app/invaders_run.c      Space Invaders path of the runtime (fire button, portrait window)
src/boards/frogger.c      Konami Frogger board (Phase 15): Galaxian-style video, two 8255, sound Z80 + AY-8910 (frogger_sets.inc generated by tools/gen_frogger_sets.py); uses z80_t.exact_idx_timing
src/app/frogger_run.c      Frogger path of the runtime (portrait window, hop keys)
src/boards/centiped.c     Atari Centipede board (Phase 15): 6502 + POKEY, trackball, ER2055 EAROM, 32V timer partial video updates (centiped_sets.inc generated by tools/gen_centiped_sets.py); test hooks AP_RAMDUMP / AP_RNDLOG; uses opt-in pokey_hold_reset()
src/app/centiped_run.c    Centipede path of the runtime (trackball from mouse/keys/pad, fire, .nv high scores)
src/boards/cps2.c           CPS-2 board (see below)
src/boards/cps2crypt.c      CPS-2 opcode decryption (ported from MAME cps2crypt.cpp, BSD-3-Clause)
src/boards/qsound_hle.c     QSound HLE (16 PCM + 3 ADPCM voices, panning, echo)
src/z80/                    Z80 decoder, interpreter, C emitter
src/i186/                   80186 decoder, interpreter, emitter, peripherals, SST harness
src/backend/sdl2/main.c     arcadeport_window (phase 1 SDL shell stub)
third_party/musashi/        Musashi 68000 core (MIT) + softfloat
third_party/cps2crypt/      license text for the decryption code
third_party/zexall/         ZEXDOC/ZEXALL Z80 exercisers (GPL-2.0 guest programs)
tools/analyze.py            MAME listxml -> per-target compatibility scores
tools/make_compat.py        compatibility.csv -> src/gui/compat.zz
tools/frame_compare.py      pixel diff of two 320x240 frames (PPM/raw/PNG)
tools/i186_sst.py           SingleStepTests 8086 sample runner
tests/                      unit tests (synthetic data only)
```

### CMake targets

| Target | Kind | Sources / links |
| --- | --- | --- |
| `arcadeport_z80` | static lib | `src/z80/z80_{exec,decode,emit}.c` |
| `arcadeport_i186` | static lib | `src/i186/i186_{exec,decode,emit,periph}.c`, `leland_sound.c` |
| `i186_sst` | shared lib | `i186_exec.c`, `i186_flat.c` |
| `arcadeport_leland` | static lib | `leland.c`, `leland_snd.c`, `leland_zip.c`, `eeprom93.c`, `ay8910.c`; links z80, i186, ZLIB |
| `arcadeport_cps2` | static lib (only if SDL2 found) | `cps2.c`, `cps2crypt.c`, `qsound_hle.c`, Musashi `m68kcpu.c`, `m68kops.c`, `softfloat.c`; links leland, z80, ZLIB, m |
| `arcadeport_pacman` | static lib | `pacman.c`, `namco_wsg.c`; links z80, ZLIB, m |
| `arcadeport_galaga` | static lib | `galaga.c`, `namco_wsg.c`; links z80, ZLIB, m |
| `arcadeport_williams` | static lib | `williams.c`, `src/cpu/m6809.c`, `m6800.c`; links ZLIB, m |
| `arcadeport_packcore` | static lib | `src/app/packcore.c`; links leland, cps2, pacman, galaga, williams |
| `arcadeport-pack` | exe | `src/app/pack.c` |
| `arcadeport` | exe (if SDL2 found) | `arcadeport.c`, `cps2_run.c`; SDL2 dynamic or static |
| `arcadeport_window` | exe | `src/backend/sdl2/main.c` |
| `ArcadePortBuilder` | WIN32 GUI exe (Windows only) | `builder_win32.c` + generated `builder.rc`; links packcore, comctl32, comdlg32, shell32, ole32, `-municode -static -s` |
| tests | exe | `test_z80`, `test_zex`, `test_emit`, `test_i186`, `test_i186_emit`, `test_leland`, `test_packcore` |

CMake quirk: `arcadeport_packcore` is declared **before** `arcadeport_cps2`
in `CMakeLists.txt`. That works because the link is resolved at generate
time, but keep new CPS-2 dependencies in mind.

### Machine ids

`leland_machine` (`include/arcadeport/boards/leland.h`): `LELAND_OFFROAD` 0,
`LELAND_OFFROADT` 1, `LELAND_OFFROADT2P` 2. `cps2_machine`
(`include/arcadeport/boards/cps2.h`): `CPS2_AVSP` 16 (Europe), `CPS2_AVSPU`
17 (USA), `CPS2_AVSPJ` 18 (Japan), `CPS2_AVSPA` 19 (Asia), `CPS2_AVSPH` 20
(Hispanic), `CPS2_AVSPD` 21 (Phoenix bootleg). packcore stores CPS-2 ids in
the `leland_machine` field and tells them apart with `ap_is_cps2()`.

### CPS-2 core (`src/boards/cps2.c`)

68000 main CPU via **Musashi (MIT)**; Z80 sound CPU driving **QSound HLE**;
**CPS-2 decryption** of program opcodes with the 20-byte key from the
user's zip (per-set key names `avsp.key`, `avspu.key`, ... `phoenix.key`);
**CPS-A/B video** (three tile layers, sprites, palette, sprite/layer
priority model following MAME); **93C46 EEPROM**. A merged `avsp.zip`
holds all six regional sets (region sub-folders `avspu/`, `avspj/`, ...).

### Leland board

Master + slave Z80, Intel 80186 sound board (timers, DMA, PITs, DACs),
AY-3-8910, 93C46 EEPROM, 320x240 at 65.955649 Hz.

### Analyzer and compatibility table

`tools/analyze.py` scores machines from a MAME listxml (0.289 lx archive,
downloaded into `~/.cache/arcadeport`, never committed). Rules in
`config/scoring.toml`; note `supported = ["Z80", "I80186"]` and
`planned = ["M68000", ...]` — the 68000 is still "planned" there although
the CPS-2 core now runs it through Musashi. `tools/make_compat.py` turns
`compatibility.csv` into `src/gui/compat.zz` (deflate, magic `APCT`, names,
clone parents, six 2-bit verdicts and short reasons). packcore reads it
with `ap_compat_open` / `ap_compat_lookup`.

## 4. Build and test commands

Existing build trees on the box (outside the repo, `/tmp` is not
persistent across box replacements, so recreate if missing):
Linux Release `/tmp/bl`, Linux Debug `/tmp/bld`, Windows `/tmp/bw`.
Older trees: `/workspace/porting-toolkit/build-linux-4b`, `build-win-5`.

### Linux native

```sh
cd /workspace/arcadeport-toolkit
cmake -S . -B /tmp/bl -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/bl -j4
ctest --test-dir /tmp/bl            # 10 tests; zexdoc + zexall ~80 s each
ctest --test-dir /tmp/bl -E 'zexdoc|zexall'   # quick pass
```

Tests: `z80_unit`, `i186_unit`, `leland_board`, `packcore`,
`arcadeport_demo`, `i186_emit`, `analyze_fixture`, `emit`, `zexdoc`, `zexall`.

### Windows cross build (MinGW-w64, static SDL2)

```sh
cd /workspace/arcadeport-toolkit
export PKG_CONFIG_PATH=/workspace/porting-toolkit/win-sdl/SDL2-2.30.10/x86_64-w64-mingw32/lib/pkgconfig
cmake -S . -B /tmp/bw -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
      -DCMAKE_BUILD_TYPE=Release -DARCADEPORT_STATIC_SDL2=ON
cmake --build /tmp/bw -j4 --target arcadeport arcadeport-pack ArcadePortBuilder
```

Build the named targets: a plain `cmake --build` (all) also builds the old
phase 1 stub `arcadeport_window`, which fails on MinGW and on Linux when
`PKG_CONFIG_PATH` points at the MinGW SDL2 (`-mwindows` / `-lmingw32`).
Unset `PKG_CONFIG_PATH` before configuring a Linux build in the same shell.
Phase 7b trees: `/tmp/bw7b` (Windows), `/tmp/bl7b` (Linux).

Outputs: `/tmp/bw/arcadeport.exe`, `arcadeport-pack.exe`,
`ArcadePortBuilder.exe`.

**DLL check (required before packaging any Windows release).** Since
2026-12-21 the MinGW build sets `ZLIB_USE_STATIC_LIBS ON`, so zlib comes
from `libz.a`. Before that, `find_package(ZLIB)` picked `libz.dll.a` and
both exes imported `zlib1.dll`, which Windows does not ship (the owner saw
"zlib1.dll was not found"). Check every shipped exe:

```sh
for f in ArcadePortBuilder.exe arcadeport.exe; do
  echo "== $f"; x86_64-w64-mingw32-objdump -p "$f" | grep 'DLL Name:'
done
```

Only built-in Windows system DLLs may appear (KERNEL32, USER32, GDI32,
ADVAPI32, SHELL32, ole32, OLEAUT32, COMCTL32, comdlg32, IMM32, WINMM,
VERSION, SETUPAPI, msvcrt). Any `zlib1.dll`, `SDL2.dll`, `libgcc_s_*.dll`,
`libwinpthread-1.dll` or `libstdc++-6.dll` means the build is wrong: do not
release it. Existing build trees configured before the fix keep
`libz.dll.a` in their cache; reconfigure in a fresh directory or pass
`-DZLIB_LIBRARY=/usr/x86_64-w64-mingw32/lib/libz.a`.

Phase 7b (zlib fix) Windows tree: `/tmp/bw7c`.
Also smoke-test in Wine with `WINEPATH=""` so no MinGW DLL folder is on the
search path. Note: Wine loads its own builtin `zlib1.dll` internally even
for programs that do not import it, so trust the `objdump` list, not
Wine's `+loaddll` trace. If the SDL2 mingw folder is gone, download
`SDL2-devel-2.30.x-mingw` (zlib.org/libsdl.org release) and point
`PKG_CONFIG_PATH` at its `x86_64-w64-mingw32/lib/pkgconfig`.

### CLI usage

```sh
arcadeport [zip]                      # play from a zip
arcadeport --demo                     # one synthetic frame
arcadeport --machine <set> --frames N --dump-frames DIR --script "f150-160:coin1,..." \
           --dump-wav out.wav --trace zip   # headless, comparable runs
arcadeport-pack --identify avsp.zip   # identify + list regions
arcadeport-pack avspu avsp.zip out arcadeport.exe
arcadeport-pack offroad.zip out arcadeport.exe
ArcadePortBuilder.exe avsp.zip --out out --port
```

Headless runs write `arcadeport.log` and frames in the working directory;
they never touch `.nv` saves.

### Wine smoke test

```sh
export WINEDEBUG=-all WINEPREFIX=/workspace/porting-toolkit/wineprefix
xvfb-run -a wine ArcadePortBuilder.exe ...
```

Use a private Xvfb display (`xvfb-run -a`) and `wineserver -k` afterwards.
Screenshots: `ffmpeg -f x11grab -video_size WxH -i $DISPLAY -frames:v 1 shot.png`.
Wine is a smoke test only; real behaviour must be confirmed by the owner
on Windows 10.

### MAME reference comparison

MAME 0.276 was used as the CPS-2 reference (install/extract and snapshots
under `/workspace/porting-toolkit/phase7/mame`, `/workspace/porting-toolkit/phase7/mref`;
private, never commit). Capture the same frames from MAME and from
`arcadeport --frames N --dump-frames`, then compare with
`tools/frame_compare.py` (320x240) or an image diff. Phase 7 result:
109 of 120 AvP attract/game snapshots exactly equal.

## 5. Engineering conventions

- `docs/PROGRESS.md`: **newest entry first**, each dated entry with
  **Done / What works / What does not work yet / Next** (the Phase 7 entry
  was appended at the bottom and does not follow the section format).
  Commit and push progress after each step so there is a visible trail.
- Before reporting a result, compare it against a reference (MAME, the
  previous phase, the spec) and fix obvious misses first.
- When a technical term matters, name it and explain it in a few words.
- Propose hidden debug/tweak helpers before adding them.
- Before big or rough work, restate the request as a short spec and get the
  owner's OK.
- Ask before large downloads.
- Keep the code C99 with `-Wall -Wextra` clean.

## 6. Packaging a Windows release

Stage `ArcadePort/` with the ROM-free files only, zip it into
`/workspace/porting-toolkit/releases/`, check with `unzip -l`, record
SHA-256, and attach it to a GitHub Release with `gh release create` on
`DimensionSlide/ArcadePort-Toolkit`. Never put a ported game exe in it.

## 7. Phase 7b layout (current)

- `src/gui/builder.rc.in`: only the manifest (`1 24`) and `VS_VERSION_INFO`
  (0.7.1.0). The old `100 10 "@AP_RUNTIME_EXE@"` and `201 RCDATA compat.zz`
  are gone.
- `src/runtime/arcadeport.rc.in`: `VS_VERSION_INFO` for `arcadeport.exe`,
  configured to `<build>/arcadeport.rc` and added to `arcadeport` on WIN32.
  Standalone ports are copies of `arcadeport.exe` with the game appended,
  so they carry the same VERSIONINFO.
- `src/gui/builder_win32.c`: `runtime_bytes()` reads `<g_dir>arcadeport.exe`;
  `open_compat()` reads `<g_dir>compat.zz` into `g_compat_file` (kept alive
  because the table points into the inflated data). `g_dir` is the exe
  folder with a trailing backslash.
- CMake copies `src/gui/compat.zz` to the Windows build folder after
  building `ArcadePortBuilder`; project version is 0.7.1.
- Release layout: `ArcadePort/{ArcadePortBuilder.exe, arcadeport.exe,
  compat.zz, README.txt}`. GitHub Release `v0.7.1-phase7b`.

## Phase 16 (Midway T-Unit)
- src/cpu/tms34010/ (BSD-3-Clause MAME port) + src/boards/midtunit.c (machine IDs from 512) are in place for mk/mkr4 (Stages 1-3 done); Stage 4 runtime/Builder/Controls integration is next.
