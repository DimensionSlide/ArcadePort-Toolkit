#ifndef ARCADEPORT_OKIM6295_H
#define ARCADEPORT_OKIM6295_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* OKI MSM6295: four-voice 4-bit ADPCM sample player. Original implementation
   from the public data sheet (phrase table at the start of the sample ROM,
   two-byte start command, single-byte stop command, 49-step OKI ADPCM
   decoder, 9-step attenuator). One output sample is produced every
   clock / 132 (pin 7 high) or clock / 165 (pin 7 low) input clocks. Reused by
   the Capcom CPS-1 board. */

typedef struct okim6295_voice {
    int playing;
    uint32_t pos, stop;   /* nibble positions */
    int signal, step;     /* ADPCM state */
    int vol;              /* attenuator index */
} okim6295_voice;

typedef struct okim6295 {
    const uint8_t *rom;
    size_t rom_size;      /* bytes, power of two */
    double clock;
    int pin7;
    int pending;          /* phrase waiting for its second command byte, -1 none */
    okim6295_voice v[4];
} okim6295_t;

void okim6295_init(okim6295_t *o, double clock_hz, int pin7);
void okim6295_set_rom(okim6295_t *o, const uint8_t *rom, size_t size);
void okim6295_reset(okim6295_t *o);
void okim6295_write(okim6295_t *o, uint8_t data);
uint8_t okim6295_read(const okim6295_t *o);   /* bits 0-3: voices playing */
void okim6295_set_pin7(okim6295_t *o, int high);
double okim6295_sample_rate(const okim6295_t *o);
/* One output sample: sum of the four voices, 16-bit signed range (about +-8000 per voice at full volume). */
int okim6295_step(okim6295_t *o);

#ifdef __cplusplus
}
#endif
#endif
