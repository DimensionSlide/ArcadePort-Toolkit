#ifndef ARCADEPORT_AVGDVG_H
#define ARCADEPORT_AVGDVG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Atari vector generators (Phase 13): the Digital Vector Generator (Asteroids)
   and the Analog Vector Generator (Tempest, Star Wars). Both are small state
   machines driven by a PROM that is clocked at 1.512 MHz (master clock / 8);
   the board gives them a read callback for the vector RAM / ROM and runs
   them in lock step with the main CPU. The output is a list of beam points
   (position in 16.16 screen units, colour and 0-255 intensity); intensity 0
   means "move". The behaviour follows the BSD-3-Clause MAME avgdvg video
   device as a hardware reference; the code is original. */

enum { VG_DVG = 0, VG_AVG_TEMPEST = 1, VG_AVG_STARWARS = 2 };
enum { VG_MAXPTS = 12000 };

typedef struct vg_point { int32_t x, y; uint32_t rgb; uint8_t inten; } vg_point;

typedef struct vg_list {
    vg_point p[VG_MAXPTS];
    int n;
} vg_list;

typedef struct vgen vgen_t;

typedef uint8_t (*vg_read_fn)(void *ctx, uint32_t addr);

/* type: VG_*; membase: where vector memory starts in the CPU address space;
   width / height: size of the coordinate window the game draws into
   (DVG: 1044 x 788, Tempest 580 x 570, Star Wars 250 x 280). prom: 256 bytes. */
vgen_t *vg_create(int type, uint32_t membase, int width, int height, const uint8_t *prom, vg_read_fn rd, void *ctx);
void vg_destroy(vgen_t *v);
void vg_reset_cold(vgen_t *v);

void vg_go_w(vgen_t *v);     /* VGGO strobe */
void vg_reset_w(vgen_t *v);  /* VGRST strobe */
/* Advances the state machine to master clock time `now` (12.096 MHz cycles). */
void vg_run(vgen_t *v, uint64_t now);
int vg_halted(vgen_t *v, uint64_t now);   /* 1 once the generator has visibly halted */
void vg_set_flip(vgen_t *v, int fx, int fy);
void vg_set_colorram(vgen_t *v, const uint8_t *ram16); /* Tempest colour RAM (16 bytes) */

/* The picture that is currently on the tube (the last complete frame). */
const vg_list *vg_display(const vgen_t *v);
unsigned long vg_frames(const vgen_t *v);
int vg_pending(const vgen_t *v);

#ifdef __cplusplus
}
#endif
#endif
