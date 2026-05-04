#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "world.h"

/*
 * World data and pattern seeding live in this module. The world buffer is a
 * flat row-major array, so every coordinate is converted with y * width + x.
 */

static const PatternDef EDIT_PATTERNS[EDIT_PATTERN_COUNT] = {
    {"Cursor", {NULL, NULL, NULL, NULL, NULL}, 0},
    {"Block", {"##", "##", NULL, NULL, NULL}, 2},
    {"Blinker", {"###", NULL, NULL, NULL, NULL}, 1},
    {"Glider", {".#.", "..#", "###", NULL, NULL}, 3},
    {"Toad", {".###", "###.", NULL, NULL, NULL}, 2},
    {"Beacon", {"##..", "##..", "..##", "..##", NULL}, 4},
    {"LWSS", {".####", "#...#", "....#", "#..#.", NULL}, 4},
    {"Tub", {".#.", "#.#", ".#.", NULL, NULL}, 3},
    {"Boat", {"##.", "#.#", ".#.", NULL, NULL}, 3},
    {"Loaf", {".##.", "#..#", ".#.#", "..#.", NULL}, 4}
};

typedef struct {
    const char *name;
    MapSeedType seed;
} PregenMapOption;

/*
 * Lexicon pattern rows below were transcribed from playgameoflife.com/lexicon,
 * which republishes Stephen A. Silver's Life Lexicon under CC BY-SA 3.0.
 */
static const PregenMapOption PREGEN_MAP_OPTIONS[] = {
    {"Demo Patterns", MAP_SEED_DEMO},
    {"Glider Lane", MAP_SEED_GLIDER_LANE},
    {"Oscillator Garden", MAP_SEED_OSCILLATOR_GARDEN},
    {"Pulsar", MAP_SEED_PULSAR},
    {"Pentadecathlon", MAP_SEED_PENTADECA},
    {"Century", MAP_SEED_CENTURY},
    {"Acorn", MAP_SEED_ACORN},
    {"R-pentomino", MAP_SEED_R_PENTOMINO},
    {"Gosper Glider Gun", MAP_SEED_GOSPER_GUN},
    {"B-heptomino", MAP_SEED_B_HEPTOMINO},
    {"Pi-heptomino", MAP_SEED_PI_HEPTOMINO},
    {"C-heptomino", MAP_SEED_C_HEPTOMINO},
    {"X-pentomino", MAP_SEED_X_PENTOMINO}
};

/** @brief Return a random live or dead cell for random map generation. */
static char random_cell(void) {
    return (rand() % 100) < RANDOM_FILL_PERCENT ? LIVE_CELL : DEAD_CELL;
}

