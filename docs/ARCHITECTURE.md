# ArcadePort architecture

ArcadePort is a toolkit that turns a MAME arcade machine into a native
program. The goal is the same game: same instructions, same timing, same
pixels, same sound. The method is static recompilation of the original CPU
program into C, with every hardware access going through a board profile and
then a target backend. A frame-compare harness checks that against MAME.
A builder reads the owner's own MAME ROM zip at build time and writes a
native binary or a disc image. The repository holds code, rules, and docs.
It does not hold ROM bytes, graphics, sound, or the MAME listxml.

Phase 1 is the pipeline, the scorer, a Z80 foundation, and a Windows window
stub. It does not boot a game.

## Pipeline

```
MAME listxml  -->  compatibility analyzer  -->  yes / maybe / no per target
                        |
owner's ROM zip -->  builder  -->  load regions, decrypt if required
                        |
                   CPU translator (Z80, later 68000, 6809, 6502, 80186)
                        |
                   C translation unit + board profile
                        |
                   target backend (Windows, PS1, Saturn, Dreamcast, N64)
                        |
                   frame-compare harness  -->  RAM and pixels vs a MAME trace
```

The analyzer runs before any ROM is opened. It answers whether a machine is
worth a port. The builder runs on the owner's machine, against the owner's
zip, and writes its cache outside the repository. The translator never sees
a console SDK. The backend never sees a Z80 opcode.

## Components

### CPU translators

A translator has three pieces that share one flag implementation:

1. A decoder for the documented and undocumented instruction set. It returns
   length, a mnemonic, and enough structure for the emitter.
2. An interpreter. Self-modifying code, computed jumps, and the exerciser's
   own test stub all run here. The Z80 exerciser plants an instruction and
   calls it, so a pure static image of that program cannot pass the test.
3. A C emitter. It walks leaders (entry point, jump targets, the instruction
   after a branch) and writes one function per leader. Lowered opcodes call
   the same helpers as the interpreter. Anything else is one call to
   `z80_step`, and the dispatcher resumes at the new PC.

Memory and I/O go through `z80_bus`: read, write, in, out, plus a context
pointer. A board profile fills that bus. The emitter's generated C includes
only the portable headers.

Flag results are the tested contract. T-state counts are approximate until a
board profile locks them to a crystal and a horizontal counter. The Z80 core
keeps the internal WZ register and the Q latch. Q is F after an instruction
that computes flags, and 0 otherwise. `POP AF` and `EX AF,AF'` change F and
still clear Q. `SCF` and `CCF` then set bits 5 and 3 from `((Q ^ F) | A)`.
That is the Zilog NMOS behavior described by Patrik Rak in 2012. Block-move
and block-compare flags follow the published hardware notes (the parity bit
tracks BC, and bits 5 and 3 come from the adjusted byte, not from a normal
ALU result).

Later translators use the same shape: decoder, interpreter for the dynamic
cases, emitter for the static ones, one bus.

| CPU | Phase | Why it is in this order |
| --- | --- | --- |
| Z80 | 1, foundation in tree | First exerciser, and one of the two CPUs on the Leland board |
| 68000 | next | CPS-1 / CPS-2 main CPU, and a lot of the rest of the arcade set |
| 80186 | with the Leland port | Sound CPU on Off Road. listxml reports the 16 MHz pin clock |
| 6809, 6502 | after a second board | Smaller code, many older boards |
| others | not planned | The analyzer scores them `no` |

### Board profiles

A profile is the memory map, the clock, the video timing, and the handlers
that sit behind the CPU bus. `include/arcadeport/boards/leland8.h` is the
Off Road / Track-Pak map and nothing else: no pixels, no sound, no bank
switch implementation. Handlers will be ordinary C that calls the hardware
layer. They stay out of the translator.

### Hardware layer

`include/arcadeport/hw.h` is the target-facing side. A backend fills a
function table: init, shutdown, present, poll input, should quit. `present`
takes a packed framebuffer and the backend scales it by an integer. The
logical size and the refresh rational (`num/den`) come from the profile, so
65.955649 Hz is not rounded to 66 before the scheduler sees it.

Input bits are board-defined. The window stub uses bit 0 as "the host asked
to quit". A real Leland binding will map wheels, pedals, and coins there.

### Target backends

The Windows backend is SDL2 (`src/backend/sdl2/main.c`). It opens a 320x240
logical frame, scaled by an integer (default 3), with nearest-neighbor
sampling. It is the Windows target and also the smoke test on any SDL2 host.
Console backends are not written yet. They implement the same function table
against PSn00bSDK, a Saturn toolchain, KallistiOS, and an N64 SDK. None of
those headers are included by the core.

