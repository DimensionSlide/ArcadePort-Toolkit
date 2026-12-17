#ifndef ARCADEPORT_BOARDS_LELAND_H
#define ARCADEPORT_BOARDS_LELAND_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Super Off-Road / Track-Pak on the Leland "lelandi" board.
   Behavior is summarized from MAME 0.289 cinematronics/leland.cpp,
   leland_m.cpp, leland_v.cpp and leland_a.cpp, used as a hardware
   reference. No MAME source is copied.

   This is not a cycle-accurate recreation. EEPROM, AY tone synthesis,
   80186 interrupt delivery and DMA sample playback are incomplete.
   See docs/PROGRESS.md. */

enum {
    LELAND_W = 320,
    LELAND_H = 240,
    LELAND_PLAYERS = 3
};

typedef enum leland_machine {
    LELAND_OFFROAD = 0,
    LELAND_OFFROADT = 1,
    LELAND_OFFROADT2P = 2
} leland_machine;

typedef struct leland leland_t;

typedef struct leland_controls {
    /* wheel_delta is added to that player's dial once per frame.
       pedal is 0 (released) .. 255 (full). nitro/coin/start/service
       are 1 when pressed. */
    int wheel_delta[LELAND_PLAYERS];
    int pedal[LELAND_PLAYERS];
    int nitro[LELAND_PLAYERS];
    int coin[LELAND_PLAYERS];
    int start[2];
    int service;
} leland_controls;

leland_t *leland_create(leland_machine machine);
void leland_destroy(leland_t *board);
void leland_reset(leland_t *board);

/* Raw MAME-style regions, before the bank rotate. Names: master, slave,
   audiocpu, bg_gfx, bg_prom. Returns 0 on success. */
int leland_load_region(leland_t *board, const char *name,
                       const uint8_t *data, size_t size);

/* Place one ROM file inside a region. odd=1 writes every other byte
   starting at offset (80186 interleaved ROMs). */
int leland_load_bytes(leland_t *board, const char *region, uint32_t offset,
                      const uint8_t *data, size_t size, int odd);

/* Read a MAME zip the player already owns. Does not keep the zip.
   Returns 0 after the bank rotate. err receives a short reason. */
int leland_load_zip(leland_t *board, const char *path, char *err, size_t errlen);
/* Same, from a zip already in memory (the caller keeps the buffer). */
int leland_load_zip_mem(leland_t *board, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
/* MAME CRC32 of a known ROM file name (base name), 0 if unknown. */
uint32_t leland_rom_crc(const char *name);

/* Rotate master once and slave twice, matching the board init. */
void leland_finish_load(leland_t *board);

void leland_set_controls(leland_t *board, const leland_controls *controls);

/* Run one frame (about 65.955649 Hz) and draw 320x240 ARGB. */
void leland_frame(leland_t *board);

/* Run a limited number of master T-states. Used by tests. */
void leland_run(leland_t *board, int master_tstates);
void leland_render(leland_t *board);

const uint32_t *leland_pixels(const leland_t *board);
int leland_machine_players(const leland_t *board);
leland_machine leland_machine_id(const leland_t *board);

typedef struct leland_cpu_state {
    uint16_t master_pc;
    uint16_t slave_pc;
    uint8_t master_iff;
    uint16_t sound_cs;
    uint16_t sound_ip;
    uint8_t sound_halted;
    int irqs;
    int blank;
} leland_cpu_state;

void leland_read_cpu(const leland_t *board, leland_cpu_state *out);
uint8_t leland_peek_main(const leland_t *board, uint16_t offset);
void leland_load_eeprom(leland_t *board, const uint8_t *be, size_t n);
/* Save data: the 93C46 EEPROM (settings, bookkeeping) and the battery-backed
   RAM (high scores). leland_nvram_save fills leland_nvram_size() bytes;
   leland_nvram_load returns -1 if the block is not one of ours. */
size_t leland_nvram_size(void);
void leland_nvram_save(const leland_t *board, uint8_t *out);
int leland_nvram_load(leland_t *board, const uint8_t *in, size_t n);
void leland_log_clear(leland_t *board);
void leland_log(leland_t *board, const char *line);
const char *leland_load_log(const leland_t *board);

/* Sample-and-hold mix of the DAC channels. n samples, mono int16. */
void leland_mix(const leland_t *board, int16_t *dst, int n);
/* Samples (mono, 44100 Hz) rendered by the last leland_frame. */
int leland_frame_audio(const leland_t *board, const int16_t **samples);
/* Samples rendered but not yet taken by leland_mix (audio callback). */
int leland_audio_fill(const leland_t *board);
/* Real board frame rate: 14.318181 MHz / 2 / (424 * 256). */
#define LELAND_FPS 65.9495

int leland_write_gamebin(const leland_t *board, FILE *out);
/* Emit the translated master entry block. The running exe still interprets. */
int leland_emit_master(const leland_t *board, FILE *out, size_t bytes);
int leland_read_gamebin(leland_t *board, FILE *in);

/* One ROM file inside a MAME zip. offset is into the region. */
typedef struct leland_rom {
    const char *region;
    const char *name; /* exact zip entry, or a prefix ending in '-' */
    int prefix;       /* 1: match name as a prefix plus the same suffix */
    uint32_t offset;
    uint32_t size;
    int odd;          /* 1: ROM_LOAD16_BYTE on the odd addresses */
} leland_rom;

const leland_rom *leland_roms(leland_machine machine, int *count);
uint32_t leland_region_size(leland_machine machine, const char *name);

#ifdef __cplusplus
}
#endif

#endif
