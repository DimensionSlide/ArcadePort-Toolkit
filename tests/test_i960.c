#include "arcadeport/i960.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t g_mem[65536];

static uint8_t  t_r8(void *ctx, uint32_t a)  { (void)ctx; return g_mem[a & 0xffffu]; }
static uint16_t t_r16(void *ctx, uint32_t a) {
    (void)ctx;
    return (uint16_t)(g_mem[a & 0xffffu] | ((uint16_t)g_mem[(a + 1) & 0xffffu] << 8));
}
static uint32_t t_r32(void *ctx, uint32_t a) {
    (void)ctx;
    return (uint32_t)g_mem[a & 0xffffu]
         | ((uint32_t)g_mem[(a + 1) & 0xffffu] << 8)
         | ((uint32_t)g_mem[(a + 2) & 0xffffu] << 16)
         | ((uint32_t)g_mem[(a + 3) & 0xffffu] << 24);
}
static void t_w8(void *ctx, uint32_t a, uint8_t v)   { (void)ctx; g_mem[a & 0xffffu] = v; }
static void t_w16(void *ctx, uint32_t a, uint16_t v) {
    (void)ctx;
    g_mem[a & 0xffffu] = (uint8_t)v;
    g_mem[(a + 1) & 0xffffu] = (uint8_t)(v >> 8);
}
static void t_w32(void *ctx, uint32_t a, uint32_t v) {
    (void)ctx;
    g_mem[a & 0xffffu] = (uint8_t)v;
    g_mem[(a + 1) & 0xffffu] = (uint8_t)(v >> 8);
    g_mem[(a + 2) & 0xffffu] = (uint8_t)(v >> 16);
    g_mem[(a + 3) & 0xffffu] = (uint8_t)(v >> 24);
}

static void put32(uint32_t a, uint32_t v) { t_w32(NULL, a, v); }

/* Encode REG format: op(31..24), dst(23..19), src2(18..14), m3(13), m2(12), m1(11), op2(10..7), s1(4..0) */
static uint32_t reg_op(uint8_t op, uint8_t op2, uint8_t dst, uint8_t s2, uint8_t s1, int m1, int m2, int m3) {
    return ((uint32_t)op << 24) | ((uint32_t)(dst & 31) << 19) | ((uint32_t)(s2 & 31) << 14)
         | ((uint32_t)(m3 & 1) << 13) | ((uint32_t)(m2 & 1) << 12) | ((uint32_t)(m1 & 1) << 11)
         | ((uint32_t)(op2 & 15) << 7) | (uint32_t)(s1 & 31);
}

static int check_reset_and_alu(void) {
    memset(g_mem, 0, sizeof g_mem);
    put32(0, 0x0100);  /* SAT */
    put32(4, 0x0200);  /* PRCB */
    put32(12, 0x1000); /* Initial IP */
    put32(0x0200 + 24, 0x4000); /* Initial FP */

    /* Program at 0x1000:
       mov  10, g0   (0x5c, op2=0xc, dst=16, s1=10, m1=1)
       mov  25, g1   (0x5c, op2=0xc, dst=17, s1=25, m1=1)
       addi g0, g1, g2  (0x59, op2=0x1, dst=18, s2=17, s1=16) -> 35
       muli g0, g1, g3  (0x74, op2=0x1, dst=19, s2=17, s1=16) -> 250
       cmpi g0, g1      (0x5a, op2=0x1, s2=17, s1=16) -> AC & 7 == 4 (less) */
    put32(0x1000, reg_op(0x5c, 0xc, 16, 0, 10, 1, 0, 0));
    put32(0x1004, reg_op(0x5c, 0xc, 17, 0, 25, 1, 0, 0));
    put32(0x1008, reg_op(0x59, 0x1, 18, 17, 16, 0, 0, 0));
    put32(0x100c, reg_op(0x74, 0x1, 19, 17, 16, 0, 0, 0));
    put32(0x1010, reg_op(0x5a, 0x1, 0, 17, 16, 0, 0, 0));
    put32(0x1014, 0x08000000u);

    i960_bus bus = { NULL, t_r8, t_r16, t_r32, NULL, t_r32, t_w8, t_w16, t_w32, NULL, NULL };
    i960_t c;
    i960_init(&c, &bus);
    i960_reset(&c);
    if (c.SAT != 0x0100 || c.PRCB != 0x0200 || c.IP != 0x1000 || c.r[I960_FP] != 0x4000) return 1;
    i960_run(&c, 100);
    if (c.r[16] != 10 || c.r[17] != 25 || c.r[18] != 35 || c.r[19] != 250) return 2;
    if ((c.AC & 7) != 4) return 3;
    return 0;
}