### Frame-compare harness

The harness is how a port is allowed to claim it matches. It is specified
here and not built in phase 1.

1. Record, from the owner's MAME, a stream of inputs and a per-frame dump of
   the CPU-visible RAM windows plus the displayed frame. The recording stays
   on the owner's machine.
2. The native build replays the same inputs on the same frame boundaries.
   Frame boundaries come from the original vertical timing, not from the
   host's 60 Hz vsync.
3. Compare RAM windows first, then pixels. The first mismatch prints the
   frame number, the address or the pixel, and both values.
4. Sound comes after the picture matches: compare the mixed sample stream
   at the original sample rate.

A mismatch in translated code fails the RAM compare before anyone looks at
the picture. A mismatch in a handler fails the picture with RAM still
matching. That split is why the harness compares both.

### Builder

The builder is a host tool, also not built in phase 1.

- Input: a path to the owner's MAME zip, a machine name, and a target.
- It reads the zip, checks CRCs against listxml, and refuses to run if a
  required file is missing. Decryption, where the driver needs it (CPS-2),
  happens here, in memory, and the plaintext is not written back into the
  repository.
- Output: a native executable, or a disc image layout for a console target.
- Cache directory: outside the repo (`~/.cache/arcadeport` or a flag). The
  gitignore already rejects `*.zip`, `*.xml`, and ROM-like blobs so a stray
  dump does not become a commit.

### Compatibility analyzer

`tools/analyze.py` reads MAME 0.289 `-listxml` (the `mame0289lx.zip` asset
from the mamedev release). Fetch and extract go to the cache. The XML is not
committed.

For each machine it records CPUs and clocks, audio chips, display size and
refresh, players, the driver source file, and ROM region sizes. Region size
is the sum of file sizes in that region. Offsets in listxml are hexadecimal;
sizes are decimal. Summing files counts bytes that must be stored and does
not count sparse holes in a chip-select map. A clone inherits a parent region
only when the clone's own list does not already have that region.

Scores are `yes`, `maybe`, and `no`. The rules live in `config/scoring.toml`.
Hard failures (unknown CPU, graphics that fit in neither RAM nor VRAM,
translated code that cannot be paged) produce `no`. Soft failures (a planned
CPU, a protection MCU, a refresh the target cannot present, code that has to
be paged, custom audio, encryption) produce `maybe`. A machine with none of
those is `yes`.

Demand is `sum(clock_MHz * cpu_cost)`. Expansion is `code_bytes * factor`,
with the factor chosen from the CPU family that owns the region. Both tables
are guesses. The report prints the numbers so a bad guess is obvious and can
be edited without a code change.

## Data flow inside one frame

Once a port exists, a frame is:

1. The scheduler runs each CPU for the number of cycles that belong to this
   original frame (`clock / refresh`).
2. Translated blocks run until a block returns. The dispatcher looks up the
   new PC. Unknown or modified PCs hit the interpreter for one instruction.
3. Bus cycles hit the profile. Video handlers write into a framebuffer or
   into VRAM registers. Audio handlers push samples.
4. At the original vertical blank, the backend presents the framebuffer and
   the harness, if it is attached, compares.

The host's video clock does not drive step 1. See refresh below.

## Repository layout

```
CMakeLists.txt          host build. Core is C99 with no OS calls.
config/scoring.toml     tunable yes / maybe / no rules
docs/ARCHITECTURE.md    this file
include/arcadeport/     public headers: z80, hardware layer, board profiles
src/z80/                decoder, interpreter, emitter
src/backend/sdl2/       Windows / SDL2 stub
tools/analyze.py        listxml scorer
tests/                  unit tests, emitter round-trip, ZEXDOC, ZEXALL
third_party/zexall/     GPL-2.0 exerciser, kept out of the library
```

Generated C and the cache stay out of git. `build/` and `out/` are ignored.

## Per-target constraints

Numbers the scorer uses are in `config/scoring.toml`. This is the hardware
those numbers come from.

### Windows

A current PC is not the limiting factor for a 1980s or 1990s board. The
budget in the rules is 256 MiB and 8000 MIPS so a broken expansion factor
still shows up, not so the tool pretends a PC has 2 MiB. Refresh is not
locked: the simulation runs at the original rate and the window presents as
fast as the display allows, dropping or repeating only the presented image.
SDL2 integer scaling keeps 320x240 sharp.

### PlayStation (PS1)

