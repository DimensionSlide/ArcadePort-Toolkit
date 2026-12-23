#ifndef ARCADEPORT_VECTOR_H
#define ARCADEPORT_VECTOR_H

#include <stdint.h>

#include "arcadeport/avgdvg.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Shared vector renderer (Phase 13): draws the beam points of an Atari
   DVG / AVG list as crisp anti-aliased lines with beam intensity, colour,
   a short phosphor decay and a subtle glow into a 32-bit ARGB frame. The
   coordinate window (world width x height) is stretched over the frame, so
   landscape games use a 4:3 frame and Tempest a 3:4 portrait frame. */

typedef struct vec_view vec_view;

vec_view *vec_create(int width, int height, int world_w, int world_h);
void vec_destroy(vec_view *v);
void vec_clear(vec_view *v);
/* Phosphor persistence 0..0.9 (fraction of the previous frame that stays). */
void vec_set_persistence(vec_view *v, float p);
void vec_set_beam(vec_view *v, float width_px, float gain, float glow);
/* Draws one frame of beam points on top of the decayed previous frame and
   converts it to ARGB (0xFFRRGGBB) in `out` (width * height). */
void vec_render(vec_view *v, const vg_list *list, uint32_t *out);
int vec_width(const vec_view *v);
int vec_height(const vec_view *v);

#ifdef __cplusplus
}
#endif
#endif
