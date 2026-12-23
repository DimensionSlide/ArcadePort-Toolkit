#ifndef ARCADEPORT_BOARDS_MODEL2_3D_H
#define ARCADEPORT_BOARDS_MODEL2_3D_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sega Model 2 3D Geometry Engine & Quad/Triangle Rasterizer
   Pure C99 port of MAME 0.276 BSD-3-Clause model2_v.cpp + model2rd.ipp
   (R. Belmont, Olivier Galibert, ElSemi, Angelo Salese). */

typedef struct model2_3d model2_3d_t;

typedef struct model2_3d_mem {
    const uint32_t *bufferram;      /* 0x20000 bytes (32768 u32) */
    const uint32_t *polygons_rom;   /* polygon ROM */
    size_t          polygons_bytes;
    const uint16_t *textures_rom;   /* texture ROM */
    size_t          textures_bytes;
    const uint32_t *textureram0;    /* 2 MB */
    const uint32_t *textureram1;    /* 2 MB */
    const uint16_t *palram;         /* 0x4000 bytes (8192 u16) */
    const uint16_t *colorxlat;      /* 0xc000 bytes (24576 u16) */
    const uint16_t *lumaram;        /* 0x10000 bytes (32768 u16) */
} model2_3d_mem_t;

model2_3d_t *model2_3d_create(const model2_3d_mem_t *mem);
void model2_3d_destroy(model2_3d_t *r);
void model2_3d_reset(model2_3d_t *r);

void model2_3d_set_zclip(model2_3d_t *r, uint32_t data);
void model2_3d_set_xoffset(model2_3d_t *r, int16_t xoffs);
void model2_3d_set_yoffset(model2_3d_t *r, int16_t yoffs);

uint32_t model2_3d_render_frame(model2_3d_t *r, uint32_t geo_read_start_address,
                                uint32_t *pixels, int width, int height);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_BOARDS_MODEL2_3D_H */
