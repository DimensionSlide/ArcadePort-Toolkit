# Progress

Newest first. Each entry is a date, what was done, what works, what does not
work yet, and what is next.

## 2026-12-28 - TMNT attract-demo audio clipping fix

Linux only. No Windows .exe was built.

### Done
- Fixed the YM2151 envelope in `src/audio/ym2151.c`: when the first decay rate (D1R) was 0 and the sustain level (D1L) was already reached, the operator stayed at full volume instead of entering the second decay (D2R). TMNT uses this for some notes, which made the summed left and right FM outputs clip.
- Added MAME 0.276's default output compression to `src/boards/tmnt.c`, with a final ceiling of 32700. The board's mixer gains already matched MAME 0.276 and are unchanged: YM2151 left and right 1.0 each, K007232 0.33, uPD7759 0.60, title PCM 0.50.
- Added a YM2151 regression test. Video and layering are unchanged.

### Measurements
Exact 13–25 s and 29–41 s windows, using the generated 48 kHz sample rate. Clipped samples are counted on one channel of the mono output. The headless TMNT WAV header still labels this audio as 44.1 kHz; that separate issue was left unchanged.

| Stretch | Recording | RMS | Peak | Clipped |
|---|---|---:|---:|---:|
| Title 13–25 s | MAME 0.276 | 3952 | 16383 | 0 |
| Title 13–25 s | Before | 4182 | 16384 | 0 |
| Title 13–25 s | After | 4182 | 16384 | 0 |
| Attract demo 29–41 s | MAME 0.276 | 4706 | 32767 | 6 |
| Attract demo 29–41 s | Before | 11679 | 32768 | 30394 |
| Attract demo 29–41 s | After | 5466 | 32700 | 0 |

- Title samples before and after are identical.
- Stage 1 gameplay, 20–43 s: before RMS 4101 / peak 32768 / 243 clipped; after RMS 3728 / peak 32700 / 0 clipped; MAME RMS 3301 / peak 22755 / 0 clipped.
- `ctest` 37/37.

### Remaining
- The attract demo is still somewhat louder than MAME, partly because MAME's resampling reduces high-frequency content.
- Windows runtime not built or tested.

## 2026-12-27 - Phase 20 stage 2 (Teenage Mutant Ninja Turtles arcade)

Linux only. No Windows .exe, zip, or GitHub Release was produced.

### Done
- Konami TMNT board (1989): 68000, Z80, K052109 tiles, K051960 sprites, YM2151, K007232 PCM, uPD7759 speech, and the title-theme sample.
- 14 official sets from `tmnt.zip`. `tmnt` (World 4 players) is the default. `tmntu` is the US 4-player set. `tmnt2po` is labeled `Teenage Mutant Ninja Turtles (Oceania 2 Players - Character Select)`. UK 2-player sets `tmht2p` / `tmht2pa` are labeled Character Select as well. Bootleg `tmntucbl` is not included.
- 4-player Start is bit 0x80 of the player port. After a coin those sets show PRESS START; Start now leaves that screen.
- `arcadeport-pack` auto-detects `tmnt.zip` and packs the parent set. A brace error had left that detection unreachable.
- `compat.zz`: the 14 TMNT sets report Windows = yes (192 ported sets).

### What works
- Title screen matches MAME 0.276 pixel for pixel. Attract demo is within a few hundred pixels of the nearest MAME frame.
- `tmnt2po`: coin then Start opens SELECT YOUR TURTLE.
- Stage 1: coin, Start, 8-way movement, Attack and Jump respond.
- Attract music RMS is close to MAME. Stage audio RMS is close to MAME.
- `ctest` 37/37. 28 private zips start for 30 frames, including `tmnt.zip`.

### What does not work yet
- The title-theme stretch of the attract audio is louder than MAME and clips (ours RMS about 14k-17k vs MAME about 4k-6k, thousands of clipped samples). Attract music and later stage audio do not show that.
- Some animated frames differ from MAME by sprite phase. High-score portraits can sit at a different point in their animation.
- Windows runtime not built or tested.

### Next
- Owner check on Windows after a confirmed build. Title-theme level vs MAME if that stretch sounds wrong.

## 2026-12-27 - Phase 20 stage 1 (per-game port folders, Asteroids rotation, Simpsons 2P default, MK2 CMOS/volume, boot POST skip, compat.zz)

Linux only. No Windows .exe, zip, or GitHub Release was produced.

