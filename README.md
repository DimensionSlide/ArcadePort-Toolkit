# ArcadePort

ArcadePort is a toolkit, now at Phase 19, that turns your own MAME arcade zips into standalone native C/SDL2 builds across the arcade boards listed below, from classic 2D systems to Sega Model 2. The Windows app `ArcadePortBuilder.exe` and the `arcadeport-pack` command-line packer check your ROM zip and package a portable executable that boots straight into the game. Frames and RAM are compared against MAME, with matching results and known differences documented for each board. The current runtime interprets or emulates the arcade hardware; static recompilation of the original CPU program into C remains the long-term design.

This tree does not contain ROM data, graphics, sound, or the MAME listxml.
Those stay on the machine that owns them.

What works, what does not, and what comes next is in [docs/PROGRESS.md](docs/PROGRESS.md).

## Supported games (bring your own MAME 0.289 zips)

| Board | Games (zip) |
| --- | --- |
| Leland | Super Off-Road, Track-Pak (offroad.zip, offroadt.zip) |
| Capcom CPS-2 | Alien vs. Predator, six regions (avsp.zip); Dungeons & Dragons: Tower of Doom / Shadow over Mystara (ddtod.zip, ddsom.zip) |
| Namco Pac-Man | Pac-Man, Puck Man, Ms. Pac-Man |
| Namco Galaga | Galaga, Dig Dug (5 sets each) |
| Williams Gen-1 | Defender, Joust, Robotron: 2084 |
| Atari vector | Asteroids, Tempest, Star Wars |
| Capcom CPS-1 (Phase 14) | Street Fighter II: The World Warrior (sf2 World + sf2ug USA rev. G), Champion Edition (sf2ce + 8 revisions), Hyper Fighting (sf2hf + 2 revisions). Other revisions of the original sf2 (US/Japan) are not supported. Known difference: sf2hf fights are not identical to MAME (cause unknown). |
| Nintendo Donkey Kong (Phase 15) | Donkey Kong (dkong.zip: 5 sets). Video matched MAME in 32 of 49 level-1 snapshots, the rest differ in barrel/ape timing (cause unknown); music via the real 8035, walk/jump/boom effects are approximations. |
| Taito / Midway Space Invaders (Phase 15) | Space Invaders (invaders.zip: 6 sets - Space Invaders, TV versions rev 1/2, SV versions rev 2/3/4). Video 0 px against MAME in 53 of 53 snapshots including play, work RAM identical in 581 of 581 frames; sounds are a synthesis fitted to MAME (RMS 0.89-1.10x, envelope correlation 0.97), UFO-hit and bonus sounds are guesses. |
| Konami Frogger (Phase 15) | Frogger (frogger.zip: 4 sets - Konami parent and Sega sets 1-3). Video identical to MAME in 61 of 61 snapshots including play (0 px at the >24 threshold and also 0 px with zero colour tolerance), work RAM identical in 3286 of 3300 frames; sound level matches MAME (RMS 0.94-1.05x) but the tone is duller; reaching a home bay not tested. |
| Atari Centipede (Phase 15) | Centipede (centiped.zip: 4 Atari sets - revisions 4, 3, 2, 1; Japan set, bootlegs, hacks and the other games of the driver are left out). 6502 + POKEY, trackball (mouse, arrow keys or pad), high scores kept in a .nv file next to the exe. Against MAME with the POKEY RANDOM reads replayed from our log: 37 of 60 snapshots identical, 898 px differ in total (same count at zero tolerance), work RAM identical in 2998 of 2999 frames. **Without the replay it does not match MAME** (0 of 60 snapshots): our POKEY RANDOM reads differ from MAME's in the first two frames (cause unknown) and the game's own randomness then diverges. Sound level matches MAME (RMS 0.96-1.05x, gain fitted) but is brighter (cause unknown). Not tested: player 2 / cocktail, DIP switches, real pad and real mouse, running the Windows exe. |
| Midway T-Unit (Phase 16 / 16b / 16c) | Mortal Kombat (`mk.zip`: `mk` rev 5.0, `mkr4` rev 4.0) and NBA Jam (`nbajam.zip`: `nbajam` rev 3.01, `nbajamr2`, `nbajamr1`, `nbajamp2`, `nbajamp1`). TMS34010 @ 6.25 MHz states, T-Unit DMA blitter, 32768-colour xRGB555 palette, 16 KB CMOS (`.nv`, auto-initialized on first launch), Williams ADPCM sound (6809 + YM2151 + OKI M6295). MK: 18/26 pre-opponent frames 0-px exact vs MAME, 318.7 fps headless; NBA Jam: 23/23 pre-opponent frames 0-px exact vs MAME, 284.6 fps headless, 4-player Controls (P1-P4) + 4 gamepads. Mortal Kombat II (`mk2.zip`: 8 official Midway revisions `mk2`..`mk2r11`, hacks excluded) with Midway DCS Audio 2K (`ADSP-2105` @ 10 MHz): 25/50 frames 0-px exact vs MAME, 99.96% Work RAM pre-fight, DCS audio RMS 251.8 vs MAME 250.6 (0.9303 envelope corr on matched stretch), 186.5 fps headless. |
| Konami GX072 (Phase 17) | The Simpsons (`simpsons.zip`: all 9 official Konami sets — 4P `simpsons`, `simpsons4pe`, `simpsons4pe2`, `simpsons4pa` and 2P `simpsons2p`, `simpsons2p2`, `simpsons2p3`, `simpsons2pa`, `simpsons2pj`). Konami 053248 CPU @ 3 MHz, K052109+K051962 tilemaps, K053246+K053247 sprites, K053251 priority, ER5911 128-byte EEPROM (`.nv`, clean first launch), Z80 + YM2151 + K053260 stereo sound. 22/58 frames 0-px exact vs MAME (15 consecutive exact across coin-up/intro; boot/attract few-frame offset, cause unknown), 99.11% Work RAM at f=2200, audio RMS 2773.9 vs MAME 2756.6 (0.8902 active envelope corr), 320.2 fps headless, 4P/2P Controls tabs + gamepads. |
| Sega Model 2 (Phase 18b) | Daytona USA (`daytona.zip`: 4 Sega sets - `daytona`, `daytonase`, `daytona93`, `daytonas`; 4 community hacks and linked play are left out). Drivable on Linux at about 168 fps in a race; untested on Windows, and a full race was not run. Road is as pale as in MAME 0.276 (run with an imitated I/O board) but paler than a reference picture; the course map under TRAFFIC does not appear, cause unknown. |

