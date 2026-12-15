#include "arcadeport/z80.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    const uint8_t prog[] = {0x3e, 0x00, 0x3c, 0xfe, 0x0a, 0x20, 0xfb, 0x47, 0x76};
    FILE *out;
    if (argc != 2) {
        fprintf(stderr, "usage: test_emit out.c\n");
        return 2;
    }
    out = fopen(argv[1], "w");
    if (!out) return 1;
    if (z80_emit_c(prog, sizeof prog, 0, out) != 0) {
        fclose(out);
        return 1;
    }
    fclose(out);
    return 0;
}
