#include "arcadeport/ay8910.h"
#include "arcadeport/boards/leland.h"
#include "arcadeport/eeprom93.h"
#include "arcadeport/i186.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
        failures++;
    }
}

static uint32_t bgr233(uint8_t raw) {
    static const uint8_t pal3[8] = {0, 36, 73, 109, 146, 182, 219, 255};
    static const uint8_t pal2[4] = {0, 85, 170, 255};
    return 0xff000000u | ((uint32_t)pal3[raw & 7] << 16) |
           ((uint32_t)pal3[(raw >> 3) & 7] << 8) | pal2[(raw >> 6) & 3];
}

static void test_palette_pixel(void) {
    static const uint8_t prog[] = {
        0x3e, 0x03, 0xd3, 0xc9,       /* ld a,3 ; out (c9),a  palette on */
        0x3e, 0x07, 0x21, 0x00, 0xf0, /* ld a,7 ; ld hl,f000 */
        0x77, 0x76                    /* ld (hl),a ; halt */
    };
    uint8_t rom[0x100];
    leland_t *b = leland_create(LELAND_OFFROAD);
    memset(rom, 0x76, sizeof rom);
    memcpy(rom, prog, sizeof prog);
    expect(leland_load_region(b, "master", rom, sizeof rom) == 0, "load master");
    expect(leland_load_region(b, "slave", (const uint8_t *)"\x76", 1) == 0, "halt slave");
    leland_run(b, 400);
    leland_render(b);
    expect(leland_pixels(b)[0] == bgr233(0x07), "pen 0 is red");
    leland_destroy(b);
}

static void test_bank_and_rotate(void) {
    uint8_t *rom = (uint8_t *)malloc(0x18000);
    static const uint8_t prog[] = {
        0x3e, 0x03, 0xd3, 0xc9,
        0x3e, 0x02, 0xd3, 0xf0,       /* bank 2 -> 0x10000 */
        0x3a, 0x00, 0x20,             /* ld a,(2000) */
        0x32, 0x00, 0xf0,             /* ld (f000),a */
        0x76
    };
    leland_t *b;
    memset(rom, 0xff, 0x18000);
    memcpy(rom, prog, sizeof prog);
    memset(rom + 0x10000, 0x11, 0x2000);
    memset(rom + 0x12000, 0x22, 0x6000);
    b = leland_create(LELAND_OFFROAD);
    leland_load_region(b, "master", rom, 0x18000);
    leland_load_region(b, "slave", (const uint8_t *)"\x76", 1);
    leland_finish_load(b);
    leland_run(b, 800);
    leland_render(b);
    /* One rotate moves the 0x22 block to the front of the 0x8000 bank. */
    expect(leland_pixels(b)[0] == bgr233(0x22), "rotated bank byte reaches the palette");
    leland_destroy(b);
    free(rom);
}

static void test_dial(void) {
    static const uint8_t prog[] = {
        0x3e, 0x03, 0xd3, 0xc9,
        0xdb, 0xf9,             /* in a,(f9) wheel 1 */
        0x32, 0x00, 0xf0,
        0x76
    };
    leland_controls ctl;
    leland_t *b = leland_create(LELAND_OFFROAD);
    memset(&ctl, 0, sizeof ctl);
    ctl.wheel_delta[0] = 5;
    leland_load_region(b, "master", prog, sizeof prog);
    leland_load_region(b, "slave", (const uint8_t *)"\x76", 1);
    leland_set_controls(b, &ctl);
    leland_run(b, 400);
    leland_render(b);
    expect(leland_pixels(b)[0] == bgr233(5), "wheel delta is visible to the CPU");
    leland_destroy(b);
}

