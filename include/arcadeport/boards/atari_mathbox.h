#ifndef ARCADEPORT_BOARDS_ATARI_MATHBOX_H
#define ARCADEPORT_BOARDS_ATARI_MATHBOX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Atari math boxes (Phase 13).
   Tempest: the 4-bit-slice microcoded math box is modelled at the level of its
   documented commands (register loads, rotate / multiply-accumulate, divide,
   window test and distance); the command numbers are the low address bits of
   $6080-$609F. Star Wars: the matrix processor (microcode PROMs 136021-110..113
   driving a serial multiplier-accumulator with its own 2K-word RAM, shared
   with the 6809 at $5000-$5FFF) and the hardware divider. Behaviour follows the
   BSD-3-Clause MAME mathbox / starwars drivers as a hardware reference; the
   code is original. */

typedef struct tempest_mathbox {
    int32_t result;
    int16_t reg[16];
} tempest_mathbox;

void tempest_mathbox_reset(tempest_mathbox *m);
void tempest_mathbox_go(tempest_mathbox *m, int offset, uint8_t data);
static inline uint8_t tempest_mathbox_lo(const tempest_mathbox *m) { return (uint8_t)(m->result & 0xff); }
static inline uint8_t tempest_mathbox_hi(const tempest_mathbox *m) { return (uint8_t)((m->result >> 8) & 0xff); }

typedef struct sw_matrix {
    uint8_t strobe[1024], mask[1024], am[1024];   /* decoded microcode */
    int mpa, bic;
    int16_t a, b, c;
    int32_t acc;
    uint8_t ram[0x1000];                          /* math RAM, big-endian 16-bit words */
    uint64_t run_until;                           /* master clock time the processor stays busy until */
    uint16_t dvd_shift, quotient, divisor, dividend;
    uint32_t prng;
} sw_matrix;

/* proms: the four 1K x 4 PROM images (136021-110, -111, -112, -113), 1024 bytes each. */
void sw_matrix_init(sw_matrix *m, const uint8_t *prom0, const uint8_t *prom1, const uint8_t *prom2, const uint8_t *prom3);
void sw_matrix_reset(sw_matrix *m);
void sw_matrix_write(sw_matrix *m, int offset, uint8_t data, uint64_t now);   /* $4700-$4707 */
uint8_t sw_matrix_read(sw_matrix *m, int offset);                              /* $4700, $4701, $4703 */
int sw_matrix_busy(const sw_matrix *m, uint64_t now);

#ifdef __cplusplus
}
#endif
#endif
