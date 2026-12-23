/* Unit tests for ADSP-2105 DSP core (Phase 16c, Midway DCS Audio 2K). */
#include "arcadeport/adsp2105.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t pm[0x400];
    uint16_t dm[0x400];
    int tx_count;
    int last_sport;
    uint16_t last_tx;
} test_mem;

static uint32_t t_pm_r(void *c, uint32_t a) { return ((test_mem *)c)->pm[a & 0x3ffu]; }
static void     t_pm_w(void *c, uint32_t a, uint32_t d) { ((test_mem *)c)->pm[a & 0x3ffu] = d & 0xffffffu; }
static uint16_t t_dm_r(void *c, uint32_t a) { return ((test_mem *)c)->dm[a & 0x3ffu]; }
static void     t_dm_w(void *c, uint32_t a, uint16_t d) { ((test_mem *)c)->dm[a & 0x3ffu] = d; }
static void     t_tx(void *c, int sport, uint16_t d) {
    test_mem *m = (test_mem *)c;
    m->tx_count++; m->last_sport = sport; m->last_tx = d;
}

static int fail(const char *msg) { fprintf(stderr, "FAIL: %s\n", msg); return 1; }

int main(void)
{
    test_mem mem;
    memset(&mem, 0, sizeof(mem));
    adsp2105_bus bus = { &mem, t_pm_r, t_pm_w, t_dm_r, t_dm_w, t_tx, NULL, NULL };
    adsp2105_t cpu;
    adsp2105_init(&cpu, &bus);

    /* 1. Boot loader test: load 8 words (src[3] = 0 -> (0+1)*8 = 8 words) */
    uint8_t boot[32];
    memset(boot, 0, sizeof(boot));
    boot[0] = 0x40; boot[1] = 0x00; boot[2] = 0x50; boot[3] = 0x00; /* AX0 = 0x0005 */
    boot[4] = 0x40; boot[5] = 0x00; boot[6] = 0x74;                 /* AY0 = 0x0007 */
    /* ALU AR = AX0 + AY0 (always): case 0x22/0x23, bits 13..17 = 0x13 (x+y), cond = 0xf */
    boot[8] = 0x22; boot[9] = 0x60; boot[10] = 0x0f;
    adsp2105_load_boot_data(boot, mem.pm);
    if (mem.pm[0] != 0x400050u || mem.pm[1] != 0x400074u || mem.pm[2] != 0x22600fu)
        return fail("boot loader mismatch");

    /* 2. ALU immediate load + addition */
    adsp2105_reset(&cpu);
    adsp2105_run(&cpu, 3);
    if (cpu.core.ax0.u != 5 || cpu.core.ay0.u != 7 || cpu.core.ar.u != 12) {
        fprintf(stderr, "ax0=%u ay0=%u ar=%u\n", cpu.core.ax0.u, cpu.core.ay0.u, cpu.core.ar.u);
        return fail("ALU AX0+AY0=AR failed");
    }

    /* 3. MAC integer multiply: MSTAT=0x10 (integer mode), MX0=6, MY0=7, MR=MX0*MY0(SS) -> MR0=42 */
    memset(mem.pm, 0, sizeof(mem.pm));
    adsp2105_reset(&cpu);
    cpu.mstat = 0x10;
    cpu.core.mx0.s = 6;
    cpu.core.my0.s = 7;
    /* case 0x20: conditional MAC to MR, op=(0x04<<13) MR=x*y(SS), cond=0xf */
    mem.pm[0] = 0x20800fu;
    adsp2105_run(&cpu, 1);
    if (cpu.core.mr.mrx.mr0.s != 42) {
        fprintf(stderr, "MR0=%d\n", cpu.core.mr.mrx.mr0.s);
        return fail("MAC integer multiply failed");
    }

    /* 4. SPORT1 TX callback: TX1 = AR (case 0x0d, dst_grp=3, src_grp=0, dst=0x0b TX1, src=0x0a AR) */
    adsp2105_reset(&cpu);
    cpu.core.ar.u = 0x1234;
    mem.pm[0] = 0x0d0cbau;
    adsp2105_run(&cpu, 1);
    if (mem.tx_count != 1 || mem.last_sport != 1 || mem.last_tx != 0x1234)
        return fail("SPORT1 TX callback failed");

    /* 5. IRQ2 vectoring (vector 0x04, IMASK bit 5 = 0x20) */
    adsp2105_reset(&cpu);
    cpu.imask = 0x20;
    mem.pm[0] = 0x000000u; /* NOP */
    mem.pm[4] = 0x400420u; /* AX0 = 0x0042 */
    adsp2105_set_irq_line(&cpu, ADSP2105_IRQ_IRQ2, 1);
    adsp2105_run(&cpu, 1);
    if (cpu.core.ax0.u != 0x42)
        return fail("IRQ2 vectoring failed");

    printf("test_adsp2105: all 5 checks passed\n");
    return 0;
}
