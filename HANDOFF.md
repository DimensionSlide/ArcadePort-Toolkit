# Handoff — ArcadePort Toolkit

**Current state (2026-12-28):** TMNT attract-demo audio clipping fixed on Linux by correcting the YM2151 decay-to-sustain transition and adding MAME 0.276-style output compression. Title-sample audio and video/layering are unchanged. Attract demo and Stage 1 gameplay now have 0 clipped samples; `ctest` 37/37. See `docs/PROGRESS.md`. No Windows .exe built.

**Previous state (2026-12-27):** Phase 20 stage 2 done on Linux: Teenage Mutant Ninja Turtles arcade added (14 official sets; `tmnt2po` labeled Character Select). Comparison image: `/workspace/phase20/tmnt_compare.png`. No Windows .exe built. Known limit: title-theme attract audio is louder than MAME and clips.

**Current state (2026-12-27):** Phase 20 stage 1 done on Linux (commits f6dfcf5, 3317177, 18b5797, 6241766, 08a568e, 2b78329, 36aeb7c). TMNT zip is at /workspace/private-roms/tmnt.zip for stage 2. No Windows .exe built.

**Previous state (2026-12-23):** **Phase 19 (all 7 Windows feedback items fixed & verified on Linux; see PROGRESS.md). Next Windows build/Release waits for owner confirmation — no .exe or zip built.**
- **Correction (Phase 19 follow-up):** `daytona93` Circuit Select blue-triangle background was a fault in our data ROM mirroring (`daytona93` has a full 1 MB data ROM at 0x800000, so MAME leaves 0x900000 blank), not the prototype's own art. Fixed; see PROGRESS.md.
- **Model 2 3D projection (Phase 19 follow-up):** For Model 2 3D geometry, MAME 0.276 is NOT a valid reference; use the MAME 0.289 source (x / (pz + FLT_MIN)). 830ad37 (1/(1+pz), copied from 0.276) was reverted in c9986c3; our 1/pz stays. 0.289 renderer changes possibly relevant to the missing course map and pale road are listed in PROGRESS.md, unverified and not ported.
**Latest Windows release:** `/workspace/porting-toolkit/releases/arcadeport-windows-phase18c.zip` (see `.sha256` beside the zip). Phase 18 and earlier zips untouched.

## Phase 18c Summary - CPS-2 D&D Shadow over Mystara
- Fixed: scroll3 wrapped at 1024 px instead of 2048 px (8eba190). Restores the stage 1 far background (sky/mountains) and the flying-ship deck in the attract demo.
- Intro music missing: not reproduced on Linux (with/without qsound.zip, packed builds, saved nvram, F5 reset).
- "Some squares are drawn": open, not reproduced.

## Phase 18b Summary — Sega Model 2 Original (Daytona USA)
- **4 official Sega sets** from `daytona.zip`: `daytona` (Rev A), `daytonase` (Special Edition Rev A), `daytona93` (1993), `daytonas` (With Saturn Adverts). 4 community hacks excluded.
- **Pure C99 cores (BSD-3-Clause MAME 0.276 references):**
  - Intel **i960KB** @ 25 MHz (`src/cpu/i960.c`, `i960_unit`)
  - Fujitsu **MB86234** TGP coprocessor @ 16 MHz (`src/cpu/mb86233.c`, `mb86233_unit`)
  - **Model 2 3D Geometry Engine + Textured Quad/Triangle Rasterizer** (`src/boards/model2_3d.c`) with true `1/pz` perspective (near clip `0.1f`), `geo_w` Eye Mode/`center_sel` bits, 16-px affine span subdivision, and per-triangle 16-entry LUT
  - **Sega System 24** 4-layer 2D tilemaps with full special window/scroll modes (`ctrl & 0x6000`) + xBGR555 palette (`src/boards/model2.c`, 496x384 @ 57.524 Hz)
  - **Sega Model 1 Sound Board** (`segam1audio`): Motorola M68000 @ 10 MHz + 2x Sega 315-5560 **MultiPCM** (56 voices, stereo 44.1 kHz, `src/audio/multipcm.c`, `multipcm_unit`) + YM3438 timers
  - **Runtime & Packer:** `src/app/model2_run.c`, `src/app/arcadeport.c`, `src/app/packcore.c`; per-set SINGLE-cabinet default NVRAM (`daytona`, `daytonase`, `daytonas`, blank factory init for `daytona93`) + 16 KB `.nv` persistence; analog wheel/trigger/pedal + keyboard + VR1-VR4 + 4-speed shifter.
- **Phase 18b Audit Fixes (Linux x64 Release `-O3 -DNDEBUG`, single-threaded):**
  - **Per-set SINGLE-cabinet NVRAM:** All 4 sets boot cleanly from fresh start (no `.nv`) through attract -> coin (3 coins for `daytona93`) -> start -> course select -> car select -> live track.
  - **TRAFFIC radar alignment:** Fixed `geo_w` `center_sel`/Eye Mode bits and switched projection to true `1/pz` perspective; TRAFFIC radar now sits centered inside the 2D brackets.
  - **Top-of-frame olive/brown strip:** Fixed System 24 special window/scroll modes (`ctrl & 0x6000`); strip is gone in attract and live race frames.
  - **Speed & in-race audio:** **192.62 fps** over 1800 frames (attract + menus + race, 9.34 s) and **168.53 fps** over 600 live-race frames (`f=1201..1800`, 3.56 s; arcade native 57.524 Hz). In-race audio (`f=1201..1800`, 44.1 kHz stereo): 459,980 stereo frames (10.430 s), 100.00% active (`|s| > 16`), RMS L=8524.6 / R=8599.9 (-11.66 dBFS), peak 32768 (0.00 dBFS), 236 clipped frames (0.05%). Audio has not been listened to.
  - **Tests & regressions:** **36/36 ctests** pass; packed Linux executables built and booted to 3D attract (300 frames) for all 4 Daytona sets; `simpsons` and `mk2` regressions pass (180 frames each); Windows x64 Release binaries rebuilt and DLL-checked (built-in Windows DLLs only).
- **MAME 0.276 comparison (with an imitated I/O board) & open visual notes:**
  - Real `model1io.zip` is not present in `/workspace/private-roms/`. In a scratch folder outside the repo, MAME 0.276 was run with a zero-filled placeholder `model1io.zip` (`epr-14869.25`, `epr-14869b.25`, `epr-14869c.25`) and a Lua script supplying DPRAM I/O values and inputs.
  - **Frames compared:** Attract frame 240 was compared byte-for-byte on `palram` (16,384/16,384 B identical), `colorxlat` (49,152/49,152 B identical), and `lumaram` (65,536/65,536 B identical; 0 diff bytes across 131,072 B) plus road pixel stats (`avg=(174.2,170.9,164.9)` MAME vs `(173.0,168.4,160.6)` ours). Live-race MAME frames 2600 and 2900 were visually checked; the race was not compared frame by frame.
  - **Road appearance:** Matches MAME 0.276 (run with an imitated I/O board), tables identical at frame 240, but both look whiter than a reference picture of the game; MAME's own source says the luma/texel combination is not fully known.
  - **Course map under TRAFFIC:** Not shown in our races or in the MAME race pictures; it is in one reference picture; why is unknown.
- **Untested / Pending:** No full multi-lap race or race finish tested; manual 4-speed gears, VR1-VR4 view buttons, Windows runtime/GUI/controls, and human listening of audio are untested; official MAME comparison requires real `model1io.zip`.