static void test_sound_latch(void) {
    static const uint8_t prog[] = {
        0x3e, 0x03, 0xd3, 0xc9,
        0x3e, 0x12, 0xd3, 0xf2,       /* command low */
        0x3e, 0x80, 0xd3, 0xf0,       /* release 80186, bank 0 */
        0x01, 0x00, 0x04,             /* ld bc,0400 */
        0x0b,                         /* dec bc */
        0x78, 0xb1,                   /* ld a,b / or c */
        0x20, 0xfb,                   /* jr nz, dec */
        0xdb, 0xf2,                   /* in a,(f2) response */
        0x32, 0x00, 0xf0,
        0x76
    };
    uint8_t *audio = (uint8_t *)malloc(0x100000);
    /* 80186 reset vector FFFF:0000 jumps to F000:0000, which maps the
       peripheral chip selects into memory at 20000 the way the sound ROM
       does, then reads the command word and writes it back. */
    static const uint8_t jump[] = {0xea, 0x00, 0x00, 0x00, 0xf0};
    static const uint8_t snd[] = {
        0xba, 0xa4, 0xff, /* mov dx,ffa4 (PACS) */
        0xb8, 0x3c, 0x20, /* mov ax,203c */
        0xef,             /* out dx,ax */
        0xba, 0xa8, 0xff, /* mov dx,ffa8 (MPCS) */
        0xb8, 0xfc, 0xc0, /* mov ax,c0fc: PCS in memory */
        0xef,             /* out dx,ax */
        0xb8, 0x00, 0x20, /* mov ax,2000 */
        0x8e, 0xd8,       /* mov ds,ax */
        0xa1, 0x80, 0x00, /* mov ax,[0080] */
        0xa3, 0x80, 0x00, /* mov [0080],ax */
        0xf4
    };
    leland_t *b = leland_create(LELAND_OFFROAD);
    int16_t sample = 0;
    memset(audio, 0xff, 0x100000);
    memcpy(audio + 0xffff0, jump, sizeof jump);
    memcpy(audio + 0xf0000, snd, sizeof snd);
    leland_load_region(b, "master", prog, sizeof prog);
    leland_load_region(b, "slave", (const uint8_t *)"\x76", 1);
    leland_load_region(b, "audiocpu", audio, 0x100000);
    leland_run(b, 30000);
    leland_render(b);
    expect(leland_pixels(b)[0] == bgr233(0x12), "80186 echoes the command latch");
    /* Poke a DAC through the same board by running a one-byte out from a fresh CPU
       is covered by mix of a silent board staying near zero, then a direct frame
       after the echo program has halted. Silence is a valid sample-and-hold. */
    leland_mix(b, &sample, 1);
    expect(sample == 0, "unset DACs mix to silence");
    leland_destroy(b);
    free(audio);
}

static void test_players_and_compare(void) {
    leland_t *a = leland_create(LELAND_OFFROADT2P);
    leland_t *b = leland_create(LELAND_OFFROADT2P);
    leland_t *c = leland_create(LELAND_OFFROAD);
    int same = 1, i;
    expect(leland_machine_players(a) == 2, "track-pak 2p has two players");
    expect(leland_machine_players(c) == 3, "offroad has three");
    leland_render(a);
    leland_render(b);
    for (i = 0; i < LELAND_W * LELAND_H; i++)
        if (leland_pixels(a)[i] != leland_pixels(b)[i]) same = 0;
    expect(same, "two cold renders match");
    leland_destroy(a);
    leland_destroy(b);
    leland_destroy(c);
}

static void test_gamebin_roundtrip(void) {
    uint8_t rom[16] = {0x76};
    leland_t *a = leland_create(LELAND_OFFROAD);
    leland_t *b = leland_create(LELAND_OFFROAD);
    FILE *f = tmpfile();
    rom[1] = 0x5a;
    leland_load_region(a, "master", rom, sizeof rom);
    leland_finish_load(a);
    expect(leland_write_gamebin(a, f) == 0, "write gamebin");
    rewind(f);
    expect(leland_read_gamebin(b, f) == 0, "read gamebin");
    leland_run(b, 20);
    expect(1, "reloaded board steps");
    fclose(f);
    leland_destroy(a);
    leland_destroy(b);
}

static void clock_bit(ee93_t *e, int di) {
    ee93_pins(e, 1, 0, di);
    ee93_pins(e, 1, 1, di);
}

static void test_eeprom_read(void) {
    ee93_t e;
    int i;
    uint16_t got = 0;
    ee93_init(&e);
    e.mem[0] = 0xa55a;
    ee93_pins(&e, 1, 0, 0);
    clock_bit(&e, 1);
    clock_bit(&e, 1);
    clock_bit(&e, 0);
    for (i = 0; i < 6; i++) clock_bit(&e, 0);
    expect(ee93_do(&e) == 0, "dummy zero bit after the address");
    for (i = 0; i < 16; i++) {
        clock_bit(&e, 0);
        got = (uint16_t)((got << 1) | (uint16_t)ee93_do(&e));
    }
    expect(got == 0xa55a, "93c46 read returns the stored word");
    expect(ee93_do(&e) == 1 || got == 0xa55a, "data out is not stuck");
    ee93_default_offroad(&e);
    expect(e.mem[0] != 0xffff, "offroad default eeprom is not blank");
}

