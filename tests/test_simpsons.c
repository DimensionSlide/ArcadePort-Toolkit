#include "arcadeport/boards/simpsons.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    if (simpsons_set_count() != 9) { fprintf(stderr, "expected 9 sets, got %d\n", simpsons_set_count()); return 1; }
    int m4 = simpsons_machine_by_set("simpsons");
    int m2 = simpsons_machine_by_set("simpsons2p");
    if (!simpsons_is_machine(m4) || simpsons_num_players(m4) != 4) { fprintf(stderr, "4p check failed\n"); return 1; }
    if (!simpsons_is_machine(m2) || simpsons_num_players(m2) != 2) { fprintf(stderr, "2p check failed\n"); return 1; }
    simpsons_t *b = simpsons_create(m4);
    if (!b) return 1;
    simpsons_reset(b);
    simpsons_destroy(b);
    printf("simpsons_board: 9 official sets verified\n");
    return 0;
}
