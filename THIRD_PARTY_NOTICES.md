# Third-party notices

ArcadePort is released under the MIT License (see [LICENSE](LICENSE)). Some
files are ports, adaptations or generated tables of source code from the
[MAME](https://github.com/mamedev/mame) project, tag `mame0276`. Each MAME
source file listed below carries `license:BSD-3-Clause` in its header; the
copyright holders are the ones named on its `copyright-holders:` line.
Those files stay under the BSD 3-Clause License, reproduced at the end of
this file.

Other third-party code keeps its own license file:

- `third_party/musashi/`: Musashi 68000 core (MIT), see `third_party/musashi/LICENSE.txt`.
- `third_party/cps2crypt/`: license text for `src/boards/cps2crypt.c`, a C port of MAME's BSD-3-Clause `src/mame/capcom/cps2crypt.cpp` (Paul Leaman, Andreas Naive, Nicola Salmoria, Charles MacDonald).
- `third_party/tms5220/`: notice for the TMS5220 LPC tables, see `third_party/tms5220/NOTICE.txt`.
- `third_party/zexall/`: ZEXDOC/ZEXALL Z80 exercisers, Copyright (C) 1994 Frank D. Cringle, GPL-2.0. They are guest test programs and are not linked into ArcadePort.

## Files derived from MAME 0.276

| ArcadePort file | MAME 0.276 source | Copyright holders | Relationship |
| --- | --- | --- | --- |
| `include/arcadeport/adsp2105.h`, `src/cpu/adsp2105.c` | `src/devices/cpu/adsp2100/adsp2100.{h,cpp}` | Aaron Giles | Ported |
| `include/arcadeport/i960.h`, `src/cpu/i960.c` | `src/devices/cpu/i960/i960.{h,cpp}` | Farfetch'd, R. Belmont | Derived |
| `include/arcadeport/k053260.h`, `src/audio/k053260.c` | `src/devices/sound/k053260.{h,cpp}` | Ernesto Corvi, Alex W. Jackson | Derived |
| `include/arcadeport/konami_cpu.h`, `src/cpu/konami_cpu.c` | `src/devices/cpu/m6809/konami.{cpp,h,lst}`, `base6x09.lst`, `m6809inl.h` | Nathan Woods | Derived |
| `include/arcadeport/mb86233.h`, `src/cpu/mb86233.c` | `src/devices/cpu/mb86233/mb86233.{h,cpp}` | Olivier Galibert | Derived |
| `src/boards/model2.c` | `src/mame/sega/model2.cpp`, `model2_v.cpp`; `src/mame/sega/segaic24.cpp` | R. Belmont, Olivier Galibert, ElSemi, Angelo Salese; Olivier Galibert (segaic24) | Derived |
| `include/arcadeport/boards/model2_3d.h`, `src/boards/model2_3d.c` | `src/mame/sega/model2_v.cpp`, `model2rd.ipp` | R. Belmont, Olivier Galibert, ElSemi, Angelo Salese | Ported |
| `src/boards/simpsons.c` | `src/mame/konami/simpsons.cpp`; `k052109.cpp`; `k053246_k053247_k055673.cpp`; `k053251.cpp` | Ernesto Corvi; Fabio Priuli, Acho A. Tang, R. Belmont; David Haywood | Hardware behaviour derived |
| `src/boards/tmnt.c` | `src/mame/konami/tmnt.cpp`; `k052109.cpp`; `k051960.cpp`; `src/devices/sound/k007232.cpp`; `upd7759.cpp` | Nicola Salmoria; Fabio Priuli, Acho A. Tang, R. Belmont; Nicola Salmoria, Hiromitsu Shioya; Juergen Buchmueller, Mike Balfour, Howie Cohen, Olivier Galibert, Aaron Giles | Hardware behaviour derived |
| `include/arcadeport/audio/multipcm.h`, `src/audio/multipcm.c` | `src/devices/sound/multipcm.{h,cpp}`, `gew.{h,cpp}` | Miguel Angel Horna | Ported |
| `include/arcadeport/tms34010.h`, `src/cpu/tms34010/tms34010.c`, `src/cpu/tms34010/tms34010_ops.h` | `src/devices/cpu/tms34010/tms34010.{h,cpp}`, `34010ops.h` | Alex Pasadyn, Zsolt Vasvari (parts based on code by Aaron Giles) | Adapted |
| `src/cpu/tms34010/tms34010_fld.inc`, `tms34010_ops.inc`, `tms34010_tbl.inc`, `tms34010_gfx.inc` | `src/devices/cpu/tms34010/` | Alex Pasadyn, Zsolt Vasvari; `tms34010_gfx.inc` also Aaron Giles | Adapted; these files keep MAME's own `license:` and `copyright-holders:` lines |
| `src/boards/midtunit.c` (NBA Jam protection table) | `src/mame/midway/midtunit_m.cpp` | Alex Pasadyn, Zsolt Vasvari, Ernesto Corvi, Aaron Giles | Table taken from MAME |
| `src/boards/cps2crypt.c`, `src/boards/cps2crypt.h` | `src/mame/capcom/cps2crypt.cpp` | Paul Leaman, Andreas Naive, Nicola Salmoria, Charles MacDonald | Ported; license text in `third_party/cps2crypt/LICENSE.txt` |
| `src/audio/tms5220_tables.inc` | `src/devices/sound/tms5220.cpp`, `tms5220.h` | Frank Palazzolo, Aaron Giles, Jonathan Gevaryahu, Raphael Nabet, Couriersud, Michael Zapf | Constant tables; notice in `third_party/tms5220/NOTICE.txt` |

## ROM set tables generated from MAME

These files list ROM file names, load offsets, sizes and CRC-32 values taken
from MAME driver ROM tables or from MAME listxml. They contain no ROM data.

| ArcadePort file | MAME source | Copyright holders |
| --- | --- | --- |
| `src/boards/daytona_sets.inc` | `src/mame/sega/model2.cpp` (0.276) | R. Belmont, Olivier Galibert, ElSemi, Angelo Salese |
| `src/boards/simpsons_sets.inc` | `src/mame/konami/simpsons.cpp` (0.276) | Ernesto Corvi |
| `src/boards/tmnt_sets.inc` | `src/mame/konami/tmnt.cpp` (0.276) | Nicola Salmoria |
| `src/boards/midtunit_sets.inc` | MAME 0.276 listxml, Midway T-Unit sets | MAME project (listxml data) |
| `src/boards/atarivec_sets.inc` | Atari vector driver ROM tables | MAME project |
| `src/boards/centiped_sets.inc` | `src/mame/atari/centiped.cpp` | Nicola Salmoria |
| `src/boards/cps1_sets.inc` | `src/mame/capcom/cps1.cpp` | Paul Leaman |
| `src/boards/dkong_sets.inc` | `src/mame/nintendo/dkong.cpp` | Couriersud |
| `src/boards/frogger_sets.inc` | `src/mame/galaxian/galaxian.cpp` | Aaron Giles, Couriersud, Stephane Humbert, Robbbert |
| `src/boards/galaga_sets.inc` | `src/mame/namco/galaga.cpp` | Nicola Salmoria |
| `src/boards/invaders_sets.inc` | `src/mame/midw8080/mw8080bw.cpp`, Taito 8080bw driver | Nicola Salmoria, Tormod Tjaberg, Mirko Buffoni, Lee Taylor, Valerio Verrando, Zsolt Vasvari |
| `src/boards/pacman_sets.inc` | `src/mame/pacman/pacman.cpp` | Nicola Salmoria, Stephane Humbert |
| `src/boards/williams_sets.inc` | `src/mame/midway/williams.cpp` | Aaron Giles |

## Used as a hardware reference only

Several other board and chip files say that their behaviour follows a
BSD-3-Clause MAME driver or device used as a hardware reference, and that the
code itself is original (for example the Leland, Pac-Man, Galaga, Williams,
CPS-1, CPS-2, Donkey Kong, Space Invaders, Frogger, Centipede and Atari vector
boards, QSound HLE, DCS, and the AVG/DVG device). `src/audio/ym2151.c` and
`src/cpu/m6809.c` are original implementations written from public chip
documentation.

## BSD 3-Clause License

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
