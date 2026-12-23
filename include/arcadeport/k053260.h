/*
 * Konami 053260 KDSC — 4-voice PCM/KADPCM sound chip + host comm ports.
 * Derived from MAME 0.276 devices/sound/k053260.{h,cpp}
 * (BSD-3-Clause, copyright Ernesto Corvi, Alex W. Jackson).
 */
#ifndef ARCADEPORT_K053260_H
#define ARCADEPORT_K053260_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct k053260_voice {
    uint32_t position;
    int      pan_volume[2];
    int      counter;
    int8_t   output;
    uint8_t  playing;
    uint32_t start;
    uint16_t length;
    uint16_t pitch;
    uint8_t  volume;
    uint8_t  pan;
    uint8_t  loop;
    uint8_t  kadpcm;
    uint8_t  reverse;
} k053260_voice_t;

typedef struct k053260 {
    const uint8_t  *rom;
    uint32_t        rom_size;
    uint8_t         portdata[4]; /* 0,1 = main->sub; 2,3 = sub->main */
    uint8_t         keyon;
    uint8_t         mode;
    k053260_voice_t voice[4];
} k053260_t;

void    k053260_init(k053260_t *k, const uint8_t *rom, uint32_t rom_size);
void    k053260_reset(k053260_t *k);
uint8_t k053260_main_read(const k053260_t *k, uint8_t offset);
void    k053260_main_write(k053260_t *k, uint8_t offset, uint8_t data);
uint8_t k053260_read(k053260_t *k, uint8_t offset);
void    k053260_write(k053260_t *k, uint8_t offset, uint8_t data);
/* Render one stereo sample (every 64 chip clocks = 55,930.39 Hz @ 3.579545 MHz) */
void    k053260_step(k053260_t *k, int *left, int *right);

#ifdef __cplusplus
}
#endif
#endif