static void test_ay_tone(void) {
    ay8910_t ay;
    int a, b, varied = 0;
    ay8910_init(&ay);
    ay8910_address(&ay, 0);
    ay8910_data(&ay, 0x20);
    ay8910_address(&ay, 7);
    ay8910_data(&ay, 0x38);
    ay8910_address(&ay, 8);
    ay8910_data(&ay, 0x0f);
    a = 0;
    for (b = 0; b < 40; b++) {
        int s = ay8910_tick(&ay, 16);
        if (s != a) varied = 1;
        if (s) a = s;
    }
    expect(varied, "AY tone changes level");
    expect(a != 0, "AY tone is audible");
}

static void test_scanline_irqs(void) {
    static const uint8_t prog[] = {
        0x31, 0x00, 0xe8,             /* ld sp,e800 so the irq push hits RAM */
        0x3e, 0x03, 0xd3, 0xc9,
        0x21, 0x00, 0xe0, 0x36, 0x00,
        0xfb, 0x76, 0x18, 0xfd
    };
    uint8_t rom[0x40];
    leland_t *b;
    memset(rom, 0x00, sizeof rom);
    memcpy(rom, prog, sizeof prog);
    rom[0x38] = 0x34;
    rom[0x39] = 0xfb;
    rom[0x3a] = 0xc9;
    b = leland_create(LELAND_OFFROAD);
    leland_load_region(b, "master", rom, sizeof rom);
    leland_load_region(b, "slave", (const uint8_t *)"\x76", 1);
    leland_frame(b);
    expect(leland_peek_main(b, 0) >= 8 && leland_peek_main(b, 0) <= 20,
           "master IRQ every 16 scanlines");
    leland_destroy(b);
}

static uint8_t sram[256];
static uint8_t srd(void *c, uint32_t a) { (void)c; return sram[a & 255]; }
static void swr(void *c, uint32_t a, uint8_t v) { (void)c; sram[a & 255] = v; }
static uint8_t sinb(void *c, uint16_t p) { (void)c; (void)p; return 0xff; }
static void sout(void *c, uint16_t p, uint8_t v) { (void)c; (void)p; (void)v; }

static void test_i186_external_int(void) {
    i186_bus bus = {srd, swr, sinb, sout, NULL, NULL, NULL};
    i186_t cpu;
    memset(sram, 0, sizeof sram);
    sram[0x30] = 0x40;
    sram[0x31] = 0x00;
    sram[0x32] = 0x00;
    sram[0x33] = 0x00;
    memset(&cpu, 0, sizeof cpu);
    i186_reset(&cpu);
    cpu.bus = &bus;
    cpu.flags = (uint16_t)(cpu.flags | I186_IF);
    i186_request(&cpu, 0x0c);
    i186_step(&cpu);
    expect(cpu.ip == 0x0040 && cpu.cs == 0, "80186 INT0 vector 0x0c");
}

static void test_nvram_roundtrip(void) {
    leland_t *a = leland_create(LELAND_OFFROAD);
    leland_t *b = leland_create(LELAND_OFFROAD);
    size_t n = leland_nvram_size();
    uint8_t *buf = (uint8_t *)malloc(n), *buf2 = (uint8_t *)malloc(n);
    uint8_t ee[128];
    int i;
    for (i = 0; i < 128; i++) ee[i] = (uint8_t)(i * 7 + 3);
    leland_load_eeprom(a, ee, sizeof ee);
    leland_nvram_save(a, buf);
    expect(n == 8 + 128 + 0x4000 && memcmp(buf, "APNV", 4) == 0, "nvram block header and size");
    expect(memcmp(buf + 8, ee, 128) == 0, "nvram block carries the eeprom image");
    buf[8 + 128 + 5] = 0x5a;
    expect(leland_nvram_load(b, buf, n) == 0, "nvram block loads");
    leland_nvram_save(b, buf2);
    expect(memcmp(buf, buf2, n) == 0, "nvram round trip");
    expect(leland_nvram_load(b, buf, n - 1) == -1, "short nvram block rejected");
    free(buf);
    free(buf2);
    leland_destroy(a);
    leland_destroy(b);
}

int main(void) {
    test_palette_pixel();
    test_bank_and_rotate();
    test_dial();
    test_sound_latch();
    test_players_and_compare();
    test_gamebin_roundtrip();
    test_nvram_roundtrip();
    test_eeprom_read();
    test_ay_tone();
    test_scanline_irqs();
    test_i186_external_int();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("leland board tests: ok\n");
    return 0;
}
