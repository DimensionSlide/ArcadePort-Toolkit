#ifndef ARCADEPORT_BOARDS_LELAND8_H
#define ARCADEPORT_BOARDS_LELAND8_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* WORK IN PROGRESS. Leland 8-bit board profile, Off Road / Track-Pak shape.
   Nothing here emulates video or sound yet. The tables are the memory map
   the CPU translators will bind to the hardware layer.

   Summarized from the board notes and address-map structure in MAME 0.289
   src/mame/cinematronics/leland.cpp (BSD-3-Clause). That file was used as a
   hardware reference. No MAME source is copied into this header. The machine
   configuration used by offroad and offroadt is the "lelandi" setup: the
   Redline-style master map, the large slave map, and the 80186 sound block.

   Clocks, from the same reference and from MAME 0.289 -listxml:
   - master Z80 and slave Z80: 12 MHz crystal divided by 2 = 6 MHz
   - 80186: 16 MHz pin clock, internal divide by 2
   - AY-3-8910: 10 MHz / 6, one socket populated
   - raster: 320x240 at 65.955649 Hz (listxml). That is the refresh case
     the architecture doc uses for 60 Hz targets.
*/

typedef enum leland_cpu {
    LELAND_CPU_MASTER = 0,
    LELAND_CPU_SLAVE = 1,
    LELAND_CPU_SOUND_80186 = 2,
    LELAND_CPU_COUNT = 3
} leland_cpu;

typedef enum leland_space {
    LELAND_SPACE_PROGRAM = 0,
    LELAND_SPACE_IO = 1
} leland_space;

typedef enum leland_kind {
    LELAND_ROM = 0,
    LELAND_RAM,
    LELAND_NVRAM,
    LELAND_BANK,
    LELAND_PALETTE,
    LELAND_MMIO,
    LELAND_UNMAPPED
} leland_kind;

typedef struct leland_window {
    uint32_t start;
    uint32_t end;
    leland_kind kind;
    const char *name;
} leland_window;

/* Master program space. Battery RAM, when its view is enabled, replaces
   A000-DFFF. Palette RAM, when its view is enabled, occupies F000-F3FF.
   Both views are toggled by the game; the windows below are the Off Road
   decode, not a cycle-accurate implementation. */
static const leland_window leland_master_program[] = {
    {0x0000, 0x1fff, LELAND_ROM, "master ROM"},
    {0x2000, 0x9fff, LELAND_BANK, "master bank window"},
    {0xa000, 0xdfff, LELAND_ROM, "master ROM, overlaid by battery RAM when enabled"},
    {0xe000, 0xefff, LELAND_RAM, "shared main RAM"},
    {0xf000, 0xf3ff, LELAND_PALETTE, "palette RAM when the palette view is enabled"},
    {0xf800, 0xf801, LELAND_MMIO, "master video address"},
};

/* Master I/O is 8-bit. Off Road installs two video windows on purpose. */
static const leland_window leland_master_io_offroad[] = {
    {0x00, 0x1f, LELAND_MMIO, "master video RAM port window"},
    {0x40, 0x5f, LELAND_MMIO, "second master video RAM port window"},
    {0x80, 0x8f, LELAND_MMIO, "output latch"},
    {0x80, 0x9f, LELAND_MMIO, "input port"},
    {0xc0, 0xcf, LELAND_MMIO, "second output latch"},
    {0xc0, 0xdf, LELAND_MMIO, "second input port"},
    {0xf0, 0xf0, LELAND_MMIO, "bank switch"},
    {0xf2, 0xf2, LELAND_MMIO, "80186 response / command low"},
    {0xf4, 0xf4, LELAND_MMIO, "80186 command high"},
    {0xf8, 0xf8, LELAND_MMIO, "wheel 3"},
    {0xf9, 0xf9, LELAND_MMIO, "wheel 1"},
    {0xfb, 0xfb, LELAND_MMIO, "wheel 2"},
    {0xfd, 0xff, LELAND_MMIO, "analog key"},
};

/* Track-Pak uses a different I/O base (video at 0x80, inputs at 0x40).
   The program map matches Off Road. */
static const leland_window leland_master_io_offroadt[] = {
    {0x40, 0x4f, LELAND_MMIO, "output latch"},
    {0x40, 0x5f, LELAND_MMIO, "input port"},
    {0x80, 0x9f, LELAND_MMIO, "master video RAM port window"},
    {0xf0, 0xf0, LELAND_MMIO, "bank switch"},
    {0xf2, 0xf2, LELAND_MMIO, "80186 response / command low"},
    {0xf4, 0xf4, LELAND_MMIO, "80186 command high"},
    {0xf8, 0xf8, LELAND_MMIO, "wheel 3"},
    {0xf9, 0xf9, LELAND_MMIO, "wheel 1"},
    {0xfb, 0xfb, LELAND_MMIO, "wheel 2"},
    {0xfd, 0xff, LELAND_MMIO, "analog key"},
};

static const leland_window leland_slave_program[] = {
    {0x0000, 0x1fff, LELAND_ROM, "slave ROM"},
    {0x4000, 0xbfff, LELAND_BANK, "slave bank window"},
    {0xc000, 0xc000, LELAND_MMIO, "slave bank switch"},
    {0xe000, 0xefff, LELAND_RAM, "slave RAM"},
    {0xf800, 0xf801, LELAND_MMIO, "slave video address"},
    {0xf802, 0xf802, LELAND_MMIO, "raster counter"},
};

static const leland_window leland_slave_io[] = {
    {0x00, 0x1f, LELAND_MMIO, "slave video RAM ports, mirrored at 0x40"},
};

/* 80186 sound CPU, Super Off-Road / Track-Pak chip-select windows.
   Addresses are 20-bit. This is a note for the later translator, not a
   working bus decoder. */
static const leland_window leland_sound_80186[] = {
    {0x00000, 0x7ffff, LELAND_BANK, "middle chip select, 128 KiB chunks, 512 KiB"},
    {0x20000, 0x2037f, LELAND_MMIO, "peripheral chip select, 128-byte blocks"},
    {0xe0000, 0xfffff, LELAND_ROM, "upper chip select, 128 KiB"},
};

/* Video RAM is DRAM on the bottom board (64K x 4 devices), reached through
   the I/O port windows above. It is not a linear framebuffer in the Z80
   map. Background graphics ROMs are small (about 96 KiB plus PROMs).
   TODO: pixel fetch, palette view switching, and the 80186 DAC mix. */

#ifdef __cplusplus
}
#endif

#endif