/** @brief Clamp an integer between the provided lower and upper bounds. */
static int clamp_int(int value, int minimum, int maximum) {
    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

const PatternDef *get_edit_pattern(int pattern_index) {
    if (pattern_index < 0 || pattern_index >= EDIT_PATTERN_COUNT) {
        return &EDIT_PATTERNS[0];
    }

    return &EDIT_PATTERNS[pattern_index];
}

int get_pregen_map_option_count(void) {
    return (int)(sizeof(PREGEN_MAP_OPTIONS) / sizeof(PREGEN_MAP_OPTIONS[0]));
}

const char *get_pregen_map_option_name(int option_index) {
    if (option_index < 0 || option_index >= get_pregen_map_option_count()) {
        return "Unknown";
    }

    return PREGEN_MAP_OPTIONS[option_index].name;
}

MapSeedType get_pregen_map_option_seed(int option_index) {
    if (option_index < 0 || option_index >= get_pregen_map_option_count()) {
        return MAP_SEED_DEMO;
    }

    return PREGEN_MAP_OPTIONS[option_index].seed;
}

void apply_world_border(World *world) {
    if (world->cells == NULL || world->width <= 0 || world->height <= 0) {
        return;
    }

    for (int x = 0; x < world->width; ++x) {
        world->cells[x] = BORDER_CELL;
        world->cells[(world->height - 1) * world->width + x] = BORDER_CELL;
    }

    for (int y = 0; y < world->height; ++y) {
        world->cells[y * world->width] = BORDER_CELL;
        world->cells[y * world->width + (world->width - 1)] = BORDER_CELL;
    }
}

void clear_world(World *world, char fill) {
    if (world->cells == NULL) {
        return;
    }

    memset(world->cells, fill, (size_t)world->width * (size_t)world->height);
}

void set_cell(World *world, int x, int y, char value) {
    if (x < 0 || x >= world->width || y < 0 || y >= world->height) {
        return;
    }

    world->cells[y * world->width + x] = value;
}

void toggle_edit_cell(World *world, int x, int y) {
    char *cell;

    if (x <= 0 || x >= world->width - 1 || y <= 0 || y >= world->height - 1) {
        return;
    }

    cell = &world->cells[y * world->width + x];
    *cell = (*cell == LIVE_CELL) ? DEAD_CELL : LIVE_CELL;
}

void copy_world_interior(World *destination, const World *source) {
    int copy_width;
    int copy_height;

    if (destination->cells == NULL || source->cells == NULL) {
        return;
    }

    clear_world(destination, DEAD_CELL);

    copy_width = destination->width < source->width ? destination->width : source->width;
    copy_height = destination->height < source->height ? destination->height : source->height;

    for (int y = 1; y < copy_height - 1; ++y) {
        for (int x = 1; x < copy_width - 1; ++x) {
            destination->cells[y * destination->width + x] = source->cells[y * source->width + x];
        }
    }

    apply_world_border(destination);
}

int create_world(World *world, int width, int height) {
    int cell_count = width * height;

    world->cells = (char *)malloc((size_t)cell_count);
    if (world->cells == NULL) {
        return 0;
    }

    world->width = width;
    world->height = height;

    for (int i = 0; i < cell_count; ++i) {
        world->cells[i] = DEAD_CELL;
    }

    apply_world_border(world);
    return 1;
}

void free_world(World *world) {
    if (world == NULL) {
        return;
    }

    free(world->cells);
    world->cells = NULL;
    world->width = 0;
    world->height = 0;
}

int ensure_world_capacity_with_offset(World *world, int visible_width, int visible_height, int *offset_x, int *offset_y) {
    int old_width = world->width;
    int old_height = world->height;
    int required_width = visible_width * WORLD_SCALE_FACTOR;
    int required_height = visible_height * WORLD_SCALE_FACTOR;
    int new_width = world->width;
    int new_height = world->height;
    int shift_x = 0;
    int shift_y = 0;
    char *resized_cells;

    if (offset_x != NULL) {
        *offset_x = 0;
    }
    if (offset_y != NULL) {
        *offset_y = 0;
    }

    if (required_width < MIN_WORLD_WIDTH) {
        required_width = MIN_WORLD_WIDTH;
    }

    if (required_height < MIN_WORLD_HEIGHT) {
        required_height = MIN_WORLD_HEIGHT;
    }

    if (new_width < required_width) {
        new_width = required_width;
    }

    if (new_height < required_height) {
        new_height = required_height;
    }

    if (new_width == world->width && new_height == world->height) {
        return 1;
    }

    /*
     * Keep the old content visually centered when the backing world grows.
     * The caller applies the same shift to camera/cursor coordinates.
     */
    shift_x = (new_width - old_width) / 2;
    shift_y = (new_height - old_height) / 2;

    resized_cells = (char *)malloc((size_t)new_width * (size_t)new_height);
    if (resized_cells == NULL) {
        return 0;
    }

    memset(resized_cells, DEAD_CELL, (size_t)new_width * (size_t)new_height);

    /* Copy only the playable interior; the border is rebuilt afterwards. */
    for (int y = 1; y < old_height - 1; ++y) {
        for (int x = 1; x < old_width - 1; ++x) {
            resized_cells[(y + shift_y) * new_width + (x + shift_x)] = world->cells[y * old_width + x];
        }
    }

    free(world->cells);
    world->cells = resized_cells;
    world->width = new_width;
    world->height = new_height;
    apply_world_border(world);

    if (offset_x != NULL) {
        *offset_x = shift_x;
    }
    if (offset_y != NULL) {
        *offset_y = shift_y;
    }

    return 1;
}

int create_shrunk_world_copy(
    const World *source,
    World *destination,
    int visible_width,
    int visible_height,
    int focus_x,
    int focus_y,
    int *offset_x,
    int *offset_y) {
    int target_width = visible_width * WORLD_SCALE_FACTOR;
    int target_height = visible_height * WORLD_SCALE_FACTOR;
    int source_left;
    int source_top;
    char *resized_cells;

    if (source == NULL || destination == NULL || source->cells == NULL) {
        return 0;
    }

    if (offset_x != NULL) {
        *offset_x = 0;
    }
    if (offset_y != NULL) {
        *offset_y = 0;
    }

    if (target_width < MIN_WORLD_WIDTH) {
        target_width = MIN_WORLD_WIDTH;
    }

    if (target_height < MIN_WORLD_HEIGHT) {
        target_height = MIN_WORLD_HEIGHT;
    }

    if (target_width > source->width) {
        target_width = source->width;
    }
    if (target_height > source->height) {
        target_height = source->height;
    }

    if (target_width < 2 || target_height < 2) {
        return 0;
    }

    /*
     * Choose a source rectangle around the requested focus point, but clamp it
     * so the rectangle always stays inside the existing world.
     */
    source_left = clamp_int(focus_x - (target_width / 2), 0, source->width - target_width);
    source_top = clamp_int(focus_y - (target_height / 2), 0, source->height - target_height);

    resized_cells = (char *)malloc((size_t)target_width * (size_t)target_height);
    if (resized_cells == NULL) {
        return 0;
    }

    memset(resized_cells, DEAD_CELL, (size_t)target_width * (size_t)target_height);

    /* Copy the selected playable area into a fresh destination buffer. */
    for (int y = 1; y < target_height - 1; ++y) {
        for (int x = 1; x < target_width - 1; ++x) {
            int old_x = source_left + x;
            int old_y = source_top + y;

            if (old_x > 0 && old_x < source->width - 1 &&
                old_y > 0 && old_y < source->height - 1) {
                resized_cells[y * target_width + x] = source->cells[old_y * source->width + old_x];
            }
        }
    }

    free(destination->cells);
    destination->cells = resized_cells;
    destination->width = target_width;
    destination->height = target_height;
    apply_world_border(destination);

    if (offset_x != NULL) {
        *offset_x = -source_left;
    }
    if (offset_y != NULL) {
        *offset_y = -source_top;
    }

    return 1;
}

int resize_world_to_match(World *destination, const World *source) {
    char *cells;

    if (destination->width == source->width && destination->height == source->height) {
        return 1;
    }

    cells = (char *)malloc((size_t)source->width * (size_t)source->height);
    if (cells == NULL) {
        return 0;
    }

    free(destination->cells);
    destination->cells = cells;
    destination->width = source->width;
    destination->height = source->height;
    return 1;
}

void stamp_pattern(World *world, int origin_x, int origin_y, const char *const pattern[], int pattern_height) {
    for (int y = 0; y < pattern_height; ++y) {
        int pattern_width = (int)strlen(pattern[y]);

        for (int x = 0; x < pattern_width; ++x) {
            /* Only # is painted; dots/spaces keep the existing map untouched. */
            if (pattern[y][x] == '#') {
                set_cell(world, origin_x + x, origin_y + y, LIVE_CELL);
            }
        }
    }
}

void stamp_edit_pattern(World *world, int origin_x, int origin_y, int pattern_index) {
    const PatternDef *pattern = get_edit_pattern(pattern_index);

    if (pattern->height <= 0) {
        toggle_edit_cell(world, origin_x, origin_y);
        return;
    }

    stamp_pattern(world, origin_x, origin_y, pattern->rows, pattern->height);
    apply_world_border(world);
}

/** @brief Clear the world and stamp one pattern around the center of the map. */
static void seed_single_centered_pattern(
    World *world,
    const char *const pattern[],
    int pattern_height) {
    int pattern_width = (int)strlen(pattern[0]);
    int origin_x = (world->width - pattern_width) / 2;
    int origin_y = (world->height - pattern_height) / 2;

    clear_world(world, DEAD_CELL);
    stamp_pattern(world, origin_x, origin_y, pattern, pattern_height);
    apply_world_border(world);
}

void seed_demo_patterns(World *world) {
    static const char *glider[] = {
        ".#.",
        "..#",
        "###"
    };
    static const char *blinker[] = {
        "###"
    };
    static const char *toad[] = {
        ".###",
        "###."
    };
    static const char *beacon[] = {
        "##..",
        "##..",
        "..##",
        "..##"
    };
    int center_x = world->width / 2;
    int center_y = world->height / 2;

    clear_world(world, DEAD_CELL);
    stamp_pattern(world, center_x - 10, center_y - 5, glider, 3);
    stamp_pattern(world, center_x - 2, center_y, blinker, 1);
    stamp_pattern(world, center_x + 6, center_y - 2, toad, 2);
    stamp_pattern(world, center_x - 12, center_y + 4, beacon, 4);
    apply_world_border(world);
}

void seed_random_map(World *world) {
    clear_world(world, DEAD_CELL);

    for (int y = 1; y < world->height - 1; ++y) {
        for (int x = 1; x < world->width - 1; ++x) {
            world->cells[y * world->width + x] = random_cell();
        }
    }

    apply_world_border(world);
}

void clear_map_interior(World *world) {
    clear_world(world, DEAD_CELL);
    apply_world_border(world);
}

void seed_glider_lane(World *world) {
    static const char *glider[] = {
        ".#.",
        "..#",
        "###"
    };
    int center_y = world->height / 2;

    clear_world(world, DEAD_CELL);

    for (int x = 6; x < world->width - 8; x += 14) {
        stamp_pattern(world, x, center_y - 2 + ((x / 14) % 2), glider, 3);
    }

    apply_world_border(world);
}

void seed_oscillator_garden(World *world) {
    static const char *blinker[] = {
        "###"
    };
    static const char *toad[] = {
        ".###",
        "###."
    };
    static const char *beacon[] = {
        "##..",
        "##..",
        "..##",
        "..##"
    };
    int center_x = world->width / 2;
    int center_y = world->height / 2;

    clear_world(world, DEAD_CELL);

    stamp_pattern(world, center_x - 22, center_y - 8, blinker, 1);
    stamp_pattern(world, center_x - 8, center_y - 6, toad, 2);
    stamp_pattern(world, center_x + 10, center_y - 8, beacon, 4);

    stamp_pattern(world, center_x - 22, center_y + 6, blinker, 1);
    stamp_pattern(world, center_x - 8, center_y + 4, toad, 2);
    stamp_pattern(world, center_x + 10, center_y + 4, beacon, 4);

    apply_world_border(world);
}

void seed_pulsar(World *world) {
    static const char *pulsar[] = {
        "..###...###..",
        ".............",
        "#....#.#....#",
        "#....#.#....#",
        "#....#.#....#",
        "..###...###..",
        ".............",
        "..###...###..",
        "#....#.#....#",
        "#....#.#....#",
        "#....#.#....#",
        ".............",
        "..###...###.."
    };

    seed_single_centered_pattern(world, pulsar, 13);
}

void seed_pentadecathlon(World *world) {
    static const char *pentadecathlon[] = {
        "..#....#..",
        "##.####.##",
        "..#....#.."
    };

    seed_single_centered_pattern(world, pentadecathlon, 3);
}

void seed_century(World *world) {
    static const char *century[] = {
        "..##",
        "###.",
        ".#.."
    };

    seed_single_centered_pattern(world, century, 3);
}

void seed_acorn(World *world) {
    static const char *acorn[] = {
        ".#.....",
        "...#...",
        "##..###"
    };

    seed_single_centered_pattern(world, acorn, 3);
}

void seed_r_pentomino(World *world) {
    static const char *r_pentomino[] = {
        ".##",
        "##.",
        ".#."
    };

    seed_single_centered_pattern(world, r_pentomino, 3);
}

void seed_gosper_glider_gun(World *world) {
    static const char *gosper_glider_gun[] = {
        "........................#...........",
        "......................#.#...........",
        "............##......##............##",
        "...........#...#....##............##",
        "##........#.....#...##..............",
        "##........#...#.##....#.#...........",
        "..........#.....#.......#...........",
        "...........#...#....................",
        "............##......................"
    };

    seed_single_centered_pattern(world, gosper_glider_gun, 9);
}

void seed_b_heptomino(World *world) {
    static const char *b_heptomino[] = {
        "#.##",
        "###.",
        ".#.."
    };

    seed_single_centered_pattern(world, b_heptomino, 3);
}

void seed_pi_heptomino(World *world) {
    static const char *pi_heptomino[] = {
        "###",
        "#.#",
        "#.#"
    };

    seed_single_centered_pattern(world, pi_heptomino, 3);
}

void seed_c_heptomino(World *world) {
    static const char *c_heptomino[] = {
        ".###",
        "###.",
        ".#.."
    };

    seed_single_centered_pattern(world, c_heptomino, 3);
}

void seed_x_pentomino(World *world) {
    static const char *x_pentomino[] = {
        ".#.",
        "###",
        ".#."
    };

    seed_single_centered_pattern(world, x_pentomino, 3);
}

void seed_map(World *world, MapSeedType map_seed) {
    switch (map_seed) {
        case MAP_SEED_RANDOM:
            seed_random_map(world);
            break;
        case MAP_SEED_GLIDER_LANE:
            seed_glider_lane(world);
            break;
        case MAP_SEED_OSCILLATOR_GARDEN:
            seed_oscillator_garden(world);
            break;
        case MAP_SEED_PULSAR:
            seed_pulsar(world);
            break;
        case MAP_SEED_PENTADECA:
            seed_pentadecathlon(world);
            break;
        case MAP_SEED_CENTURY:
            seed_century(world);
            break;
        case MAP_SEED_ACORN:
            seed_acorn(world);
            break;
        case MAP_SEED_R_PENTOMINO:
            seed_r_pentomino(world);
            break;
        case MAP_SEED_GOSPER_GUN:
            seed_gosper_glider_gun(world);
            break;
        case MAP_SEED_B_HEPTOMINO:
            seed_b_heptomino(world);
            break;
        case MAP_SEED_PI_HEPTOMINO:
            seed_pi_heptomino(world);
            break;
        case MAP_SEED_C_HEPTOMINO:
            seed_c_heptomino(world);
            break;
        case MAP_SEED_X_PENTOMINO:
            seed_x_pentomino(world);
            break;
        case MAP_SEED_DEMO:
        default:
            seed_demo_patterns(world);
            break;
    }
}
