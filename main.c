#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#define WORLD_SCALE_FACTOR 2
#define MIN_WORLD_WIDTH 120
#define MIN_WORLD_HEIGHT 60
#define RANDOM_FILL_PERCENT 38

#define LIVE_CELL '#' //((char)223)
#define DEAD_CELL '.'
#define BORDER_CELL '@'
#define CURSOR_ON_CHAR 'X'

#define FRAME_DELAY_MS 33
#define INITIAL_SIMULATION_DELAY_MS 180
#define MIN_SIMULATION_DELAY_MS 30
#define MAX_SIMULATION_DELAY_MS 800
#define SIMULATION_DELAY_STEP_MS 20

#define CAMERA_MOVE_DELAY_MS 25
#define EDIT_CURSOR_MOVE_DELAY_MS 50
#define CENTER_CAMERA_AFTER_RESET 0
#define CENTER_CAMERA_AFTER_RANDOM_MAP 0
#define MENU_MOVE_DELAY_MS 140
#define SPEED_CONTROL_DELAY_MS 50
#define RESET_CONTROL_DELAY_MS 160
#define PAUSE_CONTROL_DELAY_MS 160
#define TOGGLE_CONTROL_DELAY_MS 120
#define CLEAR_CONTROL_DELAY_MS 160
#define HUD_TOGGLE_DELAY_MS 160
#define PATTERN_SELECT_DELAY_MS 160
#define CURSOR_BLINK_DELAY_MS 260

#define GAME_RESIZE_ANIMATION_MS 2000
#define GAME_EDGE_CHARSET "_/->"
#define GAME_EDGE_FRAME_MS 45

#define MENU_EDGE_CHARSET "|/-\\<>*+"
#define MENU_EDGE_FRAME_MS 90

/** @brief Stores the full simulated world, including border and cell contents. */
typedef struct {
    int width;
    int height;
    char *cells;
} World;

/** @brief Stores the currently visible console dimensions. */
typedef struct {
    short width;
    short height;
} ConsoleSize;

/** @brief Tracks the top-left world cell currently visible in the viewport. */
typedef struct {
    int x;
    int y;
    DWORD last_move_at;
} Camera;

/** @brief Holds the Conway timing state and gameplay hotkey cooldowns. */
typedef struct {
    DWORD last_step_at;
    DWORD last_speed_change_at;
    DWORD step_delay_ms;
    DWORD last_reset_at;
    DWORD last_pause_toggle_at;
    DWORD last_clear_at;
    int paused;
} Simulation;

/** @brief Stores a moveable edit cursor used before the simulation starts. */
typedef struct {
    int x;
    int y;
    DWORD last_move_at;
    DWORD last_toggle_at;
    DWORD last_blink_at;
    DWORD last_pattern_select_at;
    int visible;
    int selected_pattern;
} EditCursor;

/** @brief Describes a rotating border animation that can be reused by menu and gameplay. */
typedef struct {
    DWORD started_at;
    DWORD duration_ms;
    DWORD frame_interval_ms;
    int active;
    int loop_forever;
    int perimeter_length;
    char *ring_chars;
    const char *charset;
} BorderAnimation;

/** @brief Identifies the current high-level screen or gameplay state. */
typedef enum {
    APP_STATE_MENU,
    APP_STATE_HELP,
    APP_STATE_PREGEN_MENU,
    APP_STATE_EDIT,
    APP_STATE_RUNNING,
    APP_STATE_EXIT
} AppState;

/** @brief Defines how a newly selected map should be seeded. */
typedef enum {
    MAP_SEED_DEMO,
    MAP_SEED_RANDOM,
    MAP_SEED_GLIDER_LANE,
    MAP_SEED_OSCILLATOR_GARDEN
} MapSeedType;

/** @brief Describes one placeable Conway structure used in edit mode. */
typedef struct {
    const char *name;
    const char *rows[5];
    int height;
} PatternDef;

