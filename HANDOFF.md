# Handoff — ArcadePort Toolkit

**Current state (2026-12-23):** **Phase 18 (Daytona USA, Sega Model 2 Original) — COMPLETE (unverified against MAME 0.276 pending `model1io.zip`).**
**Latest Windows release:** `/workspace/porting-toolkit/releases/arcadeport-windows-phase18.zip` (3,358,570 bytes, SHA-256 `4479e60a7a9113e5192efb69877c93f2f4df022942b29c4e8e32ad21b08d3e9a`). Phase 17 zip untouched.

## Phase 18 Summary — Sega Model 2 Original (Daytona USA)
- **4 official Sega sets** from `daytona.zip`: `daytona` (Rev A), `daytonase` (Special Edition Rev A), `daytona93` (1993), `daytonas` (With Saturn Adverts). 4 community hacks excluded.
- **Pure C99 cores (all BSD-3-Clause MAME 0.276 references):**
  - Intel **i960KB** @ 25 MHz (`src/cpu/i960.c`, `i960_unit`)
  - Fujitsu **MB86234** TGP coprocessor @ 16 MHz (`src/cpu/mb86233.c`, `mb86233_unit`)
  - **Model 2 3D Geometry Engine + Textured Quad/Triangle Rasterizer** (`src/boards/model2_3d.c`) with 16-px affine span subdivision & per-triangle 16-entry LUT
  - **Sega System 24** 4-layer 2D tilemaps + xBGR555 palette (`src/boards/model2.c`, 496x384 @ 57.524 Hz)
  - **Sega Model 1 Sound Board** (`segam1audio`): Motorola M68000 @ 10 MHz + 2x Sega 315-5560 **MultiPCM** (56 voices, stereo 44.1 kHz, `src/audio/multipcm.c`, `multipcm_unit`) + YM3438 timers
  - **Runtime & Packer:** `src/app/model2_run.c`, `src/app/arcadeport.c`, `src/app/packcore.c`; first-run clean single-cabinet NVRAM header (`LINK ID: SINGLE`) + 16 KB `.nv` persistence; analog wheel/trigger/pedal + keyboard + VR1-VR4 + 4-speed shifter.
- **Verified on Linux x64:**
  - All **36/36 ctests** pass.
  - **131.4 fps** single-threaded (`-O3` Release) during live 3D attract + full stereo MultiPCM audio (2.28x arcade 57.524 fps).
  - Full gameplay verified: Coin -> Start -> Circuit Select -> Mission Select -> Rolling Start -> Live 3D Racing (289 km/h) + stereo audio (peak 20739, RMS 1806.4, zero clipping).
  - Standalone packer verified: `arcadeport-pack` builds 20 MB standalone `DaytonaUSARevisionA` executable that boots cleanly with zero external zip.
  - Regressions verified: `simpsons` and `mk2` boot cleanly via `arcadeport`.
  - Windows x64 Release binaries cross-compiled cleanly (`arcadeport.exe`, `arcadeport-pack.exe`, `ArcadePortBuilder.exe`).
- **Open / Pending Verification:**
  - **UNVERIFIED AGAINST MAME 0.276:** `model1io.zip` (`epr-14869c.25`) was not in `/workspace/private-roms/`, so MAME 0.276 could not launch `daytona`. Model 1 I/O board DPRAM is currently handled via high-level imitation (HLE). Once `model1io.zip` arrives, run MAME 0.276 frame/RAM/audio comparison and verify/refine I/O board behavior.
  - Windows GUI, real gamepad/wheel/keyboard input, Windows audio playback, and full multi-lap races on `daytonase`/`daytonas` not yet tested.
