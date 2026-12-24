/* Sega Model 2 3D Geometry Engine & Quad/Triangle Rasterizer
 * Derived from MAME 0.276 BSD-3-Clause model2_v.cpp and model2rd.ipp
 * Copyright-holders: R. Belmont, Olivier Galibert, ElSemi, Angelo Salese
 * Pure C99 port for ArcadePort Toolkit (Phase 18 — Daytona USA).
 */

#include "arcadeport/boards/model2_3d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  u8;
typedef int8_t   s8;
typedef uint16_t u16;
typedef int16_t  s16;
typedef uint32_t u32;
typedef int32_t  s32;
typedef uint64_t u64;
typedef int64_t  s64;

static inline float m2_u2f(u32 v) {
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

static inline u32 m2_f2u(float f) {
    u32 v;
    memcpy(&v, &f, sizeof(v));
    return v;
}

static inline int m2_min_i(int a, int b) { return a < b ? a : b; }
static inline int m2_max_i(int a, int b) { return a > b ? a : b; }
static inline u8 pal5bit(u8 bits) { return (u8)((bits << 3) | (bits >> 2)); }

typedef struct poly_vertex {
    float x, y;
    float p[3]; /* p[0]=pz, p[1]=pu, p[2]=pv */
} poly_vertex;

#define pz p[0]
#define pu p[1]
#define pv p[2]

typedef struct plane {
    poly_vertex normal;
    float distance;
} plane;

typedef struct texture_parameter {
    float diffuse;
    float ambient;
    u32 specular_control;
    float specular_scale;
} texture_parameter;

typedef struct triangle {
    void *next;
    poly_vertex v[3];
    u16 z;
    u16 texheader[4];
    u8 luma;
    s16 viewport[4];
    s16 center[2];
} triangle;

typedef struct quad_m2 {
    poly_vertex v[4];
    u16 z;
    u16 texheader[4];
    u8 luma;
} quad_m2;

#define MAX_TRIANGLES 32768

typedef struct raster_state {
    u16 *texture_rom;
    u32 texture_rom_mask;
    s16 viewport[4];
    s16 center[4][2];
    u16 center_sel;
    u32 reverse;
    float z_adjust;
    float triangle_z;
    u8 master_z_clip;
    u32 cur_command;
    u32 command_buffer[32];
    u32 command_index;
    triangle tri_list[MAX_TRIANGLES];
    u32 tri_list_index;
    triangle *tri_sorted_list[0x10000];
    u16 min_z;
    u16 max_z;
    u16 texture_ram[0x10000];
    u8 log_ram[0x40000];
} raster_state;

typedef struct geo_state {
    raster_state *raster;
    u32 mode;
    u32 *polygon_rom;
    u32 polygon_rom_mask;
    float matrix[12];
    poly_vertex focus;
    poly_vertex light;
    float lod;
    float coef_table[32];
    texture_parameter texture_parameters[32];
    u32 polygon_ram0[0x8000];
    u32 polygon_ram1[0x8000];
    const u32 *buf_end;
} geo_state;

struct model2_3d {
    model2_3d_mem_t mem;
    raster_state raster;
    geo_state geo;
    s16 crtc_xoffset;
    s16 crtc_yoffset;
    u8 gamma_table[256];
};

static inline u16 get_texel(u32 base_x, u32 base_y, int x, int y, const u32 *sheet) {
    u32 baseoffs = ((base_y >> 1) * 512u) + (base_x >> 1);
    u32 texeloffs = (((u32)y >> 1) * 512u) + ((u32)x >> 1);
    u32 offset = (baseoffs + texeloffs) & 0xfffffu;
    u32 texel = sheet[offset >> 1];
    if (offset & 1u) texel >>= 16;
    if ((y & 1) == 0) texel >>= 8;
    if ((x & 1) == 0) texel >>= 4;
    return (u16)(texel & 0x0fu);
}

static void m2_noop(const char *fmt, ...) { (void)fmt; }
static void model2_3d_process_quad(raster_state *raster, u32 attr);
static void model2_3d_process_triangle(raster_state *raster, u32 attr);
static void model2_3d_push(raster_state *raster, u32 input);

static inline void transform_point( poly_vertex *point, float *matrix )
{
	float tx = (point->x * matrix[0]) + (point->y * matrix[3]) + (point->pz * matrix[6]) + (matrix[9]);
	float ty = (point->x * matrix[1]) + (point->y * matrix[4]) + (point->pz * matrix[7]) + (matrix[10]);
	float tz = (point->x * matrix[2]) + (point->y * matrix[5]) + (point->pz * matrix[8]) + (matrix[11]);

	point->x = tx;
	point->y = ty;
	point->pz = tz;
}

static inline void transform_vector( poly_vertex *vector, float *matrix )
{
	float tx = (vector->x * matrix[0]) + (vector->y * matrix[3]) + (vector->pz * matrix[6]);
	float ty = (vector->x * matrix[1]) + (vector->y * matrix[4]) + (vector->pz * matrix[7]);
	float tz = (vector->x * matrix[2]) + (vector->y * matrix[5]) + (vector->pz * matrix[8]);

	vector->x = tx;
	vector->y = ty;
	vector->pz = tz;
}

static inline void normalize_vector( poly_vertex *vector )
{
	float n = sqrt( (vector->x * vector->x) + (vector->y * vector->y) + (vector->pz * vector->pz) );

	if ( n )
	{
		float oon = 1.0f / n;
		vector->x *= oon;
		vector->y *= oon;
		vector->pz *= oon;
	}
}

static inline float dot_product( poly_vertex *v1, poly_vertex *v2 )
{
	return (v1->x * v2->x) + (v1->y * v2->y) + (v1->pz * v2->pz);
}

static inline void vector_cross3( poly_vertex *dst, poly_vertex *v0, poly_vertex *v1, poly_vertex *v2 )
{
	poly_vertex p1, p2;

	p1.x = v1->x - v0->x;   p1.y = v1->y - v0->y;   p1.pz = v1->pz - v0->pz;
	p2.x = v2->x - v0->x;   p2.y = v2->y - v0->y;   p2.pz = v2->pz - v0->pz;

	dst->x = (p1.y * p2.pz) - (p1.pz * p2.y);
	dst->y = (p1.pz * p2.x) - (p1.x * p2.pz);
	dst->pz = (p1.x * p2.y) - (p1.y * p2.x);
}

static inline void apply_focus( geo_state *geo, poly_vertex *p0)
{
	p0->x *= geo->focus.x;
	p0->y *= geo->focus.y;
}

/* 1.8.23 float to 4.12 float converter, courtesy of Aaron Giles */
static inline u16 float_to_zval( float floatval )
{
	s32 fpint = m2_f2u(floatval);
	s32 exponent = ((fpint >> 23) & 0xff) - 127;
	u32 mantissa = fpint & 0x7fffff;

	/* round the low bits and reduce to 12 */
	mantissa += 0x400;
	if (mantissa > 0x7fffff) { exponent++; mantissa = (mantissa & 0x7fffff) >> 1; }
	mantissa >>= 11;

	/* if negative, clamp to 0 */
	if (fpint < 0)
		return 0x0000;

	/* the rest depends on the exponent */
	/* less than -12 is too small, return 0 */
	if ( exponent < -12 )
		return 0x0000;

	/* between -12 and 0 create a denormal with exponent of 0 */
	if ( exponent < 0 )
		return (mantissa | 0x1000) >> -exponent;

	/* between 0 and 14 create a FP value with exponent + 1 */
	if ( exponent < 15 )
		return (( exponent + 1 ) << 12) | mantissa;

	/* above 14 is too large */
	return 0xffff;
}

static s32 clip_polygon(poly_vertex *v, s32 num_vertices, poly_vertex *vout)
{
	poly_vertex *cur, *out;
	float   curdot, nextdot, scale;
	s32   i, curin, nextin, nextvert, outcount;
	plane clip_plane;

	clip_plane.normal.x = 0.0f;
	clip_plane.normal.y = 0.0f;
	clip_plane.normal.pz = 1.0f;
	clip_plane.distance = 0.1f;

	outcount = 0;

	cur = v;
	out = vout;

	curdot = dot_product( cur, &clip_plane.normal );
	curin = (curdot >= clip_plane.distance) ? 1 : 0;

	for( i = 0; i < num_vertices; i++ )
	{
		nextvert = (i + 1) % num_vertices;

		/* if the current point is inside the plane, add it */
		if ( curin ) memcpy( &out[outcount++], cur, sizeof( poly_vertex ) );

		nextdot = dot_product( &v[nextvert], &clip_plane.normal );
		nextin = (nextdot >= clip_plane.distance) ? 1 : 0;

		/* Add a clipped vertex if one end of the current edge is inside the plane and the other is outside */
		// TODO: displaying Honey in Fighting Vipers and Bean in Sonic the Fighters somehow causes a NaN dot product here,
		//       causing MAME to hardlock in the renderer routine. They are also causing lots of invalid polygon renders
		//       which might be related.
		if ( curin != nextin && isnan(curdot) == 0 && isnan(nextdot) == 0 )
		{
			scale = (clip_plane.distance - curdot) / (nextdot - curdot);

			out[outcount].x = cur->x + ((v[nextvert].x - cur->x) * scale);
			out[outcount].y = cur->y + ((v[nextvert].y - cur->y) * scale);
			out[outcount].pz = cur->pz + ((v[nextvert].pz - cur->pz) * scale);
			out[outcount].pu = (u16)((float)cur->pu + (((float)v[nextvert].pu - (float)cur->pu) * scale));
			out[outcount].pv = (u16)((float)cur->pv + (((float)v[nextvert].pv - (float)cur->pv) * scale));
			outcount++;
		}

		curdot = nextdot;
		curin = nextin;
		cur++;
	}

	return outcount;
}

static inline int check_culling( raster_state *raster, u32 attr, float min_z, float max_z )
{
	/* if doubleside is disabled */
	if ( ((attr >> 17) & 1) == 0 )
	{
		/* if it's the backface, cull it */
		if ( raster->command_buffer[9] & 0x00800000 )
			return 1;
	}

	/* if the linktype is 0, then we can also cull it */
	if ( ((attr >> 8) & 3) == 0 )
		return 1;

	/* if the minimum z value is bigger than the master z clip value, don't render */
	if ( (s32)(1.0/min_z) > raster->master_z_clip )
		return 1;

	/* if the maximum z value is < 0 then we can safely clip the entire polygon */
	if ( max_z < 0 )
		return 1;

	return 0;
}

static void model2_3d_process_quad( raster_state *raster, u32 attr )
{
	quad_m2 object;
	u16 *th, *tp;
	s32 tho;
	u32 i;
	int cull;
	float zvalue;
	float min_z, max_z;

	/* extract P0(n-1) */
	object.v[1].x = m2_u2f( raster->command_buffer[2] << 8 );
	object.v[1].y = m2_u2f( raster->command_buffer[3] << 8 );
	object.v[1].pz = m2_u2f( raster->command_buffer[4] << 8 );

	/* extract P1(n-1) */
	object.v[0].x = m2_u2f( raster->command_buffer[5] << 8 );
	object.v[0].y = m2_u2f( raster->command_buffer[6] << 8 );
	object.v[0].pz = m2_u2f( raster->command_buffer[7] << 8 );

	/* extract P0(n) */
	object.v[2].x = m2_u2f( raster->command_buffer[11] << 8 );
	object.v[2].y = m2_u2f( raster->command_buffer[12] << 8 );
	object.v[2].pz = m2_u2f( raster->command_buffer[13] << 8 );

	/* extract P1(n) */
	object.v[3].x = m2_u2f( raster->command_buffer[14] << 8 );
	object.v[3].y = m2_u2f( raster->command_buffer[15] << 8 );
	object.v[3].pz = m2_u2f( raster->command_buffer[16] << 8 );

	/* always calculate the min z and max z value */
	min_z = object.v[0].pz;
	if ( object.v[1].pz < min_z ) min_z = object.v[1].pz;
	if ( object.v[2].pz < min_z ) min_z = object.v[2].pz;
	if ( object.v[3].pz < min_z ) min_z = object.v[3].pz;

	max_z = object.v[0].pz;
	if ( object.v[1].pz > max_z ) max_z = object.v[1].pz;
	if ( object.v[2].pz > max_z ) max_z = object.v[2].pz;
	if ( object.v[3].pz > max_z ) max_z = object.v[3].pz;

	/* read in the texture information */

	/* texture point data */
	if ( raster->command_buffer[0] & 0x800000 )
		tp = &raster->texture_ram[raster->command_buffer[0] & 0xFFFF];
	else
		tp = &raster->texture_rom[raster->command_buffer[0] & raster->texture_rom_mask];

	object.v[0].pv = *tp++;
	object.v[0].pu = *tp++;
	object.v[1].pv = *tp++;
	object.v[1].pu = *tp++;
	object.v[2].pv = *tp++;
	object.v[2].pu = *tp++;
	object.v[3].pv = *tp++;
	object.v[3].pu = *tp++;

	/* update the address */
	raster->command_buffer[0] += 8;

	/* texture header data */
	if ( raster->command_buffer[1] & 0x800000 )
		th = &raster->texture_ram[raster->command_buffer[1] & 0xFFFF];
	else
		th = &raster->texture_rom[raster->command_buffer[1] & raster->texture_rom_mask];

	object.texheader[0] = *th++;
	object.texheader[1] = *th++;
	object.texheader[2] = *th++;
	object.texheader[3] = *th++;

	/* extract the texture header offset */
	tho = (attr >> 12) & 0x1F;

	/* adjust for sign */
	if ( tho & 0x10 )
		tho |= -16;

	/* update the address */
	raster->command_buffer[1] += tho * 4;

	/* set the luma value of this quad */
	object.luma = (raster->command_buffer[9] >> 15) & 0xFF;

	/* determine whether we can cull this quad */
	cull = check_culling(raster,attr,min_z,max_z);

	/* set the object's z value */
	switch((attr >> 10) & 3)
	{
		case 0: // old value
			zvalue = raster->triangle_z;
			break;
		case 1: // min z
			zvalue = min_z;
			break;
		case 2: // max z
			zvalue = max_z;
			break;
		case 3: // error
		default:
			zvalue = 1e10;
			break;
	}

	raster->triangle_z = zvalue;

	if ( cull == 0 )
	{
		s32 clipped_verts;
		poly_vertex verts[10];

		/* do near z clipping */
		clipped_verts = clip_polygon( object.v, 4, verts);

		if ( clipped_verts > 2 )
		{
			triangle *ztri;

			/* adjust and set the object z-sort value */
			object.z = float_to_zval( zvalue + raster->z_adjust );

			/* get our list read to add the triangles */
			ztri = raster->tri_sorted_list[object.z];

			if ( ztri != NULL )
			{
				while( ztri->next != NULL )
					ztri = (triangle *)ztri->next;
			}

			/* go through the clipped vertex list, adding triangles */
			for( i = 2; (s32)i < clipped_verts; i++ )
			{
				triangle    *tri;

				tri = &raster->tri_list[raster->tri_list_index++];

				if ( raster->tri_list_index >= MAX_TRIANGLES )
				{
					m2_noop( "SEGA 3D: Max triangle limit exceeded\n" );
				}

				/* copy the object information */
				tri->z = object.z;
				tri->texheader[0] = object.texheader[0];
				tri->texheader[1] = object.texheader[1];
				tri->texheader[2] = object.texheader[2];
				tri->texheader[3] = object.texheader[3];
				tri->luma = object.luma;

				/* set the viewport */
				tri->viewport[0] = raster->viewport[0];
				tri->viewport[1] = raster->viewport[1];
				tri->viewport[2] = raster->viewport[2];
				tri->viewport[3] = raster->viewport[3];

				/* set the center */
				tri->center[0] = raster->center[raster->center_sel][0];
				tri->center[1] = raster->center[raster->center_sel][1];

				memcpy( &tri->v[0], &verts[0], sizeof( poly_vertex ) );
				memcpy( &tri->v[1], &verts[i-1], sizeof( poly_vertex ) );
				memcpy( &tri->v[2], &verts[i], sizeof( poly_vertex ) );

				/* add to our sorted list */
				tri->next = NULL;

				if ( ztri == NULL )
				{
					raster->tri_sorted_list[object.z] = tri;
				}
				else
				{
					ztri->next = tri;
				}

				ztri = tri;
			}

			/* keep around the min and max z values for this frame */
			if ( object.z < raster->min_z ) raster->min_z = object.z;
			if ( object.z > raster->max_z ) raster->max_z = object.z;
		}
	}

	/* update linking */
	switch( ((attr >> 8) & 3) )
	{
		case 0:
		case 2:
		{
			/* reuse P0(n) and P1(n) */
			for( i = 0; i < 6; i++ )                                        /* P0(n) -> P0(n-1) */
				raster->command_buffer[2+i] = raster->command_buffer[11+i]; /* P1(n) -> P1(n-1) */
		}
		break;

		case 1:
		{
			/* reuse P0(n-1) and P0(n) */
			for( i = 0; i < 3; i++ )
				raster->command_buffer[5+i] = raster->command_buffer[11+i]; /* P0(n) -> P1(n-1) */
		}
		break;

		case 3:
		{
			/* reuse P1(n-1) and P1(n) */
			for( i = 0; i < 3; i++ )
				raster->command_buffer[2+i] = raster->command_buffer[14+i]; /* P1(n) -> P1(n-1) */
		}
		break;
	}
}

static void model2_3d_process_triangle( raster_state *raster, u32 attr )
{
	triangle object;
	u16 *th, *tp;
	s32 tho;
	u32 i;
	int cull;
	float zvalue;
	float min_z, max_z;

	/* extract P0(n-1) */
	object.v[1].x = m2_u2f( raster->command_buffer[2] << 8 );
	object.v[1].y = m2_u2f( raster->command_buffer[3] << 8 );
	object.v[1].pz = m2_u2f( raster->command_buffer[4] << 8 );

	/* extract P1(n-1) */
	object.v[0].x = m2_u2f( raster->command_buffer[5] << 8 );
	object.v[0].y = m2_u2f( raster->command_buffer[6] << 8 );
	object.v[0].pz = m2_u2f( raster->command_buffer[7] << 8 );

	/* extract P0(n) */
	object.v[2].x = m2_u2f( raster->command_buffer[11] << 8 );
	object.v[2].y = m2_u2f( raster->command_buffer[12] << 8 );
	object.v[2].pz = m2_u2f( raster->command_buffer[13] << 8 );

	/* for triangles, the rope of P1(n) is achieved by P0(n-1) (linktype 3) */
	raster->command_buffer[14] = raster->command_buffer[11];
	raster->command_buffer[15] = raster->command_buffer[12];
	raster->command_buffer[16] = raster->command_buffer[13];

	/* always calculate the min z and max z values */
	min_z = object.v[0].pz;
	if ( object.v[1].pz < min_z ) min_z = object.v[1].pz;
	if ( object.v[2].pz < min_z ) min_z = object.v[2].pz;

	max_z = object.v[0].pz;
	if ( object.v[1].pz > max_z ) max_z = object.v[1].pz;
	if ( object.v[2].pz > max_z ) max_z = object.v[2].pz;

	/* read in the texture information */

	/* texture point data */
	if ( raster->command_buffer[0] & 0x800000 )
		tp = &raster->texture_ram[raster->command_buffer[0] & 0xFFFF];
	else
		tp = &raster->texture_rom[raster->command_buffer[0] & raster->texture_rom_mask];

	object.v[0].pv = *tp++;
	object.v[0].pu = *tp++;
	object.v[1].pv = *tp++;
	object.v[1].pu = *tp++;
	object.v[2].pv = *tp++;
	object.v[2].pu = *tp++;

	/* update the address */
	raster->command_buffer[0] += 6;

	/* texture header data */
	if ( raster->command_buffer[1] & 0x800000 )
		th = &raster->texture_ram[raster->command_buffer[1] & 0xFFFF];
	else
		th = &raster->texture_rom[raster->command_buffer[1] & raster->texture_rom_mask];

	object.texheader[0] = *th++;
	object.texheader[1] = *th++;
	object.texheader[2] = *th++;
	object.texheader[3] = *th++;

	/* extract the texture header offset */
	tho = (attr >> 12) & 0x1F;

	/* adjust for sign */
	if ( tho & 0x10 )
		tho |= -16;

	/* update the address */
	raster->command_buffer[1] += tho * 4;

	/* set the luma value of this quad */
	object.luma = (raster->command_buffer[9] >> 15) & 0xFF;

	/* determine whether we can cull this quad */
	cull = check_culling(raster,attr,min_z,max_z);

	/* set the object's z value */
	switch((attr >> 10) & 3)
	{
		case 0: // old value
			zvalue = raster->triangle_z;
			break;
		case 1: // min z
			zvalue = min_z;
			break;
		case 2: // max z
			zvalue = max_z;
			break;
		case 3: // error
		default:
			zvalue = 1e10;
			break;
	}

	raster->triangle_z = zvalue;

	/* if we're not culling, do z-clip and add to out triangle list */
	if ( cull == 0 )
	{
		s32       clipped_verts;
		poly_vertex verts[10];

		/* do near z clipping */
		clipped_verts = clip_polygon( object.v, 3, verts);

		if ( clipped_verts > 2 )
		{
			triangle *ztri;

			/* adjust and set the object z-sort value */
			object.z = float_to_zval( zvalue + raster->z_adjust );

			/* get our list read to add the triangles */
			ztri = raster->tri_sorted_list[object.z];

			if ( ztri != NULL )
			{
				while( ztri->next != NULL )
					ztri = (triangle *)ztri->next;
			}

			/* go through the clipped vertex list, adding triangles */
			for( i = 2; (s32)i < clipped_verts; i++ )
			{
				triangle    *tri;

				tri = &raster->tri_list[raster->tri_list_index++];

				if ( raster->tri_list_index >= MAX_TRIANGLES )
				{
					m2_noop( "SEGA 3D: Max triangle limit exceeded\n" );
				}

				/* copy the object information */
				tri->z = object.z;
				tri->texheader[0] = object.texheader[0];
				tri->texheader[1] = object.texheader[1];
				tri->texheader[2] = object.texheader[2];
				tri->texheader[3] = object.texheader[3];
				tri->luma = object.luma;

				/* set the viewport */
				tri->viewport[0] = raster->viewport[0];
				tri->viewport[1] = raster->viewport[1];
				tri->viewport[2] = raster->viewport[2];
				tri->viewport[3] = raster->viewport[3];

				/* set the center */
				tri->center[0] = raster->center[raster->center_sel][0];
				tri->center[1] = raster->center[raster->center_sel][1];

				memcpy( &tri->v[0], &verts[0], sizeof( poly_vertex ) );
				memcpy( &tri->v[1], &verts[i-1], sizeof( poly_vertex ) );
				memcpy( &tri->v[2], &verts[i], sizeof( poly_vertex ) );

				/* add to our sorted list */
				tri->next = NULL;

				if ( ztri == NULL )
				{
					raster->tri_sorted_list[object.z] = tri;
				}
				else
				{
					ztri->next = tri;
				}

				ztri = tri;
			}

			/* keep around the min and max z values for this frame */
			if ( object.z < raster->min_z ) raster->min_z = object.z;
			if ( object.z > raster->max_z ) raster->max_z = object.z;
		}
	}

	/* update linking */
	switch( ((attr >> 8) & 3) )
	{
		case 0:
		case 2:
		{
			/* reuse P0(n) and P1(n) */
			for( i = 0; i < 6; i++ )                                        /* P0(n) -> P0(n-1) */
				raster->command_buffer[2+i] = raster->command_buffer[11+i]; /* P1(n) -> P1(n-1) */
		}
		break;

		case 1:
		{
			/* reuse P0(n-1) and P0(n) */
			for( i = 0; i < 3; i++ )
				raster->command_buffer[5+i] = raster->command_buffer[11+i]; /* P0(n) -> P1(n-1) */
		}
		break;

		case 3:
		{
			/* reuse P1(n-1) and P1(n) */
			for( i = 0; i < 3; i++ )
				raster->command_buffer[2+i] = raster->command_buffer[14+i]; /* P1(n) -> P1(n-1) */
		}
		break;
	}
}


/* 3D Rasterizer main data input port */
static void model2_3d_push( raster_state *raster, u32 input )
{
	/* see if we have a command in progress */
	if ( raster->cur_command != 0 )
	{
		raster->command_buffer[raster->command_index++] = input;

		switch( raster->cur_command )
		{
			case 0x00:  /* NOP */
			break;

			case 0x01:  /* Polygon Data */
			{
				u32  attr;

				/* start by looking if we have the basic input data */
				if ( raster->command_index < 9 )
					return;

				/* get the attributes */
				attr = raster->command_buffer[8];

				/* see if we're done */
				if ( (attr & 3) == 0 )
				{
					raster->cur_command = 0;
					return;
				}

				/* see if it's a quad or a triangle */
				if ( attr & 1 )
				{
					/* it's a quad, wait for the rest of the points */
					if ( raster->command_index < 17 )
						return;

					/* we have a full quad info, fill up our quad structure */
					model2_3d_process_quad( raster, attr );

					/* back up and wait for more data */
					raster->command_index = 8;
				}
				else
				{
					/* it's a triangle, wait for the rest of the point */
					if ( raster->command_index < 14 )
						return;

					/* we have a full quad info, fill up our quad structure */
					model2_3d_process_triangle( raster, attr );

					/* back up and wait for more data */
					raster->command_index = 8;
				}
			}
			break;

			case 0x03:  /* Window Data */
			{
				u32  i;

				/* make sure we have all the data */
				if ( raster->command_index < 6 )
					return;

				/* coordinates are 12 bit signed */

				/* extract the viewport start x */
				raster->viewport[0] = (raster->command_buffer[0] >> 12) & 0xFFF;

				if ( raster->viewport[0] & 0x800 )
					raster->viewport[0] = -( 0x800 - (raster->viewport[0] & 0x7FF) );

				/* extract the viewport start y */
				raster->viewport[1] = raster->command_buffer[0] & 0xFFF;

				if ( raster->viewport[1] & 0x800 )
					raster->viewport[1] = -( 0x800 - (raster->viewport[1] & 0x7FF) );

				/* extract the viewport end x */
				raster->viewport[2] = (raster->command_buffer[1] >> 12) & 0xFFF;

				if ( raster->viewport[2] & 0x800 )
					raster->viewport[2] = -( 0x800 - (raster->viewport[2] & 0x7FF) );

				/* extract the viewport end y */
				raster->viewport[3] = raster->command_buffer[1] & 0xFFF;

				if ( raster->viewport[3] & 0x800 )
					raster->viewport[3] = -( 0x800 - (raster->viewport[3] & 0x7FF) );

				/* extract the centers */
				for( i = 0; i < 4; i++ )
				{
					/* center x */
					raster->center[i][0] = (raster->command_buffer[2+i] >> 12) & 0xFFF;

					if ( raster->center[i][0] & 0x800 )
						raster->center[i][0] = -( 0x800 - (raster->center[i][0] & 0x7FF) );

					/* center y */
					raster->center[i][1] = raster->command_buffer[2+i] & 0xFFF;

					if ( raster->center[i][1] & 0x800 )
						raster->center[i][1] = -( 0x800 - (raster->center[i][1] & 0x7FF) );
				}

				/* done with this command */
				raster->cur_command = 0;
			}
			break;

			case 0x04:  /* Texture/Log Data write */
			{
				/* make sure we have enough data */
				if ( raster->command_index < 2 )
					return;

				/* see if the count is non-zero */
				if ( raster->command_buffer[1] > 0 )
				{
					/* see if we have data available */
					if ( raster->command_index >= 3 )
					{
						/* get the address */
						u32  address = raster->command_buffer[0];

						/* do the write */
						if ( address & 0x800000 )
							raster->texture_ram[address&0xFFFF] = raster->command_buffer[2];
						else
							raster->log_ram[address&0xFFFF] = raster->command_buffer[2];

						/* increment the address and decrease the count */
						raster->command_buffer[0]++;
						raster->command_buffer[1]--;

						/* decrease the index, so we keep placing data in the same slot */
						raster->command_index--;
					}
				}

				/* see if we're done with this command */
				if ( raster->command_buffer[1] == 0 )
					raster->cur_command = 0;
			}
			break;

			case 0x08:  /* ZSort mode */
			{
				/* save the zsort mode value */
				raster->z_adjust = m2_u2f( raster->command_buffer[0] << 8 );

				/* done with this command */
				raster->cur_command = 0;
			}
			break;

			default:
			{
				m2_noop( "SEGA 3D: Unknown rasterizer command %08x\n", raster->cur_command );
			}
		}
	}
	else
	{
		/* new command */
		raster->cur_command = input & 0x0F;
		raster->command_index = 0;

		/* see if it's object data */
		if ( raster->cur_command == 1 )
		{
			/* extract reverse bit */
			raster->reverse = (input >> 4) & 1;

			/* extract center select */
			raster->center_sel = ( input >> 6 ) & 3;

			/* reset the triangle z value */
			// Zero Gunner sets backgrounds with "previous z value" mode at the start of the display list,
			// needs this to be this big in order to work properly
			raster->triangle_z = 1e10;
		}
	}
}

/***********************************************************************************************/

/* Parse Polygons: Normals Present, No Specular case */
static void geo_parse_np_ns( geo_state *geo, u32 *input, u32 count )
{
	raster_state *raster = geo->raster;
	poly_vertex point, normal;
	u32  attr, i;

	/* read the 1st point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* read the 2nd point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* loop through the following links */
	for( i = 0; i < count; i++ )
	{
		/* read in the attributes */
		attr = *input++;

		/* push to the 3d rasterizer */
		model2_3d_push( raster, attr & 0x0003FFFF );

		/* read in the normal */
		normal.x = m2_u2f(*input++);
		normal.y = m2_u2f(*input++);
		normal.pz = m2_u2f(*input++);

		/* transform with the current matrix */
		transform_vector( &normal, geo->matrix );

		if ( (attr & 3) != 0 ) /* quad or triangle */
		{
			float               dotl, dotp, luminance, distance;
			float               coef, face;
			s32               luma;
			texture_parameter * texparam;

			/* read in the next point */
			point.x = m2_u2f( *input++ );
			point.y = m2_u2f( *input++ );
			point.pz = m2_u2f( *input++ );

			/* transform with the current matrix */
			transform_point( &point, geo->matrix );

			/* calculate the dot product of the normal and the light vector */
			dotl = dot_product( &normal, &geo->light );

			/* calculate the dot product of the normal and the point */
			dotp = dot_product( &normal, &point );

			/* apply focus */
			apply_focus( geo, &point );

			/* determine whether this is the front or the back of the polygon */
			face = 0x100; /* rear */
			if ( dotp >= 0 ) face = 0; /* front */

			/* get the texture parameters */
			texparam = &geo->texture_parameters[(attr>>18) & 0x1f];

			/* calculate luminance */
			if ( (dotl * dotp) < 0 ) luminance = 0;
			else luminance = fabs( dotl );

			luminance = (luminance * texparam->diffuse) + texparam->ambient;
			luma = (s32)luminance;

			if ( luma > 255 ) luma = 255;
			if ( luma < 0 ) luma = 0;

			/* add the face bit to the luma */
			luma += face;

			/* extract distance coefficient */
			coef = geo->coef_table[attr>>27];

			/* calculate texture level of detail */
			distance = coef * fabs( dotp ) * geo->lod;

			/* push to the 3d rasterizer */
			model2_3d_push( raster, luma << 15 );
			model2_3d_push( raster, m2_f2u(distance) >> 8 );
			model2_3d_push( raster, m2_f2u(point.x) >> 8 );
			model2_3d_push( raster, m2_f2u(point.y) >> 8 );
			model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

			/* if it's a quad, push one more point */
			if ( attr & 1 )
			{
				/* read in the next point */
				point.x = m2_u2f( *input++ );
				point.y = m2_u2f( *input++ );
				point.pz = m2_u2f( *input++ );

				/* transform with the current matrix */
				transform_point( &point, geo->matrix );

				/* apply focus */
				apply_focus( geo, &point );

				/* push to the 3d rasterizer */
				model2_3d_push( raster, m2_f2u(point.x) >> 8 );
				model2_3d_push( raster, m2_f2u(point.y) >> 8 );
				model2_3d_push( raster, m2_f2u(point.pz) >> 8 );
			}
			else /* triangle */
			{
				/* skip the next 3 points */
				input += 3;
			}
		}
		else /* we're done */
		{
			break;
		}
	}

	/* notify the 3d rasterizer we're done */
	model2_3d_push( raster, 0 );
}

/* Parse Polygons: Normals Present, Specular case */
static void geo_parse_np_s( geo_state *geo, u32 *input, u32 count )
{
	raster_state *raster = geo->raster;
	poly_vertex point, normal;
	u32  attr, i;

	/* read the 1st point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* read the 2nd point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* loop through the following links */
	for( i = 0; i < count; i++ )
	{
		/* read in the attributes */
		attr = *input++;

		/* push to the 3d rasterizer */
		model2_3d_push( raster, attr & 0x0003FFFF );

		/* read in the normal */
		normal.x = m2_u2f(*input++);
		normal.y = m2_u2f(*input++);
		normal.pz = m2_u2f(*input++);

		/* transform with the current matrix */
		transform_vector( &normal, geo->matrix );

		if ( (attr & 3) != 0 ) /* quad or triangle */
		{
			float               dotl, dotp, luminance, distance, specular;
			float               coef, face;
			s32               luma;
			texture_parameter * texparam;

			/* read in the next point */
			point.x = m2_u2f( *input++ );
			point.y = m2_u2f( *input++ );
			point.pz = m2_u2f( *input++ );

			/* transform with the current matrix */
			transform_point( &point, geo->matrix );

			/* calculate the dot product of the normal and the light vector */
			dotl = dot_product( &normal, &geo->light );

			/* calculate the dot product of the normal and the point */
			dotp = dot_product( &normal, &point );

			/* apply focus */
			apply_focus( geo, &point );

			/* determine whether this is the front or the back of the polygon */
			face = 0x100; /* rear */
			if ( dotp >= 0 ) face = 0; /* front */

			/* get the texture parameters */
			texparam = &geo->texture_parameters[(attr>>18) & 0x1f];

			/* calculate luminance and specular */
			if ( (dotl * dotp) < 0 ) luminance = 0;
			else luminance = fabs( dotl );

			specular = ((2*dotl) * normal.pz) - geo->light.pz;
			if ( specular < 0 ) specular = 0;
			if ( texparam->specular_control == 0 ) specular = 0;
			if ( (texparam->specular_control >> 1) != 0 ) specular *= specular;
			if ( (texparam->specular_control >> 2) != 0 ) specular *= specular;
			if ( ((texparam->specular_control+1) >> 3) != 0 ) specular *= specular;

			specular *= texparam->specular_scale;

			luminance = (luminance * texparam->diffuse) + texparam->ambient + specular;
			luma = (s32)luminance;

			if ( luma > 255 ) luma = 255;
			if ( luma < 0 ) luma = 0;

			/* add the face bit to the luma */
			luma += face;

			/* extract distance coefficient */
			coef = geo->coef_table[attr>>27];

			/* calculate texture level of detail */
			distance = coef * fabs( dotp ) * geo->lod;

			/* push to the 3d rasterizer */
			model2_3d_push( raster, luma << 15 );
			model2_3d_push( raster, m2_f2u(distance) >> 8 );
			model2_3d_push( raster, m2_f2u(point.x) >> 8 );
			model2_3d_push( raster, m2_f2u(point.y) >> 8 );
			model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

			/* if it's a quad, push one more point */
			if ( attr & 1 )
			{
				/* read in the next point */
				point.x = m2_u2f( *input++ );
				point.y = m2_u2f( *input++ );
				point.pz = m2_u2f( *input++ );

				/* transform with the current matrix */
				transform_point( &point, geo->matrix );

				/* apply focus */
				apply_focus( geo, &point );

				/* push to the 3d rasterizer */
				model2_3d_push( raster, m2_f2u(point.x) >> 8 );
				model2_3d_push( raster, m2_f2u(point.y) >> 8 );
				model2_3d_push( raster, m2_f2u(point.pz) >> 8 );
			}
			else /* triangle */
			{
				/* skip the next 3 points */
				input += 3;
			}
		}
		else /* we're done */
		{
			break;
		}
	}

	/* notify the 3d rasterizer we're done */
	model2_3d_push( raster, 0 );
}

/* Parse Polygons: No Normals, No Specular case */
static void geo_parse_nn_ns( geo_state *geo, u32 *input, u32 count )
{
	raster_state *raster = geo->raster;
	poly_vertex point, normal, p0, p1, p2, p3;
	u32  attr, i;

	/* read the 1st point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* save for normal calculation */
	p0.x = point.x; p0.y = point.y; p0.pz = point.pz;

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* read the 2nd point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* save for normal calculation */
	p1.x = point.x; p1.y = point.y; p1.pz = point.pz;

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* loop through the following links */
	for( i = 0; i < count; i++ )
	{
		/* read in the attributes */
		attr = *input++;

		/* push to the 3d rasterizer */
		model2_3d_push( raster, attr & 0x0003FFFF );

		if ( (attr & 3) != 0 ) /* quad or triangle */
		{
			float               dotl, dotp, luminance, distance;
			float               coef, face;
			s32               luma;
			texture_parameter * texparam;

			/* Skip normal */
			input += 3;

			/* read in the next point */
			point.x = m2_u2f( *input++ );
			point.y = m2_u2f( *input++ );
			point.pz = m2_u2f( *input++ );

			/* transform with the current matrix */
			transform_point( &point, geo->matrix );

			/* save for normal calculation */
			p2.x = point.x; p2.y = point.y; p2.pz = point.pz;

			/* compute the normal */
			vector_cross3( &normal, &p0, &p1, &p2 );

			/* normalize it */
			normalize_vector( &normal );

			/* calculate the dot product of the normal and the light vector */
			dotl = dot_product( &normal, &geo->light );

			/* calculate the dot product of the normal and the point */
			dotp = dot_product( &normal, &point );

			/* apply focus */
			apply_focus( geo, &point );

			/* determine whether this is the front or the back of the polygon */
			face = 0x100; /* rear */
			if ( dotp >= 0 ) face = 0; /* front */

			/* get the texture parameters */
			texparam = &geo->texture_parameters[(attr>>18) & 0x1f];

			/* calculate luminance */
			if ( (dotl * dotp) < 0 ) luminance = 0;
			else luminance = fabs( dotl );

			luminance = (luminance * texparam->diffuse) + texparam->ambient;
			luma = (s32)luminance;

			if ( luma > 255 ) luma = 255;
			if ( luma < 0 ) luma = 0;

			/* add the face bit to the luma */
			luma += face;

			/* extract distance coefficient */
			coef = geo->coef_table[attr>>27];

			/* calculate texture level of detail */
			distance = coef * fabs( dotp ) * geo->lod;

			/* push to the 3d rasterizer */
			model2_3d_push( raster, luma << 15 );
			model2_3d_push( raster, m2_f2u(distance) >> 8 );
			model2_3d_push( raster, m2_f2u(point.x) >> 8 );
			model2_3d_push( raster, m2_f2u(point.y) >> 8 );
			model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

			/* if it's a quad, push one more point */
			if ( attr & 1 )
			{
				/* read in the next point */
				point.x = m2_u2f( *input++ );
				point.y = m2_u2f( *input++ );
				point.pz = m2_u2f( *input++ );

				/* transform with the current matrix */
				transform_point( &point, geo->matrix );

				/* save for normal calculation */
				p3.x = point.x; p3.y = point.y; p3.pz = point.pz;

				/* apply focus */
				apply_focus( geo, &point );

				/* push to the 3d rasterizer */
				model2_3d_push( raster, m2_f2u(point.x) >> 8 );
				model2_3d_push( raster, m2_f2u(point.y) >> 8 );
				model2_3d_push( raster, m2_f2u(point.pz) >> 8 );
			}
			else
			{
				/* skip the next 3 points */
				input += 3;

				/* for triangles, the rope of P1(n) is achieved by P0(n-1) (linktype 3) */
				p3.x = p2.x; p3.y = p2.y; p3.pz = p2.pz;
			}
		}
		else /* we're done */
		{
			break;
		}

		/* link type */
		switch( (attr>>8) & 3 )
		{
			case 0:
			case 2:
			{
				/* reuse P0(n) and P1(n) */
				p0.x = p2.x; p0.y = p2.y; p0.pz = p2.pz;
				p1.x = p3.x; p1.y = p3.y; p1.pz = p3.pz;
			}
			break;

			case 1:
			{
				/* reuse P0(n-1) and P0(n) */
				p1.x = p2.x; p1.y = p2.y; p1.pz = p2.pz;
			}
			break;

			case 3:
			{
				/* reuse P1(n-1) and P1(n) */
				p0.x = p3.x; p0.y = p3.y; p0.pz = p3.pz;
			}
			break;
		}
	}

	/* notify the 3d rasterizer we're done */
	model2_3d_push( raster, 0 );
}

/* Parse Polygons: No Normals, Specular case */
static void geo_parse_nn_s( geo_state *geo, u32 *input, u32 count )
{
	raster_state *raster = geo->raster;
	poly_vertex point, normal, p0, p1, p2, p3;
	u32  attr, i;

	/* read the 1st point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* save for normal calculation */
	p0.x = point.x; p0.y = point.y; p0.pz = point.pz;

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* read the 2nd point */
	point.x = m2_u2f( *input++ );
	point.y = m2_u2f( *input++ );
	point.pz = m2_u2f( *input++ );

	/* transform with the current matrix */
	transform_point( &point, geo->matrix );

	/* save for normal calculation */
	p1.x = point.x; p1.y = point.y; p1.pz = point.pz;

	/* apply focus */
	apply_focus( geo, &point );

	/* push it to the 3d rasterizer */
	model2_3d_push( raster, m2_f2u(point.x) >> 8 );
	model2_3d_push( raster, m2_f2u(point.y) >> 8 );
	model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

	/* loop through the following links */
	for( i = 0; i < count; i++ )
	{
		/* read in the attributes */
		attr = *input++;

		/* push to the 3d rasterizer */
		model2_3d_push( raster, attr & 0x0003FFFF );

		if ( (attr & 3) != 0 ) /* quad or triangle */
		{
			float               dotl, dotp, luminance, distance, specular;
			float               coef, face;
			s32               luma;
			texture_parameter * texparam;

			/* Skip normal */
			input += 3;

			/* read in the next point */
			point.x = m2_u2f( *input++ );
			point.y = m2_u2f( *input++ );
			point.pz = m2_u2f( *input++ );

			/* transform with the current matrix */
			transform_point( &point, geo->matrix );

			/* save for normal calculation */
			p2.x = point.x; p2.y = point.y; p2.pz = point.pz;

			/* compute the normal */
			vector_cross3( &normal, &p0, &p1, &p2 );

			/* normalize it */
			normalize_vector( &normal );

			/* calculate the dot product of the normal and the light vector */
			dotl = dot_product( &normal, &geo->light );

			/* calculate the dot product of the normal and the point */
			dotp = dot_product( &normal, &point );

			/* apply focus */
			apply_focus( geo, &point );

			/* determine whether this is the front or the back of the polygon */
			face = 0x100; /* rear */
			if ( dotp >= 0 ) face = 0; /* front */

			/* get the texture parameters */
			texparam = &geo->texture_parameters[(attr>>18) & 0x1f];

			/* calculate luminance and specular */
			if ( (dotl * dotp) < 0 ) luminance = 0;
			else luminance = fabs( dotl );

			specular = ((2*dotl) * normal.pz) - geo->light.pz;
			if ( specular < 0 ) specular = 0;
			if ( texparam->specular_control == 0 ) specular = 0;
			if ( (texparam->specular_control >> 1) != 0 ) specular *= specular;
			if ( (texparam->specular_control >> 2) != 0 ) specular *= specular;
			if ( ((texparam->specular_control+1) >> 3) != 0 ) specular *= specular;

			specular *= texparam->specular_scale;

			luminance = (luminance * texparam->diffuse) + texparam->ambient + specular;
			luma = (s32)luminance;

			if ( luma > 255 ) luma = 255;
			if ( luma < 0 ) luma = 0;

			/* add the face bit to the luma */
			luma += face;

			/* extract distance coefficient */
			coef = geo->coef_table[attr>>27];

			/* calculate texture level of detail */
			distance = coef * fabs( dotp ) * geo->lod;

			/* push to the 3d rasterizer */
			model2_3d_push( raster, luma << 15 );
			model2_3d_push( raster, m2_f2u(distance) >> 8 );
			model2_3d_push( raster, m2_f2u(point.x) >> 8 );
			model2_3d_push( raster, m2_f2u(point.y) >> 8 );
			model2_3d_push( raster, m2_f2u(point.pz) >> 8 );

			/* if it's a quad, push one more point */
			if ( attr & 1 )
			{
				/* read in the next point */
				point.x = m2_u2f( *input++ );
				point.y = m2_u2f( *input++ );
				point.pz = m2_u2f( *input++ );

				/* transform with the current matrix */
				transform_point( &point, geo->matrix );

				/* save for normal calculation */
				p3.x = point.x; p3.y = point.y; p3.pz = point.pz;

				/* apply focus */
				apply_focus( geo, &point );

				/* push to the 3d rasterizer */
				model2_3d_push( raster, m2_f2u(point.x) >> 8 );
				model2_3d_push( raster, m2_f2u(point.y) >> 8 );
				model2_3d_push( raster, m2_f2u(point.pz) >> 8 );
			}
			else
			{
				/* skip the next 3 points */
				input += 3;

				/* for triangles, the rope of P1(n) is achieved by P0(n-1) (linktype 3) */
				p3.x = p2.x; p3.y = p2.y; p3.pz = p2.pz;
			}
		}
		else /* we're done */
		{
			break;
		}

		/* link type */
		switch( (attr>>8) & 3 )
		{
			case 0:
			case 2:
			{
				/* reuse P0(n) and P1(n) */
				p0.x = p2.x; p0.y = p2.y; p0.pz = p2.pz;
				p1.x = p3.x; p1.y = p3.y; p1.pz = p3.pz;
			}
			break;

			case 1:
			{
				/* reuse P0(n-1) and P0(n) */
				p1.x = p2.x; p1.y = p2.y; p1.pz = p2.pz;
			}
			break;

			case 3:
			{
				/* reuse P1(n-1) and P1(n) */
				p0.x = p3.x; p0.y = p3.y; p0.pz = p3.pz;
			}
			break;
		}
	}

	/* notify the 3d rasterizer we're done */
	model2_3d_push( raster, 0 );
}

/*******************************************
 *
 *  Geometry Engine Commands
 *
 *******************************************/

/* Command 00: NOP */
u32 *geo_nop( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;

	/* push the opcode to the 3d rasterizer */
	model2_3d_push( raster, opcode >> 23 );

	return input;
}

/* Command 01: Object Data */
u32 *geo_object_data( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;
	u32  tpa = *input++;     /* Texture Point Address */
	u32  tha = *input++;     /* Texture Header Address */
	u32  oba = *input++;     /* Object Address */
	u32  obc = *input++;     /* Object Count */

	u32 *obp;                /* Object Pointer */

	/* push the initial set of data to the 3d rasterizer */
	model2_3d_push( raster, opcode >> 23 );
	model2_3d_push( raster, tpa );
	model2_3d_push( raster, tha );

	/* select where we're reading polygon information from */
	if ( oba & 0x01000000 )
	{
		/* Fast polygon RAM */
		obp = &geo->polygon_ram1[oba & 0x7FFF];
	}
	else if ( oba & 0x00800000 )
	{
		/* Polygon ROM */
		obp = &geo->polygon_rom[oba & geo->polygon_rom_mask];
	}
	else
	{
		/* Slow Polygon RAM */
		obp = &geo->polygon_ram0[oba & 0x7FFF];
	}

	// if count == 0 then rolls over to max size
	// Virtual On & Gunblade NY
	if(obc == 0)
		obc = 0xfffff;

	switch( geo->mode & 3 )
	{
		/* Normals present, No Specular */
		case 0: geo_parse_np_ns( geo, obp, obc ); break;

		/* Normals present, Specular */
		case 1: geo_parse_np_s( geo, obp, obc ); break;

		/* No Normals present, No Specular */
		case 2: geo_parse_nn_ns( geo, obp, obc ); break;

		/* No Normals present, Specular */
		case 3: geo_parse_nn_s( geo, obp, obc ); break;
	}

	/* move by 4 parameters */
	return input;
}

/* Command 02: Direct Data */
u32 *geo_direct_data( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;
	u32  tpa = *input++;     /* Texture Point Address */
	u32  tha = *input++;     /* Texture Header Address */
	u32  attr;

	/* push the initial set of data to the 3d rasterizer */
	model2_3d_push( raster, (opcode >> 23) - 1 );
	model2_3d_push( raster, tpa );
	model2_3d_push( raster, tha );

	/* push the initial points */
	model2_3d_push( raster, (*input++) >> 8 ); /* x */
	model2_3d_push( raster, (*input++) >> 8 ); /* y */
	model2_3d_push( raster, (*input++) >> 8 ); /* z */

	model2_3d_push( raster, (*input++) >> 8 ); /* x */
	model2_3d_push( raster, (*input++) >> 8 ); /* y */
	model2_3d_push( raster, (*input++) >> 8 ); /* z */

	do
	{
		/* read in the attributes */
		attr = *input++;

		if ( (attr & 3) == 0 )
			break;

		/* push attributes */
		model2_3d_push( raster, attr & 0x00FFFFFF );

		/* push luma */
		model2_3d_push( raster, (*input++) >> 8 );

		/* push distance */
		model2_3d_push( raster, (*input++) >> 8 );

		/* push the next point */
		model2_3d_push( raster, (*input++) >> 8 ); /* x */
		model2_3d_push( raster, (*input++) >> 8 ); /* y */
		model2_3d_push( raster, (*input++) >> 8 ); /* z */

		/* if it's a quad, output another point */
		if ( attr & 1 )
		{
			model2_3d_push( raster, (*input++) >> 8 ); /* x */
			model2_3d_push( raster, (*input++) >> 8 ); /* y */
			model2_3d_push( raster, (*input++) >> 8 ); /* z */
		}
	} while( 1 );

	/* we're done */
	model2_3d_push( raster, 0 );

	return input;
}

/* Command 03: Window Data */
u32 *geo_window_data( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;
	u32  x, y, i;

	/* start by pushing the opcode */
	model2_3d_push( raster, opcode >> 23 );

	/*
	    we're going to move 6 coordinates to the 3d rasterizer:
	    - starting coordinate
	    - completion coordinate
	    - vanishing point 0 (eye mode 0)
	    - vanishing point 1 (eye mode 1)
	    - vanishing point 2 (eye mode 2)
	    - vanishing point 3 (eye mode 3)
	*/

	for( i = 0; i < 6; i++ )
	{
		/* read in the coordinate */
		y = *input++;

		/* convert to the 3d rasterizer format (00XXXYYY) */
		x = ( y & 0x0FFF0000 ) >> 4 ;
		y &= 0xFFF;

		/* push it */
		model2_3d_push( raster, x | y );
	}

	return input;
}

/* Command 04: Texture Data Write */
u32 *geo_texture_data( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;
	u32  i, count;

	/* start by pushing the opcode */
	model2_3d_push( raster, opcode >> 23 );

	/* push the starting address/dsp id */
	model2_3d_push( raster, *input++ );

	/* get the count */
	count = *input++;
	if ( input + count > geo->buf_end ) count = (input < geo->buf_end) ? (u32)(geo->buf_end - input) : 0;

	/* push the count */
	model2_3d_push( raster, count );

	/* loop and send the data */
	for( i = 0; i < count; i++ )
		model2_3d_push( raster, *input++ );

	return input;
}

/* Command 05: Polygon Data */
u32 *geo_polygon_data( geo_state *geo, u32 opcode, u32 *input )
{
	u32  address, count, i;
	u32 *p;

	(void)opcode;

	/* read in the address */
	address = *input++;

	/* prepare the pointer */
	if ( address & 0x01000000 )
	{
		/* Fast polygon RAM */
		p = &geo->polygon_ram1[address & 0x7FFF];
	}
	else
	{
		/* Slow Polygon RAM */
		p = &geo->polygon_ram0[address & 0x7FFF];
	}

	/* read the count */
	count = *input++;

	/* move the data (bounds-checked) */
	if ( input + count > geo->buf_end ) count = (input < geo->buf_end) ? (u32)(geo->buf_end - input) : 0;
	u32 *base = (address & 0x01000000u) ? geo->polygon_ram1 : geo->polygon_ram0;
	(void)p;
	for( i = 0; i < count; i++ )
		base[(address + i) & 0x7fffu] = *input++;

	return input;
}

/* Command 06: Texture Parameters */
u32 *geo_texture_parameters( geo_state *geo, u32 opcode, u32 *input )
{
	u32  index, count, i, param;

	(void)opcode;

	/* read in the index */
	index = (*input++) & 0x1fu;

	/* read in the conut */
	count = *input++;
	if ( count > 32u ) count = 32u;
	if ( input + count * 2u > geo->buf_end ) return (u32 *)geo->buf_end;

	for( i = 0; i < count; i++ )
	{
		/* read in the texture parameters */
		param = *input++;

		geo->texture_parameters[index & 31u].diffuse = (float)( param & 0xFF );
		geo->texture_parameters[index & 31u].ambient = (float)( (param >> 8) & 0xFF );
		geo->texture_parameters[index & 31u].specular_control = (param >> 24) & 0xFF;
		geo->texture_parameters[index & 31u].specular_scale = (float)( (param >> 16) & 0xFF );

		/* read in the distance coefficient */
		geo->coef_table[index] = m2_u2f(*input++);

		index = (index + 1) & 0x1F;
	}

	return input;
}

/* Command 07: Geo Mode */
u32 *geo_mode( geo_state *geo, u32 opcode, u32 *input )
{
	(void)opcode;

	/* read in the mode */
	geo->mode = *input++;

	return input;
}

/* Command 08: ZSort Mode */
u32 *geo_zsort_mode( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;

	/* push the opcode */
	model2_3d_push( raster, opcode >> 23 );

	/* push the mode */
	model2_3d_push( raster, (*input++) >> 8 );

	return input;
}

/* Command 09: Focal Distance */
u32 *geo_focal_distance( geo_state *geo, u32 opcode, u32 *input )
{
	(void)opcode;

	/* read the x focus value */
	geo->focus.x = m2_u2f( *input++ );

	/* read the y focus value */
	geo->focus.y = m2_u2f( *input++ );

	return input;
}

/* Command 0A: Light Source Vector Write */
u32 *geo_light_source( geo_state *geo, u32 opcode, u32 *input )
{
	(void)opcode;

	/* read the x light value */
	geo->light.x = m2_u2f( *input++ );

	/* read the y light value */
	geo->light.y = m2_u2f( *input++ );

	/* read the z light value */
	geo->light.pz = m2_u2f( *input++ );

	return input;
}

/* Command 0B: Transformation Matrix Write */
u32 *geo_matrix_write( geo_state *geo, u32 opcode, u32 *input )
{
	u32  i;

	(void)opcode;

	/* read in the transformation matrix */
	for( i = 0; i < 12; i++ )
		geo->matrix[i] = m2_u2f( *input++ );

	return input;
}

/* Command 0C: Parallel Transfer Vector Write */
u32 *geo_translate_write( geo_state *geo, u32 opcode, u32 *input )
{
	u32  i;

	(void)opcode;

	/* read in the translation vector */
	for( i = 0; i < 3; i++ )
		geo->matrix[i+9] = m2_u2f( *input++ );

	return input;
}

/* Command 0D: Geo Data Memory Push (undocumented, unsupported) */
u32 *geo_data_mem_push( geo_state *geo, u32 opcode, u32 *input )
{
	u32  address, count, i;

	/*
	    This command pushes data stored in the Geometry DSP's RAM
	    to the hardware 3D rasterizer. Since we don't emulate the
	    DSP, we don't know what the RAM contents are.

	    Eventually, we could check for the address, and if it
	    happens to point to a polygon ROM, we could potentially
	    emulate it partially.

	    No games are known to use this command yet.
	*/


	(void)opcode;

	/* read in the address */
	address = *input++;

	/* read in the count */
	count = *input++;

	m2_noop( "SEGA GEO: Executing unsupported geo_data_mem_push (address = %08x, count = %08x)\n", address, count );

	(void)i;
/*
    for( i = 0; i < count; i++ )
        model2_3d_push( 0 );
*/

	return input;
}

/* Command 0E: Geo Test */
u32 *geo_test( geo_state *geo, u32 opcode, u32 *input )
{
	u32      data, blocks, address, count, checksum, i;

	(void)opcode;

	/* fifo test */
	data = 1;

	for( i = 0; i < 32; i++ )
	{
		if ( *input++ != data )
		{
			/* TODO: Set Red LED on */
			m2_noop( "SEGA GEO: FIFO Test failed\n" );
		}

		data <<= 1;
	}

	/* get the number of checksums we have to run */
	blocks = *input++;

	for( i = 0; i < blocks; i++ )
	{
		u32  sum_even, sum_odd, j;

		/* read in the address */
		address = (*input++) & 0x7FFFFF;

		/* read in the count */
		count = *input++;

		/* read in the checksum */
		checksum = *input++;

		/* reset the checksum counters */
		sum_even = 0;
		sum_odd = 0;

		for( j = 0; j < count; j++ )
		{
			data = geo->polygon_rom[address++];

			address &= geo->polygon_rom_mask;

			sum_even += data >> 16;
			sum_even &= 0xFFFF;

			sum_odd += data & 0xFFFF;
			sum_odd &= 0xFFFF;
		}

		sum_even += checksum >> 16;
		sum_even &= 0xFFFF;

		sum_odd += checksum & 0xFFFF;
		sum_odd &= 0xFFFF;

		if ( sum_even != 0 || sum_odd != 0 )
		{
			/* TODO: Set Green LED on */
			m2_noop( "SEGA GEO: Polygon ROM Test failed\n" );
		}
	}

	return input;
}

/* Command 0F: End */
u32 *geo_end( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;

	(void)opcode;

	/* signal the end of this data block the rasterizer */
	model2_3d_push( raster, 0xFF000000 );

	/* signal end by returning NULL */
	return NULL;
}

/* Command 10: Dummy */
u32 *geo_dummy( geo_state *geo, u32 opcode, u32 *input )
{
//  u32  data;
	(void)opcode;

	/* do the dummy read cycle */
//  data = *input++;
	input++;

	return input;
}

/* Command 14: Log Data Write */
u32 *geo_log_data( geo_state *geo, u32 opcode, u32 *input )
{
	raster_state *raster = geo->raster;
	u32  i, count;

	/* start by pushing the opcode */
	model2_3d_push( raster, opcode >> 23 );

	/* push the starting address/dsp id */
	model2_3d_push( raster, *input++ );

	/* get the count */
	count = *input++;

	/* push the count */
	model2_3d_push( raster, count << 2 );

	/* loop and send the data */
	for( i = 0; i < count; i++ )
	{
		u32  data = *input++;

		model2_3d_push( raster, data & 0xff );
		model2_3d_push( raster, (data >> 8) & 0xff );
		model2_3d_push( raster, (data >> 16) & 0xff );
		model2_3d_push( raster, (data >> 24) & 0xff );
	}

	return input;
}

/* Command 16: LOD */
u32 *geo_lod( geo_state *geo, u32 opcode, u32 *input )
{
	(void)opcode;

	/* read in the LOD */
	geo->lod = m2_u2f(*input++);

	return input;
}

/* Command 1D: Code Upload  (undocumented, unsupported) */
u32 *geo_code_upload( geo_state *geo, u32 opcode, u32 *input )
{
	u32  count, i;

	/*
	    This command uploads code to program memory and
	    optionally runs it. Probably used for debugging.

	    No games are known to use this command yet.
	*/

	m2_noop( "SEGA GEO: Uploading debug code (unimplemented)\n" );

	(void)opcode;

	/* read in the flags */
//  flags = *input++;
	input++;

	/* read in the count */
	count = *input++;

	for( i = 0; i < count; i++ )
	{
		[[maybe_unused]] u64  code;

		/* read the top part of the opcode */
		code = *input++;

		code <<= 32;

		/* the bottom part comes in two pieces */
		code |= *input++;
		code |= (*input++) << 16;
	}

	/*
	    Bit 10 of flags indicate whether to run iummediately after upload
	*/

/*
    if ( flags & 0x400 )
        code_jump();
*/

	return input;
}

/* Command 1E: Code Jump (undocumented, unsupported) */
u32 *geo_code_jump( geo_state *geo, u32 opcode, u32 *input )
{
//  u32  address;

	/*
	    This command jumps to a specified address in program
	    memory. Code can be uploaded with function 1D.
	    Probably used for debugging.

	    No games are known to use this command yet.
	*/

	m2_noop( "SEGA GEO: Jumping to debug code (unimplemented)\n" );

	(void)opcode;

//  address = *input++ & 0x3FF;
	input++;

/*
    code_jump( address )
*/
	return input;
}

u32 *geo_process_command( geo_state *geo, u32 opcode, u32 *input, int *end_code )
{
	switch( (opcode >> 23) & 0x1f )
	{
		case 0x00: input = geo_nop( geo, opcode, input );                   break;
		case 0x01: input = geo_object_data( geo, opcode, input );           break;
		case 0x02: input = geo_direct_data( geo, opcode, input );           break;
		case 0x03: input = geo_window_data( geo, opcode, input );           break;
		case 0x04: input = geo_texture_data( geo, opcode, input );          break;
		case 0x05: input = geo_polygon_data( geo, opcode, input );          break;
		case 0x06: input = geo_texture_parameters( geo, opcode, input );    break;
		case 0x07: input = geo_mode( geo, opcode, input );                  break;
		case 0x08: input = geo_zsort_mode( geo, opcode, input );            break;
		case 0x09: input = geo_focal_distance( geo, opcode, input );        break;
		case 0x0A: input = geo_light_source( geo, opcode, input );          break;
		case 0x0B: input = geo_matrix_write( geo, opcode, input );          break;
		case 0x0C: input = geo_translate_write( geo, opcode, input );       break;
		case 0x0D: input = geo_data_mem_push( geo, opcode, input );         break;
		case 0x0E: input = geo_test( geo, opcode, input );                  break;
		case 0x0F: input = geo_end( geo, opcode, input ); *end_code = 1; break;
		case 0x10: input = geo_dummy( geo, opcode, input );                 break;
		case 0x11: input = geo_object_data( geo, opcode, input );           break;
		case 0x12: input = geo_direct_data( geo, opcode, input );           break;
		case 0x13: input = geo_window_data( geo, opcode, input );           break;
		case 0x14: input = geo_log_data( geo, opcode, input );              break;
		case 0x15: input = geo_polygon_data( geo, opcode, input );          break;
		case 0x16: input = geo_lod( geo, opcode, input );                   break;
		case 0x17: input = geo_mode( geo, opcode, input );                  break;
		case 0x18: input = geo_zsort_mode( geo, opcode, input );            break;
		case 0x19: input = geo_focal_distance( geo, opcode, input );        break;
		case 0x1A: input = geo_light_source( geo, opcode, input );          break;
		case 0x1B: input = geo_matrix_write( geo, opcode, input );          break;
		case 0x1C: input = geo_translate_write( geo, opcode, input );       break;
		case 0x1D: input = geo_code_upload( geo, opcode, input );           break;
		case 0x1E: input = geo_code_jump( geo, opcode, input );             break;
		case 0x1F: input = geo_end( geo, opcode, input ); *end_code = 1; break;
	}

	return input;
}


/* ---- Pure C99 Scanline Triangle Rasterizer (faithful to model2rd.ipp) ---- */
static void raster_tri_span_untex(model2_3d_t *r, u32 *dst_row, int y, int x0, int x1,
                                  u32 colorbase, int checker) {
    u16 c16 = r->mem.palram[(colorbase + 0x1000u) & 0x1fffu];
    u32 tr = pal5bit((u8)((c16 >>  0) & 0x1fu));
    u32 tg = pal5bit((u8)((c16 >>  5) & 0x1fu));
    u32 tb = pal5bit((u8)((c16 >> 10) & 0x1fu));
    u32 argb = 0xff000000u | (tr << 16) | (tg << 8) | tb;
    if (checker) {
        for (int x = x0; x < x1; x++)
            if ((x ^ y) & 1) dst_row[x] = argb;
    } else {
        for (int x = x0; x < x1; x++)
            dst_row[x] = argb;
    }
}

static inline void build_tex_lut16(model2_3d_t *r, u32 colorbase, u32 lumabase, u32 lut[16]) {
    u16 c16 = r->mem.palram[(colorbase + 0x1000u) & 0x1fffu] & 0x7fffu;
    const u16 *col_r = &r->mem.colorxlat[0x0000 + (((c16 >>  0) & 0x1fu) << 8)];
    const u16 *col_g = &r->mem.colorxlat[0x2000 + (((c16 >>  5) & 0x1fu) << 8)];
    const u16 *col_b = &r->mem.colorxlat[0x4000 + (((c16 >> 10) & 0x1fu) << 8)];
    const u16 *lumaram = r->mem.lumaram;
    const u8  *gamma = r->gamma_table;
    for (u32 t = 0; t < 16u; t++) {
        u32 luma = lumaram[(lumabase + (t << 3)) & 0x7fffu];
        if (luma > 0x3fu) luma = 0x3fu;
        u32 tr = gamma[col_r[luma] & 0xffu];
        u32 tg = gamma[col_g[luma] & 0xffu];
        u32 tb = gamma[col_b[luma] & 0xffu];
        lut[t] = 0xff000000u | (tr << 16) | (tg << 8) | tb;
    }
}

static void raster_tri_span_tex(u32 *dst_row, int y, int x0, int x1,
                                float ooz, float uoz, float voz,
                                float dooz, float duoz, float dvoz,
                                const u32 lut[16],
                                const u32 *sheet, u32 texx, u32 texy,
                                u32 texw_mask, u32 texh_mask,
                                int checker, int translucent) {
    /* 16-pixel affine span subdivision: perspective divide only at segment endpoints */
    float inv0 = (ooz != 0.0f) ? (65536.0f / ooz) : 0.0f;
    int32_t u0 = (int32_t)(uoz * inv0);
    int32_t v0 = (int32_t)(voz * inv0);
    int x = x0;
    while (x < x1) {
        int seg = x1 - x;
        if (seg > 16) seg = 16;
        float fseg = (float)seg;
        ooz += dooz * fseg;
        uoz += duoz * fseg;
        voz += dvoz * fseg;
        float inv1 = (ooz != 0.0f) ? (65536.0f / ooz) : 0.0f;
        int32_t u1 = (int32_t)(uoz * inv1);
        int32_t v1 = (int32_t)(voz * inv1);
        int32_t du = (u1 - u0) / seg;
        int32_t dv = (v1 - v0) / seg;
        int32_t cu = u0, cv = v0;
        int xe = x + seg;
        if (!checker && !translucent) {
            for (; x < xe; x++, cu += du, cv += dv) {
                u16 t = get_texel(texx, texy, (cu >> 16) & (int)texw_mask, (cv >> 16) & (int)texh_mask, sheet);
                dst_row[x] = lut[t & 0xfu];
            }
        } else if (!checker) {
            for (; x < xe; x++, cu += du, cv += dv) {
                u16 t = get_texel(texx, texy, (cu >> 16) & (int)texw_mask, (cv >> 16) & (int)texh_mask, sheet);
                if (t != 0x0fu) dst_row[x] = lut[t & 0xfu];
            }
        } else {
            for (; x < xe; x++, cu += du, cv += dv) {
                if (((x ^ y) & 1) == 0) continue;
                u16 t = get_texel(texx, texy, (cu >> 16) & (int)texw_mask, (cv >> 16) & (int)texh_mask, sheet);
                if (translucent && t == 0x0fu) continue;
                dst_row[x] = lut[t & 0xfu];
            }
        }
        u0 = u1;
        v0 = v1;
    }
}

static void render_triangle_c99(model2_3d_t *r, const triangle *tri_in,
                                u32 *pixels, int fb_w, int fb_h) {
    u8 renderer = (u8)((tri_in->texheader[0] >> 13) & 7u);
    int checker     = (renderer & 4) != 0;
    int textured    = (renderer & 2) != 0;
    int translucent = (renderer & 1) != 0;
    if (!textured && translucent) return;

    int vp_x0 = tri_in->viewport[0] + r->crtc_xoffset;
    int vp_x1 = tri_in->viewport[2] + r->crtc_xoffset;
    int vp_y0 = (384 - tri_in->viewport[3]) + r->crtc_yoffset;
    int vp_y1 = (384 - tri_in->viewport[1]) + r->crtc_yoffset;
    if (vp_x0 < 0) vp_x0 = 0;
    if (vp_y0 < 0) vp_y0 = 0;
    if (vp_x1 >= fb_w) vp_x1 = fb_w - 1;
    if (vp_y1 >= fb_h) vp_y1 = fb_h - 1;
    if (vp_x0 > vp_x1 || vp_y0 > vp_y1) return;

    poly_vertex v[3];
    for (int i = 0; i < 3; i++) {
        float invz = 1.0f / (tri_in->v[i].pz > 0.001f ? tri_in->v[i].pz : 0.001f);
        v[i].x = (float)(r->crtc_xoffset + tri_in->center[0]) + tri_in->v[i].x * invz;
        v[i].y = (float)((384 - tri_in->center[1]) + r->crtc_yoffset) - tri_in->v[i].y * invz;
        if (textured) {
            v[i].pz = invz;
            v[i].pu = tri_in->v[i].pu * invz * 0.125f;
            v[i].pv = tri_in->v[i].pv * invz * 0.125f;
        } else {
            v[i].pz = v[i].pu = v[i].pv = 0.0f;
        }
    }

    if (v[0].y > v[1].y) { poly_vertex t = v[0]; v[0] = v[1]; v[1] = t; }
    if (v[1].y > v[2].y) { poly_vertex t = v[1]; v[1] = v[2]; v[2] = t; }
    if (v[0].y > v[1].y) { poly_vertex t = v[0]; v[0] = v[1]; v[1] = t; }

    float total_h = v[2].y - v[0].y;
    if (total_h < 0.001f) return;

    float dooz = 0.0f, duoz = 0.0f, dvoz = 0.0f;
    u32 lumabase = ((u32)(tri_in->texheader[1] & 0xffu) << 7) + (((u32)tri_in->luma >> 5) ^ 7u);
    u32 colorbase = (tri_in->texheader[3] >> 6) & 0x3ffu;
    u32 texw_mask = 0, texh_mask = 0, texx = 0, texy = 0;
    const u32 *sheet = NULL;
    if (textured) {
        u32 texw = 32u << ((tri_in->texheader[0] >> 0) & 7u);
        u32 texh = 32u << ((tri_in->texheader[0] >> 3) & 7u);
        texw_mask = texw - 1u;
        texh_mask = texh - 1u;
        texx = 32u * ((tri_in->texheader[2] >> 0) & 0x1fu);
        texy = 32u * (((tri_in->texheader[2] >> 6) & 0x1fu) + (tri_in->texheader[2] & 0x20u));
        sheet = (tri_in->texheader[2] & 0x1000u) ? r->mem.textureram1 : r->mem.textureram0;

        float denom = (v[1].x - v[2].x) * (v[0].y - v[2].y) - (v[0].x - v[2].x) * (v[1].y - v[2].y);
        if (fabsf(denom) < 1e-6f) return;
        float inv_d = 1.0f / denom;
        dooz = ((v[1].pz - v[2].pz) * (v[0].y - v[2].y) - (v[0].pz - v[2].pz) * (v[1].y - v[2].y)) * inv_d;
        duoz = ((v[1].pu - v[2].pu) * (v[0].y - v[2].y) - (v[0].pu - v[2].pu) * (v[1].y - v[2].y)) * inv_d;
        dvoz = ((v[1].pv - v[2].pv) * (v[0].y - v[2].y) - (v[0].pv - v[2].pv) * (v[1].y - v[2].y)) * inv_d;
    }

    int y_start = (int)ceilf(v[0].y - 0.5f);
    int y_end   = (int)ceilf(v[2].y - 0.5f) - 1;
    if (y_start < vp_y0) y_start = vp_y0;
    if (y_end   > vp_y1) y_end   = vp_y1;
    if (y_start > y_end) return;

    float inv_02 = 1.0f / total_h;
    float h01 = v[1].y - v[0].y;
    float h12 = v[2].y - v[1].y;
    float inv_01 = (h01 > 1e-5f) ? (1.0f / h01) : 0.0f;
    float inv_12 = (h12 > 1e-5f) ? (1.0f / h12) : 0.0f;

    u32 lut[16];
    if (textured) build_tex_lut16(r, colorbase, lumabase, lut);
    for (int y = y_start; y <= y_end; y++) {
        float fy = (float)y + 0.5f;
        float t02 = (fy - v[0].y) * inv_02;
        if (t02 < 0.0f) t02 = 0.0f;
        if (t02 > 1.0f) t02 = 1.0f;
        float xa = v[0].x + (v[2].x - v[0].x) * t02;
        float ooza = v[0].pz + (v[2].pz - v[0].pz) * t02;
        float uoza = v[0].pu + (v[2].pu - v[0].pu) * t02;
        float voza = v[0].pv + (v[2].pv - v[0].pv) * t02;

        float xb, oozb, uozb, vozb;
        if (fy < v[1].y && inv_01 > 0.0f) {
            float t = (fy - v[0].y) * inv_01;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            xb   = v[0].x  + (v[1].x  - v[0].x)  * t;
            oozb = v[0].pz + (v[1].pz - v[0].pz) * t;
            uozb = v[0].pu + (v[1].pu - v[0].pu) * t;
            vozb = v[0].pv + (v[1].pv - v[0].pv) * t;
        } else {
            float t = (inv_12 > 0.0f) ? ((fy - v[1].y) * inv_12) : 0.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            xb   = v[1].x  + (v[2].x  - v[1].x)  * t;
            oozb = v[1].pz + (v[2].pz - v[1].pz) * t;
            uozb = v[1].pu + (v[2].pu - v[1].pu) * t;
            vozb = v[1].pv + (v[2].pv - v[1].pv) * t;
        }

        if (xa > xb) {
            float tmp;
            tmp = xa; xa = xb; xb = tmp;
            tmp = ooza; ooza = oozb; oozb = tmp;
            tmp = uoza; uoza = uozb; uozb = tmp;
            tmp = voza; voza = vozb; vozb = tmp;
        }

        int x0 = (int)ceilf(xa - 0.5f);
        int x1 = (int)ceilf(xb - 0.5f);
        if (x0 < vp_x0) x0 = vp_x0;
        if (x1 > vp_x1 + 1) x1 = vp_x1 + 1;
        if (x0 >= x1) continue;

        u32 *dst_row = &pixels[y * fb_w];
        if (!textured) {
            raster_tri_span_untex(r, dst_row, y, x0, x1, colorbase, checker);
        } else {
            float dx = ((float)x0 + 0.5f) - xa;
            raster_tri_span_tex(dst_row, y, x0, x1,
                                ooza + dooz * dx, uoza + duoz * dx, voza + dvoz * dx,
                                dooz, duoz, dvoz,
                                lut, sheet, texx, texy,
                                texw_mask, texh_mask, checker, translucent);
        }
    }
}

model2_3d_t *model2_3d_create(const model2_3d_mem_t *mem) {
    model2_3d_t *r = (model2_3d_t *)calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->mem = *mem;
    for (int i = 0; i < 256; i++)
        r->gamma_table[i] = (u8)(255.0 * pow((double)i / 255.0, 2.2));
    model2_3d_reset(r);
    return r;
}

void model2_3d_destroy(model2_3d_t *r) { free(r); }

void model2_3d_reset(model2_3d_t *r) {
    if (!r) return;
    memset(&r->raster, 0, sizeof(r->raster));
    memset(&r->geo, 0, sizeof(r->geo));
    r->raster.texture_rom = (u16 *)r->mem.textures_rom;
    r->raster.texture_rom_mask = (r->mem.textures_bytes >= 2) ? (u32)((r->mem.textures_bytes / 2) - 1) : 0;
    r->geo.raster = &r->raster;
    r->geo.polygon_rom = (u32 *)r->mem.polygons_rom;
    r->geo.polygon_rom_mask = (r->mem.polygons_bytes >= 4) ? (u32)((r->mem.polygons_bytes / 4) - 1) : 0;
    r->geo.buf_end = r->mem.bufferram + (0x20000 / 4);
    r->crtc_xoffset = 0;
    r->crtc_yoffset = 0;
}

void model2_3d_set_zclip(model2_3d_t *r, uint32_t data) {
    if (r) r->raster.master_z_clip = (u8)data;
}

void model2_3d_set_xoffset(model2_3d_t *r, int16_t xoffs) {
    if (r) r->crtc_xoffset = xoffs;
}

void model2_3d_set_yoffset(model2_3d_t *r, int16_t yoffs) {
    if (r) r->crtc_yoffset = yoffs;
}

uint32_t model2_3d_render_frame(model2_3d_t *r, uint32_t geo_read_start_address,
                                uint32_t *pixels, int width, int height) {
    if (!r || !r->mem.bufferram || !pixels) return 0;
    raster_state *raster = &r->raster;

    raster->tri_list_index = 0;
    memset(raster->tri_sorted_list, 0, sizeof(raster->tri_sorted_list));
    raster->min_z = 0xffffu;
    raster->max_z = 0;

    u32 address = (geo_read_start_address & 0x1ffffu) / 4u;
    u32 *input = (u32 *)&r->mem.bufferram[address];
    int end_code = 0;
    int guard = 0;
    while (!end_code && (input >= r->mem.bufferram) && (input - r->mem.bufferram) < (0x20000 / 4) && guard < 100000) {
        guard++;
        u32 opcode = *input++;
        if (opcode & 0x80000000u) {
            if (opcode & 0x78000000u) break;
            address = (opcode & 0x1ffffu) / 4u;
            input = (u32 *)&r->mem.bufferram[address];
            continue;
        }
        input = geo_process_command(&r->geo, opcode, input, &end_code);
    }

    if (raster->tri_list_index == 0) return 0;

    for (s32 z = (s32)raster->max_z; z >= (s32)raster->min_z; z--) {
        triangle *tri = raster->tri_sorted_list[z];
        while (tri) {
            render_triangle_c99(r, tri, pixels, width, height);
            tri = (triangle *)tri->next;
        }
    }
    return raster->tri_list_index;
}