static int check_call_ret_rcache_spill(void) {
    /* Test nested call/ret deeper than I960_RCACHE_SIZE (6 levels deep) */
    memset(g_mem, 0, sizeof g_mem);
    put32(0, 0x0100);
    put32(4, 0x0200);
    put32(12, 0x1000);
    put32(0x0200 + 24, 0x4000);

    /* Main at 0x1000: mov 6, g0; call 0x1100; mov 0x1f, g5 */
    put32(0x1000, reg_op(0x5c, 0xc, 16, 0, 6, 1, 0, 0));
    put32(0x1004, (0x09u << 24) | (0x1100u - 0x1004u)); /* call 0x1100 */
    put32(0x1008, reg_op(0x5c, 0xc, 21, 0, 31, 1, 0, 0));
    put32(0x100c, 0x08000000u);

    /* Recursive fn at 0x1100:
       mov  g0, r4      (save depth in local r4)
       cmpi 0, g0       (0x5a, op2=1, s2=16, s1=0, m1=1)
       be   +16 (0x1118) (0x12 << 24 | 16)
       subi 1, g0, g0   (0x59, op2=2, dst=16, s2=16, s1=1, m1=1)
       call -16 (0x1100) (0x09 << 24 | ((-16) & 0xffffff))
       addi r4, g1, g1  (0x59, op2=1, dst=17, s2=17, s1=4)
       ret              (0x0a << 24) */
    put32(0x1100, reg_op(0x5c, 0xc, 4, 0, 16, 0, 0, 0));
    put32(0x1104, reg_op(0x5a, 0x1, 0, 16, 0, 1, 0, 0));
    put32(0x1108, (0x12u << 24) | 16u);
    put32(0x110c, reg_op(0x59, 0x2, 16, 16, 1, 1, 0, 0));
    put32(0x1110, (0x09u << 24) | ((uint32_t)(-16) & 0xffffffu));
    put32(0x1114, reg_op(0x59, 0x1, 17, 17, 4, 0, 0, 0));
    put32(0x1118, 0x0au << 24);

    i960_bus bus = { NULL, t_r8, t_r16, t_r32, NULL, t_r32, t_w8, t_w16, t_w32, NULL, NULL };
    i960_t c;
    i960_init(&c, &bus);
    i960_reset(&c);
    i960_run(&c, 1000);
    /* Sum 1+2+3+4+5+6 = 21 in g1, and g5 == 31 */
    if (c.r[17] != 21 || c.r[21] != 31 || c.rcache_pos != 0) {
        fprintf(stderr, "rcache fail: g1=%u g5=%u pos=%d\n", c.r[17], c.r[21], c.rcache_pos);
        return 1;
    }
    return 0;
}

static int check_float_ops(void) {
    memset(g_mem, 0, sizeof g_mem);
    put32(0, 0x0100);
    put32(4, 0x0200);
    put32(12, 0x1000);
    put32(0x0200 + 24, 0x4000);

    /* cvtir g0, fp0 (0x67, op2=4, dst=0 m3=1, s1=16)
       cvtir g1, fp1 (0x67, op2=4, dst=1 m3=1, s1=17)
       mulr  fp0, fp1, fp2 (0x78, op2=0xc, dst=2 m3=1, s2=1 m2=1, s1=0 m1=1)
       cvtri fp2, g2 (0x6c, op2=2, dst=18 m3=0, s1=2 m1=1) */
    put32(0x1000, reg_op(0x5c, 0xc, 16, 0, 7, 1, 0, 0));
    put32(0x1004, reg_op(0x5c, 0xc, 17, 0, 6, 1, 0, 0));
    put32(0x1008, reg_op(0x67, 0x4, 0, 0, 16, 0, 0, 1));
    put32(0x100c, reg_op(0x67, 0x4, 1, 0, 17, 0, 0, 1));
    put32(0x1010, reg_op(0x78, 0xc, 2, 1, 0, 1, 1, 1));
    put32(0x1014, reg_op(0x6c, 0x2, 18, 0, 2, 1, 0, 0));
    put32(0x1018, 0x08000000u);

    i960_bus bus = { NULL, t_r8, t_r16, t_r32, NULL, t_r32, t_w8, t_w16, t_w32, NULL, NULL };
    i960_t c;
    i960_init(&c, &bus);
    i960_reset(&c);
    i960_run(&c, 100);
    if (c.r[18] != 42 || fabs(c.fp[2] - 42.0) > 1e-9) {
        fprintf(stderr, "fp fail: g2=%u fp2=%f\n", c.r[18], c.fp[2]);
        return 1;
    }
    return 0;
}

int main(void) {
    int rc;
    if ((rc = check_reset_and_alu()) != 0) { fprintf(stderr, "check_reset_and_alu failed (%d)\n", rc); return 1; }
    if ((rc = check_call_ret_rcache_spill()) != 0) { fprintf(stderr, "check_call_ret_rcache_spill failed (%d)\n", rc); return 1; }
    if ((rc = check_float_ops()) != 0) { fprintf(stderr, "check_float_ops failed (%d)\n", rc); return 1; }
    puts("i960_unit: 3/3 checks passed");
    return 0;
}