Details and verification numbers: [docs/PROGRESS.md](docs/PROGRESS.md).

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

## Super Off-Road shell

```sh
./build/arcadeport [your.zip]
./build/arcadeport --demo
./build/arcadeport-pack offroad /path/to/your.zip packed/offroad ./build/arcadeport
```

`arcadeport` is the SDL2 window: a resizable window whose border stays locked to
4:3 while you drag it (the picture fills it, no bars; maximized or
fullscreen it is centred with bars), with a menu bar for the game,
controls, video (window size, optional integer scale, fullscreen, CRT,
vsync, FPS display), audio and the service switch. Settings go to an ini
named after the exe, next to it; EEPROM and high scores go to `<set>.nv`.

`arcadeport-pack` and the Windows GUI `ArcadePortBuilder.exe` (drag and drop your
zip, press Port) build a standalone, portable copy from your own MAME zip:
one exe with the game image embedded that boots straight into the game.
Both share `src/app/packcore.c` (zip identification by ROM CRC, packing). That
output is a private copy and is gitignored. Details are in
[docs/WINDOWS.md](docs/WINDOWS.md).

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
| windows | yes | yes |
| ps1 | maybe | maybe |
| saturn | maybe | maybe |
| saturn_4mb | maybe | maybe |
| dreamcast | maybe | maybe |
| n64 | no | no |

Windows is `yes`: both Z80s and the 80186 are supported, 320x240 fits, and
the host can pace the simulation at 65.96 Hz. PS1 and Saturn can page the
~10 MiB of translated code from disc, but they cannot present 65.96 Hz, and
the PS1's 33 MIPS budget is past 85% (31.2 MIPS). Dreamcast has room for the
code and the 96 KiB of graphics; it is still `maybe` because of the refresh.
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
| windows | 2895 | 7720 | 16504 |
| ps1 | 700 | 6485 | 19934 |
| saturn | 698 | 6557 | 19864 |
| saturn_4mb | 776 | 8298 | 18045 |
| dreamcast | 2280 | 7764 | 17075 |
| n64 | 309 | 6450 | 20360 |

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

## License

ArcadePort is MIT licensed; see [LICENSE](LICENSE). Files derived from MAME and the other third-party components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