static const PatternDef EDIT_PATTERNS[] = {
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

#define EDIT_PATTERN_COUNT ((int)(sizeof(EDIT_PATTERNS) / sizeof(EDIT_PATTERNS[0])))

/* ========================================================================== */
/* World Helpers                                                               */
/* ========================================================================== */

/** @brief Return a random live or dead cell for random map generation. */
static char random_cell(void) {
    return (rand() % 100) < RANDOM_FILL_PERCENT ? LIVE_CELL : DEAD_CELL;
}

/** @brief Set the outer world border to the non-simulated border character. */
static void apply_world_border(World *world) {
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

/** @brief Fill the whole world with a single character value. */
static void clear_world(World *world, char fill) {
    if (world->cells == NULL) {
        return;
    }

    memset(world->cells, fill, (size_t)world->width * (size_t)world->height);
}

/** @brief Return the placeable pattern for an edit selection index. */
static const PatternDef *get_edit_pattern(int pattern_index) {
    if (pattern_index < 0 || pattern_index >= EDIT_PATTERN_COUNT) {
        return &EDIT_PATTERNS[0];
    }

    return &EDIT_PATTERNS[pattern_index];
}

/** @brief Safely write one cell if the target position is inside the world. */
static void set_cell(World *world, int x, int y, char value) {
    if (x < 0 || x >= world->width || y < 0 || y >= world->height) {
        return;
    }

    world->cells[y * world->width + x] = value;
}

/** @brief Toggle one editable cell between alive and dead while preserving the border. */
static void toggle_edit_cell(World *world, int x, int y) {
    char *cell;

    if (x <= 0 || x >= world->width - 1 || y <= 0 || y >= world->height - 1) {
        return;
    }

    cell = &world->cells[y * world->width + x];
    *cell = (*cell == LIVE_CELL) ? DEAD_CELL : LIVE_CELL;
}

/** @brief Copy only the editable interior from one world to another and rebuild the border fresh. */
static void copy_world_interior(World *destination, const World *source) {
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

/** @brief Allocate the persistent world buffer sized for the current console. */
static int create_world(World *world, int width, int height) {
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

/** @brief Grow the world when the console becomes larger, filling new space with dead cells. */
static int ensure_world_capacity(World *world, int visible_width, int visible_height) {
    int old_width = world->width;
    int old_height = world->height;
    int required_width = visible_width * WORLD_SCALE_FACTOR;
    int required_height = visible_height * WORLD_SCALE_FACTOR;
    int new_width = world->width;
    int new_height = world->height;
    char *resized_cells;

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

    resized_cells = (char *)malloc((size_t)new_width * (size_t)new_height);
    if (resized_cells == NULL) {
        return 0;
    }

    for (int y = 0; y < new_height; ++y) {
        for (int x = 0; x < new_width; ++x) {
            if (x < old_width && y < old_height) {
                int was_old_border = (x == 0 || y == 0 || x == old_width - 1 || y == old_height - 1);
                int is_new_border = (x == 0 || y == 0 || x == new_width - 1 || y == new_height - 1);

                if (was_old_border && !is_new_border) {
                    resized_cells[y * new_width + x] = DEAD_CELL;
                } else {
                    resized_cells[y * new_width + x] = world->cells[y * old_width + x];
                }
            } else {
                resized_cells[y * new_width + x] = DEAD_CELL;
            }
        }
    }

    free(world->cells);
    world->cells = resized_cells;
    world->width = new_width;
    world->height = new_height;
    apply_world_border(world);
    return 1;
}

/** @brief Resize one world to exactly match another world's dimensions. */
static int resize_world_to_match(World *destination, const World *source) {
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

/** @brief Stamp an ASCII pattern where '#' marks an alive cell. */
static void stamp_pattern(World *world, int origin_x, int origin_y, const char *const pattern[], int pattern_height) {
    for (int y = 0; y < pattern_height; ++y) {
        int pattern_width = (int)strlen(pattern[y]);

        for (int x = 0; x < pattern_width; ++x) {
            if (pattern[y][x] == '#') {
                set_cell(world, origin_x + x, origin_y + y, LIVE_CELL);
            }
        }
    }
}

/** @brief Stamp one predefined edit structure into the world at the current cursor position. */
static void stamp_edit_pattern(World *world, int origin_x, int origin_y, int pattern_index) {
    const PatternDef *pattern = get_edit_pattern(pattern_index);

    if (pattern->height <= 0) {
        toggle_edit_cell(world, origin_x, origin_y);
        return;
    }

    stamp_pattern(world, origin_x, origin_y, pattern->rows, pattern->height);
    apply_world_border(world);
}

/** @brief Seed the original demo map used for the default Start Game path. */
static void seed_demo_patterns(World *world) {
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

/** @brief Seed a random interior map for quick experimentation. */
static void seed_random_map(World *world) {
    clear_world(world, DEAD_CELL);

    for (int y = 1; y < world->height - 1; ++y) {
        for (int x = 1; x < world->width - 1; ++x) {
            world->cells[y * world->width + x] = random_cell();
        }
    }

    apply_world_border(world);
}

/** @brief Clear the interior of the world while preserving the border wall. */
static void clear_map_interior(World *world) {
    clear_world(world, DEAD_CELL);
    apply_world_border(world);
}

/** @brief Seed a pre-generated lane of gliders. */
static void seed_glider_lane(World *world) {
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

/** @brief Seed a pre-generated map focused on oscillators. */
static void seed_oscillator_garden(World *world) {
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

/** @brief Seed the world using the requested map preset. */
static void seed_map(World *world, MapSeedType map_seed) {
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
        case MAP_SEED_DEMO:
        default:
            seed_demo_patterns(world);
            break;
    }
}

/* ========================================================================== */
/* Console, Camera, And Cursor                                                 */
/* ========================================================================== */

/** @brief Query the current visible console size through the Windows API. */
static int get_console_size(HANDLE console, ConsoleSize *size) {
    CONSOLE_SCREEN_BUFFER_INFO info;

    if (!GetConsoleScreenBufferInfo(console, &info)) {
        return 0;
    }

    size->width = (short)(info.srWindow.Right - info.srWindow.Left + 1);
    size->height = (short)(info.srWindow.Bottom - info.srWindow.Top + 1);
    return size->width > 0 && size->height > 0;
}

/** @brief Hide the blinking terminal cursor for a cleaner full-screen look. */
static void hide_cursor(HANDLE console) {
    CONSOLE_CURSOR_INFO cursor_info;

    if (GetConsoleCursorInfo(console, &cursor_info)) {
        cursor_info.bVisible = FALSE;
        SetConsoleCursorInfo(console, &cursor_info);
    }
}

/** @brief Clamp one camera axis so the viewport never leaves the world. */
static int clamp_camera_axis(int value, int world_size, int visible_size) {
    int max_offset = world_size - visible_size;

    if (max_offset < 0) {
        max_offset = 0;
    }

    if (value < 0) {
        return 0;
    }

    if (value > max_offset) {
        return max_offset;
    }

    return value;
}

/** @brief Clamp the full camera coordinates against the world bounds. */
static void clamp_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = clamp_camera_axis(camera->x, world->width, visible_width);
    camera->y = clamp_camera_axis(camera->y, world->height, visible_height);
}

/** @brief Recenter the viewport on the middle of the world. */
static void center_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = (world->width - visible_width) / 2;
    camera->y = (world->height - visible_height) / 2;
    clamp_camera(camera, world, visible_width, visible_height);
}

/** @brief Move the camera using WASD while keeping it in bounds. */
static void update_camera_from_input(Camera *camera, const World *world, short visible_width, short visible_height) {
    DWORD now = GetTickCount();
    bool moved = false;

    if (now - camera->last_move_at < CAMERA_MOVE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('A') & 0x8000) {
        camera->x -= 1;
        moved = true;
    }

    if (GetAsyncKeyState('D') & 0x8000) {
        camera->x += 1;
        moved = true;
    }

    if (GetAsyncKeyState('W') & 0x8000) {
        camera->y -= 1;
        moved = true;
    }

    if (GetAsyncKeyState('S') & 0x8000) {
        camera->y += 1;
        moved = true;
    }

    if (moved) {
        clamp_camera(camera, world, visible_width, visible_height);
        camera->last_move_at = now;
    }
}

/** @brief Reset the edit cursor to the center of the world and make it visible immediately. */
static void reset_edit_cursor(EditCursor *cursor, const World *world) {
    cursor->x = world->width / 2;
    cursor->y = world->height / 2;
    cursor->last_move_at = GetTickCount();
    cursor->last_toggle_at = GetTickCount();
    cursor->last_blink_at = GetTickCount();
    cursor->last_pattern_select_at = GetTickCount();
    cursor->visible = 1;
    cursor->selected_pattern = 0;
}

/** @brief Update the blinking state of the edit cursor. */
static void update_cursor_blink(EditCursor *cursor) {
    DWORD now = GetTickCount();

    if (now - cursor->last_blink_at >= CURSOR_BLINK_DELAY_MS) {
        cursor->visible = !cursor->visible;
        cursor->last_blink_at = now;
    }
}

/** @brief Move the edit cursor using the arrow keys without forcing the camera to center on it. */
static void update_edit_cursor_from_input(EditCursor *cursor, const World *world) {
    DWORD now = GetTickCount();
    bool moved = false;

    if (now - cursor->last_move_at < EDIT_CURSOR_MOVE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState(VK_LEFT) & 0x8000) {
        cursor->x -= 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) {
        cursor->x += 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_UP) & 0x8000) {
        cursor->y -= 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_DOWN) & 0x8000) {
        cursor->y += 1;
        moved = true;
    }

    if (moved) {
        if (cursor->x < 1) {
            cursor->x = 1;
        }
        if (cursor->x > world->width - 2) {
            cursor->x = world->width - 2;
        }
        if (cursor->y < 1) {
            cursor->y = 1;
        }
        if (cursor->y > world->height - 2) {
            cursor->y = world->height - 2;
        }

        cursor->last_move_at = now;
        cursor->visible = 1;
        cursor->last_blink_at = now;
    }
}

/** @brief Toggle the current edit cell with Space. */
static void update_edit_toggle_from_input(EditCursor *cursor, World *world) {
    DWORD now = GetTickCount();

    if (now - cursor->last_toggle_at < TOGGLE_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState(VK_SPACE) & 0x8000) {
        stamp_edit_pattern(world, cursor->x, cursor->y, cursor->selected_pattern);
        cursor->last_toggle_at = now;
        cursor->visible = 1;
        cursor->last_blink_at = now;
    }
}

/** @brief Change the currently selected edit structure using numpad or Czech top-row keys. */
static void update_pattern_selection_from_input(EditCursor *cursor) {
    DWORD now = GetTickCount();
    int selected_pattern = -1;

    if (now - cursor->last_pattern_select_at < PATTERN_SELECT_DELAY_MS) {
        return;
    }

    if ((GetAsyncKeyState(VK_NUMPAD0) & 0x8000) || (GetAsyncKeyState('0') & 0x8000)) {
        selected_pattern = 0;
    } else if ((GetAsyncKeyState(VK_NUMPAD1) & 0x8000) || (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000)) {
        selected_pattern = 1;
    } else if ((GetAsyncKeyState(VK_NUMPAD2) & 0x8000) || (GetAsyncKeyState('2') & 0x8000)) {
        selected_pattern = 2;
    } else if ((GetAsyncKeyState(VK_NUMPAD3) & 0x8000) || (GetAsyncKeyState('3') & 0x8000)) {
        selected_pattern = 3;
    } else if ((GetAsyncKeyState(VK_NUMPAD4) & 0x8000) || (GetAsyncKeyState('4') & 0x8000)) {
        selected_pattern = 4;
    } else if ((GetAsyncKeyState(VK_NUMPAD5) & 0x8000) || (GetAsyncKeyState('5') & 0x8000)) {
        selected_pattern = 5;
    } else if ((GetAsyncKeyState(VK_NUMPAD6) & 0x8000) || (GetAsyncKeyState('6') & 0x8000)) {
        selected_pattern = 6;
    } else if ((GetAsyncKeyState(VK_NUMPAD7) & 0x8000) || (GetAsyncKeyState('7') & 0x8000)) {
        selected_pattern = 7;
    } else if ((GetAsyncKeyState(VK_NUMPAD8) & 0x8000) || (GetAsyncKeyState('8') & 0x8000)) {
        selected_pattern = 8;
    } else if ((GetAsyncKeyState(VK_NUMPAD9) & 0x8000) || (GetAsyncKeyState('9') & 0x8000)) {
        selected_pattern = 9;
    }

    if (selected_pattern >= 0) {
        cursor->selected_pattern = selected_pattern;
        cursor->last_pattern_select_at = now;
        cursor->visible = 1;
        cursor->last_blink_at = now;
    }
}

/* ========================================================================== */
/* Simulation                                                                  */
/* ========================================================================== */

/** @brief Count the alive neighbors around one world cell. */
static int count_live_neighbors(const World *world, int x, int y) {
    int neighbors = 0;

    for (int offset_y = -1; offset_y <= 1; ++offset_y) {
        for (int offset_x = -1; offset_x <= 1; ++offset_x) {
            int neighbor_x;
            int neighbor_y;

            if (offset_x == 0 && offset_y == 0) {
                continue;
            }

            neighbor_x = x + offset_x;
            neighbor_y = y + offset_y;

            if (neighbor_x < 0 || neighbor_x >= world->width || neighbor_y < 0 || neighbor_y >= world->height) {
                continue;
            }

            if (world->cells[neighbor_y * world->width + neighbor_x] == LIVE_CELL) {
                neighbors += 1;
            }
        }
    }

    return neighbors;
}

/** @brief Compute one Conway generation into a fresh buffer and swap it into place. */
static int step_simulation(World *world) {
    char *next_cells = (char *)malloc((size_t)world->width * (size_t)world->height);

    if (next_cells == NULL) {
        return 0;
    }

    memset(next_cells, DEAD_CELL, (size_t)world->width * (size_t)world->height);

    for (int y = 1; y < world->height - 1; ++y) {
        for (int x = 1; x < world->width - 1; ++x) {
            int neighbors = count_live_neighbors(world, x, y);
            char current = world->cells[y * world->width + x];

            if (current == LIVE_CELL) {
                next_cells[y * world->width + x] =
                    (neighbors == 2 || neighbors == 3) ? LIVE_CELL : DEAD_CELL;
            } else {
                next_cells[y * world->width + x] = (neighbors == 3) ? LIVE_CELL : DEAD_CELL;
            }
        }
    }

    free(world->cells);
    world->cells = next_cells;
    apply_world_border(world);
    return 1;
}

/** @brief Advance the simulation only when enough time has passed for the current speed. */
static int try_step_simulation(World *world, Simulation *simulation) {
    DWORD now = GetTickCount();

    if (now - simulation->last_step_at < simulation->step_delay_ms) {
        return 1;
    }

    if (!step_simulation(world)) {
        return 0;
    }

    simulation->last_step_at = now;
    return 1;
}

/** @brief Handle Q and E speed control for the running simulation. */
static void update_speed_from_input(Simulation *simulation) {
    DWORD now = GetTickCount();
    bool changed = false;

    if (now - simulation->last_speed_change_at < SPEED_CONTROL_DELAY_MS) {
        return;
    }

    if ((GetAsyncKeyState('Q') & 0x8000) && simulation->step_delay_ms > MIN_SIMULATION_DELAY_MS) {
        DWORD next_delay = simulation->step_delay_ms - SIMULATION_DELAY_STEP_MS;
        simulation->step_delay_ms = next_delay < MIN_SIMULATION_DELAY_MS ? MIN_SIMULATION_DELAY_MS : next_delay;
        changed = true;
    }

    if ((GetAsyncKeyState('E') & 0x8000) && simulation->step_delay_ms < MAX_SIMULATION_DELAY_MS) {
        DWORD next_delay = simulation->step_delay_ms + SIMULATION_DELAY_STEP_MS;
        simulation->step_delay_ms = next_delay > MAX_SIMULATION_DELAY_MS ? MAX_SIMULATION_DELAY_MS : next_delay;
        changed = true;
    }

    if (changed) {
        simulation->last_speed_change_at = now;
    }
}

/** @brief Restore the stored start-of-run map snapshot. */
static void restore_saved_map(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    if (!resize_world_to_match(world, saved_world)) {
        return;
    }

    copy_world_interior(world, saved_world);
#if CENTER_CAMERA_AFTER_RESET
    center_camera(camera, world, visible_width, visible_height);
#else
    clamp_camera(camera, world, visible_width, visible_height);
#endif
    reset_edit_cursor(cursor, world);
    simulation->last_step_at = GetTickCount();
    simulation->paused = 0;
}

/** @brief Reseed a fresh random map while keeping the current game flow alive. */
static void restart_random_map(
    World *world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    seed_random_map(world);
#if CENTER_CAMERA_AFTER_RANDOM_MAP
    center_camera(camera, world, visible_width, visible_height);
#else
    clamp_camera(camera, world, visible_width, visible_height);
#endif
    reset_edit_cursor(cursor, world);
    simulation->last_step_at = GetTickCount();
    simulation->paused = 0;
}

/** @brief Handle R and N reset hotkeys during gameplay or edit mode. */
static void update_reset_from_input(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    DWORD now = GetTickCount();

    if (now - simulation->last_reset_at < RESET_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('R') & 0x8000) {
        restore_saved_map(world, saved_world, camera, cursor, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
        return;
    }

    if (GetAsyncKeyState('N') & 0x8000) {
        restart_random_map(world, camera, cursor, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
    }
}

/** @brief Toggle simulation pause state with P. */
static void update_pause_from_input(Simulation *simulation) {
    DWORD now = GetTickCount();

    if (now - simulation->last_pause_toggle_at < PAUSE_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('P') & 0x8000) {
        simulation->paused = !simulation->paused;
        simulation->last_pause_toggle_at = now;
        if (!simulation->paused) {
            simulation->last_step_at = now;
        }
    }
}

/** @brief Clear the current edit map when C is pressed. */
static void update_clear_from_input(World *world, Simulation *simulation) {
    DWORD now = GetTickCount();

    if (now - simulation->last_clear_at < CLEAR_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('C') & 0x8000) {
        clear_map_interior(world);
        simulation->last_clear_at = now;
    }
}

/* ========================================================================== */
/* Border Animation                                                             */
/* ========================================================================== */

/** @brief Return how many cells exist along a rectangular frame perimeter. */
static int get_perimeter_length(short visible_width, short visible_height) {
    if (visible_width <= 0 || visible_height <= 0) {
        return 0;
    }

    if (visible_width == 1 && visible_height == 1) {
        return 1;
    }

    if (visible_width == 1) {
        return visible_height;
    }

    if (visible_height == 1) {
        return visible_width;
    }

    return (visible_width * 2) + ((visible_height - 2) * 2);
}

/** @brief Free any allocated data owned by a border animation. */
static void free_border_animation(BorderAnimation *animation) {
    free(animation->ring_chars);
    animation->ring_chars = NULL;
    animation->perimeter_length = 0;
    animation->active = 0;
}

/** @brief Start a reusable border animation with configurable characters and speed. */
static int start_border_animation(
    BorderAnimation *animation,
    short visible_width,
    short visible_height,
    const char *charset,
    DWORD frame_interval_ms,
    DWORD duration_ms,
    int loop_forever) {
    int perimeter_length = get_perimeter_length(visible_width, visible_height);
    size_t charset_length;

    free_border_animation(animation);
    if (perimeter_length <= 0 || charset == NULL || charset[0] == '\0') {
        return 0;
    }

    animation->ring_chars = (char *)malloc((size_t)perimeter_length);
    if (animation->ring_chars == NULL) {
        return 0;
    }

    charset_length = strlen(charset);
    for (int i = 0; i < perimeter_length; ++i) {
        animation->ring_chars[i] = charset[rand() % charset_length];
    }

    animation->perimeter_length = perimeter_length;
    animation->started_at = GetTickCount();
    animation->duration_ms = duration_ms;
    animation->frame_interval_ms = frame_interval_ms;
    animation->active = 1;
    animation->loop_forever = loop_forever;
    animation->charset = charset;
    return 1;
}

/** @brief Write one character into the frame buffer at a logical border index. */
static void write_edge_cell(char *frame, short visible_width, short visible_height, int index, char value) {
    int x = 0;
    int y = 0;

    if (visible_width == 1 && visible_height == 1) {
        frame[0] = value;
        return;
    }

    if (visible_height == 1) {
        frame[index] = value;
        return;
    }

    if (visible_width == 1) {
        frame[index * visible_width] = value;
        return;
    }

    if (index < visible_width) {
        x = index;
        y = 0;
    } else if (index < visible_width + visible_height - 2) {
        x = visible_width - 1;
        y = index - visible_width + 1;
    } else if (index < (visible_width * 2) + visible_height - 2) {
        x = visible_width - 1 - (index - (visible_width + visible_height - 2));
        y = visible_height - 1;
    } else {
        x = 0;
        y = visible_height - 2 - (index - ((visible_width * 2) + visible_height - 2));
    }

    frame[y * visible_width + x] = value;
}

/** @brief Draw the current border animation over the frame buffer. */
static void overlay_border_animation(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation) {
    DWORD elapsed_ms;
    int offset;

    if (!animation->active || animation->ring_chars == NULL || animation->perimeter_length <= 0) {
        return;
    }

    elapsed_ms = GetTickCount() - animation->started_at;
    if (!animation->loop_forever && elapsed_ms >= animation->duration_ms) {
        free_border_animation(animation);
        return;
    }

    offset = (int)((elapsed_ms / animation->frame_interval_ms) % (DWORD)animation->perimeter_length);
    for (int i = 0; i < animation->perimeter_length; ++i) {
        int source_index = (i + offset) % animation->perimeter_length;
        write_edge_cell(frame, visible_width, visible_height, i, animation->ring_chars[source_index]);
    }
}

/* ========================================================================== */
/* Frame Rendering                                                              */
/* ========================================================================== */

/** @brief Write one line of text into a character frame buffer. */
static void draw_text(char *frame, short frame_width, short frame_height, int x, int y, const char *text) {
    int length;

    if (text == NULL || y < 0 || y >= frame_height) {
        return;
    }

    length = (int)strlen(text);
    for (int i = 0; i < length; ++i) {
        int draw_x = x + i;

        if (draw_x >= 0 && draw_x < frame_width) {
            frame[y * frame_width + draw_x] = text[i];
        }
    }
}

/** @brief Fill a rectangular area in the frame buffer with one character. */
static void fill_rect(char *frame, short frame_width, short frame_height, int x, int y, int width, int height, char fill) {
    for (int row = 0; row < height; ++row) {
        int draw_y = y + row;

        if (draw_y < 0 || draw_y >= frame_height) {
            continue;
        }

        for (int col = 0; col < width; ++col) {
            int draw_x = x + col;

            if (draw_x < 0 || draw_x >= frame_width) {
                continue;
            }

            frame[draw_y * frame_width + draw_x] = fill;
        }
    }
}

/** @brief Draw a simple HUD box using | for sides and _ for top/bottom edges. */
static void draw_box(char *frame, short frame_width, short frame_height, int x, int y, int width, int height) {
    if (width < 2 || height < 2) {
        return;
    }

    for (int col = 0; col < width; ++col) {
        int top_x = x + col;
        int bottom_x = x + col;
        int top_y = y - 1;

        if (top_x >= 0 && top_x < frame_width && top_y >= 0 && top_y < frame_height) {
            frame[top_y * frame_width + top_x] = '_';
        }
        if (bottom_x >= 0 && bottom_x < frame_width && y + height - 1 >= 0 && y + height - 1 < frame_height) {
            frame[(y + height - 1) * frame_width + bottom_x] = '_';
        }
    }

    for (int row = 0; row < height; ++row) {
        int draw_y = y + row;

        if (draw_y < 0 || draw_y >= frame_height) {
            continue;
        }

        if (x >= 0 && x < frame_width) {
            frame[draw_y * frame_width + x] = '|';
        }
        if (x + width - 1 >= 0 && x + width - 1 < frame_width) {
            frame[draw_y * frame_width + (x + width - 1)] = '|';
        }
    }
}

/** @brief Draw multiple centered lines in the middle of the frame. */
static void draw_centered_lines(
    char *frame,
    short frame_width,
    short frame_height,
    const char *lines[],
    int line_count,
    int start_y) {
    for (int i = 0; i < line_count; ++i) {
        int line_length = (int)strlen(lines[i]);
        int line_x = (frame_width - line_length) / 2;

        draw_text(frame, frame_width, frame_height, line_x, start_y + i, lines[i]);
    }
}

/** @brief Render the current camera view of the world and optionally overlay the edit cursor. */
static void render_world_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_cursor) {
    for (short y = 0; y < visible_height; ++y) {
        int world_y = camera->y + y;

        if (world_y >= world->height) {
            world_y = world->height - 1;
        }

        for (short x = 0; x < visible_width; ++x) {
            int world_x = camera->x + x;

            if (world_x >= world->width) {
                world_x = world->width - 1;
            }

            frame[y * visible_width + x] = world->cells[world_y * world->width + world_x];
        }
    }

    if (show_cursor && cursor != NULL && cursor->visible) {
        const PatternDef *pattern = get_edit_pattern(cursor->selected_pattern);

        if (pattern->height <= 0) {
            int cursor_screen_x = cursor->x - camera->x;
            int cursor_screen_y = cursor->y - camera->y;

            if (cursor_screen_x >= 0 && cursor_screen_x < visible_width &&
                cursor_screen_y >= 0 && cursor_screen_y < visible_height) {
                frame[cursor_screen_y * visible_width + cursor_screen_x] = CURSOR_ON_CHAR;
            }
        } else {
            for (int pattern_y = 0; pattern_y < pattern->height; ++pattern_y) {
                int pattern_width = (int)strlen(pattern->rows[pattern_y]);

                for (int pattern_x = 0; pattern_x < pattern_width; ++pattern_x) {
                    int screen_x;
                    int screen_y;

                    if (pattern->rows[pattern_y][pattern_x] != '#') {
                        continue;
                    }

                    screen_x = cursor->x + pattern_x - camera->x;
                    screen_y = cursor->y + pattern_y - camera->y;

                    if (screen_x >= 0 && screen_x < visible_width &&
                        screen_y >= 0 && screen_y < visible_height) {
                        frame[screen_y * visible_width + screen_x] = CURSOR_ON_CHAR;
                    }
                }
            }
        }
    }
}

/** @brief Push a full frame buffer into the Windows console. */
static void present_frame(HANDLE console, const char *frame, short visible_width, short visible_height) {
    COORD origin = {0, 0};
    DWORD written = 0;
    int frame_cells = visible_width * visible_height;

    SetConsoleCursorPosition(console, origin);
    WriteConsoleOutputCharacterA(console, frame, (DWORD)frame_cells, origin, &written);
}

/** @brief Render the startup or chooser menu centered in the window. */
static void render_menu_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation) {
    static const char *title_art[] = {
        "  ____    _    __  __ _____    ___  _____   _     ___ _____ _____ ",
        " / ___|  / \\  |  \\/  | ____|  / _ \\|  ___| | |   |_ _|  ___| ____|",
        "| |  _  / _ \\ | |\\/| |  _|   | | | | |_    | |    | || |_  |  _|  ",
        "| |_| |/ ___ \\| |  | | |___  | |_| |  _|   | |___ | ||  _| | |___ ",
        " \\____/_/   \\_\\_|  |_|_____|  \\___/|_|     |_____|___|_|   |_____|"
    };
    char *frame;
    int frame_cells = visible_width * visible_height;
    int art_count = (int)(sizeof(title_art) / sizeof(title_art[0]));
    int block_height = art_count + option_count + 8;
    int top_y = (visible_height - block_height) / 2;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    memset(frame, ' ', (size_t)frame_cells);

    draw_centered_lines(frame, visible_width, visible_height, title_art, art_count, top_y);
    draw_text(frame, visible_width, visible_height, (visible_width - 14) / 2, top_y + art_count + 1, "Author: Fisa06");
    draw_text(frame, visible_width, visible_height, (visible_width - (int)strlen(menu_title)) / 2, top_y + art_count + 4, menu_title);

    for (int i = 0; i < option_count; ++i) {
        char line[128];
        int line_y = top_y + art_count + 6 + i;

        snprintf(line, sizeof(line), "%s %s %s", i == selected_index ? ">" : " ", options[i], i == selected_index ? "<" : " ");
        draw_text(frame, visible_width, visible_height, (visible_width - (int)strlen(line)) / 2, line_y, line);
    }

    overlay_border_animation(frame, visible_width, visible_height, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

/** @brief Render the edit mode with a blinking cursor over the world viewport. */
static void render_edit_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_hud,
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    render_world_frame(frame, visible_width, visible_height, world, camera, cursor, 1);

    if (show_hud) {
        int hud_x = 0;
        int hud_y = 1;
        int hud_width = 28;
        int hud_height = 13;

        fill_rect(frame, visible_width, visible_height, hud_x, hud_y, hud_width, hud_height, ' ');
        draw_box(frame, visible_width, visible_height, hud_x, hud_y, hud_width, hud_height);

        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 1, "EDIT HUD");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 3, "Arrows : Move cursor");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 4, "WASD   : Move camera");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 5, "Space  : Place tool");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 6, "C      : Clear map");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 7, "H      : Toggle HUD");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 8, "Enter  : Start sim");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 9, "Esc    : Main menu");
        draw_text(frame, visible_width, visible_height, hud_x + 2, hud_y + 11, "Tool:");
        draw_text(frame, visible_width, visible_height, hud_x + 8, hud_y + 11, get_edit_pattern(cursor->selected_pattern)->name);
    }

    overlay_border_animation(frame, visible_width, visible_height, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

/** @brief Render the running simulation viewport without the edit cursor. */
static void render_running_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    render_world_frame(frame, visible_width, visible_height, world, camera, NULL, 0);
    overlay_border_animation(frame, visible_width, visible_height, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

/** @brief Render a centered help screen with fuller keybind descriptions. */
static void render_help_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    BorderAnimation *animation) {
    static const char *help_lines[] = {
        "MAIN MENU",
        "W / S or Arrow Keys : Move through menu items",
        "Enter               : Open selected item",
        "",
        "EDITOR",
        "Arrow Keys          : Move blinking edit cursor",
        "W A S D             : Move the camera around the map",
        "Space               : Place selected tool or toggle current cell",
        "0 / Num0 / CZ 'e'   : Select default single-cell cursor",
        "1-9 / Numpad / CZ row: Select Conway structure brush",
        "C                   : Clear the editable map area",
        "H                   : Show or hide the editor HUD",
        "Enter               : Save current edit state and start the simulation",
        "Esc                 : Return to the main menu",
        "",
        "RUNNING SIMULATION",
        "W A S D             : Move the camera",
        "Q / E               : Speed up / slow down simulation",
        "P                   : Pause or resume simulation",
        "R                   : Reset to saved start state of current run",
        "N                   : Generate a new random map",
        "Esc                 : Pause and jump back to the editor",
        "",
        "Press Esc or Enter to go back"
    };
    char *frame;
    int frame_cells = visible_width * visible_height;
    int line_count = (int)(sizeof(help_lines) / sizeof(help_lines[0]));
    int start_y = 3;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    memset(frame, ' ', (size_t)frame_cells);

    for (int i = 0; i < line_count; ++i) {
        draw_text(frame, visible_width, visible_height, 4, start_y + i, help_lines[i]);
    }

    overlay_border_animation(frame, visible_width, visible_height, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

/* ========================================================================== */
/* Menus And Flow                                                               */
/* ========================================================================== */

/** @brief Move a menu selection with W/S or arrow keys. */
static void update_menu_selection(int *selected_index, int option_count, DWORD *last_move_at) {
    DWORD now = GetTickCount();

    if (now - *last_move_at < MENU_MOVE_DELAY_MS) {
        return;
    }

    if ((GetAsyncKeyState('W') & 0x8000) || (GetAsyncKeyState(VK_UP) & 0x8000)) {
        *selected_index -= 1;
        if (*selected_index < 0) {
            *selected_index = option_count - 1;
        }
        *last_move_at = now;
    } else if ((GetAsyncKeyState('S') & 0x8000) || (GetAsyncKeyState(VK_DOWN) & 0x8000)) {
        *selected_index += 1;
        if (*selected_index >= option_count) {
            *selected_index = 0;
        }
        *last_move_at = now;
    }
}

/** @brief Return whether Enter is currently pressed. */
static int enter_pressed(void) {
    return (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
}

/** @brief Prepare a selected map and transition into edit mode. */
static void enter_edit_mode(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height,
    MapSeedType map_seed) {
    seed_map(world, map_seed);
    if (resize_world_to_match(saved_world, world)) {
        copy_world_interior(saved_world, world);
    }
    center_camera(camera, world, visible_width, visible_height);
    reset_edit_cursor(cursor, world);
    simulation->last_step_at = GetTickCount();
    simulation->paused = 1;
}

/** @brief Save the current edited world as the starting point for the upcoming run. */
static void capture_run_start(World *saved_world, const World *world, Simulation *simulation) {
    if (resize_world_to_match(saved_world, world)) {
        copy_world_interior(saved_world, world);
    }

    simulation->last_step_at = GetTickCount();
    simulation->paused = 0;
}

/** @brief Toggle the edit HUD visibility with H. */
static void update_hud_toggle_from_input(int *show_hud, DWORD *last_hud_toggle_at) {
    DWORD now = GetTickCount();

    if (now - *last_hud_toggle_at < HUD_TOGGLE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('H') & 0x8000) {
        *show_hud = !*show_hud;
        *last_hud_toggle_at = now;
    }
}

/* ========================================================================== */
/* Main                                                                         */
/* ========================================================================== */

/** @brief Program entry point containing menu, edit mode, and running simulation flow. */
int main(void) {
    static const char *main_menu_options[] = {
        "Start Game",
        "Random Map Gen",
        "Pregen Map Chooser",
        "Help",
        "Exit"
    };
    static const char *pregen_menu_options[] = {
        "Demo Patterns",
        "Glider Lane",
        "Oscillator Garden",
        "Back"
    };

    HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
    ConsoleSize console_size;
    ConsoleSize previous_size;
    World world = {0};
    World saved_world = {0};
    Camera camera = {0};
    Simulation simulation = {0};
    EditCursor edit_cursor = {0};
    BorderAnimation game_animation = {0};
    BorderAnimation menu_animation = {0};
    AppState app_state = APP_STATE_MENU;
    int main_menu_selected = 0;
    int pregen_menu_selected = 0;
    DWORD menu_last_move_at = 0;
    DWORD pregen_last_move_at = 0;
    DWORD last_enter_at = 0;
    DWORD last_hud_toggle_at = 0;
    int show_edit_hud = 0;

    if (console == INVALID_HANDLE_VALUE || !get_console_size(console, &console_size)) {
        fprintf(stderr, "Failed to read the console size.\n");
        return 1;
    }

    srand((unsigned int)time(NULL));
    hide_cursor(console);
    previous_size = console_size;

    simulation.step_delay_ms = INITIAL_SIMULATION_DELAY_MS;
    simulation.last_step_at = GetTickCount();
    simulation.last_speed_change_at = GetTickCount();
    simulation.last_reset_at = GetTickCount();
    simulation.last_pause_toggle_at = GetTickCount();
    simulation.last_clear_at = GetTickCount();
    simulation.paused = 1;

    if (!create_world(
            &world,
            console_size.width * WORLD_SCALE_FACTOR > MIN_WORLD_WIDTH
                ? console_size.width * WORLD_SCALE_FACTOR
                : MIN_WORLD_WIDTH,
            console_size.height * WORLD_SCALE_FACTOR > MIN_WORLD_HEIGHT
                ? console_size.height * WORLD_SCALE_FACTOR
                : MIN_WORLD_HEIGHT)) {
        fprintf(stderr, "Failed to allocate the world grid.\n");
        return 1;
    }

    if (!create_world(
            &saved_world,
            console_size.width * WORLD_SCALE_FACTOR > MIN_WORLD_WIDTH
                ? console_size.width * WORLD_SCALE_FACTOR
                : MIN_WORLD_WIDTH,
            console_size.height * WORLD_SCALE_FACTOR > MIN_WORLD_HEIGHT
                ? console_size.height * WORLD_SCALE_FACTOR
                : MIN_WORLD_HEIGHT)) {
        fprintf(stderr, "Failed to allocate the saved world grid.\n");
        free(world.cells);
        return 1;
    }

    start_border_animation(
        &menu_animation,
        console_size.width,
        console_size.height,
        MENU_EDGE_CHARSET,
        MENU_EDGE_FRAME_MS,
        0,
        1);

    while (app_state != APP_STATE_EXIT) {
        if (!get_console_size(console, &console_size)) {
            Sleep(FRAME_DELAY_MS);
            continue;
        }

        if (!ensure_world_capacity(&world, console_size.width, console_size.height)) {
            fprintf(stderr, "Failed to resize the world grid.\n");
            free(world.cells);
            free(saved_world.cells);
            free_border_animation(&game_animation);
            free_border_animation(&menu_animation);
            return 1;
        }

        if (!ensure_world_capacity(&saved_world, console_size.width, console_size.height)) {
            fprintf(stderr, "Failed to resize the saved world grid.\n");
            free(world.cells);
            free(saved_world.cells);
            free_border_animation(&game_animation);
            free_border_animation(&menu_animation);
            return 1;
        }

        if (console_size.width != previous_size.width || console_size.height != previous_size.height) {
            start_border_animation(
                &menu_animation,
                console_size.width,
                console_size.height,
                MENU_EDGE_CHARSET,
                MENU_EDGE_FRAME_MS,
                0,
                1);

            if (app_state == APP_STATE_EDIT || app_state == APP_STATE_RUNNING) {
                start_border_animation(
                    &game_animation,
                    console_size.width,
                    console_size.height,
                    GAME_EDGE_CHARSET,
                    GAME_EDGE_FRAME_MS,
                    GAME_RESIZE_ANIMATION_MS,
                    0);
            }

            clamp_camera(&camera, &world, console_size.width, console_size.height);
            previous_size = console_size;
        }

        switch (app_state) {
            case APP_STATE_MENU:
                update_menu_selection(
                    &main_menu_selected,
                    (int)(sizeof(main_menu_options) / sizeof(main_menu_options[0])),
                    &menu_last_move_at);

                if (enter_pressed() && GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();

                    if (main_menu_selected == 0) {
                        enter_edit_mode(
                            &world,
                            &saved_world,
                            &camera,
                            &edit_cursor,
                            &simulation,
                            console_size.width,
                            console_size.height,
                            MAP_SEED_DEMO);
                        app_state = APP_STATE_EDIT;
                    } else if (main_menu_selected == 1) {
                        enter_edit_mode(
                            &world,
                            &saved_world,
                            &camera,
                            &edit_cursor,
                            &simulation,
                            console_size.width,
                            console_size.height,
                            MAP_SEED_RANDOM);
                        app_state = APP_STATE_EDIT;
                    } else if (main_menu_selected == 2) {
                        app_state = APP_STATE_PREGEN_MENU;
                    } else if (main_menu_selected == 3) {
                        app_state = APP_STATE_HELP;
                    } else if (main_menu_selected == 4) {
                        app_state = APP_STATE_EXIT;
                    }
                }

                render_menu_screen(
                    console,
                    console_size.width,
                    console_size.height,
                    "Main Menu",
                    main_menu_options,
                    (int)(sizeof(main_menu_options) / sizeof(main_menu_options[0])),
                    main_menu_selected,
                    &menu_animation);
                break;

            case APP_STATE_HELP:
                if (((GetAsyncKeyState(VK_ESCAPE) & 0x8000) || enter_pressed()) &&
                    GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();
                    app_state = APP_STATE_MENU;
                }

                render_help_screen(
                    console,
                    console_size.width,
                    console_size.height,
                    &menu_animation);
                break;

            case APP_STATE_PREGEN_MENU:
                update_menu_selection(
                    &pregen_menu_selected,
                    (int)(sizeof(pregen_menu_options) / sizeof(pregen_menu_options[0])),
                    &pregen_last_move_at);

                if (enter_pressed() && GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();

                    if (pregen_menu_selected == 0) {
                        enter_edit_mode(
                            &world,
                            &saved_world,
                            &camera,
                            &edit_cursor,
                            &simulation,
                            console_size.width,
                            console_size.height,
                            MAP_SEED_DEMO);
                        app_state = APP_STATE_EDIT;
                    } else if (pregen_menu_selected == 1) {
                        enter_edit_mode(
                            &world,
                            &saved_world,
                            &camera,
                            &edit_cursor,
                            &simulation,
                            console_size.width,
                            console_size.height,
                            MAP_SEED_GLIDER_LANE);
                        app_state = APP_STATE_EDIT;
                    } else if (pregen_menu_selected == 2) {
                        enter_edit_mode(
                            &world,
                            &saved_world,
                            &camera,
                            &edit_cursor,
                            &simulation,
                            console_size.width,
                            console_size.height,
                            MAP_SEED_OSCILLATOR_GARDEN);
                        app_state = APP_STATE_EDIT;
                    } else if (pregen_menu_selected == 3) {
                        app_state = APP_STATE_MENU;
                    }
                }

                render_menu_screen(
                    console,
                    console_size.width,
                    console_size.height,
                    "Pregen Map Chooser",
                    pregen_menu_options,
                    (int)(sizeof(pregen_menu_options) / sizeof(pregen_menu_options[0])),
                    pregen_menu_selected,
                    &menu_animation);
                break;

            case APP_STATE_EDIT:
                update_reset_from_input(
                    &world,
                    &saved_world,
                    &camera,
                    &edit_cursor,
                    &simulation,
                    console_size.width,
                    console_size.height);
                clamp_camera(&camera, &world, console_size.width, console_size.height);
                update_camera_from_input(&camera, &world, console_size.width, console_size.height);
                update_edit_cursor_from_input(&edit_cursor, &world);
                update_pattern_selection_from_input(&edit_cursor);
                update_edit_toggle_from_input(&edit_cursor, &world);
                update_clear_from_input(&world, &simulation);
                update_hud_toggle_from_input(&show_edit_hud, &last_hud_toggle_at);
                update_cursor_blink(&edit_cursor);

                if (enter_pressed() && GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();
                    capture_run_start(&saved_world, &world, &simulation);
                    app_state = APP_STATE_RUNNING;
                }

                if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) &&
                    GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();
                    app_state = APP_STATE_MENU;
                }

                render_edit_screen(
                    console,
                    console_size.width,
                    console_size.height,
                    &world,
                    &camera,
                    &edit_cursor,
                    show_edit_hud,
                    &game_animation);
                break;

            case APP_STATE_RUNNING:
                update_speed_from_input(&simulation);
                update_pause_from_input(&simulation);
                update_reset_from_input(
                    &world,
                    &saved_world,
                    &camera,
                    &edit_cursor,
                    &simulation,
                    console_size.width,
                    console_size.height);
                clamp_camera(&camera, &world, console_size.width, console_size.height);
                update_camera_from_input(&camera, &world, console_size.width, console_size.height);

                if (!simulation.paused) {
                    if (!try_step_simulation(&world, &simulation)) {
                        fprintf(stderr, "Failed to advance the simulation.\n");
                        free(world.cells);
                        free(saved_world.cells);
                        free_border_animation(&game_animation);
                        free_border_animation(&menu_animation);
                        return 1;
                    }
                }

                if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) &&
                    GetTickCount() - last_enter_at > MENU_MOVE_DELAY_MS) {
                    last_enter_at = GetTickCount();
                    simulation.paused = 1;
                    app_state = APP_STATE_EDIT;
                }

                render_running_screen(
                    console,
                    console_size.width,
                    console_size.height,
                    &world,
                    &camera,
                    &game_animation);
                break;

            case APP_STATE_EXIT:
            default:
                break;
        }

        Sleep(FRAME_DELAY_MS);
    }

    free(world.cells);
    free(saved_world.cells);
    free_border_animation(&game_animation);
    free_border_animation(&menu_animation);
    return 0;
}