- R3000 at 33 MHz, about 33 MIPS in the budget.
- 2 MiB RAM.
- 1 MiB VRAM.
- 512 KiB SPU RAM.
- CD for code paging. Graphics that do not fit in RAM or VRAM are a hard no:
  tile fetches are random, and a 1:1 picture cannot stream the whole set off
  the disc every frame.
- Output is locked near 60 Hz (or 50 Hz). A 65.96 Hz game cannot be presented
  at its original rate.

### Saturn

- Two SH-2s. The budget is a conservative 40 MIPS combined, not a marketing
  peak.
- 2 MiB work RAM on `saturn`.
- `saturn_4mb` is that 2 MiB plus a 4 MiB cart, 6 MiB usable.
- VDP1 and VDP2 VRAM are scored as one 1 MiB pool. Real boards split that
  pool; a later backend can split the rule the same way.
- 512 KiB sound RAM.
- CD, same paging rule as PS1.
- Refresh locked near 60 Hz.

### Dreamcast

- SH-4. Budget 200 MIPS.
- 16 MiB RAM.
- 8 MiB VRAM.
- 2 MiB sound RAM.
- GD-ROM, so code paging is allowed.
- VGA output can do more than one rate, but not an arbitrary arcade timing.
  The rules lock it to 60 Hz and let a large delta become `maybe`.

### N64

Experimental, and last. The scored config is the Expansion Pak: 8 MiB RDRAM.
Without the pak the machine has 4 MiB, which only makes the same game worse.
TMEM is 4 KiB. A textured game therefore cannot score `yes`; textures have to
be sliced into 4 KiB tiles even when the framebuffer lives in RDRAM. There is
no optical disc in the scored config, so translated code has to be resident.
Audio is mixed by the CPU and the RSP, so SPU RAM is not a separate pool.

## Refresh

Arcade boards are not 60 Hz just because a television is.

Off Road's listxml display is 320x240 at 65.955649 Hz. CPS-1 and CPS-2
titles in the same list are often 59.637405 Hz. The difference matters:

- Inside 0.75 Hz of 60 (the tolerance in the rules), a locked target can run
  the simulation at 60 and the error stays under a percent. The report says
  so and does not downgrade.
- Past that, a locked target (PS1, Saturn, Dreamcast, N64) is `maybe`. The
  simulation still steps at the original rate. The backend repeats or drops
  a presented frame so the television stays at 60. RAM compares use the
  original frame, not the presented one. The picture the player sees is not
  a 1:1 recording of every original frame. That is an honest `maybe`, not a
  `yes`.
- Windows is not locked. The interpreter's clock is the original refresh.
  The window may vsync at 60 and show the latest completed frame. Gameplay
  time does not speed up or slow down to match the monitor.

Running the game fast to hit 60, or slow to hit 50, is not the plan. Audio
pitch and NPC timing would move with it.

## Phased roadmap

1. **This tree.** Architecture, analyzer, Z80 decoder, interpreter, emitter,
   hardware-layer header, Leland map skeleton, SDL2 window. ZEXDOC and
   ZEXALL are the CPU gate.
2. **Leland on Windows, CPU only.** Bind the Off Road map to the bus. Run
   both Z80s from the owner's zip against a RAM trace. 80186 sound can still
   be an interpreter. No claim of a matching picture yet.
3. **Leland picture and sound.** Video-port handlers, palette, the 65.96 Hz
   scheduler, and the 80186 translator or a temporary interpreter behind the
   same bus. Frame-compare harness against a MAME recording. First game that
   is allowed to say it matches.
4. **68000 translator**, then a CPS board. Cadillacs and Dinosaurs and
   Alien vs Predator are the analyzer's examples of why this is not phase 2:
   68000 is still planned, QSound is a custom chip, the graphics sets are
   multi-megabyte, and Alien vs Predator's program ROM is encrypted.
5. **Builder.** Zip in, native Windows binary out, cache outside the repo.
6. **PS1 backend** on PSn00bSDK, only for machines the analyzer does not
   score `no`. Disc image, 2 MiB budget, integer 320x240, SPU for the audio
   that fits.
7. **Dreamcast, then Saturn.** Same hardware layer. Saturn's 4 MiB cart is
   already a separate score, so a game can be `no` on the stock console and
   `maybe` with the cart without a code change.
8. **N64, experimental.** Only after a game has matched on a target with
   normal VRAM. The work here is the 4 KiB TMEM tiling, not another CPU.

## Licensing

ArcadePort's own code is MIT, copyright DimensionSlide. ZEXDOC and ZEXALL
under `third_party/zexall/` are GPL-2.0 and are a guest program, not part of
the library. MAME is a hardware reference. The Leland header names the file
it was summarized from. No MAME source is copied. No ROM, graphic, or sound
byte is committed.
