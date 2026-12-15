#include "arcadeport/z80.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t z80_direct_mem[65536];

uint8_t z80_direct_in(uint16_t port) {
    (void)port;
    return 0xff;
}

void z80_direct_out(uint16_t port, uint8_t value) {
    (void)port;
    (void)value;
}

static char logbuf[128 * 1024];
static size_t log_len;

static void emit_ch(char ch) {
    fputc(ch, stdout);
    if (log_len + 1 < sizeof logbuf) logbuf[log_len++] = ch;
}

static void bdos(z80_t *cpu) {
    uint8_t fn = cpu->c;
    if (fn == 2) {
        emit_ch((char)cpu->e);
    } else if (fn == 9) {
        uint16_t a = (uint16_t)((cpu->d << 8) | cpu->e);
        for (;;) {
            uint8_t ch = z80_direct_mem[a++];
            if (ch == '$') break;
            emit_ch((char)ch);
        }
        fflush(stdout);
    }
    uint16_t ret = (uint16_t)(z80_direct_mem[cpu->sp] | (z80_direct_mem[(uint16_t)(cpu->sp + 1)] << 8));
    cpu->sp = (uint16_t)(cpu->sp + 2);
    cpu->pc = ret;
}

static int load_com(const char *path) {
    FILE *f = fopen(path, "rb");
    long n;
    if (!f) {
        perror(path);
        return 0;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    n = ftell(f);
    if (n < 0 || n > 60000) {
        fclose(f);
        return 0;
    }
    rewind(f);
    memset(z80_direct_mem, 0, sizeof z80_direct_mem);
    if (fread(z80_direct_mem + 0x100, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return 0;
    }
    fclose(f);
    z80_direct_mem[6] = 0x00;
    z80_direct_mem[7] = 0xfe;
    return 1;
}

int main(int argc, char **argv) {
    z80_t cpu;
    unsigned long steps = 0;
    const char *path = argc > 1 ? argv[1] : "third_party/zexall/zexdoc.com";
    const unsigned long limit = argc > 2 ? strtoul(argv[2], NULL, 10) : 20000000000UL;
    if (!load_com(path)) return 1;
    memset(&cpu, 0, sizeof cpu);
    z80_reset(&cpu);
    cpu.pc = 0x0100;
    log_len = 0;
    while (steps < limit) {
        if (cpu.pc == 0) break;
        if (cpu.pc == 5) {
            bdos(&cpu);
            logbuf[log_len] = 0;
            if (strstr(logbuf, "ERROR")) {
                fprintf(stderr, "\nexerciser reported ERROR after %lu steps\n", steps);
                return 1;
            }
            continue;
        }
        if (cpu.halted) {
            fprintf(stderr, "halted at %04x\n", cpu.pc);
            return 1;
        }
        z80_step(&cpu);
        steps++;
    }
    if (cpu.pc != 0) {
        fprintf(stderr, "stopped after %lu steps at pc=%04x\n", steps, cpu.pc);
        return 1;
    }
    logbuf[log_len] = 0;
    if (!strstr(logbuf, "Tests complete")) {
        fprintf(stderr, "\n%s ended without 'Tests complete' after %lu steps\n", path, steps);
        return 1;
    }
    fprintf(stderr, "\n%s finished in %lu instructions\n", path, steps);
    return 0;
}