### Done
1. **Per-game folders (`f6dfcf5`, `src/gui/builder_win32.c`):** ArcadePortBuilder writes each port into `<output>\<game title>\` (revision suffix removed, Windows-invalid characters replaced by `_`). `arcadeport-pack` CLI output is unchanged.
2. **Asteroids rotation (`3317177`, `src/app/atarivec_run.c`):** interactive Rotate Left/Right were read but never copied to the board inputs. Now wired. Sound was not silent on Linux (headless peak 19797, RMS 2019; MAME peak 19197); no sound change.
3. **MK2 CMOS (`2b78329`):** a blank or foreign saved `.nv` skipped factory init and left `CMOS INVALID -- FACTORY SETTINGS RESTORED`. Boot now runs the POST silently and taps through that notice.
4. **MK2 volume (`08a568e`, `src/boards/midtunit.c`):** DCS output matched MAME (peak 995, RMS 161) but was about 9x quieter than MK. Now 6x with a soft limiter above 24000: peak 5970, AC RMS 966, no clipped samples.
5. **NBA Jam:** after the POST notice is dismissed, gameplay audio is present, including continuous YM2151 music. Headless AC RMS 1382 vs MAME 897. No music or gain change.
6. **Simpsons (`18b5797`):** `simpsons.zip` defaults to `simpsons2p`, titled `The Simpsons (2 Players - Character Select)`, and 2P sets are listed first. Coin then Start shows PLAYER SELECT.
7. **Boot POST skip (`2b78329`, `36aeb7c`):** MK, MK2 and NBA Jam skip checks and CMOS notices before the window opens. Simpsons, Defender, Joust and Robotron skip their RAM/ROM check screens. Simpsons also ignored a foreign-size shared `.nv` (1024-byte Williams CMOS), which made its check restart.
8. **compat.zz (`6241766`):** 178 ported sets now report Windows = yes.

### Tests
- 36/36 `ctest` pass.

### Not tested / Pending
- Windows runtime. Asteroids silence on Windows was not reproduced on Linux. TMNT Arcade is stage 2.

## 2026-12-23 - Phase 19 (Windows feedback fixes: vector speed, MK/Simpsons zip detect, Daytona NVRAM & Controls UI, Defender ship blink, Donkey Kong discrete SFX, SF2 CE/HF warning skip, Sliders)

All 7 feedback items fixed and verified on Linux. **No Windows .exe build, zip, or GitHub Release was produced** — next Windows build waits for owner confirmation.

### Done
1. **Vector game speed (`07ad75a`, `src/video/vector.c`, `src/app/atarivec_run.c`):** Replaced per-pixel `powf(val, 0.85f)` (2.36M calls/frame at 1024x768) with a 4096-entry gamma LUT, added 4x4 active-tile bitmask skipping for decay/downsample/composite, optimized separable blur, and batched `draw_crt` to <=240 rects via `SDL_RenderFillRects`.
   - Windowed FPS (Linux x64 `-O3`, `xvfb-run`):
     - `asteroid` (rev4, 61.52 Hz): 1024x768 CRT=0 **167.4 fps** (was 30.0), CRT=50 **155.1 fps**; 1920x1080 CRT=0 **147.5 fps**, CRT=50 **122.2 fps** (was 23.0).
     - `asteroid1` (rev1, 61.52 Hz): 1024x768 CRT=0 **191.5 fps**, CRT=50 **160.6 fps**; 1920x1080 CRT=0 **141.8 fps**, CRT=50 **113.1 fps**.
     - `tempest` (61.52 Hz): 1024x768 CRT=0 **123.0 fps** (was 29.5), CRT=50 **109.4 fps**; 1920x1080 CRT=0 **103.1 fps**, CRT=50 **87.5 fps** (was 22.1).
     - `starwars` (41.02 Hz): 1024x768 CRT=0 **84.0 fps** (was 24.3), CRT=50 **75.9 fps**; 1920x1080 CRT=0 **75.1 fps**, CRT=50 **64.3 fps** (was 17.7).
2. **MK, MK2, NBA Jam, The Simpsons "zip is missing" (`cd1395d`, `src/app/arcadeport.c`):** Added `midtunit_zip_variants` and `simpsons_zip_variants` to `ap_zip_versions()` and stopped falling through to Leland Off-Road when `nv == 0`, instead showing a clear unsupported-zip error.
3. **Daytona USA NETWORK CHECKING + Controls UI (`9747ff3`, `src/boards/model2.c`, `src/app/model2_run.c`, `src/app/controls_ui.h`):** Added missing `model2_reset(b)` on zip load and after `nv_load`; switched non-embedded runs to per-set `<set>.nv` and validated loaded NVRAM (`"SEGA"` magic, set version byte, SINGLE flag) so stale/cross-set `.nv` files never strand the game at `NETWORK CHECKING`; bumped `AP_MAX_ACTIONS` to 16 and added full menu bar, `.ini` persistence, and 16-action `ap_controls` UI. An earlier note here said the `daytona93` Circuit Select blue-triangle background was the 1993 prototype's own 2D tile art; that was wrong. It was a fault in our data ROM mirroring, fixed later in Phase 19 (see the follow-up entry below).
4. **Defender Red Label ship flashing (`2dffbcf`, `src/boards/williams.c`):** Changed `do_line()` from capturing every 32 scanlines to per-scanline capture so Defender's beam-chasing sprite erase/redraw never captures a blank ship. Missing/partial ship frames over 600 gameplay frames dropped from 16 (6 missing + 10 partial) to **0**; `test_williams` 160/160 checks pass.
5. **Donkey Kong discrete sounds (`c2a917c`, `5b02266`, `src/boards/dkong.c`):** Fixed discrete walk, jump, and boom/stomp synthesis to use proper phase accumulation and match MAME 0.276 50 ms spectral peaks & envelopes: walk ~430-465 Hz (fast ~0.11 s decay), jump ~9.8 Hz warble ~335-465 Hz after ~260 Hz attack (~0.60 s), stomp ~130 Hz (~0.72 s). New gameplay clips saved to `/workspace/screenshots-phase19/dkong_{ours,mame}.mp3`.
6. **SF2 CE and HF warning skip (`996930f`, `c809c9d`, `include/arcadeport/boards/cps1.h`, `src/boards/cps1.c`, `src/app/cps1_run.c`):** Added `cps1_frame_novideo()` and interactive-only boot/reset fast-forward for `sf2ce*` and `sf2hf*` sets (leaving `sf2` World Warrior untouched). Shows window with `STARTING...` immediately, pumps SDL events, uses a lock-free audio skip flag, and cuts 900-frame skip time from **3044.5 ms to 491.4 ms (6.20x speedup)** with bit-exact final state (`fb_diff=0`, `pc_same=1`). Coins and Start go cleanly into Player Select.
7. **Sliders (`5ae56f8`, `src/app/slider_ui.h`, all 14 `src/app/*.c` player windows):** Replaced stepped click-cycling for CRT strength (0-100%), Volume (0-100%), and Off Road Steer Sensitivity (10-200) with a shared horizontal slider supporting mouse drag, click-to-jump, keyboard Left/Right/Home/End, live preview, and `.ini` persistence.

### Tests
- 36/36 `ctest` pass; 24/24 games pass `--frames 5` auto-detect; Win32 `x86_64-w64-mingw32-gcc -c` object-only syntax check passed for modified app files (no `.exe` built or linked).

### Not tested / Pending
- Win32 `ap_controls_dialog` live GUI rebind on Windows (Win32-only dialog; returns 0 on Linux); Windows runtime & human audio listening; next Windows build/Release waits for owner confirmation.

## 2026-12-23 - Phase 19 follow-up: daytona93 Circuit Select background, Model 2 projection, menu symbols

- **daytona93 Circuit Select background (ec3b88b, src/boards/model2.c):** daytona93 carries a full 1 MB data ROM at 0x800000 and MAME mirrors the blank 0x900000 block; we always mirrored the 0x800000 block into 0x900000. We now mirror 0x800000 only when its upper half is empty (the 512 KB case of daytona, daytonase, daytonas). daytona93 Circuit Select now shows MAME's white background with the grey DAYTONA USA logo.
- **Model 2 3D projection: MAME 0.276 is NOT a valid reference for Model 2 3D geometry; use the MAME 0.289 source.** 830ad37 switched our projection from 1/pz to MAME 0.276's 1/(1+pz) to match 0.276's Circuit Select thumbnails. That was wrong and was reverted in c9986c3. MAME 0.289 and master model2_v.cpp project with x / (pz + FLT_MIN), and 0.276's own notes call its 1/(1+z) a workaround that scales near objects wrongly. With 1/(1+pz) the TRAFFIC/CONDITION radar panel in the race falls outside its 2D frame. Our 1/pz projection stays.
  - The Circuit Select course thumbnails being larger and further left than in MAME 0.276 (ours about 111 px wide from x=36, 0.276 about 102 px from x=57, all four Daytona sets) is therefore a difference in MAME 0.276, not a fault in our code.
  - After the revert (checked on fresh 2400-frame runs of all four sets): attract frame 240 is pixel-identical to the build before 830ad37 (0 px differ, all four sets); daytona93 Circuit Select frame 780 still has the clean background; the race TRAFFIC radar panel is back inside its frame (daytona frame 2350 and daytona93 frame 2350 match the earlier 1/pz race dumps much more closely than the 1/(1+pz) dumps).
- **MAME 0.289 renderer changes that look relevant to our known gaps (UNVERIFIED, not ported):**
  - Pale road: 0.289 computes the luma table base as (texheader[1] & 0xff) << 7 and passes the polygon luma separately; 0.276 (and we) use ((texheader[1] & 0xff) << 7) + ((luma >> 5) ^ 7). 0.289 also adds texture LOD / mip-map averaging between texture maps and microtextures. Any of these could change road brightness.
  - Missing course map under TRAFFIC: 0.289 renders polygons per "window" (later windows always on top of earlier ones, regardless of z), keeps whole clipped polygons instead of splitting them into triangles, clips against four frustum planes, uses a fill buffer for front-to-back drawing, treats master z-clip 0xff as disabled, and changed the checker handling (bit 15). A window/priority or clipping difference could hide or cover the map; not checked.
- **Course map under TRAFFIC:** still not explained by the mirror fix; left open.

## 2026-12-23 - Phase 18c (CPS-2): D&D Shadow over Mystara graphics faults

Owner report on real Windows 10 (ddsom): no music in the intro/attract, missing floor on the flying ship,
black far background in stage 1 "Descent from the Broken Lands", and "some squares are drawn".

### Done
- **scroll3 wrap fix (8eba190, src/boards/cps2.c):** scroll3 is 64x64 tiles of 32x32 = 2048x2048 px (MAME cps1_v.cpp tilemap 2),
  but every scroll layer wrapped at 0x3ff (1024 px). When the scroll3 position passed 1024 px the renderer read the blank part of the map.
  scroll3 now wraps at 0x7ff; scroll1/scroll2 keep 0x3ff.
  - Stage 1 opening: far background was black, now shows the sky and mountains (before/after: /workspace/screenshots-phase18c/stage1_before_after.png).
    Checked by eye against the owner's reference picture and the MAME CPS-2 source; NOT compared with live MAME (MAME coin input did not start a game here).
  - Flying ship: in the attract demo with the ballista on a wooden deck and blue sky, the deck was black before and is drawn after,
    matching the MAME 0.276 attract snapshot (/workspace/screenshots-phase18c/ship_demo_mame_old_new.png, ship_demo_old_vs_new.png).
    The played flying-ship stage itself was not reached.
  - Regression: ddtod attract closer to MAME 0.276 (sum of best-match diffs 2,766,748 -> 1,555,511, no frame worse);
    avsp attract best-match sums identical old/new vs MAME; audio identical old/new for avsp, ddtod, ddsom.
- **Intro music: not reproduced.** Attract audio levels (0.5 s RMS) follow MAME 0.276 -wavwrite for the first ~40 s (intro and title),
  offset about 1 s. Also checked: no qsound.zip (approximate DSP tables) - sound present, about 1.3x louder; packed standalone
  Linux builds with and without qsound.zip beside them - same as the plain player; second launch loading the saved ddsom.nv
  (byte-swapped copy of MAME's default EEPROM) - sound present; F5 reset in a windowed run - silence during reboot, then the intro
  sound returns. QSound voice volume changes over the first 2700 frames are identical with and without the DSP ROM.
- **Squares: open.** No stray squares found in the attract demos or scripted stage 1 play.

### Tests
- 36/36 ctest pass. Windows x64 Release rebuilt; the three shipped exes import only built-in Windows DLLs.

### Not tested
- Played flying-ship stage, live MAME comparison of stage 1, Windows runtime, listening to audio, ddtod gameplay stages.

## 2026-12-23 - Phase 18b (Daytona USA, Sega Model 2 Original — Audit fixes & MAME comparison with imitated I/O board)

Follow-up audit pass on **Daytona USA** (4 official Sega sets: `daytona`, `daytonase`, `daytona93`, `daytonas`).

### Done

- **Per-set SINGLE-cabinet default NVRAM (`faf8c0d`):** Genuine per-set Test Mode headers for `daytona` (ver `0x02`), `daytonase` (ver `0x03`, checksum `d8 36`), `daytonas` (ver `0x04`, checksum `6e a5`), and blank factory init for `daytona93`. All 4 sets proven from fresh start (no `.nv`) through attract -> coin (3 coins for `daytona93`) -> start -> course select -> car select -> live track.
- **TRAFFIC mini-map alignment (`53896ba`):** Fixed missing `geo_w` Eye Mode/`center_sel` bits (`src/boards/model2.c`) and changed `draw_triangle`/`clip_polygon` (`src/boards/model2_3d.c`) from `1/(1+pz)` to true `1/pz` perspective (near clip `0.1f`). TRAFFIC radar now aligns inside the 2D brackets.
- **Top-of-frame olive/brown strip (`cd983ea`):** Implemented Sega System 24 special window/scroll modes (`ctrl & 0x6000`) in `draw_s24_layer` plus partial-mask `COMBINE_DATA` on `lumaram`. Strip is gone in attract and live race frames.
- **Speed & in-race audio (Linux x64 Release `-O3 -DNDEBUG`, single-threaded):** **192.62 fps** over 1800 frames (attract + menus + race, 9.34 s) and **168.53 fps** over 600 live-race frames (`f=1201..1800`, 3.56 s; native 57.524 Hz). In-race audio (`f=1201..1800`, 44.1 kHz stereo): 459,980 stereo frames (10.430 s), 100.00% active (`|s| > 16`), RMS L=8524.6 / R=8599.9 (-11.66 dBFS), peak 32768 (0.00 dBFS), 236 clipped frames (0.05%).
- **MAME 0.276 comparison (with an imitated I/O board):** Real `model1io.zip` is still absent. In a scratch directory outside the repo, MAME 0.276 was run with a zero-filled placeholder `model1io.zip` (`epr-14869.25`, `epr-14869b.25`, `epr-14869c.25`) and a Lua script supplying DPRAM I/O values and inputs. At attract frame 240, `palram` (16,384 B), `colorxlat` (49,152 B), and `lumaram` (65,536 B) matched MAME 100.000% byte-for-byte (0 diff bytes across 131,072 B), and road RGB stats matched (`avg=(174.2,170.9,164.9)` MAME vs `(173.0,168.4,160.6)` ours). Live-race MAME frames 2600 and 2900 were visually checked; the race was not compared frame by frame.
- **Verification & Windows release:** **36/36 ctests** pass; packed Linux binaries built and booted (300 frames) for all 4 Daytona sets; `simpsons` and `mk2` regressions pass (180 frames each); Windows x64 Release binaries rebuilt, DLL-checked (built-in Windows DLLs only), and packaged into `/workspace/porting-toolkit/releases/arcadeport-windows-phase18b.zip` (leaving `phase18.zip` untouched).

### Known Limits / Untested

- **Road appearance:** Matches MAME 0.276 (run with an imitated I/O board), tables identical at frame 240, but both look whiter than a reference picture of the game; MAME's own source says the luma/texel combination is not fully known.
- **Course map under TRAFFIC:** Not shown in our races or in the MAME race pictures; it is in one reference picture; why is unknown.
- **Untested:** Full multi-lap race / finish, manual 4-speed gears, VR1-VR4 view buttons, Windows runtime/GUI/controls, and human listening of audio (only PCM stats measured). Official MAME comparison still requires real `model1io.zip`.

## 2026-12-23 - Phase 18 (Sega Model 2 Original — initial bring-up, unverified vs MAME pending model1io.zip): Daytona USA

Added **Daytona USA** (all 4 official Sega Model 2 Original sets from `daytona.zip`: `daytona`, `daytonase`, `daytona93`, `daytonas`; 4 community hacks excluded) with pure C99 **Intel i960KB** (@ 25 MHz), **Fujitsu MB86234 TGP** (@ 16 MHz), **Model 2 3D Geometry Engine & textured quad rasterizer**, **Sega System 24** 2D tilemaps (496x384 @ 57.524 Hz), and **Sega Model 1 Sound Board** (M68000 @ 10 MHz + 2x 28-voice **Sega 315-5560 MultiPCM** stereo 44.1 kHz + YM3438 timers).

### Done

- **CPU & Audio Cores:** Pure C99 `i960.c` (`i960_unit`), `mb86233.c` (`mb86233_unit`), `multipcm.c` (`multipcm_unit`), all referencing BSD-3-Clause MAME 0.276 sources.
- **3D & 2D Video:** `model2_3d.c` (16-px affine span subdivision + per-triangle 16-entry color/luma/gamma LUT) + System 24 4-layer tilemaps. Single-threaded Linux x64 Release (`-O3`) achieves **131.4 fps** during live 3D attract with full stereo MultiPCM audio (2.28x arcade 57.524 fps).
- **Runtime, Packer & Windows Release:** Wired into `model2_run.c`, `arcadeport.c`, and `packcore.c` with analog steering/gas/brake + keyboard + gamepad + VR1-VR4 + 4-speed shifter, clean single-cabinet default NVRAM (`LINK ID: SINGLE`) + 16 KB `.nv` persistence. Standalone Linux packer produces a 20 MB self-contained executable. All **36/36 ctests** pass, regressions (`simpsons`, `mk2`) pass, and Windows x64 Release binaries packaged into `/workspace/porting-toolkit/releases/arcadeport-windows-phase18.zip` (SHA-256 `4479e60a7a9113e5192efb69877c93f2f4df022942b29c4e8e32ad21b08d3e9a`).

### Known Limits / Pending

- **Unverified against MAME 0.276:** `model1io.zip` (`epr-14869c.25`) was not available in `/workspace/private-roms/` during initial bring-up. Model 1 I/O DPRAM uses HLE imitation until `model1io.zip` is supplied for MAME cross-verification.
- Not tested on Windows hardware (GUI, real wheel/gamepad/keyboard, Windows audio playback) or full multi-lap races on `daytonase`/`daytonas`.

## 2026-12-23 - Phase 17 (Konami GX072, COMPLETE): The Simpsons

Added **The Simpsons** (all 9 official Konami GX072 sets from `simpsons.zip`: 4-player `simpsons`, `simpsons4pe`, `simpsons4pe2`, `simpsons4pa` and 2-player `simpsons2p`, `simpsons2p2`, `simpsons2p3`, `simpsons2pa`, `simpsons2pj`; no sets excluded) with a pure C99 **Konami 053248** CPU core, **K052109+K051962** tilemaps, **K053246+K053247** sprites, **K053251** priority encoder, **ER5911** serial EEPROM, and **Z80 + YM2151 + K053260** stereo sound.

### Done

- **Konami 053248 CPU & ROM sets (commit `eb9e27a`):** Ported MAME 0.276 BSD-3-Clause Konami 053248 CPU core (`include/arcadeport/konami_cpu.h`, `src/cpu/konami_cpu.c`, attributed to Nathan Woods) with `konami_cpu_unit` ctest (5 checks). Generated `src/boards/simpsons_sets.inc` via `tools/gen_simpsons_sets.py` with exact CRC+size checks for all 9 official sets (14 ROMs each).
- **GX072 board & Z80/YM2151/K053260 sound (commit `bb55b89`):** Implemented `include/arcadeport/boards/simpsons.h`, `src/boards/simpsons.c` (288x224 @ 59.185606 Hz, K052109+K051962 3-layer tilemaps with scroll/clip/row-scroll, K053246+K053247 sprites with zoom/mirror/shadow/priority, K053251 priority, 2048-entry xBGR_555 palette with 0.6x shadow, ER5911 128-byte serial EEPROM with factory `12c.nv` defaults) and `include/arcadeport/k053260.h`, `src/audio/k053260.c` (BSD-3-Clause MAME 0.276, Ernesto Corvi & Alex W. Jackson). All PCB self-test checks pass (`OK`).
- **Runtime, packing, Controls & .nv saves (commits `9af1fef`, `ececb6d`):** Added `src/app/simpsons_run.h`, `src/app/simpsons_run.c` (stereo 44.1 kHz audio, 4:3 window, Controls dialog with 4 Player tabs on 4P sets and 2 Player tabs on 2P sets, up to 4/2 gamepads, 128-byte `.nv` save, clean first launch with zero EEPROM error), `tests/test_simpsons.c`, and `packcore.c` / `arcadeport.c` integration (Version Selector + standalone `APG1`+`APGX` packing).

### Verified

- **MAME 0.276 zero-tolerance video (`simpsons`, 2,410 frames, 320.2 fps headless):** **22/58 snapshots exact (0 px diff)** including 6 boot self-test frames, **15 consecutive 0-px exact frames (#29 f=1280 .. #43 f=1840)** across coin-up/join/intro, and #57 f=2400 (0 px diff). Boot/attract frames (#12..#27) run a few frames out of step with MAME (**cause unknown**; coin-up re-synchronizes). Work RAM: 6,881/8,192 (**84.00%**) at f=1100 (phase-shifted attract), 8,119/8,192 (**99.11%**) at f=2200 (gameplay/intro).
- **Sound (YM2151 + K053260, 48 kHz, 40.72 s):** Full run RMS **2773.9** vs MAME **2756.6** (**1.006x**), 20 ms envelope correlation **0.8829**; active stretch (12–38 s) RMS **3201.3** vs MAME **3177.5** (**1.007x**), correlation **0.8902**.
- **Gameplay (visual inspection, `/workspace/screenshots-phase17/simpsons_gameplay.png`):** 4P parent (`simpsons`) title, coin + all 4 players joined and moved to distinct street positions, P1 Marge jumping mid-air, P1 & P2 attacking, P3 Bart grabbed with health bar dropping, 1P Marge hitting & knocking down enemies and scrolling Stage 1 right past Springfield Jewelers -> Barnacle Restaurant -> Noiseland Video Arcade; 2P set (`simpsons2p`) character select and live Stage 1 Bart attack.
- **Regression & Windows release:** Full `ctest` **32/32 passed**; packed standalone Linux `TheSimpsons4PlayersWorldSet1` (4.7 MB) booted headless for 900 frames with 2.8 MB WAV output; zero-tolerance regressions unchanged (`mk2` **25/50**, `nbajam` **24/45**, `mk` **19/48**). Built `/workspace/porting-toolkit/releases/arcadeport-windows-phase17.zip` (3,208,127 bytes, built-in Windows DLLs only, zero ROM/NVRAM data).

### Not yet tested

- Windows GUI, real keyboard and gamepads, audio listening on Windows speakers, stages beyond Stage 1 Downtown Springfield / boss fights, and sets other than `simpsons` and `simpsons2p` played into live gameplay.

## 2026-12-23 - Phase 16c (Midway T-Unit + DCS Audio 2K, COMPLETE): Mortal Kombat II

Added **Mortal Kombat II** (all 8 official Midway T-Unit sets from `mk2.zip`: `mk2` rev L3.1, `mk2r32e` rev L3.2 EU, `mk2r31e` rev L3.1 EU, `mk2r30` rev L3.0, `mk2r21` rev L2.1, `mk2r20` rev L2.0, `mk2r14` rev L1.4, `mk2r11` rev L1.1) on the shared Midway T-Unit board with a pure C99 **Midway DCS Audio 2K** sound board (`ADSP-2105` @ 10 MHz). Hacks/bootlegs marked as hacks in MAME 0.276 (`mk2r42`, `mk2r91`, `mk2chal`) are intentionally excluded.

### Done

- **Board & ROM sets (commit `68763e0`):** Added the 8 official `mk2*` sets to `src/boards/midtunit_sets.inc` via `tools/gen_midtunit_sets.py` with CRC+size checks; implemented MK2 protection (`init_mk2`), 12 MB GFX ROM support (`gfx_rom_large = 1`, `0x01b00000` T-Unit control mirror), MK2 `IN2` Low Punch/Low Kick/Block 2 mapping, `DSW = 0xfc7d`, and compact 3 MB DCS ROM storage (6 x 512 KB `u2..u7`) + gamebin serialization.
- **DCS Audio 2K & ADSP-2105 core (commits `001ffb4`, `879736a`):** Ported MAME 0.276 BSD-3-Clause `adsp2100` (`src/cpu/adsp2105.c`, `include/arcadeport/adsp2105.h`, attributed to Aaron Giles) and `dcs.cpp` (`src/audio/dcs.c`, `include/arcadeport/dcs.h`): 1K internal PM + 2K external PM/DM SRAM, 512W internal DM, banked DCS ROM (`0x2000..0x2fff`), host input/output latches & IRQ2, SYSCONTROL reboot, internal timer, and SPORT1 autobuffer DMA -> mono DAC resampled to output rate. Added `adsp2105_unit` ctest (5 checks). Fixed 64-bit `BIT()` macro in `mac_op_mr` so 40-bit MAC overflow (`MV`) matches MAME.
- **Runtime, Controls & CMOS (commit `ae72aa4`):** Added `mk2` parent preference in `packcore.c` and `midtunit_run.c`, verified silent first-launch `.nv` CMOS auto-init across all 8 official MK2 revisions (640 frames, Start1 at `f=580..600`), and reused the 2-player 6-button MK Controls dialog (P1/P2 tabs with High Punch, Block, High Kick, Low Punch, Low Kick, Block 2; 2 gamepads).
- **Regression & Windows release:** All **30/30** `ctest` targets pass (including `adsp2105_unit`, `zexdoc`, `zexall`). Re-verified `mk` is still **19/48 exact** (299.8 fps) and `nbajam` is still **24/45 exact** (213.7 fps). Packed and headless-booted standalone Linux `Mortal_Kombat_II_Rev_L3_1` (14.4 MB exe, 12.1 MB game image, `.nv` created, 338,568 audio samples over 420 frames). Cross-compiled Windows `.exe`s (verified pure built-in Windows DLLs only via `objdump -p`) and built ROM-free `/workspace/porting-toolkit/releases/arcadeport-windows-phase16c.zip` (3,121,754 bytes, SHA-256 `94ab756be519451e2bc3fd8e2c620de9bc876800795c086db9e1f58252f75353`).

### Verification Numbers (vs MAME 0.276, `mk2` rev L3.1)

- **Headless speed:** **186.5 fps** (2,100 frames in 11.262 s, ~3.4x real time with full ADSP-2105 DCS audio).
- **Video (50 snapshots, `f=120..2080` every 40):** **25/50 exact** at zero tolerance (100% exact through boot, CMOS, story intro, and Battle Plan `#26 f=1160`). Remaining pre-fight differences are a 1-frame phase shift on the blinking `PRESS START` text and Liu Kang's idle animation; fight frames diverge when the random first CPU opponent rolls differently (MAME: Baraka, ours: Raiden). Side-by-side saved at `/workspace/screenshots-phase16/mk2_mame_left_ours_right.png`.
- **Work RAM (512 KB):** `524,088 / 524,288` (**99.96%**) identical at `f=960` (Title); `522,353 / 524,288` (**99.63%**) at `f=1900` (Round 1 fight).
- **Audio (DCS Audio 2K, 48 kHz, 38.38 s):**
  - Matched pre-divergence stretch (11-24 s): MAME RMS `250.6`, ours `251.8` (**1.005x**), 20 ms envelope correlation **0.9303**.
  - Full run (0-38.4 s): MAME RMS `222.2` (peak 1901), ours `237.0` (peak 2412), 20 ms envelope correlation **0.8347** (active 12-35 s: `0.7318`).
- **Gameplay (visually verified in `/workspace/screenshots-phase16/mk2_gameplay.png`):** P2 joining at character select, Round 1 start, P1 walk/jump/crouch, P2 block, P1 High Kick/Uppercut/Low Punch/Low Kick landing, health dropping, Round 1 KO (`LIU KANG WINS` + win icon), Round 2 start (`FIGHT !!`), P2 attacking P1 and dropping P1's health, plus second revision `mk2r32e` (rev L3.2 EU) in a live fight.

### Not Tested Yet

- Windows GUI, real keyboard and gamepads, and listening to DCS audio on Windows speakers.
- Playing revisions other than `mk2` and `mk2r32e` into a fight (all 8 official revisions were verified for CRC/size load and silent CMOS auto-init).

## 2026-12-23 - Phase 16b (Midway T-Unit, COMPLETE): NBA Jam

Added **NBA Jam** (all 5 Midway T-Unit sets from `nbajam.zip`: `nbajam` rev 3.01, `nbajamr2` rev 2.00, `nbajamr1` rev 1.00, `nbajamp2` proto v2.00, `nbajamp1` proto v1.01) on the shared Midway T-Unit + Williams ADPCM sound board. NBA Jam Tournament Edition (separate zip) and Mortal Kombat II (DCS Audio 2K) are not included in this run.

### Done

- **Board & ROM sets (commit `e3474ca`):** Added `nbajam`, `nbajamr2`, `nbajamr1`, `nbajamp2`, `nbajamp1` to `src/boards/midtunit_sets.inc` via `tools/gen_midtunit_sets.py` (with CRC+size checks), 128-entry `nbajam_prot_values` protection at `0x01b14020..0x01b2503f`, Williams ADPCM sound CPU hidden RAM at `0xfbaa..0xfbd4`, 4-player `IN0`/`IN1`/`IN2` mapping (widened `midtunit_controls` to 4 players), `DSW = 0x7ffd`, `ROM_RELOAD` mirrors for 128 KB `adpcm:cpu` and 256 KB proto `maincpu`, and 8 MB GFX gamebin serialization. Mortal Kombat (`mk`, `mkr4`) left untouched.
- **Stage 4 runtime, 4-player Controls & CMOS (commit `fe904af`):** Updated `src/app/midtunit_run.c` and `src/app/packcore.c` for 4-player NBA Jam:
  - Controls dialog with P1-P4 tabs using MAME's exact port names (`Shoot / Block`, `Pass / Steal`, `Turbo`, `Coin`, `Start`, 8-way move) and 4 gamepads.
  - Non-clashing 4-player default keys: P1 Arrows + `Z/X/C` + `5/1`; P2 `W/S/A/D` + `F/G/H` + `6/2`; P3 `I/K/J/L` + `U/O/P` + `7/3`; P4 Numpad `8/5/4/6` + `KP1/KP2/KP3` + `8/4`.
  - First-launch `.nv` CMOS auto-init verified per revision: `nbajam` (rev 3.01) dismisses factory CMOS at `f=50..55` (65 frames); earlier revisions (`nbajamr2/r1/p2/p1`) run the full board RAM/ROM POST on power-on, so auto-init holds `Start1` at `f=550..700` to skip the ROM check and dismisses CMOS at `f=760..770` (820 frames), saving `<exe>.nv`.
- **Regression & Windows release:** All 29/29 `ctest` targets pass (including `zexdoc` and `zexall`). Re-ran `mk` vs MAME 0.276 snapshot comparison: still **19/48 exact** at zero tolerance (318.7 fps). Packed & headless-booted standalone `nbajam`, `nbajamr2`, and `mk`. Cross-compiled Windows `.exe`s (verified pure built-in Windows system DLLs only via `objdump -p`) and built ROM-free `/workspace/porting-toolkit/releases/arcadeport-windows-phase16b.zip` (3,072,753 bytes, SHA-256 `f2089c339eb567d594f0bc58f5918793b560d9e1ffe019440be9437562752dbb`).

### Verification Numbers (vs MAME 0.276, `nbajam` rev 3.01)

- **Headless speed:** **284.6 fps** (1,900 frames in 6.676 s, ~5.2x real time).
- **Video (45 snapshots, `f=120..1880` every 40):**
  - Pre-opponent (`f=120..1000`, 23 frames): **23/23 exact (0 px diff)** at zero tolerance.
  - All 45 frames: **24/45 exact** at zero tolerance (`f=1400` black transition also exact). From `f=1040` onward, MAME's random CPU opponent rolled Sacramento Kings while ours rolled L.A. Lakers (likely the same 1-frame `VSBLNK`/PRNG phase as MK; court, crowd, HUD, ref, and P1 players remain pixel-aligned). Side-by-side saved at `/workspace/screenshots-phase16/nbajam_mame_left_ours_right.png`.
- **Work RAM (512 KB):** `524,005 / 524,288` (**99.95%**) identical at `f=300`; `460,384 / 524,288` (**87.81%**) at `f=1800` (different opponent team data).
- **Audio (48 kHz, 34.72 s):**
  - Attract+Coin (2.0-7.0 s): MAME RMS `3110.7`, ours `3207.9` (**1.03x**).
  - TeamSelect+Matchup (13.0-25.0 s, matched stretch): MAME RMS `2685.2`, ours `2953.7` (**1.10x**), 20 ms envelope correlation **0.777**.
  - TipOff+Court (27.0-34.7 s): MAME RMS `2295.1`, ours `2754.1` (**1.20x**), corr `0.476` (different team-name announcer callout).
  - Full (0-34.7 s): MAME RMS `2820.6`, ours `3000.6` (**1.06x**), corr `0.303`.
- **Headless gameplay confirmed from pictures:** Move, Turbo (meter draining), Shoot (jump shots & ball arc), Pass/Steal (exercised), baskets raising the score (`0-0` -> `2-6` -> `2-8` -> `8-12` -> `PHOENIX 8, L.A. LAKERS 14`), 1st quarter ending (`END OF 1ST QUARTER 00:0` -> `I love this game. NBA`), P2/P3/P4 all joining on Team Select (P1 Barkley + P2 Majerle vs P3 Ewing + P4 Oakley), plus `nbajamr2` (rev 2.00) booted to a player-controlled live game (Suns vs Nets).

### Still untested / known limits

- Not tested on native Windows 10 GUI, with a real keyboard, or with physical gamepads.
- P2-P4 active on-court moves were not separately pictured (P2-P4 joining was confirmed).
- `nbajamr1`, `nbajamp2`, and `nbajamp1` were verified through CRC load and board POST but not played to a live court game.
- Random CPU opponent team differs from MAME (likely the same 1-frame `VSBLNK`/PRNG phase as MK; not separately proven for NBA Jam).

## 2026-12-23 - Phase 16 (Board family #11, COMPLETE): Midway T-Unit + Mortal Kombat

Completed Phase 16 for Mortal Kombat (`mk` rev 5.0 T-Unit and `mkr4` rev 4.0 T-Unit) with exact display alignment, matched-stretch audio verification, full headless gameplay confirmation, Stage 4 standalone runtime/Builder/Controls/`.nv` integration, full regression checks, and the ROM-free Phase 16 Windows package.

### Done

- **Picture alignment (commit `58c3b7c`):** Measured exact `dx = +10, dy = +1` shift against MAME 0.276. Fixed `tms34010_scanline_begin` / `tms34010_scanline_end` (render scanline before advancing `DPYADR`, matching MAME's `tms34010.cpp`) and switched `render_scanline` in `src/boards/midtunit.c` from hardcoded `VIS_X0=100, VIS_Y0=20` to dynamic `HEBLNK*pixperclock` / `VEBLNK` (`90..489 x 19..272`). Eliminated the 10 px right-edge black strip.
- **Random opponent divergence cause:** Investigated the 30 differing Work RAM bytes at frame 300 (`524,258 / 524,288` = 99.99% identical). MK's frame/DI counters (`0x0104FC10`, `0x010511F0`) are 1 frame ahead of MAME (`0xC8` vs `0xC7` because MAME's `register_frame_done` aligns at `VSBLNK` vs our `y=0..288`), which shifts MK's 32-bit PRNG `RAND` (`0x0104FA80`, mixed with `HCOUNT`/`VCOUNT`) and causes MAME to roll Sonya while ours rolls Scorpion.
- **Sound mixer tuning (commit `01f5e2d`):** Aligned Williams ADPCM mixer gains in `src/boards/midtunit.c` (`YM2151` 0.20, `OKI6295` 0.37, `AD7524` DAC 0.24) to MAME's `williamssound.cpp`.
- **Stage 4 runtime & Builder (commit `361eb81`):** Added `src/app/midtunit_run.h` and `src/app/midtunit_run.c`, wired `midtunit` into `include/arcadeport/packcore.h`, `src/app/packcore.c`, `src/app/arcadeport.c`, and `CMakeLists.txt`.
  - 400x254 displayed at 4:3 (400x300), 54.706840 Hz, mono 44.1 kHz audio, integer/aspect scale, horizontal CRT scanlines, Alt+Enter fullscreen.
  - Controls dialog with P1 & P2 tabs for all 6 buttons (High Punch, Block, High Kick, Low Punch, Low Kick, Block 2) + 8-way move + Coin + Start, plus gamepad support. Pause/Mute hotkeys use `Pause`/`Ctrl+P` and `Ctrl+M` so P2's `P` (HK) and `M` (LK) keys never conflict.
  - 16 KB battery-backed CMOS saved to `<exe>.nv` beside the exe. On first interactive launch with no `.nv` file, ArcadePort silently runs the ~1.9 s ROM POST + one button press (dropping POST audio) so MK's ROM initializes factory CMOS and saves `<exe>.nv`, matching a real cabinet after dismissing the factory notice once.
  - Packed standalone `mk` (rev 5.0) and `mkr4` (rev 4.0) Linux executables built with `arcadeport-pack` (7.37 MB, 5.19 MB compressed game image) and booted headless with no zip.
- **Regression & Windows release:** All 29/29 `ctest` targets pass (including `zexdoc` and `zexall`). Packed & headless-booted Williams (`defender`, shared `m6809`), CPS-1 (`sf2`, shared `ym2151`/`okim6295`), and Atari Centipede (`centiped`) with zero regressions. Cross-compiled `ArcadePortBuilder.exe`, `arcadeport-pack.exe`, and `arcadeport.exe` with MinGW (verified pure built-in Windows system DLLs only via `objdump -p`) and built ROM-free `/workspace/porting-toolkit/releases/arcadeport-windows-phase16.zip` (3,063,806 bytes, SHA-256 `a67262b8326db51480e8b10f7fa8d321d4ad302f928e046f3362e15a6743fb95`).

### Verification Numbers (vs MAME 0.276)

- **Headless speed:** 306-309 fps (1565 frames in ~5.1 s, ~5.6x real time).
- **Video (48 snapshots, frames 150..1560 every 30):**
  - Pre-opponent (`f=150..900`, 26 frames): **18/26 exact (0 px diff)** at both zero tolerance and `>24` (`f=150, 180, 240, 270, 300, 330, 360, 390, 420, 450, 480, 510, 540, 570, 600, 780, 840, 900`). Remaining 8 pre-opponent frames are 1-frame phase offsets.
  - All 48 frames (`f=150..1560`): **19/48 exact** at zero tolerance and `>24`. Fight frame `f=1500` dropped from 82.23% to **5.12%** pixel diff (5,202 px — solely Sonya vs Scorpion; stage, HUD, dragons, Shang Tsung, Kano are 0 px diff). Refreshed `/workspace/screenshots-phase16/mk_mame_left_ours_right.png`.
- **Audio (48 kHz, 28.6 s):**
  - Matched stretch (Coin + Character Select, 11.0-16.5 s): MAME RMS `2376.5`, ours `2394.3` (**1.01x**), 20 ms envelope correlation **0.939** at 0 ms lag.
  - Fight stretch (20.0-28.5 s): MAME RMS `1950.4`, ours `2219.9` (**1.14x**), envelope correlation **0.817** at 0 ms lag.
  - Full run (0-28.6 s): MAME RMS `2621.1`, ours `2653.4` (**1.01x**), corr `0.355` (attract plays different random SFX).
- **Real gameplay test (headless, confirmed from pictures):** P2 joining (`P1 Kano` + `P2 Sonya`), walk right, walk left, jump, crouch, block, High Punch, Low Punch, High Kick, Low Kick, hits landing with health bar dropping, round ending (`KANO WINS`, win medal), Round 2 starting, plus `mkr4` booting to a Courtyard fight.

### Still untested / known limits

- Not tested on native Windows 10 GUI, with a real keyboard, or with a physical gamepad.
- `Block 2` (`btn[0][5]`) and P2 combat moves were not separately pictured (P2 joining and character selection were confirmed).
- Random ladder opponent differs from MAME due to 1-frame `VSBLNK` alignment + PRNG seed.
- NBA Jam and Mortal Kombat II (DCS Audio 2K) are deferred to a later phase.

## 2026-12-23 - Phase 16 (Board family #11, initial Stages 1-3): Midway T-Unit + Mortal Kombat (Stages 1-3 + MAME comparison)

Started Phase 16 (Midway T-Unit family: Mortal Kombat first, designed so NBA Jam and Mortal Kombat II reuse the shared CPU, video/DMA, palette, CMOS and ADPCM sound foundation). Reference: MAME 0.276 (midtunit.*, williamssound.*, tms34010/*, BSD-3-Clause).

### Done

- **Stage 1 -- TMS34010 CPU core** (include/arcadeport/tms34010.h, src/cpu/tms34010/*, tests/test_tms34010.c, ctest tms34010_unit): pure C99 port of MAME 0.276's BSD-3-Clause TMS34010 core (bit-addressed memory, signed/unsigned field sizes, PIXBLT/FILL/LINE, I/O registers, scanline DI interrupt, tms34010_abort_timeslice for accurate DMA completion).
- **Stage 2 -- Midway T-Unit board** (include/arcadeport/boards/midtunit.h, src/boards/midtunit.c, src/boards/midtunit_sets.inc, tools/gen_midtunit_sets.py, tests/test_midtunit.c, ctest midtunit_board, machine ids from 512): 50 MHz / 8 = 6.25 MHz state clock, 400x254 @ 54.706840 Hz, 1 MB local VRAM, 16-register DMA blitter (41 ns/px timer asserting INT1), 32768-colour xRGB555 palette, 512 KB main RAM, 16 KB CMOS NVRAM API, MK T-Unit protection, 6-button P1/P2 + coin/start/service inputs, CRC+size merged-zip loader.
  - **2 original Midway T-Unit sets**: mk (rev 5.0 T-Unit) and mkr4 (rev 4.0 T-Unit). Left out: mktturbo (T-Unit hack), mkla1-mkla4 & mkprot4/8/9 (different board: Midway Y-Unit midyunit.cpp), and Y-Unit bootlegs/hacks (mkla3bl, mknifty*, mkrep, mkyawdim*, mkyturbo*).
- **Stage 3 -- Williams ADPCM sound board** (inside src/boards/midtunit.c): reuses the repo's m6809, ym2151 and okim6295 (PIN7_HIGH) plus AD7524 DAC and MK 43-byte hidden RAM (0xfb9c..0xfbc6). Shared with NBA Jam; MK2 will add DCS Audio 2K (ADSP-2105) in a later run.
- **Hardware facts verified from MAME 0.276** for mk, mk2, nbajam: all three parent sets run on Midway T-Unit (midtunit.cpp); mk and nbajam share Williams ADPCM sound; mk2 uses DCS Audio 2K.

### Against MAME 0.276 (same scripted input, 1565 frames: CMOS dismiss, attract, 2 coins, P1 Start, Kano select, endurance tower, Courtyard fight)

- **Headless speed:** 297.2 fps (1565 frames in 5.266 s, ~5.4x real time on default unoptimized CMake build).
- **Work RAM (0x01000000..0x0107FFFF, 512 KB):** 524,258 / 524,288 bytes identical (99.99%) at frame 300 (title screen); 522,715 / 524,288 bytes identical (99.70%) at frame 1500 (mid-fight).
- **Video (48 snapshots, frames 150..1560 every 30):** 3/48 identical at both zero tolerance and >24 per channel (frames 420, 450, 480 = 0 px diff). Non-blank frames have a ~6 px horizontal display offset (VIS_X0 vs HEBLNK in render_scanline) and random ladder opponent divergence (MAME rolled Sonya, ours rolled Scorpion at frame 1500). Side-by-side verified at /workspace/screenshots-phase16/mk_mame_left_ours_right.png.
- **Audio (48 kHz, 28.6 s):** MAME RMS 2628.5, ours RMS 3848.6 (1.46x MAME), 20 ms envelope correlation 0.350 (gain/timing not yet tuned).

### What works

- mk boots past first-boot factory CMOS notice, runs attract mode, takes 2 coins, enters character select, chooses fighter, shows endurance tower, and enters a playable Courtyard fight with sprites, backgrounds, HUD, and ADPCM/FM audio at ~297 fps headless.
- All 27 fast ctest targets pass including tms34010_unit and midtunit_board (existing shared CPU/audio cores untouched).

### What does not work yet

- Horizontal display offset (~6 px) in render_scanline (VIS_X0 vs HEBLNK).
- Audio gain (~1.46x MAME) and envelope correlation (0.350) not yet tuned.
- Stage 4 not yet started: runtime (src/app/midtunit_run.c, arcadeport.c), packcore, arcadeport-pack, Windows Builder (builder_win32.c), Controls dialog (6-button P1/P2 + per-player tabs), .nv CMOS persistence, mkr4 test, and arcadeport-windows-phase16.zip.

### Next

1. Fix render_scanline horizontal alignment (HEBLNK/VIS_X0) and tune Williams ADPCM audio gain/timing against MAME.
2. Complete Stage 4 (runtime, packcore, Builder, Controls dialog, .nv CMOS save/load) and build arcadeport-windows-phase16.zip with DLL and no-ROM checks.
3. Reuse the T-Unit foundation for NBA Jam and Mortal Kombat II (adding DCS Audio 2K).

## 2026-12-23 - Phase 15 (Board family #10): Atari Centipede (centiped) - Phase 15 complete

Last game of Phase 15. The reference was MAME 0.276 (src/mame/atari/centiped.cpp and centiped_v.cpp, BSD-3-Clause, read for the hardware facts; the 6502 and POKEY cores are this repo's own).

### Done

- **New board** src/boards/centiped.c / include/arcadeport/boards/centiped.h (+ generated centiped_sets.inc, generator tools/gen_centiped_sets.py): 6502 at 1.512 MHz, one POKEY, 1 KB RAM, 8x8 tile
  playfield and 16 8x16 sprites, palette RAM, 32V interrupt timer (IRQ every 16 lines, video drawn in 16-line bands like MAME's partial updates), watchdog (8 vblanks), ER2055 EAROM, trackball
  counters per axis, 256x240 native picture shown as 240x256 portrait. The zip loader matches ROMs by CRC + size so merged zips work.
- **4 sets**: centiped (revision 4), centiped3, centiped2, centiped1 (Atari, same hardware). Left out on purpose: the Japan set (different ROM layout, no trackball), the bootlegs (centipdb, centipdb2, caterplr, millpac, magworm, magworma), the Dux hack (centipdd) and the other games of the same driver (Millipede, Warlords, Maze Invaders, Bulls Eye Darts, Multipede).
- Runtime src/app/centiped_run.c (menu bar, scaling, CRT effect, ini), **Controls dialog** with Trackball up/down/left/right, Fire, Coin, Start; keys: arrows = trackball, Space or either mouse button = fire, 5 coin, 1 start,
  P2 R F D G / Q / 6 coin / 2 start; pad: left stick or d-pad, A = fire, Back = coin, Start; mouse motion over the window = trackball (0.5 count per pixel). packcore / Builder / arcadeport-pack integration
  (a packed exe boots headless, tested), tests/test_centiped.c (ctest centiped_board), machine ids from 480.
- **High scores:** the EAROM image (64 bytes) is loaded from and saved to <exe name>.nv next to the exe (saved every second and at exit); it survives a reset in the unit test. Headless runs (--frames) do not load or save it.
- **Shared POKEY core:** new opt-in pokey_hold_reset() (SKCTL = 0 at power-on, like MAME, so the poly counters wait for the game's first SKCTL write). Only Centipede calls it; other boards unchanged.
  The RANDOM read is also made "stale by one access" like MAME (board-side model).
- Test hooks: AP_RAMDUMP=<file> (work RAM 0000-03ff every frame) and AP_RNDLOG=<file> (POKEY RANDOM values read), used only for the comparison.

### Against MAME 0.276 (same scripted input, 3000 frames: attract, coin, start, moves in all four directions, fire, a lost life seen (spare-life icons 2 -> 1), score 1222 -> 3042, high score 16543 shown)

- **Replay run (MAME fed the POKEY RANDOM values our run read, otherwise identical input): 37 of 60 snapshots identical (frames 50-3000 every 50), 898 px differ in total at the >24 threshold and also 898 px with ZERO colour tolerance.**
  Work RAM 0000-03ff every frame: **2998 of 2999 frames identical**; the other (frame 2) differs in stack bytes 1f2-1f5 only.
- **Natural run (no replay): 0 of 60 snapshots identical, 92,561 px at both tolerances; work RAM identical in 6 of 2999 frames.** The first difference is in frame 2: two POKEY RANDOM ($100A) reads in the first two
  frames return different values (cause unknown; fixed so far: MAME's SKCTL = 0 power-on state, read timing inside the instruction, the stale-by-one-access read, which made frame 1 identical). The game uses RANDOM for enemy behaviour, so the runs drift apart.
  The replay hook is only a test device: it shows that CPU, video and the trackball / fire / coin paths agree when RANDOM agrees.
- Remaining pixel differences in the replay run are small sprite differences at the first scanline / right edge (for example 4 px in native row 0); cause unknown (not fixed after one look).
- **Audio** (MAME 48 kHz vs ours 44.1 kHz): MAME's POKEY output goes through an opamp low pass (3.3k / 0.01 uF, 4823 Hz), modelled here; gain fitted to 3.5: RMS per 200-frame window after removing DC **0.96-1.05x MAME**, peak 18.7k vs MAME 20.4k (DC removed), no clipping;
  20 ms envelope correlation 0.83 (MAME's DC left in; 0.58 with DC removed from both - MAME has no DC blocker, ours does). Spectral centroid is about 1.25x MAME's (for example 1064 vs 816 Hz). Cause unknown.
- Screenshot of real gameplay frames (frames 1000 and 2000, MAME left, difference mask middle, ours right): /workspace/screenshots-phase15/centiped_mame_left_ours_right.png (outside the repo).

### Not tested / approximated

- Player 2 and cocktail flip, DIP switches (defaults only), a real gamepad, a real mouse (the scripted run drives the trackball with key-style steps), clicking the Controls dialog, running the Windows exe (cross-built only), sets centiped3/2/1 against MAME (the loader identifies them).
- High-score entry and the EAROM file round trip were tested only by the unit test, not by a live high-score entry compared with MAME.
- The audio gain is fitted, not derived.

### Next

- Find the two differing POKEY RANDOM reads in the first frames (then the natural run should match), the first-scanline sprite pixels, and the brighter tone.
- Midway Y/T Unit, The Simpsons (GX), Daytona USA (Model 2).

## 2026-12-23 - Phase 15 (Board family #9): Konami Frogger (frogger)

Third game of Phase 15. (Centipede, the last one, was done afterwards; see the entry above.)

### Done

- **New board** `src/boards/frogger.c` / `include/arcadeport/boards/frogger.h` (+ generated `frogger_sets.inc`, generator `tools/gen_frogger_sets.py`):
  Galaxian-style board with Frogger's own map. Main Z80 3.072 MHz (192 cycles x 264 lines, NMI at vblank gated by the irq-enable latch),
  video RAM 0xa800, object RAM 0xb000 (per-column scroll + 8 sprites), two 8255 PPIs at 0xc000 (inputs, sound latch/control),
  sound Z80 1.789 MHz + AY-8910 (shared `ay8910.c`, new optional `noise_prescale`; Leland unchanged), Konami timer on AY port B,
  ROM bit swaps at load, resistor-network palette. Picture ROT90 224x256.
- **4 sets** of the 20 in the merged `frogger.zip`: `frogger` (Konami parent), `froggers1`, `froggers2`, `froggers3` (Sega).
  Left out on purpose: the hacks and bootlegs and the Moon Cresta-type / other-hardware clones (froggert, froggermc, froggeram, froggerv, ...).
- Runtime `src/app/frogger_run.c` (keys: P1 arrows, 5 coin, 1 start; P2 R F D G, 6 coin, 2 start; pads), Controls dialog, packcore /
  Builder / `arcadeport-pack` integration, `tests/test_frogger.c` (ctest `frogger_board`), machine ids from 448.
- **Z80 core:** new field `z80_t.exact_idx_timing` (default 0 = old behaviour). When 1, DD/FD prefix T-states are also counted for IX/IY
  register forms (INC IX 10, LD IX,nn 14, PUSH IX 15, POP IX 14, JP (IX) 8 ...; checked with an 88-instruction table test, 87 pass, the
  CPIR line was a test-setup artefact). **Only Frogger turns it on.** Turned on globally it made Donkey Kong match fewer MAME snapshots
  (19 of 31 -> 12 of 31 on my 31-snapshot run, frames 400-3400 every 100), so the old timing stays for every other board. Cause of that was not
  investigated (the correct timing probably exposes another Donkey Kong timing error).

### Against MAME 0.276 (same scripted input, 3300 frames: attract, coin, start, random hops: road traffic, river logs/turtles, deaths, GAME OVER, score 00040 -> 00070 seen)

- **Video: 61 of 61 snapshots (frames 300-3300 every 50) are 0 px different** (threshold: channel difference > 24; re-checked in the Centipede session with ZERO colour tolerance: also 61 of 61 and 0 px, against the stored Frogger run dumps). Both frames in the saved
  screenshot `/workspace/screenshots-phase15/frogger_mame_left_ours_right.png` (600 and 900) are identical.
- **Work RAM** 0x8000-0x87df at every vblank: **3286 of 3300 frames identical**. The 14 others (frames 1005, 1016, 1018 ... 1058) differ in
  **one byte, 0x3c5, by exactly 1**; cause unknown, no visible effect in the snapshots. Stack bytes 0x7e0-0x7ff were excluded.
- What made it match: (1) MAME starts the screen in vblank, so time zero of the CPUs is the start of vblank and a frame here runs lines 240..263
  then 0..239 (before, the NMI came 24 lines early and the game's cycle-counted start delay ended a frame late); (2) the 8255s reset with control
  word 0x9b (all inputs); (3) NMI acceptance costs 11 and an IM 1 interrupt 13 T-states that the core does not count; (4) IX/IY register-form timing;
  (5) tile column scroll direction. With these, MAME's debugger cycle counter (`totalcycles`) and ours agree exactly at the start and end of the
  game's start-up delay routine (2449849 and 4978540). Inputs are latched at the vblank like MAME's frame callback.
- **Audio** (MAME 48 kHz vs ours 44.1 kHz): RMS **0.94-1.05x MAME** in every window with sound (gain 8.2 fitted), peak 14138 vs 14739,
  **no clipping** in either, 20 ms envelope correlation **0.997**. **The tone is duller than MAME's:** spectral centroid 474 / 879 Hz vs MAME 916 / 1205 Hz in the first
  two windows (later windows 405-534 vs 578-708 Hz). MAME runs a netlist RC filter per AY channel for the Konami sound board; I use one 6 kHz low pass + 20 Hz high pass (a guess).

### Not tested / approximated

- **Reaching a home bay was not tested.** A fork-based route search got the frog to the last river row but did not find a bay entry in the time I gave it,
  so the frog-home animation, filled-bay sprites and the level-complete screen were not compared with MAME.
- Sets froggers1/2/3 were not compared with MAME (loader accepts them). Player 2 / cocktail flip, DIP switches (defaults only), the Windows exe
  run, Controls dialog clicking and real pads were not tested.
- Sound filter is a guess; the sound CPU's interrupt timing is assumed (supported only by the envelope correlation).

### Next

- Centipede (centiped.zip; 6502 + POKEY cores exist; trackball with keyboard, pad, mouse). A Frogger home-bay run compared with MAME.
- Donkey Kong: find why exact IX/IY timing lowers its snapshot match, then enable it everywhere. Starting the frame in vblank alone did not help
  Donkey Kong in a quick try (9 of 31 with exact timing + vblank start vs 12 of 31 with exact timing), so its remaining difference is elsewhere.

## 2026-12-23 - Phase 15 (Board family #8): Taito / Midway Space Invaders (invaders)

Second game of Phase 15. **Not done: frogger.zip, centiped.zip** (see the entries above for what is next).

### Done

- **New original CPU core** `src/cpu/i8080.c` / `include/arcadeport/i8080.h`: Intel 8080 interpreter written from the public
  instruction set, with the per-instruction state counts (5/7/10/11/17 ...), the 8080 flag behaviour, DAA, rotates, IN/OUT and
  interrupts. `tests/test_i8080.c` (flags, cycle counts, stack, DAA, rotates, I/O, interrupts; no ROM data).
- **New board** `src/boards/invaders.c` / `include/arcadeport/boards/invaders.h` (+ generated `invaders_sets.inc`, generator
  `tools/gen_invaders_sets.py`): 8080 at 2 MHz, 262 lines of 128 CPU cycles, RST 8 at line 96 and RST 10 at line 224, the
  MB14241 shift register, 1-bit-per-pixel video from RAM 0x2400-0x3fff, ROT270 picture 224x260 with the colour overlay MAME shows,
  coin/start/fire/left/right (two players, cocktail input not wired), and the sound board (see audio).
- **6 sets** from the merged `invaders.zip` (222 files, mostly clones and hacks which I left out): `invaders` (Space Invaders /
  Space Invaders M, Taito/Midway), `sitv` / `sitv1` (TV Version rev 2 / rev 1), `sisv` / `sisv2` / `sisv3` (SV Version rev 4 / rev 2 / rev 3).
  Identified from the zip's Central Directory.
- Runtime `src/app/invaders_run.c` (portrait window, menus, Controls dialog: Left/Right/Fire, Coin, Start 1P/2P, keys and pads;
  mono 44.1 kHz audio; headless `--frames/--script/--dump-frames/--dump-wav`, script names coin start left right jump=fire),
  packcore / Builder / `arcadeport-pack` integration, `tests/test_invaders.c` (ROM-free checks plus a boot/audio/gamebin check when
  `ARCADEPORT_TEST_ROMS` has invaders.zip).
- Version 0.15.x.

### Against MAME 0.276 (headless, same scripted input, one run of 3200 frames: attract, coin, 1P start, real play with moves, shots, hits and a base lost)

- **Video: 53 of 53 snapshots (frames 400-3000) are 0 px different** (threshold: channel difference > 24; same also at +-2 frames
  tolerance). They include the attract screens, the score table, the first waves, the shields being eaten, UFO, explosions and the base
  being hit. Gameplay was reached. Only the first player and this one script were compared; the five other sets were only booted
  (frame 199 drawn, 1,198-1,255 lit pixels, audio produced) and not compared with MAME.
- **Game logic:** work RAM dumped at every vblank in both programs, frames 200-780: **581 of 581 frames identical**.
  (Inputs reach the game at line 224 like MAME's frame callback; the first ports differed by a frame until that was done.)
- **Audio** (MAME wav 48 kHz vs ours 44.1 kHz, same length 53.7 s): **discrete sound board is approximated by synthesis fitted to MAME's wav**
  (fleet thump: 4/3/3/3-cycle pulse trains, 33 ms delay; UFO: +-0.19 square wave swept 800-4100 Hz every 0.14 s; shot: 2.8 kHz tone 0.37 s then a noise pop;
  invader hit: low-passed noise fading over 0.34 s; base hit: noise while the line is high, then decay; power-on thump). Measured over the 3200-frame run:
  RMS per 200 frames is **0.89-1.10x MAME** (0.93-1.00x in every window that has a game sound), peaks 26-30k vs MAME 23-33k, spectral centroids within
  about 10 % in the windows where I compared them, 20 ms envelope correlation **0.966** (0.895 with no shift; best at 1 x 20 ms). Level: MAME reaches full scale
  (3 samples at 32,767, one frame of the UFO plus fleet overlap); ours stays inside the 30,000 limiter, 0 clipped samples, but it reaches that limiter in some windows
  (the earlier synthesis was 0.4-0.6x MAME and has been replaced). **Not measured, so guesses:** the UFO-hit whistle and the bonus-base warble (neither sound
  occurred in the compared run), and every sound shape beyond what is listed above; waveform-level matching of each effect was not done.
- Bugs found and fixed on the way: picture rotation (180 degrees off), input timing (latched at line 224), the vblank RAM dump hook.

- Package: `/workspace/porting-toolkit/releases/arcadeport-windows-phase15.zip` rebuilt from commit ba72f51 (ROM-free: 3 exes, README.txt, compat.zz; SHA-256 cac9e5b176816c6d44fd9669babf29539d7a6bf807f5e2a234667114e9c799bc, 2,656,420 bytes; system DLL imports only: arcadeport.exe ADVAPI32 COMCTL32 GDI32 IMM32 KERNEL32 msvcrt ole32 OLEAUT32 SETUPAPI SHELL32 USER32 VERSION WINMM, arcadeport-pack.exe KERNEL32 msvcrt, Builder COMCTL32 comdlg32 GDI32 KERNEL32 msvcrt ole32 SHELL32 USER32). The earlier Donkey-Kong-only zip is kept as arcadeport-windows-phase15.dk-only.zip.bak. The Windows exes were cross-built only; not run on Windows.
- Tests: ctest 25/25 (new: i8080_unit, invaders_board). `arcadeport-pack` on invaders.zip identifies all 6 sets and each packed exe boots headless on Linux.

### Not tested

- Controls dialog and menu clicking (no display on this box; the code is the Pac-Man runtime's), fullscreen, gamepads, the Windows exe running (cross-built only),
  player 2 and cocktail mode, the other five sets against MAME, other DIP settings (lives, bonus base score), sounds listed as guesses above.

## 2026-12-23 - Phase 15 (Board family #7): Nintendo Donkey Kong (dkong) - first game of Phase 15

Only Donkey Kong was finished in this run. **Not done: invaders.zip, frogger.zip, centiped.zip** (each is its own
board family; nothing of them was started).

### Done

- **New board** `src/boards/dkong.c` / `include/arcadeport/boards/dkong.h` (+ generated `dkong_sets.inc`, generator
  `tools/gen_dkong_sets.py`): Z80 main CPU, 8257 sprite DMA (high-level copy 6900 -> 7000), per-scanline 16-sprite buffer,
  tile layer, resistor-network palette, ROT90 portrait picture 224x256. Sound CPU is the new **original MCS-48 (8035)
  interpreter** `src/cpu/i8048.c` / `include/arcadeport/i8048.h` (written from the public instruction set), driving an 8-bit DAC.
- **5 sets** from the merged `dkong.zip`: parent `dkong` (US set 1) plus the clone revisions found in the zip
  (see `dkong_sets.inc`); the zip is identified from its Central Directory (test: under 1 ms, limit 100 ms).
- Runtime `src/app/dkong_run.c` (portrait window, menus, Controls dialog: Up/Down/Left/Right, Jump, Coin, Start for two
  players, keys and pads; mono 44.1 kHz audio; headless `--frames/--script/--dump-frames/--dump-wav`, script names
  coin start up down left right jump), packcore / Builder / `arcadeport-pack` integration, `tests/test_i8048.c`,
  `tests/test_dkong.c` (ROM-free checks plus a boot/audio/gamebin check when `ARCADEPORT_TEST_ROMS` has dkong.zip).
- Version 0.15.0.0.

### Against MAME 0.276 (headless, same scripted input, one level-1 run of 3200 frames, 49 snapshots)

- **Video:** 32 of 49 snapshots are **0 px different** (threshold: channel difference > 24; the parent re-checked the
  first eight with no tolerance). They cover the coin screen, the opening climb, "How high can you get", Mario walking, jumping,
  climbing and dying, Donkey Kong throwing, frames 700-1550 and 2000-2550 and 3050-3100. **17 snapshots differ**, 83-1,852 px of
  57,344 (frames 1600-1950 and 2600-3000). In the ones I looked at (1600, 1850) Mario, fireballs and the oil drum are
  identical; the barrels, Donkey Kong's pose and the bonus counter are at another point of their sequence (4600 vs 4500
  at frame 1600). **Cause unknown.** It follows the Z80's time lost while the 8257 holds the bus: 3, 4, 6 and 8 clocks per
  byte first diverge at frames about 1450, 1500, 1600 and 1600 and the 8-clock choice is the one kept; this is a measurement, not a
  proven cause (a fixed extra cost of 4, 12, 24 or 48 clocks on top did not fix it either). Player 2, the other three levels,
  cocktail mode and the other four sets were not compared.
- **Audio** (MAME wav 48 kHz vs ours 44.1 kHz, 20 ms envelope correlation 0.89 over 52.8 s, same length): RMS per 200 frames is
  0.76-1.10x MAME (boot thump 0.98x, intro tune 0.83-0.97x), MAME peak 28,942, ours reaches the 30,000 limiter, nothing
  at full scale (no clipping). The DAC music has the same notes (dominant frequencies equal, waveform correlation up to 0.81);
  after the 8035 and the output stage were corrected: 34 Hz and 32 Hz coupling high-pass, 1.9 kHz low-pass, DC removed, signal-decay
  circuit. **Approximated (stated, not exact):** the discrete effects. The boom is a fitted 125 Hz decaying sine
  (tau 0.27 s) with a louder power-on thump; walk, jump and the two spare triggers are simple tone blips from my own
  reading of the circuit. **Correction (checked later the same day, 3200-frame scripted run play1.txt):** the earlier statement that the run
  never produced a walk or jump trigger was wrong. Writes to 0x7d00-0x7d07 logged in both programs: bit 0 (walk) 42 three-frame pulses,
  bit 1 (jump) 7 pulses, bit 2 (boom) 12 pulses in MAME and in ours; all 42 walk pulses and all 7 jump pulses occur on the same frame in both (our frame counter runs 1 behind MAME's, a counting offset), and so do the first 7 boom pulses; the 8th boom pulse is at frame 1574 in MAME and 1638 in ours on MAME's count (part of the barrel/ape-timing difference, not looked at again). Our effects are audible: with
  the music silenced in our build the walk blip peaks at 2,903 and the jump at 2,990 (16-bit, RMS 0.8-1.6k in the 80 ms after the trigger), the boom
  peaks at 12,848, against music peaks of 10-14k. **Shape against MAME's wav at the same moments (music mixed in, so only a
  rough comparison): not matched.** MAME's walk is a sharper damped ring that starts louder (peaks about 4-6k) and MAME's jump has a longer low tail
  (about 0.4 s) than ours (0.24 s); RMS in the 80 ms after the trigger: walk MAME 5.2k / ours 3.1k, jump 7.4k / 5.4k, boom 7.1k / 6.2k (both
  include music). I could not mute MAME's music to isolate its effects (a Lua write tap that returns 0 did not change the DAC output), so walk and jump stay approximations.
  Some low bass notes peak at 1.5x MAME's peak (RMS about 1.2x); cause unknown.
- Bugs found and fixed on the way (video 0 px only after these): 8257 channel registers need the shared low/high byte
  flip-flop (sprites were never copied), portrait rotation direction, the sound CPU ran 2 % too many cycles per frame
  (sign error in the carried-over cycles).

- Package: `/workspace/porting-toolkit/releases/arcadeport-windows-phase15.zip` (ROM-free; SHA-256 98b5ec87de84abb5d41ad0ede7e47be4f2c3ec7d5c9091aa2ffcf5b9d0ca6883, 2,624,032 bytes; system DLL imports only). A dkong.zip packed with `arcadeport-pack` boots on Linux headless.
- Tests: ctest 23/23 (new: i8048_unit, dkong_board).

### Not tested

- Controls dialog and menu clicking (no display on this box; the code is the Pac-Man runtime's), fullscreen, gamepads,
  the Windows exe running (built and DLL-checked only), real-time audio output (only the headless wav).
- Sets other than `dkong`; player 2; dip switch changes.

## 2026-12-23 - Phase 14 (Board family #6): Capcom CPS-1 (Street Fighter II, Champion Edition, Hyper Fighting)

### Done

- **New board** `src/boards/cps1.c` / `include/arcadeport/boards/cps1.h` (+ generated
  `cps1_sets.inc`: names, offsets, sizes, CRC-32s and the 68000 clock only; generator
  `tools/gen_cps1_sets.py`). Musashi 68000 (shared with CPS-2 through the new
  `src/boards/m68k_bus.c`), Z80 sound CPU, original `src/audio/ym2151.c` (YM2151 FM) and
  `src/audio/okim6295.c` (OKI MSM6295 ADPCM), CPS-A/B video.
- **14 sets** from the merged MAME 0.289 zips `sf2.zip`, `sf2ce.zip`, `sf2hf.zip`:
  sf2 (World 910522) + sf2ug; sf2ce (World 920513) + sf2ceea/ec/ja/jb/jc/ua/ub/uc;
  sf2hf (World 921209) + sf2hfj/sf2hfu. **Not supported:** the other revisions of the original
  sf2 (sf2e, sf2ua..ud, sf2j*, sf2ud and so on) - the US and Japan revisions of the original
  Street Fighter II are not in the table, only sf2 (World) and sf2ug (USA rev. G).
- Runtime `src/app/cps1_run.c`: 4:3 window, menus, Controls dialog with six buttons for two
  players (keys and pads), stereo 44.1 kHz audio, headless `--frames/--script/--dump-frames/--dump-wav`
  (script names lp mp hp lk mk hk or b1..b6, plus coin start up down left right service).
  packcore / Builder / `arcadeport-pack` integration. `arcadeport --help` now prints usage and exits.
- Version 0.14.0.0.

### Follow-up fixes after the first Phase 14 commit

- **68000 clock per set.** The board ran every set at 10 MHz. MAME's machine config has
  sf2 = 10 MHz and sf2ce / sf2hf (and all their revisions) = 12 MHz. The generator now reads the
  clock from the machine config and `cps1_frame()` uses it. sf2hf before: first differing frames
  were on the select/VS screens (244 px at frame 1240, 5129 px at 1400); after: 0 px on title,
  select and VS up to frame 1400.
- **CPS-2 regression after the m68k_bus refactor** (previous check was a static frame). avsp and
  ddsom, old binary (Phase 13 build) against new, coin + start + character select + 7000 frames of
  scripted play, 118 dumped frames each: **118/118 byte-identical frames for both games and
  byte-identical WAV (20,705,124 bytes)**; 101 (avsp) / 107 (ddsom) distinct frames among the 118, so the
  frames are moving gameplay, not a static screen.
- **Input wiring**: new `tests/test_cps1.c::test_wiring` (no ROM needed) checks every input of both
  players against the words MAME 0.276 shows when each input is held (probe: `phase14/lua/ports.lua`):
  directions and punches in 0x800000-0x800006, the six kicks in CPS-B word 0x800176, coins/starts in
  0x800018. All 6 buttons of P1 and P2 (and directions, coins, starts) match for sf2, sf2ce, sf2hf.
  Not tested: real keyboard / gamepad events through SDL (headless run only).
- **Credits**: with one coin the title screen starts a game in MAME and in ArcadePort (sf2, frames 900-1700,
  0 differing pixels in all 9 compared frames). The README sentence "Start needs two credits at the title
  screen" was wrong and was removed.

### Verified

- Against MAME 0.276 (same coin/start/lp scripts, frame-matched within +-8 frames, 384x224 = 86,016 px,
  channel difference > 24 counted): sf2ce title through character select, VS and fight (frames 1000-3000, 37
  frames): 0 differing pixels in 35, 202 px at frame 1900, 656 px at 2600. sf2 one-coin run: 0 px in 9 frames.
  **sf2hf: 0 px up to frame 1400 (title, select, VS); fights differ: 3,563 px at 1480, 4,753 at 1560,
  47,575 at 1640, 3,888 at 1720, 34,133 at 1800, 52,386 at 1880, 9,179 at 1960, 32,408 at 2040, 11,602 at
  2120, 38,378 at 2200, 35,419 at 2280, 9,224 at 2360, 19,205 at 2440, 7,203 at 2520, 8,311 at 2600.**
  Before the clock fix sf2hf fights differed by 24k-63k px.
- Audio: final measurement 0.95-1.00x MAME RMS in the select music and fight sections for sf2, sf2ce and sf2hf, no clipping (an early reading of about half was before the gain fix, which landed before the first Phase 14 commit). These runs were made before the 12 MHz clock change for sf2ce/sf2hf and were not repeated afterwards.
- Linux ctest after all Phase 14 changes: 21/21 pass (including zexdoc and zexall). DLL check on the three Windows exes: only built-in system DLLs.

### What does not work yet / known differences

- **sf2hf fights still differ from MAME and the cause is unknown.** It is not the 68000 clock any more
  (fixed above) and the drift starts only after the fight begins. Not shown: whether it is the sprite
  engine, the Z80/68000 interleaving, or input timing. Do not call it "timing" or "RNG" without a test.
- The original sf2 revisions other than sf2 (World) and sf2ug (USA) are unsupported.
- Not run on real Windows 10. Real key/pad input untested.
- **Star Wars / Tempest check (Phase 13 follow-up, time-boxed, not resolved).** Tempest, MAME vs ours, same boot, frame 100 (insert-coins attract screen): MAME shows a cross-shaped level, ours a triangle-shaped (V) level; at frames 112-140 both show the player-select screen with matching layout. Whether the level shape is drawn correctly is not proven: the shape on that screen is chosen by the game, ours draws a valid Tempest level but the game state that picks it (first-boot random value) was not compared, so the cause is **unknown** (not shown to be RNG or timing). Star Wars: my replay scripts (coin at 10-50, 60-70 or 100-110, then fire held) did not start a game in MAME or ours (both stay in the attract crawl, matching each other), so the frame with the TIE fighters vs. explosion/green blobs was not reproduced; whether TIE fighters render correctly is **unverified**. Added headless env AP_DUMP_RANGES (a-b,c-d: also dump every frame in the ranges) to the Atari runtime, like the CPS-1 one.
- Corrections to earlier phases (from the previous helper's re-check): in Phase 12 only Joust matched MAME
  in every compared attract frame, Defender had 7 px differences in a later frame and Robotron's cycling
  colours drift after about 25 s; gameplay is not pixel-identical in any Williams game. In Phase 13 the Tempest
  spinner was not compared against MAME.

### Next

Phase 15: Donkey Kong, Space Invaders, Frogger, Centipede (see the Phase 15 entry once it exists), then
Midway Y/T Unit, The Simpsons, Daytona USA.

## 2026-12-23 - Phase 13 (Board family #5): Atari vector (Asteroids, Tempest, Star Wars)

### Done

- **New original cores** (written from public hardware documentation, no GPL emulator code):
  `src/cpu/m6502.c` (NMOS 6502 incl. decimal mode; Star Wars reuses the Phase 12
  `m6809.c`), `src/audio/pokey.c` (POKEY: 4 channels, poly counters, high-pass,
  pots/keyboard random), `src/audio/tms5220.c` (TMS5220 speech for Star Wars; the
  constant LPC tables in `tms5220_tables.inc` come from the BSD-3-Clause MAME
  device, see `third_party/tms5220/NOTICE.txt`), `src/video/avgdvg.c` (Atari DVG
  for Asteroids and the Analog Vector Generator for Tempest / Star Wars),
  `src/boards/atari_mathbox.c` (Tempest math box and the Star Wars matrix
  processor) and `src/video/vector.c` (HD vector renderer: anti-aliased glowing
  lines, 1024x768, Tempest 768x1024 rotated).
- **New board** `src/boards/atarivec.c` / `include/arcadeport/boards/atarivec.h`
  (+ generated `atarivec_sets.inc`: names, offsets, sizes, CRC-32s only;
  generator `tools/gen_atarivec_sets.py`). **10 sets**: Asteroids (asteroid,
  asteroid1), Tempest (tempest, tempest1r, tempest1, tempest2, tempest3), Star Wars
  (starwars, starwars1, starwarso). Merged MAME 0.289 zips `asteroid.zip`,
  `tempest.zip`, `starwars.zip` are enough; no BIOS or device zip.
- **Runtime / packer / Builder**: `src/app/atarivec_run.c` (resizable window, menus,
  Controls dialog, mouse/stick spinner and yoke, EAROM/NOVRAM `.nv`, mono 44.1 kHz
  audio, headless `--frames/--script/--dump-frames/--dump-wav`), `packcore.c`
  (identify, version list, APGX packing; "Atari Vector" board name).
  Headless script names: coin start start2 fire thrust hyper left right,
  spinl spinr zap (Tempest), stickl stickr stickup stickdown (Star Wars).
- Tests: `test_m6502`, `test_pokey`, `test_atarivec` (synthetic data only; ROM
  checks run when ARCADEPORT_TEST_ROMS is set). Version 0.13.0.0.

### Verified

- Linux ctest: 18/18 pass (z80, i186, leland, packcore, pacman, galaga, m6809, m6800,
  williams, m6502, pokey, atarivec, arcadeport_demo, i186_emit, analyze_fixture,
  emit, zexdoc, zexall), zero compiler warnings (Linux and MinGW).
- All 10 sets boot headless and draw vectors; `arcadeport-pack` packs Asteroids.
- Against MAME 0.276 (same coin/start/fire scripts, 1450 / 1450 / 1400 frames):
  scenes, scores, HUD text and Star Wars' attract table match; vector pictures are
  not pixel-comparable (MAME draws 1-px lines, ArcadePort draws glowing HD lines),
  and gameplay frames differ in timing/RNG. Audio: no clipping, same loud/silent
  pattern and similar per-second RMS as MAME (Star Wars speech/laser/explosion
  windows line up second by second). Side-by-sides:
  `/workspace/screenshots-phase13/{asteroid,tempest,starwars}_mame_left_ours_right.png`.
- MinGW-w64 static build: the three exes import only built-in Windows DLLs.
  Package `arcadeport-windows-phase13.zip`.

### Not done / caveats

- Not yet run on real Windows. The 6502 core is covered by synthetic unit tests;
  the Klaus Dormann functional test is not part of ctest (the test file is not in the repo).
- Tempest and Star Wars analog inputs are keyboard/mouse/stick approximations.

### Next

- Owner test; then Capcom CPS-1 + the 8-bit boards (Street Fighter II, Donkey Kong,
  Space Invaders, Frogger, Centipede), Midway Y/T Unit, Konami GX and Sega Model 2.

## 2026-12-23 - Phase 12 (Board family #4): Williams Gen-1 (Defender, Joust, Robotron: 2084)

### Done

- **Two new original CPU cores** (no GPL emulator code, written from the public
  Motorola manuals): `src/cpu/m6809.c` (MC6809E: opcodes, both interrupt kinds,
  indexed / post-byte modes, TFR/EXG/PSH/PUL, cycle counts) and `src/cpu/m6800.c`
  (MC6808 sound CPU). Unit tests: `test_m6809` (86 checks), `test_m6800` (43 checks).
- **New board** `src/boards/williams.c` / `include/arcadeport/boards/williams.h`
  (+ generated `williams_sets.inc`: names, offsets, sizes, CRC-32s only, no ROM
  data; generator `tools/gen_williams_sets.py`): 1 MHz 6809, 260 lines x 64
  cycles per frame, three PIAs, 4-bit-per-pixel video RAM with bank switching,
  palette, the SC1 blitter of Joust and Robotron (width/height XOR 4 quirk),
  battery-backed CMOS (a `.nv` file; the first start restores the factory
  settings by itself) and the sound board (6808 + PIA + 8-bit DAC, 44.1 kHz mono).
- **17 supported sets**: Defender (defender, defcmnd, defenderb, defenderg,
  defenderj, defenderw, defenseb, startrkd), Joust (joust, joustr, jousty),
  Robotron: 2084 (robotron, robotron12, robotron87, robotrontd, robotronun,
  robotronyo). A merged MAME 0.289 zip (defender.zip, joust.zip, robotron.zip)
  is enough; no BIOS or device zip.
- **Runtime / packer / Builder**: `src/app/williams_run.c` (landscape 292x240,
  menus, Controls dialog, CMOS/ini, headless `--frames/--script/--dump-wav`),
  `packcore.c` (identify, version list, APGX packing; the "ready to port" text
  now names the Williams board and the "unsupported" text lists all five boards).
  `test_williams` (114 checks; ROM checks run when ARCADEPORT_TEST_ROMS is set).
- **Version** 0.12.0.0 (CMake, VERSIONINFO of arcadeport.exe and the Builder).

### Verified

- Linux ctest: 15/15 pass (z80, i186, leland, packcore, pacman, galaga, m6809,
  m6800, williams, arcadeport_demo, i186_emit, analyze_fixture, emit, zexdoc, zexall).
- Against MAME 0.276 (headless, same CMOS, 292x240 = 70,080 px per frame):
  attract is pixel-identical (0 px different) for Joust at frames 300 / 1200 /
  2400, for Defender at 300 / 1200 (7 px at 2400) and for Robotron at 300 / 1200.
  Robotron's attract after about frame 1500 differs only in the colour-cycle
  phase of the border and text (layout identical). Gameplay after coin + start
  with held inputs: Joust identical at frame 1740 and 616-835 px apart later,
  Defender 503-746 px, Robotron 2k-34k px; the game RNG and input timing differ
  by about a frame, so enemy placement and shots drift. Gameplay is therefore
  checked visually, not pixel for pixel.
- WAV audio (55 s runs): peak 22,492 (Joust), 23,906 (Defender), 23,900
  (Robotron), no clipping; 15-29 distinct spectral classes in play; attract is
  nearly silent apart from the start-up tone.
- Windows build: static SDL2 + static libz; all three exes import only
  built-in Windows DLLs.

### Not done / next

- Not yet run on real Windows 10 by the owner.
- Next board families (owner's Top 20): Atari vector (Asteroids, Tempest, Star
  Wars), Capcom CPS-1 + classic 8-bit boards, Midway Y/T unit, Konami GX072 and
  Sega Model 2.

## 2026-12-22 - Phase 11 (Board family #3, step B): Namco Galaga triple-Z80 board

### Done

- **New board** `src/boards/galaga.c` / `include/arcadeport/boards/galaga.h`
  (+ generated `galaga_sets.inc`: names, offsets, sizes and CRC-32s only, no
  ROM data). Three Z80s at 3.072 MHz (main, sub, sound) share the RAM; a frame
  is 50,688 cycles, the CPUs are interleaved in 256-cycle slices, the main and
  sub CPUs get their vblank IRQ (gated by the 74LS259 latch) and the sound CPU
  its two NMIs per frame. Reuses `namco_wsg.c` (WSG gain 0.5625 like MAME) and
  the portrait 224x288 pipeline.
- **Custom I/O chips as behavioural (HLE) models** (no `namco51/53/54.zip`
  needed at run time; the device zips may sit beside the game zip and are ignored):
  - 06XX bus controller (`$7000/$7100`): chip selects, read/write bit and the
    NMI divider (`(1 << (ctrl >> 5)) * 64` cycles, first pulse of a read
    suppressed) that clocks the byte transfers.
  - 51XX coin / credit / joystick: coinage command, credit mode, the 8-way
    remap table of Dig Dug, delayed fire-edge bit, the "0xff until the first
    start" quirk. The chip's own microcontroller watches the coin and start
    buttons all the time, so credits are counted once per frame, not only when
    the main CPU asks.
  - 53XX (Dig Dug): returns the two DIP banks.
  - 54XX (Galaga): two low-pass-filtered noise voices (about 330 Hz / 190 Hz,
    time constants 0.85 s / 1.05 s, 2.75 s long) mixed with the WSG: the power-on
    burst and the player explosion.
  - Behaviour of the 51XX/53XX/54XX was measured by logging the 06XX traffic of
    MAME's MCU-ROM run against scripted inputs, then written as small clean state
    machines.
- **Video**
  - Galaga: 36x28 tilemap, 64 sprites with double width/height, the 05XX
    starfield (16-bit LFSR with the scroll and set-select latches, per-frame
    advance of 22*256 + x offset before and 10*256 after the visible area),
    colour PROMs.
  - Dig Dug: background playfield (4 KB ROM + colour select), text layer, 64
    sprites, PROMs, ER2055 EAROM state machine (kept in memory only).
- **Sets** (MAME 0.289 merged zips, found by CRC-32 + size anywhere in the
  archive, fast Central Directory scan, about 1 ms): `galaga.zip` gives
  galaga (Namco rev. B, default), galagao, galagamw, galagamk, galagamf;
  `digdug.zip` gives digdug (rev 2, default), digdug1, digdugat, digdugat1 and
  digsid (10 sets in total, see `galaga_sets.inc`). Dropping only galaga.zip or
  digdug.zip never fails.
- **Integration**: `src/app/galaga_run.c` (adapted from the Pac-Man runtime:
  portrait window, menu bar, integer scale, CRT effect, Alt+Enter, drag and
  drop, Version Selector in `arcadeport.c`), `packcore.c` (identify, variants,
  standalone APG1/APGX image of about 79 KB per game, README), Builder text,
  `arcadeport-pack`. Controls (Input > Controls... shows only what the game
  uses): Galaga Left, Right, Fire, Coin, Start; Dig Dug Up, Down, Left, Right,
  Pump, Coin, Start. P1 arrows + Ctrl (fire/pump) 5 1; P2 R F D G + A 6 2;
  pads D-pad or stick, A = fire/pump, Back = coin, Start.
- **Z80 core fix (shared)**: `LD (BC),A`, `LD A,(BC)`, `LD (DE),A`, `LD A,(DE)`
  returned 13 cycles instead of 7 (and `LD (nn),HL` / `LD HL,(nn)` 13 instead
  of 16). The Galaga boot self-test is made of such loops and ran 6 % slow
  (first custom-chip transfer at frame 756 instead of MAME's 712). With the fix
  the boot timeline matches MAME. Pac-Man still 0 pixels different from MAME at
  frame 719; zexdoc/zexall unchanged.
- **Checked against MAME 0.276** (native Debian build driven by a Lua script
  under Xvfb; same inputs; MAME applies Lua inputs at vblank and its 51XX
  reacts about two frames later, so the scripted presses for Galaga are
  shifted +2 frames on our side)
  - Galaga attract: 0 of 64,512 pixels differ at 7 snapshots from frame 900 to
    3000 (starfield, demo play, scroll changes included).
  - Galaga wave 1 (coin 1000, start 1100, move and fire): 0 pixels differ at
    frames 900 and 1300; 96 pixels at 1500-1900 (the player ship is a few pixels
    off because of input timing; enemies, score, starfield, HUD identical).
  - Dig Dug attract: 0 pixels differ at 7 snapshots from frame 300 to 3300.
    Dig Dug round 1 (coin, start, dig, pump): 0 pixels differ at frames 1000,
    1300, 2000, 2300; 101 pixels at 1700 (one Fygar is one animation frame off).
  - Audio (MAME wav vs ours, 0.5 s RMS windows): Galaga correlation 0.98,
    Dig Dug 0.9994; WSG parts match within a few percent, the 54XX bursts match
    in level and decay (power-on burst RMS 5.6k vs 5.6k, explosion 10.9k vs 9.2k);
    peak 28.7k, no clipping.
  - Screenshots in `/workspace/screenshots-phase11/`: `galaga_wave1.png`,
    `digdug_round1.png` and `..._mame_left_ours_right.png` comparison sheets.
- **Tests**: `test_galaga` (set table, junk zip handling, and, with
  `ARCADEPORT_TEST_ROMS`, boot + coin + start + picture + audio (no clipping)
  for every set of both zips, scan under 20 ms, determinism), `test_packcore`
  extended (Galaga/Dig Dug identify, variants, standalone pack). Linux ctest
  12/12 pass with the ROM folder set, zexdoc and zexall included.
- **Windows build**: cross-compiled with mingw-w64 (static SDL2), VERSIONINFO
  0.11.0.0. `objdump -p` DLL lists (all built-in Windows DLLs):
  `arcadeport.exe` ADVAPI32, COMCTL32, GDI32, IMM32, KERNEL32, msvcrt, ole32,
  OLEAUT32, SETUPAPI, SHELL32, USER32, VERSION, WINMM; `arcadeport-pack.exe`
  KERNEL32, msvcrt; `ArcadePortBuilder.exe` COMCTL32, comdlg32, GDI32,
  KERNEL32, msvcrt, ole32, SHELL32, USER32. No zlib1.dll, SDL2.dll, libgcc,
  libwinpthread or libstdc++. ROM-free release zip:
  `/workspace/porting-toolkit/releases/arcadeport-windows-phase11.zip`.
- Privacy cleanup: three old first-name mentions in this file were replaced by
  neutral wording.

### What does not work yet

- The Windows exes were cross-built, not run (no Wine on this box): the menus,
  Controls dialog, resize lock and Builder are untested on Windows.
- Galaga ship position differs by a few pixels from MAME when inputs are
  scripted, because the real 51XX runs its own program and polls at its own
  pace; the 54XX model is an approximation (level and decay measured, exact
  waveform is not).
- Not done: flip-screen (cocktail), service/test mode, persistent Dig Dug high
  scores (EAROM is kept in memory only), Galaga's Namco 05XX/06XX at gate level.

### Next

- Owner test on Windows 10 (Galaga and Dig Dug drop-in, Builder port, controls).
- Next board family from the owner's list.

## 2026-12-22 - Phase 10 (Board family #3, step A): Namco Pac-Man board

### Done

- **New reusable modules**
  - `src/audio/namco_wsg.c` / `include/arcadeport/namco_wsg.h`: the Namco WSG
    (waveform sound generator), a 3-voice 4-bit wavetable chip. It runs at
    96 kHz, is mixed at 192 kHz like MAME, then area-averaged down to 44.1 or
    48 kHz so the 4-bit waves come out clean. Standalone (no board, SDL or file
    access), so Galaga and other Namco boards can reuse it with their own
    register maps in step B.
  - `src/boards/pacman.c` / `include/arcadeport/boards/pacman.h`: Z80 at
    3.072 MHz, 60.606 Hz vblank interrupt in IM 2 (the vector byte is latched
    by `OUT (0),A`; `irq_vec` was added to the shared Z80 core, 3 lines),
    2 KB video RAM, 8 sprites, colour PROMs, tile and sprite ROM decode, WSG
    registers, DIP defaults, P1/P2 inputs. Output is the portrait 224x288 picture.
  - Ms. Pac-Man aux board (decrypted u5/u6/u7 overlay, 40 patches, address
    traps) checked against MAME by running both games, frame by frame.
  - `src/boards/pacman_sets.inc`: generated table of 44 sets (names, offsets,
    sizes, CRC-32 only; no ROM data). puckman.zip (MAME 0.289 merged) gives 31
    sets (`pacman` default, `puckman`, `puckmanb`, `pacmanf`, `hangly`,
    `newpuckx`, ...), mspacman.zip gives 13 (`mspacman` default, `mspacmnf`,
    `mspacmab`, `pacgal`, ...). Merged zips keep shared ROMs in whichever clone
    folder came first, so files are found by CRC-32 and size anywhere in the
    archive. Five sets that stayed blank in a boot test (`puckmanb3`,
    `crockmnf`, `pacmanfm`, `mspacmbmc`, `mspacmane2`) and the encrypted
    `mspacmbe` are left out on purpose.
- **Fast scan**: `pacman_zip_set_ok` / `pacman_zip_variants` read only the zip
  Central Directory (stored sizes and CRC-32s). Both zips identify in about 1 ms.
- **Runtime** (`src/app/pacman_run.c`): portrait window, about half the usable
  screen height at first launch (whole multiples of 224x288, at least 2x);
  drawn menu bar Game / Video / Input / Audio; Video: Integer scale (default
  on, nearest-neighbour), CRT effect (darkens the gaps between the native
  scanlines, which are vertical columns on the turned monitor; off by default),
  Fullscreen (Alt+Enter), FPS; Input: Controls... (shared dialog, P1/P2 tabs
  with Up Down Left Right Coin Start, keyboard and gamepad, wizards, saved in
  the .ini) and Default controls; Audio: Volume and Mute. Windows resize lock
  (WM_SIZING) keeps 224:288 and snaps to whole multiples with Integer scale on.
  Zips can be dropped on arcadeport.exe or on the open window; several sets in
  a zip open the Version Selector (puckman.zip starts on Pac-Man Midway,
  mspacman.zip on Ms. Pac-Man). Standalone ports (APG1 + APGX trailer) work
  from the Builder and `arcadeport-pack`; Builder board label "Namco Pac-Man".
- **Upright cabinet input choice**: the P2 stick is merged into the P1 stick
  bits (IN0) like the real upright; 4-way, newest direction wins; flip-screen
  is ignored. P1 arrows 5 1; P2 R F D G 6 2; pads D-pad/stick, Back = coin,
  Start.
- **Checked against MAME 0.276** (native Debian build driven by a Lua script
  under Xvfb, same inputs, same frames)
  - `pacman`: attract and coined-up maze start identical to MAME, 0 of 64,512
    pixels differ (frames 299, 599, 719). `puckman` and `pacmanso` also 0 diff.
  - `mspacman`: 0 diff at frame 599 and 720 (maze start); 66 pixels at 299
    (a sprite frame in the title). Gameplay: 1-2 frame sprite animation timing
    differences and 100-700 pixels where Ms. Pac-Man's ghosts take a different
    path (the game's random number generator depends on exact timing), maze,
    dots, score and Ms. Pac-Man identical.
  - Single-frame differences (60-240 pixels) appear while the maze is being
    drawn, because the Z80 is mid-routine at the snapshot; the Z80 core's
    indexed and repeated-instruction timings are approximate.
  - Screenshots: `/workspace/screenshots-phase10/pacman_maze.png` and
    `mspacman_maze.png` (MAME | ArcadePort | difference).
  - Audio: coin chime and start jingle are audible, no clipping, standalone
    port output byte-identical to the zip run. Not compared sample by sample
    with MAME.
  - All 44 sets boot in a headless test (lit pixels, 6+ colours).
- **Tests**: `test_pacman` (new: set table, WSG synthetic wave and volume,
  boot, picture, audio and 20 ms scan checks on real zips when
  `ARCADEPORT_TEST_ROMS` points at a folder with puckman.zip / mspacman.zip,
  skipped otherwise) and `test_packcore` (extended). Linux ctest 11/11 pass,
  including zexdoc and zexall (the Z80 change did not alter them).
- **Windows build**: cross-compiled with mingw-w64 (static SDL2, VERSIONINFO
  0.10.0.0). `objdump -p` lists only built-in Windows DLLs on all three exes.
  Release zip (ROM-free):
  `/workspace/porting-toolkit/releases/arcadeport-windows-phase10.zip`.
- This box has no root, so the toolchain came from unpacked Debian packages
  (cmake, mingw-w64, mingw zlib, SDL2 headers); the build used a small wrapper
  toolchain file that includes `cmake/mingw-w64.cmake` and only moves the
  sysroot. The repo files are unchanged by that.

### What does not work yet

- The Windows exes were cross-built, not run: no Wine on this box, so the drawn
  menus, the Controls dialog, the resize lock and the Builder are untested on
  Windows. The runtime window was run on Linux under Xvfb (menus draw, the
  picture shows).
- Ms. Pac-Man ghost paths and some animation frames differ from MAME in
  long gameplay (see above); the game plays correctly.
- Not done: sample-level audio comparison with MAME, service/test-mode inputs,
  cocktail (flip-screen) mode, the six sets listed above.

### Next

- Owner test on Windows 10.
- Step B: Galaga (Namco 06xx/51xx/53xx/54xx custom chips; `namco51.zip`,
  `namco53.zip`, `namco54.zip` are already in the private ROM folder). The WSG
  module is ready to take the Galaga register map.

## 2026-12-22 - Phase 9: optional No Spell-Pause for ddtod / ddsom

### Done

- **How the freeze works** (found by tracing the 68000 in the headless
  build, then confirmed in code): casting a spell or magic item freezes all
  game objects. Every spell routine's first state runs
  `move.b #1,<flag>(a5)` (`1B7C 0001 00xx`); the object update loops test
  `tst.b <flag>(a5)` (`4A2D 00xx`, about 290 places) and skip their work while
  it is set; the routine's last state clears it. ddsom: flag `$3d(a5)` =
  FF803D (set by 87 spell/item routines; a Fire Ball froze the game for
  about 190 frames). ddtod: flag `$5b(a5)` = FF805B (20 routines; a Magic
  Missile froze it for 99 frames). The offset differs per game, so it is
  found by signature at load time: among the a5-relative bytes tested in
  150+ places, the one whose "set to 1" sites form the biggest dense
  cluster. Isolated single sites (scripted events) are not touched.
- **The option** (`cps2_set_no_spell_pause()`): rewrites the 16-bit immediate
  of those sites in the in-memory decrypted opcode image (1 -> 0) and
  restores it when turned off. ROM files and the .gamebin are never changed.
  Default OFF (arcade behaviour). Found in all 14 ddsom and all 13 ddtod
  sets (87 / 20 sites; same signature in every revision and bootleg).
- **UI**: Options > No Spell-Pause on/off (only shown for ddtod / ddsom),
  saved as `no_spell_pause=0/1` in the game's .ini, toggles at runtime.
  CLI: `arcadeport <zip> --no-spell-pause` (turns it on and saves it).
- **Checked headless (Linux)**: Magic-User Fire Ball in ddsom (stage 1,
  gnoll next to the caster) and Elf Magic Missile in ddtod (kobold next to
  the caster). OFF: the flag stays 1 for the whole cast (181 and 91 frames)
  and the enemy is frozen. ON: the flag is never set (0 frames), the enemy
  keeps moving, the spell still fires and hits, the audio sample count is
  identical, no crash. ctest 10/10.
- Not checked on real Windows hardware yet. VERSIONINFO 0.9.0.0.

### Not done / next

- Owner test on Windows 10, then a GitHub Release if it is fine.
- Only spells and items are covered; other freezes (scripted events, level
  transitions) are deliberately left alone.

## 2026-12-22 - Phase 8c: Controls tab labels P1-P4, Builder "&" label fix

### Done

- **Controls dialog tabs**: the player tabs showed `P | P | P | P`. The tab
  control is created with `CreateWindowExW` (Unicode), but
  `TabCtrl_InsertItem` sends `TCM_INSERTITEMA` when `UNICODE` is not
  defined, so the UTF-16 `L"P1"` was read as ANSI and cut off after `P`.
  Now inserted with `SendMessageW(..., TCM_INSERTITEMW, ...)`. Checked in
  Wine: tabs read `P1` `P2` `P3` `P4`.
- **Builder labels**: `SS_NOPREFIX` added to the Game, Board, ROM check,
  message and status static labels, so `Dungeons & Dragons` shows `&`
  instead of an underlined mnemonic character. Checked in Wine with
  `ddsom.zip`.
- Windows cross-build; `objdump -p` on `arcadeport.exe`,
  `arcadeport-pack.exe` and `ArcadePortBuilder.exe` lists only built-in
  Windows DLLs. Release zip (ROM-free):
  `/workspace/porting-toolkit/releases/arcadeport-windows-phase8c.zip`.

## 2026-12-22 - Phase 8b: fast Builder scan + progress bar, Version Selector, Controls... entry fix

### Done

- **Fast zip identification**: `cps2_set_ok` used to fully load every CPS-2
  set (inflate all ROMs, decrypt opcodes, decode graphics) once per set, and
  the Builder did that again for the region list. New `cps2_zip_set_ok` /
  `cps2_zip_variants` (`src/boards/cps2.c`) read only the zip Central
  Directory (names, stored sizes, stored CRC-32s). Leland variants use the
  same Central Directory scoring as identification. `arcadeport-pack
  --identify` on Linux: `ddsom.zip` (30 MB) 124,022 ms -> 37 ms; `ddtod.zip`
  30 ms, `avsp.zip` 21 ms, `offroad.zip` 3 ms. Same version lists as before
  (ddsom 14, ddtod 13, avsp 6). The full CRC check still runs when a game is
  loaded or packed.
- **Builder background work**: scanning and Port run on a worker thread
  (`_beginthreadex`) and report back with `WM_APP_SCAN_DONE` /
  `WM_APP_PORT_DONE`. A progress bar (marquee while working, full when done)
  and a status line ("Scanning zip...", "Packing ROMs...", "Done! Zip
  scanned.") sit under the Port / Open / Play buttons; buttons, Browse and
  drops are disabled while busy, and closing is refused until the work ends.
  A zip given on the command line is scanned after the window is shown.
- **arcadeport.exe Version Selector**: the CPS-2 probe only tried AvP
  Europe, so `ddtod.zip` / `ddsom.zip` fell through to the Leland loader and
  failed ("zip is missing 03-22121-04.u58t"). Now every supported set in the
  zip is listed (fast scan). With more than one supported version a native
  "Choose version" dialog lists title + set name, with the set named like
  the zip pre-selected, Play and Cancel. One version starts directly.
  Headless runs (`--frames`, `--check`) keep the automatic choice. A zip
  dropped into an open Leland or CPS-2 window (Windows) goes through the same
  selector and starts the chosen set in a fresh process with `--machine`.
  Packed standalone exes still ignore drops.
- **Controls dialog**: in the CPS-2 drawn menu, Controls > Controls... was
  handled on click but never drawn (only "Bind keys" and "Default keys"),
  so the dialog could not be reached there. It is now drawn on Windows.
  Checked under Wine: D&D dialog shows tabs P1-P4, Action / Keyboard /
  Gamepad columns, Attack, Jump, Magic / Item, Select, Coin, Start, and
  Wizard: Keyboard / Wizard: Gamepad, Reset Player, Reset All, Close.
- VERSIONINFO 0.8.1.0.

### What works

- Linux tests 10/10. Windows `.exe`s import only built-in system DLLs.
- Wine: `ddsom.zip`, `ddtod.zip`, `avsp.zip` open the selector (14 / 13 / 6
  versions); picking USA 960209 in `ddsom.zip` started that set.
  `offroad.zip` starts directly. Builder scans `ddtod.zip` and `--port`
  builds the D&D standalone exe.
- Not tested: real drag-and-drop into an open window (needs a desktop drag),
  and the selector on real Windows.

## 2026-12-21 - Phase 8: Dungeons & Dragons: Tower of Doom and Shadow over Mystara (CPS-2, 4 players / 4 buttons)

### Done

- **CPS-2 core** (`src/boards/cps2.c`): added all 13 *Tower of Doom* sets
  (`ddtod` ... `ddtodur1`, including the Phoenix bootleg `ddtodd`) and all 14
  *Shadow over Mystara* sets (`ddsom` ... `ddsomur1`, including `ddsomud`).
  D&D ROMs are matched by CRC, because merged zips keep shared ROMs in another
  clone's folder, sometimes under another file name. `ddsom` has 24 MB of
  graphics and a second sound ROM (`dd2.02`), so the graphics and Z80 region
  sizes are now per game; AvP sizes are unchanged. The embedded game image
  stores those sizes, and older AvP standalone exes still load.
- **4 players / 4 buttons**: CPS-2 input ports follow MAME `cps2_4p4b`:
  button 4 of P1/P2 in IN0 bits 7/15, P3/P4 in IN1 (P4 in the high byte),
  Start 4 / Coin 4 in IN2 bits 11/15. The Controls window shows P1-P4 with
  Attack, Jump, Magic / Item, Select, Coin, Start for D&D; AvP stays 3 players
  / 3 buttons and Leland is unchanged.
- A zip opened directly (drag-and-drop) now prefers the set named by the file
  name, so `ddtod.zip` boots `ddtod` rather than the first clone in the table.
- Builder and CLI region lists hold up to 40 variants; the "other regions"
  text buffer grew to 256 bytes.
- VERSIONINFO 0.8.0.0.

### What works

- All 27 D&D sets load from the owner's merged zips with matching CRCs.
- `ddtod` and `ddsom`: CPS-2 decryption, boot, attract screens match the
  MAME 0.276 attract sequence visually; QSound DSP tables load from
  `qsound.zip`. `ddsom` attract audio plays; `ddtod` attract is silent in
  MAME 0.276 as well for the first minute.
- Scripted coin/start reaches character select (ddtod) and Stage 1 gameplay
  (ddsom). Player 4 coin + start on ddtod brings up P4's "SELECT" prompt.
- Standalone exes packed by the Linux packer and by the Windows Builder under
  Wine boot from the embedded image, including USA and Phoenix bootleg sets.
- Linux ctest 10/10. Windows exes import only built-in Windows DLLs.

### What does not work yet

- The optional **No Spell-Pause** toggle is **not implemented**. The spell
  freeze flag / routine was not located in the time spent (RAM traces during
  a Magic / Item ring opening did not isolate a cast-freeze flag), so no
  runtime patch was added rather than shipping an unverified one.
- Identifying a D&D zip fully decodes graphics for every set, which is slow
  in unoptimized builds and takes a while under Wine for `ddsom`.
- Not yet tested by the owner on Windows 10.

### Next

- Owner test of both D&D games, P3/P4 controls and the Controls window.
- Locate the spell-freeze routine and add the opt-in No Spell-Pause toggle.

## 2026-12-21 — Phase 7d: Controls dialog, half-screen default window, Alt+Enter fullscreen

The owner verified Phase 7c *Alien vs. Predator* on Windows 10: **working
flawlessly in gameplay**.

### Done

- **Shared Controls dialog** (src/app/controls_ui.c/.h, compiled into
  arcadeport and therefore into every standalone port): native Win32
  dialog with player tabs P1-P3 (model supports P4 for D&D), real action
  names (AvP: Up, Down, Left, Right, Attack, Jump, Special, Coin, Start;
  Super Off-Road: Steer Left, Steer Right, Gas, Nitro, Coin, Start),
  Keyboard and Gamepad columns. Click a cell to rebind (Esc cancels,
  Backspace clears); **Wizard: Keyboard** / **Wizard: Gamepad** step through
  every action of the active player; **Reset Player** / **Reset All**.
  Gamepad capture polls SDL_GameControllerUpdate() from a 16 ms Win32
  timer and binds on a fresh press (buttons, D-pad, sticks, triggers).
  Opened from **Controls > Controls...** in the drawn top menu bar of both
  the Leland and CPS-2 runtimes (Windows builds).
- Bindings saved as bind_key_p<N>_<action> / bind_pad_p<N>_<action> in
  the portable .ini beside the exe and applied as soon as the dialog
  closes. Until the dialog has been used once (no bind_* lines), the old
  Phase 7c input code paths run unchanged.
- **Default window size**: first launch (no saved win_w/win_h) uses a
  client width of half the usable screen width with a 4:3 game area
  (clamped to 75% of the usable height), centered: 960x720 game area on
  1920x1080. Saved sizes are still respected. CPS-2 now also saves
  win_w/win_h on exit.
- **Fullscreen (Windows)**: Alt+Enter toggles SDL_WINDOW_FULLSCREEN_DESKTOP
  in both runtimes; the drawn top menu bar is hidden while fullscreen so the
  4:3 picture fills the screen with letterboxing, and comes back on leaving.
  Video menu item reads "Fullscreen (Alt+Enter)".
- VERSIONINFO 0.7.3.0 on both exes.

### Verified

- Linux: 10/10 tests pass.
- MinGW build: objdump -p shows only built-in Windows DLLs on both exes.
- Wine + Xvfb (1920x1080): AvP and Super Off-Road both open at 960x742
  (960x720 game area + 22 px menu bar). The Controls dialog itself was not
  clicked through under Wine; owner test on Windows 10 pending.

## 2026-12-21 — Phase 7c: CPS-2 sprite order & mask fixes, Win32 menu bar, drag-and-drop avsp.zip

### Done

- CPS-2 video (`src/boards/cps2.c`): switched sprite draw order from reverse to
  forward (`0 .. last`, matching MAME CPS-2 so later sprites overwrite earlier
  ones; title screen `vs.` pixel diff against MAME dropped to 0), and replaced
  the invalid `& (GFXRAM_WORDS - 1)` mask (`0x18000` is not a power of two) with
  `% GFXRAM_WORDS`.
- CPS-2 Win32 runtime (`src/app/cps2_run.c`): added the full Win32 top
  configuration menu bar, `WM_SIZING` 4:3 resize lock, integer scaling / CRT
  scanlines toggles, and controller setup to match Leland ported `.exe`s.
- Drag-and-drop (`src/app/arcadeport.c`): added UTF-16 `CommandLineToArgvW`
  handling for zips dropped onto `arcadeport.exe` and CPS-2 detection on
  `SDL_DROPFILE` when dropping `avsp.zip` onto an open window.
- Built clean MinGW-w64 `arcadeport.exe` and `ArcadePortBuilder.exe` with static
  zlib (`objdump -p` verified: built-in Windows system DLLs only, zero
  `zlib1.dll` / `SDL2.dll` / MinGW DLLs).

### What works

- All 10 Linux unit tests pass; Windows Phase 7c binaries built cleanly with
  only built-in Windows DLL imports.
- CPS-2 title screen `vs.` matches MAME with 0 differing pixels after forward
  sprite order fix.

### What does not work yet

- Needs owner's retest on real Windows 10 for Stage 1 AvP gameplay (layering,
  body parts, 30 Hz shadows), Win32 menu bar on ported AvP `.exe`, and
  drag-and-drop `avsp.zip`.

### Next

- Verify Phase 7c on Windows 10; if any CPS-2 Stage 1 visual glitches remain,
  capture the exact frame and compare against MAME.

## 2026-12-21 — Phase 7b fix: static zlib (no zlib1.dll)

### Done

- Owner test of `arcadeport-windows-phase7b.zip` on Windows 10: Kaspersky no
  longer flagged `ArcadePortBuilder.exe`, but `arcadeport.exe` stopped with
  "The code execution cannot proceed because zlib1.dll was not found."
- Cause: `find_package(ZLIB)` chose the MinGW import library `libz.dll.a`,
  so `arcadeport.exe` and `ArcadePortBuilder.exe` both imported `zlib1.dll`.
- Fix: `CMakeLists.txt` sets `ZLIB_USE_STATIC_LIBS ON` for MinGW, linking
  `libz.a` into both exes.

### What works

- `objdump -p`: `arcadeport.exe` imports ADVAPI32, GDI32, IMM32, KERNEL32,
  msvcrt, ole32, OLEAUT32, SETUPAPI, SHELL32, USER32, VERSION, WINMM.
  `ArcadePortBuilder.exe` imports COMCTL32, comdlg32, GDI32, KERNEL32,
  msvcrt, ole32, SHELL32, USER32. No zlib1/SDL2/libgcc/winpthread/libstdc++.
- Linux ctest 10/10.
- Wine with `WINEPATH=""`: Builder starts and identifies avsp.zip, ports it;
  `arcadeport.exe` opens its window; the ported AvP_Europe.exe runs 300
  frames from its embedded image.
- Release `v0.7.1-phase7b` zip replaced with the fixed build.

### What does not work yet

- The fixed zip still needs the owner's check on Windows 10.

### Next

- Owner retest of the updated Phase 7b package on Windows 10.

## 2026-12-20 — Phase 7b: antivirus-clean Builder, external runtime and compatibility table

### Done

- Cause of the Kaspersky `VHO:Trojan-PSW.Win64.Coins.gen` false positive on
  the Phase 7 `ArcadePortBuilder.exe`: the Builder embedded the whole
  `arcadeport.exe` (RT_RCDATA 100, 2,514,944 bytes) and the compressed
  `compat.zz` (RT_RCDATA 201, 382,443 bytes), and had no VERSIONINFO.
- `src/gui/builder.rc.in`: resources 100 and 201 removed; manifest kept.
- `src/gui/builder_win32.c`: Port reads `arcadeport.exe` from the Builder's
  own folder (`GetModuleFileNameW`); if it is missing the log says to keep
  `arcadeport.exe` beside `ArcadePortBuilder.exe`. The compatibility view
  reads `compat.zz` from the same folder; if it is missing the box shows a
  note instead of failing.
- VERSIONINFO 0.7.1.0 (CompanyName DimensionSlide, ProductName ArcadePort
  Toolkit) added to `ArcadePortBuilder.exe` and, via the new
  `src/runtime/arcadeport.rc.in`, to `arcadeport.exe`. CMake copies
  `compat.zz` next to the exes in the Windows build folder.
- Phase 7 entry moved above Phase 6 (newest first). `AGENTS.md` and
  `HANDOFF.md` added for agent handoff.
- ROM-free package `arcadeport-windows-phase7b.zip` published as GitHub
  Release `v0.7.1-phase7b`.

### What works

- `ArcadePortBuilder.exe`: 3,765,760 -> 869,376 bytes. PE resources: only
  RT_MANIFEST and RT_VERSION (no RT_RCDATA). `arcadeport.exe` has RT_VERSION.
- ctest on Linux: 10/10.
- Wine 10, clean folder with the three files: Builder starts, identifies
  avsp.zip, compatibility view filled from `compat.zz`; `--port` builds
  AvP_Europe.exe and SuperOffRoad.exe, both with the APGX trailer and both
  booting headless with correct pictures. Without `arcadeport.exe` Port logs
  the missing-runtime message; without `compat.zz` the note appears.

### What does not work yet

- Not yet confirmed on real Windows 10 with Kaspersky (unsigned MinGW exes
  can still occasionally be flagged by heuristics).
- CPS-2 AvP still awaits the owner's Windows 10 check.

### Next

- Owner test of the Phase 7b package on Windows 10.
- See HANDOFF.md for the remaining CPS-2 follow-ups.

## 2026-12-20 — Phase 7: Capcom CPS-2 (Alien vs. Predator), region picker, compatibility view

- CPS-2 core (`src/boards/cps2.c`, `cps2crypt.c`, `qsound_hle.c`, Musashi 68000): all six merged
  AvP regions (avsp, avspu, avspj, avspa, avsph, avspd) load with MAME CRC checks and the user's key.
- Video checked against MAME 0.276 snapshots: palette page mask, pixel plane order and the
  CPS-2 sprite/layer priority model now follow MAME; 109 of 120 attract/game snapshots match exactly,
  the rest differ only in small blinking/animation details within a few frames.
- QSound HLE stereo audio with the DSP tables from the user's own qsound.zip (dl-1425.bin);
  channel levels and waveforms line up with MAME's 48 kHz capture.
- `arcadeport.exe` runs CPS-2: embedded APGX standalone images or a dropped zip, 4:3 smooth resize,
  stereo audio, FPS overlay, timing log, .ini/.nv, beat-'em-up keys.
- `arcadeport-pack` and ArcadePort Builder list every supported region/version in a merged zip
  (avsp: six regions; offroadt: Track-Pak / Track-Pak 2P). The Builder has a Region/Version dropdown.
- Builder "Compatibility by system" view: Windows, PlayStation, Saturn, Saturn + 4 MB, Dreamcast,
  Nintendo 64, Yes/Maybe/No with a short reason and whether one-click porting is implemented.
  Backed by `src/gui/compat.zz` from `tools/make_compat.py` (analyzer output, no ROM data).
- Fixed: standalone CPS-2 images stored already-unshuffled graphics and were unshuffled twice;
  Windows tmpfile() is replaced by a temp file in the exe folder.

## 2026-12-16 — Phase 6: smooth 4:3 resize and the ArcadePort Builder GUI

### Done

- Phase 5 standalone builds checked on Windows 10 by the owner: both work.
- Smooth 4:3 resize: while a restored window is dragged, its border is
  locked so the game area under the menu bar stays exactly 4:3 and the
  picture fills it with no bars. Windows: the SDL window procedure is
  subclassed for WM_SIZING (frame from AdjustWindowRectEx, the dragged
  WMSZ_* edge decides which side follows, corners keep the larger side,
  320x262 minimum), and an SDL event watch repaints the picture during the
  modal drag loop. Other systems: snap to 4:3 150 ms after a resize settles.
  Maximized and fullscreen keep the centred picture with bars. Older inis
  with a non-4:3 size are snapped on start.
- integer_scale now defaults to 0 (still under Video > Integer scale).
  Nearest-neighbour scaling is unchanged.
- New shared module src/app/packcore.c (+ include/arcadeport/packcore.h):
  zip identification from the central directory (ROM names, sizes, CRCs
  against the MAME set, file name as tie-break), friendly messages for
  damaged, unsupported or incomplete zips, UTF-8 paths with wide-char file
  APIs on Windows, and the pack step (refuses CRC mismatches). The board
  loader gained leland_load_zip_mem and leland_rom_crc.
- arcadeport-pack uses packcore: the set can be left out (auto), and
  --identify prints the check. Each output now has "<name> README.txt".
- ArcadePort Builder (src/gui/builder_win32.c): native Win32 GUI with common
  controls v6, Segoe UI, DPI aware. Drop a zip (or Browse), see game, board
  and ROM check, pick the target (Windows; PlayStation, Saturn, Dreamcast,
  N64 shown as coming soon), output folder (default "ported" beside it) and
  file name, Port, then Open output folder or Play. The clean runtime is
  embedded as resource 100, so the builder is one exe (2.1 MB) with no ROM
  data. Also: builder <zip> [--out dir] --port.
- New unit test test_packcore (synthetic zips only).

### What works

- Xvfb: drags to 1000x520, 500x700, 853x600 and the minimum snap to 4:3
  with zero bar pixels; maximize letterboxes; restore returns to the saved
  4:3 size; integer scale still toggles.
- Wine 10 with Wine-drawn frames (so WM_SIZING runs): right, bottom, corner
  and left-edge drags stay 4:3 with zero bar pixels; maximized start shows
  bars; ini keeps win_w, win_h, maximized, integer_scale.
- Builder under Wine: identifies offroad.zip and offroadt.zip (all 23 / 25
  ROMs, CRCs match), explains an unsupported zip, ports both. The ported exes
  give frames and WAV byte-identical to phase 5 over 3000 scripted frames.
- ctest: 10/10.

### What does not work yet

- WM_SIZING lock and the Builder still need a check on real Windows 10.
- Under Wine with a window manager in charge of the frame, resizes come from
  the WM and are not locked (bars appear); real Windows always sends WM_SIZING.

### Next

- Owner test of ArcadePort Builder with the real zips on Windows 10.

## 2026-12-16 — Phase 5: resizable window and standalone exe packer

### Done

- Phase 4e checked on Windows 10 by the owner: 65.9-66.0 game fps (100%),
  3.2-4.2 ms per game frame, 0 audio underruns after start-up.
- Resizable window: drag any edge or corner, maximize and restore. The 4:3
  picture is centred under the menu bar with side or top/bottom bars.
  New Video > Integer scale (on by default; off = fill the space). Video >
  Window size Nx snaps the window to 1x-4x. Minimum client size 320x262
  (1x picture + menu bar). Menu slots narrowed to 64 px so the menu bar fits
  at 320 wide; menu boxes are kept inside the window. The FPS display sits in
  the top-right corner of the picture (1x text when the picture is 1x).
  Windows DPI awareness is on (per-monitor v2), so nothing is bitmap-stretched.
- Ini: new keys win_w, win_h (restored size), maximized, integer_scale. A
  maximized window reopens maximized and Restore returns to the saved size.
  The ini and log are now named after the exe (arcadeport.exe still uses
  arcadeport.ini).
- Save data: EEPROM and battery RAM go to <set>.nv next to the exe (on exit,
  Reset, before another zip is loaded, every 30 s). New board API
  leland_nvram_size/save/load, with a unit test. Headless runs do not touch it.
- arcadeport-pack rewritten as a bring-your-own-zip standalone builder:
  output named SuperOffRoad.exe / SuperOffRoadTrackPak.exe (or --name),
  README.txt for the user, SDL2.dll copied only for a dynamic runtime,
  boot.c only with --emit-c. The game image now also carries the zip's EEPROM
  image (APG1 block with 6 regions; 5-region images still load).
- Standalone mode: window titled "Super Off-Road" / "Super Off-Road Track-Pak",
  Game > Load zip removed, dropped files ignored.
- CMake option ARCADEPORT_STATIC_SDL2 links SDL2, libgcc and winpthread into
  arcadeport.exe (1.9 MB stripped). Imports are Windows system DLLs only.
- docs/WINDOWS.md rewritten (build, window, ini keys, packer, headless runs);
  README updated.

### What works

- Under Xvfb (xfwm4): drag-resize to 1000x520, 500x700, 700x600, clamp at
  320x262, maximize (1280x960 at 4x), restore, relaunch maximized, restore to
  the saved size. Picture position and size match the expected fit in every
  case, with integer scale on and off; menu clicks and the FPS display stay
  in place.
- Packed exe = embedded ROM payload run by the same interpreter (not a static
  recompilation). 3000 scripted frames and the WAV are byte-identical to the
  zip path and to 4e, on Linux and for the static Windows exe under Wine 10.
  Setup frames still match MAME pixel for pixel.
- Static Windows exe under Wine: SDL picks the WASAPI driver, 66.0 fps (100%),
  about 2 ms per game frame, 0 underruns after start-up, resize and maximize work.

### What does not work yet

- The static build and the window behaviour still need a check on real
  Windows 10 (Wine is not Windows).
- The race frames still differ from MAME around the trucks, as before.

### Next

- Owner test of the standalone builds on Windows 10: resize, maximize,
  ini and .nv persistence, sound.

## 2026-12-15 — Phase 4e: speed fix, FPS display, sound compared with MAME

### Done

- Frame pacer: removed the audio-queue correction added in 4d. It took one
  pending game frame away on every pass of the window loop while the audio
  queue held more than 6000 samples. Without vsync the loop runs hundreds of
  times a second, so the game could be held well below real speed. Game speed
  now follows the clock at 65.95 Hz only. If the audio queue runs low
  (under 1000 samples) one extra frame is still run, which can only speed
  things up for a moment.
- FPS display in the top right corner of the game area, drawn on the window
  only (frame dumps stay clean): game frames per second and speed against
  65.95 Hz, e.g. "66.0 FPS 100%". On by default, toggled with F11 or Video >
  FPS display, saved as show_fps in the ini.
- arcadeport.log gets a timing line every 5 s: game fps, speed %, present
  fps, host ms per game frame (average and max), audio queue fill, and audio
  underruns.
- Longer comparison with MAME 0.276 (45 s scripted run with coin, start,
  nitro taps, gas and steering, both sets, same inputs).

### What works

- Under Xvfb the window runs at 66.0 game fps (100%), about 1.9 ms of host
  time per game frame.
- Host cost on Linux, 3000 frames: 1.80 ms/frame before the sound board
  (71ed0fb), 2.37 ms/frame now. Far below the 15.2 ms budget.
- Sound: log-spectrogram correlation with MAME 0.945 (offroad) and 0.960
  (offroadt). Every band from 30 Hz to 7 kHz is within about 1 dB of MAME;
  9-12 kHz is about 2 dB louder. No missing source found: the master AY-8910
  registers stay 0 and the two scanline DACs never change in this run, and
  all six 8-bit DACs plus the 10-bit DAC are written. Audio output is
  byte-identical to 4d.

### What does not work yet

- The slowdown is not reproduced on Windows here (no working Wine). The
  pacer bug is the likely cause; the FPS display and timing log will show it.
- Windows build is cross-compiled only.

### Next

- The owner is to retest with the FPS display on and send arcadeport.log.

## 2026-12-15 — Phase 4d: sound board emulated, audio matches MAME

### Done

- Found why there was no sound: the 80186 sound board was only a stub. Its
  program moves the 80186 control block into memory at 20300h (relocation
  register 9203h), but we only decoded it in I/O space, so its chip-select,
  timer, DMA and interrupt setup never landed. On top of that there were no
  8254 PITs, no DMA pacing, and audio was sampled once per frame, so even a
  working board would have produced a flat line.
- New `src/boards/leland_snd.c`: 80186 interrupt controller, timers
  and DMA, the control block in I/O or memory, peripheral chip selects, two
  8254 PITs at 4 MHz (PIT 0 outputs 0/1 drive the DMA requests, the other
  outputs are the DAC ready lines the program polls), six 8-bit DACs with
  volume, the 10-bit DAC paced by timer 0, and a box-filtered 44.1 kHz mix.
  MAME 0.276 leland_a.cpp and i186.cpp used as the hardware reference.
- The 80186 bus can now pass whole 16-bit OUTs and word writes (the control
  block and the 10-bit DAC need them). Old callers are unchanged.
- Board timing fixed: the screen runs at 65.95 Hz (14.318 MHz / 2 over
  424 x 256), not 60. The Windows window now runs board frames on that clock
  and is nudged by the audio queue. The audio device opens at 44.1 kHz and
  the log notes the driver, rate and buffer.
- Added `--dump-wav FILE` to the headless runner (mono 16-bit, 44.1 kHz).

### What works

- Music, engine and effects on both sets. Same scripted run against MAME
  0.276 `-wavwrite`: length 21.23 s vs 21.24 s; per-second loudness envelope
  correlation 0.94 (offroadt) and 0.95 (offroad); race RMS within 2-6%;
  energy per frequency band within a few percent from 0 to 16 kHz.
- Graphics unchanged: setup frames still pixel-identical to MAME.

### What does not work yet

- Not sample-exact: the 80186 is charged a flat 7 clocks per instruction,
  and PIT modes 1/5 gate inputs are not modeled (the game uses mode 2).
- The master board's AY-8910 and its two scanline DACs are mixed in but not
  checked against MAME (MAME's output for this run is all 80186 board).
- Windows audio not heard by me; the build is cross-compiled only.

### Next

- The owner is to retest sound on Windows; then wheel and pedal feel.

## 2026-12-15 — Phase 4c: track background fixed, headless input script

### Done

- Found the cause of the garbled track: the background tile decoder read the
  gfx ROM bits the wrong way round. MAME's tile layout puts pixel x on bit
  7-x of the row byte and treats the first third of the ROM region as the
  most significant pen bit; we used bit x and made it the least significant.
  Each 8x8 tile came out mirrored with its colours scrambled.
- Added `--script` to the headless runner, e.g.
  `--script "f150-160:coin1,f200-205:start1,f900-:gas1"` (fA-B holds
  frames A to B, fA- holds from A on). Names: coin1-3, start1-2, nitro1-3,
  gas1-3, left1-3, right1-3.
- Drove ours and MAME 0.276 (Lua input) with the same coin, button and pedal
  timing on both sets.

### What works

- Both sets reach a race. Race frames at 300, 450 (setup screens) and 600
  (offroadt) match MAME pixel for pixel. Offroad (Fandango) at frame 600 differs
  by 365 of 76800 pixels and later frames by about 1200-1700, all inside the
  boxes around trucks (computer-driven trucks diverge in timing), none on the
  track or HUD.

### What does not work yet

- No sound check yet, no wheel or pedal feel check (only a fixed full-gas
  pedal was tried), and the Windows build is still untested on real Windows by
  me.
- Background scroll and bank are read once per frame, while MAME updates them
  per scanline. No visible difference on the frames compared, but a
  mid-frame split would show up if a track uses one.

### Next

- The owner is to retest `arcadeport-windows-phase4c.zip`.
- Sound, then control feel.

## 2026-12-15 — Phase 4b, step 4: checked against MAME, Windows build

### Done

- Compared our frames with MAME 0.276 snapshots of the same two zips
  (`offroad`, `offroadt`): the hints screen at frame 599 and 1499 matches
  MAME's pixel for pixel (0 differing pixels out of 76800) in both sets.
- Rebuilt the Windows toolkit zip with mingw-w64 (SDL2 2.30.10, zlib linked
  in statically). Toolkit binaries only, no game data.

### What works

- Both sets boot on the Linux headless runner to the title and hints
  screens, identical to MAME on the frames compared.

### What does not work yet

- The Windows build is untested on a real Windows machine; there was no
  working Wine here to run it.
- Not checked yet: the title screen's earlier frames (fade-in timing), sound
  output against MAME, coin/start input, the demo race and the race itself.
  The hints screen waits for a coin in MAME too, so frame compare stops being
  useful past it without simulated input.

### Next

- Feed coin and start into the headless runner, compare the car-select and
  race screens, then listen to the audio.

## 2026-12-15 — Phase 4b, step 3: 93C46 read timing, Track-Pak boots

### Done

- The EEPROM model put out two zero bits before the first data bit. A real
  93C46 drives one 0 on the clock that latches the last address bit and
  then shifts out bit 15 on the very next clock. The Track-Pak (`offroadt`)
  reads its EEPROM at boot and read every word one bit late, so it never
  accepted the contents and restarted its start-up. Fixed to one dummy
  bit, plus sequential reads (the next word follows if clocking continues).
- The unit test was written to the old timing; it now checks one dummy bit.

### What works

- `offroadt` (Track-Pak) now draws the "Ironman Off Road, The New Track Pak"
  title picture at frame 71 and then the hints screen, like MAME.
- `offroad` (base) still shows its title and hints. Both sets stay on the
  hints screen (the game's attract loop) through 600 frames.

### What does not work yet

- Only the first screens have been checked, by eye against MAME snapshots.
  Palette fades, the car-select and race screens, sound output and input
  have not been looked at. The attract loop does not yet move on from the
  hints screen to the demo race within 600 frames (MAME is the same speed
  at this point, so this is probably fine).

### Next

- Run longer (several thousand frames), compare against MAME, then check
  coin and start input and the race.

## 2026-12-15 — Phase 4b, step 2: block I/O steps one byte at a time

### Done

- The Z80 core ran a whole `OTIR` / `LDIR` / `INIR` / `CPIR` (and the
  decrementing forms) inside one step. The Leland master's video port is a
  latched port that takes one byte per instruction, so only the last byte of
  the master's `OTIR` command block reached video RAM and the slave never saw
  a command. Block instructions now do one iteration per step and rewind the
  PC while repeating (21 T-states per repeat, 16 on the last), as the real
  chip does.
- Found by comparing our port trace with a MAME run of the same zip: the
  master's video address stayed put during the command write.

### What works

- `offroad` (the base set) now shows the "Ironman Ivan Stewart's Super Off
  Road" title picture at about frame 19 and the hints screen after it. It
  looks like MAME's screen.
- Master PC settles in the `6380`..`638c` wait loop, the same place MAME's
  master sits on that screen. zexdoc, zexall and the other 7 tests pass.

### What does not work yet

- `offroadt` (Track-Pak) is not right: it shows flat colour and black
  frames and its master keeps cycling through `37cb` / `0c55`.

### Next

- Trace `offroadt` against MAME.

## 2026-12-15 — Phase 4b, step 1: the slave Z80 now runs

### Done

- Master output 0x09 released the slave from reset but never cleared its
  halted flag, so the slave sat at PC 0000 forever and the master's
  start-up handshake never got its reply. Releasing reset now clears it.
- CRC entries for `03-25016-0x.u58t` and `03-25017-0x.u59t` (the MAME
  list has them), so the log no longer says "unchecked".
- `arcadeport.log` is started fresh on each run instead of appended to.

### What works

- With a real Off Road zip the slave now runs real code (its PC moves
  through `00b9`, `010d`, `10b3`..`10cd`, `1612`) and the master leaves the
  `61f6` / `6426` timeout loop. All 8 tests still pass.

### What does not work yet

- Frames are still fully black after 600 frames on both sets. MAME shows
  the Ironman Off Road title within about two seconds.

### Next

- Trace the master against MAME to see what it waits on now.

## 2026-12-15 — Phase 4: toward the Off Road title

### Done

- 93C46 serial EEPROM on the master output latch. Idle data-out is high.
  With no `eeprom-offroad.bin` in the zip the image is erased (`0xFF`) plus
  the serial bytes the Leland driver documents for Off Road. If that file
  is in the zip, it replaces the default.
- Two AY-3-8910 chips on the master data port, mixed with the 80186 DACs
  and the scanline DACs into the SDL audio.
- Master IRQ every 16 scanlines starting at line 8. Coin switches raise
  NMI at vblank. Master video-port writes are latched until the next
  instruction.
- 80186 INT0 and INT1 are rising edges to vectors `0x0C` and `0x0D`. A
  timer-0 max count requests vector `0x08`. A running DMA channel copies
  one byte onto a DAC. A read of the sound response runs the 80186 a
  short way first so the latch handshake is not always the old value.
- `--frames N --dump-frames DIR --trace` runs headless and writes PPM
  frames plus `arcadeport.log` (ROM found/missing, CRC, and PCs when the
  frame is blank). Dragging a zip onto the window was already accepted;
  it now writes the same log.

### What works

- `test_leland` covers a 93C46 read, an AY tone, 8 to 20 master IRQs in
  one frame, and an 80186 interrupt at vector `0x0C`.
- A synthetic zip dumps three blank PPMs and the log names the CRC
  mismatches and the halted PCs. `arcadeport --demo` still passes.

### What does not work yet

- No real Off Road zip was run here, so the title screen was not seen.
  The default EEPROM is not the MAME `eeprom-offroad.bin` image. DMA and
  the 80186 timers are not cycle-accurate, and the AY envelope is a
  short approximation. A real zip can still sit on a blank frame; the
  log is what says where the CPUs are.

### Next

- Dump 300 frames from `offroadt.zip` with the command in
  `docs/WINDOWS.md` and compare a late PPM to a MAME snapshot.

## 2026-12-15 — Phase 3, step 3: pack command and Windows notes

### Done

- `arcadeport-pack` reads a zip you already own and writes a private folder
  with an exe that has the rotated image appended, plus the translated
  master entry in `boot.c`. `packed/` is gitignored.
- `tools/frame_compare.py` compares two raw frames. `docs/WINDOWS.md` is
  the procedure for a mingw build, the menu, and a later MAME snapshot.

### What works

- A synthetic zip of the right file names and sizes packs, and the
  resulting exe `--check` loads the embedded image and steps the CPUs.

### What does not work yet

- The packed exe runs the interpreters. `boot.c` is not linked into the
  hot path. A real zip still does not boot. See step 1.

### Next

- EEPROM, AY tones, and 80186 interrupts, then a real frame compare.

## 2026-12-15 — Phase 3, step 2: SDL shell

### Done

- `arcadeport` opens a window with a menu bar: Game, Controls, Video,
  Audio, Options. Zip load is a typed path or a drop. Pads use the left
  stick, right trigger and A button. Keys default to arrows, Z and X.
  Settings are written to `arcadeport.ini` next to the exe. CRT strength
  darkens every other line at present time. `--demo` paints a synthetic
  frame without a zip.

### What works

- `--demo` and `--demo --dump` match the expected red pixel. The pack
  check below loads a synthetic image through the same exe.

### What does not work yet

- The menu has been built and the demo frame checked. A real game still
  does not boot, so the menus have not been exercised against one.

### Next

- The pack command.

## 2026-12-15 — Phase 3, step 1: Leland board

### Done

- Added `leland_create` for offroad, offroadt and offroadt2p. Master and
  slave Z80 maps, the Off Road bank list, battery RAM, palette view, video
  address ports, scroll, the wheel dial, pedals, nitro, coins and the
  service switch. The 80186 command latch and eight DAC channels are wired.
  One frame is 320x240 at the 65.955649 Hz raster (90970 Z80 T-states).

### What works

- `test_leland` passes: a synthetic master ROM paints a palette pixel, a
  rotated bank byte lands in the right place, a wheel delta is readable,
  the 80186 echoes the command latch, and two cold frames compare equal.

### What does not work yet

- Nothing has been run from a real game zip. EEPROM is stuck high, the AY
  chip only latches port A for the graphics bank (no tones), video writes
  are not delayed, and the 80186 does not take external interrupts or run
  DMA. A real ROM is not expected to boot yet.

### Next

- SDL shell, zip load, and the Windows pack command.

## 2026-12-15 — Phase 2, 80186 translator

### Done

- Added an 80186 real-mode translator with the same shape as the Z80 one:
  decoder, interpreter, C emitter, and a byte-wide memory and I/O bus.
  Segment:offset addressing wraps at 1 MiB. Prefixes, REP string ops, and
  the 80186 additions (PUSHA/POPA, ENTER/LEAVE, BOUND, PUSH imm, IMUL imm,
  immediate shifts, INS/OUTS) are implemented.
- Flag results for the shared ISA follow the 8086 silicon behavior in the
  MIT-licensed SingleStepTests 8086 v1 suite, including flags Intel left
  undefined.
- Added a hardware-layer stub for the 80186 timer, interrupt controller, DMA,
  and chip-select registers, and a work-in-progress Leland sound latch
  (Z80 command at I/O 0xF2/0xF4, six DAC channels). No samples are mixed yet.
- Moved `I80186` from planned to supported in `config/scoring.toml`.

### What works

- `ctest` i186 unit tests and the emitter round trip pass. The round trip
  compiles `mov ax,0` / `add ax,10` / `hlt` and matches the interpreter,
  including flags.
- Single-step sample, 8 cases per published opcode file, 0 failures:

  | Group | fail/ran |
  | --- | --- |
  | alu | 0/472 |
  | alu-imm | 0/256 |
  | shift | 0/256 |
  | mul-div | 0/64 |
  | string-moffs | 0/128 |
  | inc-dec | 0/128 |
  | push-pop | 0/120 |
  | jcc | 0/128 |
  | control | 0/96 |
  | mov-group | 0/96 |
  | mov-imm | 0/128 |
  | loop-io-branch | 0/128 |
  | convert-flags | 0/120 |
  | inc-call-push | 0/80 |
  | group-f | 0/120 |
  | shift-bcd | 0/32 |
  | total | 0/2352 |

- Off Road and Track-Pak now score `yes` on Windows. PS1, Saturn, Saturn
  with the 4 MiB cart, and Dreamcast stay `maybe` (65.96 Hz, and paging on
  the small machines). N64 stays `no`.

### What does not work yet

- The official 80186 single-step repository is only a title page, so the
  80186-only opcodes are covered by unit tests, not by silicon traces.
  8086 alias encodings of those opcodes (60-6F, C0, C1, C8, C9) and PUSH SP
  (8086 pushes the already-decremented SP) are skipped. ESC/FPU opcodes
  D8-DF are skipped. v1 publishes no file for WAIT, HLT, the prefix bytes,
  or FE forms other than INC/DEC.
- The peripheral block stores registers and ticks a timer. It does not run
  DMA or prioritize interrupts.
- The Leland DAC path does not produce audio, and no game boots.

### Next

- Drive the 80186 from the Off Road sound map and compare a RAM trace.
- Fill in DMA and the interrupt controller once a sound trace needs them.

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
