#include "arcadeport/mb86233.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint32_t g_prog[16];
static uint32_t g_data[1024];

static uint32_t t_prog_r(void *ctx, uint16_t a) { (void)ctx; return g_prog[a & 15]; }
static uint32_t t_data_r(void *ctx, uint16_t a) { (void)ctx; return g_data[a & 1023]; }
static void     t_data_w(void *ctx, uint16_t a, uint32_t v) { (void)ctx; g_data[a & 1023] = v; }

static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float    u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

int main(void) {
    memset(g_prog, 0, sizeof g_prog);
    memset(g_data, 0, sizeof g_data);

    mb86233_bus bus = { NULL, t_prog_r, t_data_r, t_data_w, NULL, NULL, NULL, NULL };
    mb86233_t c;
    mb86233_init(&c, &bus);
    mb86233_reset(&c);
    if (c.pc != 0) { fprintf(stderr, "reset pc=%u\n", c.pc); return 1; }

    /* Verify GPIO updates status bits */
    mb86233_gpio0_w(&c, 1);
    mb86233_gpio1_w(&c, 1);
    if (!c.gpio0 || !c.gpio1) { fprintf(stderr, "gpio fail\n"); return 2; }

    /* Test bitwise OR (ALU=0x02: D = D | A) and XOR (ALU=0x03: D = D ^ A) */
    c.d = 0x12340000u;
    c.a = 0x00005678u;
    g_prog[0] = (0x02u << 21); /* orad */
    g_prog[1] = (0x03u << 21); /* eord */
    mb86233_run(&c, 1);
    if (c.d != 0x12345678u) { fprintf(stderr, "orad fail: d=0x%08x\n", c.d); return 3; }
    c.a = 0x00005678u;
    mb86233_run(&c, 1);
    if (c.d != 0x12340000u) { fprintf(stderr, "eord fail: d=0x%08x\n", c.d); return 4; }

    /* Test FP add (ALU=0x06: fadd D = D + A) */
    c.d = f2u(12.5f);
    c.a = f2u(3.25f);
    g_prog[2] = (0x06u << 21);
    mb86233_run(&c, 1);
    if (fabsf(u2f(c.d) - 15.75f) > 1e-5f) {
        fprintf(stderr, "fadd fail: d=%f (0x%08x)\n", u2f(c.d), c.d);
        return 5;
    }

    puts("mb86233_unit: 4/4 checks passed");
    return 0;
}
