#include <stdio.h>

#include "../app_config.h"
#include "../world.h"

static int require_int(const char *label, int actual, int expected) {
    if (actual != expected) {
        fprintf(stderr, "%s: expected %d, got %d\n", label, expected, actual);
        return 0;
    }

    return 1;
}

static int require_char(const char *label, char actual, char expected) {
    if (actual != expected) {
        fprintf(stderr, "%s: expected '%c', got '%c'\n", label, expected, actual);
        return 0;
    }

    return 1;
}

static int test_create_shrunk_world_copy_keeps_focus_and_border(void) {
    World source = {0};
    World shrunk = {0};
    int offset_x = 0;
    int offset_y = 0;
    int ok = 1;

    if (!create_world(&source, 200, 120)) {
        fprintf(stderr, "failed to allocate source world\n");
        return 0;
    }

    set_cell(&source, 100, 60, LIVE_CELL);
    set_cell(&source, 41, 26, LIVE_CELL);

    if (!create_shrunk_world_copy(&source, &shrunk, 24, 14, 100, 60, &offset_x, &offset_y)) {
        fprintf(stderr, "create_shrunk_world_copy returned failure\n");
        free_world(&source);
        return 0;
    }

    ok = ok && require_int("shrunk width", shrunk.width, 120);
    ok = ok && require_int("shrunk height", shrunk.height, 70);
    ok = ok && require_int("x offset", offset_x, -40);
    ok = ok && require_int("y offset", offset_y, -25);
    ok = ok && require_char("focused cell", shrunk.cells[35 * shrunk.width + 60], LIVE_CELL);
    ok = ok && require_char("near-corner interior cell", shrunk.cells[1 * shrunk.width + 1], LIVE_CELL);
    ok = ok && require_char("top border", shrunk.cells[0], BORDER_CELL);
    ok = ok && require_char("left border", shrunk.cells[shrunk.width], BORDER_CELL);
    ok = ok && require_char("source stays allocated", source.cells[60 * source.width + 100], LIVE_CELL);

    free_world(&source);
    free_world(&shrunk);
    return ok;
}

int main(void) {
    if (!test_create_shrunk_world_copy_keeps_focus_and_border()) {
        return 1;
    }

    return 0;
}
