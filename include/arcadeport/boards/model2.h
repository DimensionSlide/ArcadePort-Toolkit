#ifndef ARCADEPORT_BOARDS_MODEL2_H
#define ARCADEPORT_BOARDS_MODEL2_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sega Model 2 Original — Daytona USA (Phase 18):
   Intel i960KB @ 25 MHz, Fujitsu MB86234 TGP @ 16 MHz,
   496x384 @ 57.524160 Hz (16 MHz / (656 * 424)),
   Sega System 24 2D tilemaps (4 layers, 8192-entry xBGR555 palette),
   Model 2 3D quad rasterizer, Sega Model 1 sound board (M68000 + 2x MultiPCM + YM3438),
   16 KB backup SRAM (.nv).
   Hardware behaviour follows MAME 0.276 BSD-3-Clause model2 driver
   (R. Belmont, Olivier Galibert, ElSemi, Angelo Salese). */

enum {
    MODEL2_W       = 496,
    MODEL2_H       = 384,
    MODEL2_NV_SIZE = 0x4000 /* 16 KB backup1 SRAM */
};

#define MODEL2_FPS (16000000.0 / (656.0 * 424.0)) /* 57.524160 Hz */

#define MODEL2_FIRST 700
typedef int model2_machine;

int model2_set_count(void);
int model2_is_machine(int id);
const char *model2_set_name(model2_machine m);
const char *model2_parent_name(model2_machine m);
const char *model2_title(model2_machine m);
int model2_machine_by_set(const char *set);

typedef struct model2 model2_t;

typedef struct model2_controls {
    uint8_t steer;  /* 0x00=left, 0x80=center, 0xff=right */
    uint8_t accel;  /* 0x00=released, 0xff=full gas */
    uint8_t brake;  /* 0x00=released, 0xff=full brake */
    int     coin;
    int     start;
    int     vr[4];  /* View buttons VR1..VR4 */
    int     gear;   /* 0=neutral, 1..4=gears 1..4 */
    int     service;
    int     test;
} model2_controls;

model2_t *model2_create(model2_machine m);
void model2_destroy(model2_t *b);
void model2_reset(model2_t *b);
model2_machine model2_machine_id(const model2_t *b);

int model2_load_zip_mem(model2_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int model2_load_zip(model2_t *b, const char *path, char *err, size_t errlen);
int model2_zip_set_ok(model2_machine id, const uint8_t *zip, size_t zip_size);
int model2_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);
const char *model2_load_log(const model2_t *b);
int model2_write_gamebin(const model2_t *b, FILE *out);
int model2_read_gamebin(model2_t *b, FILE *in);

void model2_set_controls(model2_t *b, const model2_controls *c);
void model2_frame(model2_t *b);
const uint32_t *model2_pixels(const model2_t *b); /* 496x384 ARGB8888 */

const uint8_t *model2_nvram(const model2_t *b);
void model2_set_nvram(model2_t *b, const uint8_t *data, size_t n);

/* Stereo interleaved int16_t audio (44100 Hz default; counts are stereo frames) */
void model2_set_audio_rate(model2_t *b, int rate);
int  model2_audio_avail(const model2_t *b);
int  model2_audio_take(model2_t *b, int16_t *out, int max_frames);
void model2_audio_drop(model2_t *b, int keep_frames);

/* Debug / verification helpers */
uint32_t model2_pc(const model2_t *b);
uint32_t model2_tgp_pc(const model2_t *b);
uint32_t model2_peek_workram32(const model2_t *b, uint32_t offset);
unsigned long model2_frames_run(const model2_t *b);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_BOARDS_MODEL2_H */
