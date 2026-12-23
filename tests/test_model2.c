#include "arcadeport/boards/model2.h"
#include <stdio.h>

int main(void) {
    if (model2_set_count() != 4) { fprintf(stderr, "expected 4 sets, got %d\n", model2_set_count()); return 1; }
    if (model2_machine_by_set("daytona") != MODEL2_FIRST) return 2;
    if (model2_machine_by_set("daytonat") != 0) return 3; /* hacks excluded */

    model2_t *b = model2_create(MODEL2_FIRST);
    if (!b) return 4;
    model2_reset(b);
    model2_destroy(b);
    puts("model2_board: basic checks passed (4 official sets, hacks excluded)");
    return 0;
}
