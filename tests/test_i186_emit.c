#include "arcadeport/i186.h"

#include <stdio.h>

int main(int argc, char **argv) {
    const uint8_t prog[] = {0xb8, 0x00, 0x00, 0x05, 0x0a, 0x00, 0xf4};
    FILE *out;
    if (argc != 2) return 2;
    out = fopen(argv[1], "w");
    if (!out) return 1;
    if (i186_emit_c(prog, sizeof prog, 0, out) != 0) {
        fclose(out);
        return 1;
    }
    fclose(out);
    return 0;
}
