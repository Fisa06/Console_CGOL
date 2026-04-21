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

#define LIVE_CELL '#'
#define DEAD_CELL '.'
#define BORDER_CELL '@'

#define FRAME_DELAY_MS 33
#define INITIAL_SIMULATION_DELAY_MS 180
#define MIN_SIMULATION_DELAY_MS 30
#define MAX_SIMULATION_DELAY_MS 800
#define SIMULATION_DELAY_STEP_MS 20

#define RESIZE_ANIMATION_MS 2000
#define EDGE_CHARSET "_/->"

#define CAMERA_MOVE_DELAY_MS 5
#define SPEED_CONTROL_DELAY_MS 10
#define RESET_CONTROL_DELAY_MS 160

/** @brief Stores the full simulated world, including the border and all cells. */
typedef struct {
    int width;
    int height;
    char *cells;
} World;

/** @brief Stores the visible size of the current console window in characters. */
typedef struct {
    short width;
    short height;
} ConsoleSize;

/** @brief Holds state for the temporary spinning edge animation shown after resize. */
typedef struct {
    DWORD started_at;
    int active;
    int perimeter_length;
    char *ring_chars;
} ResizeAnimation;

/** @brief Tracks the top-left corner of the viewport inside the larger world. */
typedef struct {
    int x;
    int y;
    DWORD last_move_at;
} Camera;

/** @brief Stores timing information for simulation ticks and hotkey throttling. */
typedef struct {
    DWORD last_step_at;
    DWORD last_speed_change_at;
    DWORD step_delay_ms;
    DWORD last_reset_at;
} Simulation;

/* ========================================================================== */
/* World Generation                                                            */
/* ========================================================================== */

/**
 * @brief Return a random Conway cell for new or randomized map areas.
 *
 * @return LIVE_CELL or DEAD_CELL based on RANDOM_FILL_PERCENT.
 */
static char random_cell(void) {
    return (rand() % 100) < RANDOM_FILL_PERCENT ? LIVE_CELL : DEAD_CELL;
}

/**
 * @brief Return one random character used by the resize border animation.
 *
 * @return A character from EDGE_CHARSET.
 */
static char random_edge_char(void) {
    size_t charset_length = strlen(EDGE_CHARSET);
    return EDGE_CHARSET[rand() % charset_length];
}

/**
 * @brief Allocate and initialize the backing world grid.
 *
 * @param world Destination world structure.
 * @param width Requested world width.
 * @param height Requested world height.
 * @return 1 on success, 0 if allocation fails.
 */
static int create_world(World *world, int width, int height) {
    int cell_count = width * height;

    world->cells = (char *)malloc((size_t)cell_count);
    if (world->cells == NULL) {
        return 0;
    }

    world->width = width;
    world->height = height;

    for (int i = 0; i < cell_count; ++i) {
        world->cells[i] = random_cell();
    }

    return 1;
}

/**
 * @brief Paint the outer world border with a non-simulated wall character.
 *
 * @param world World whose border should become BORDER_CELL.
 */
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

/**
 * @brief Fill the entire world with a single character value.
 *
 * @param world World to clear.
 * @param fill Character used for every cell.
 */
static void clear_world(World *world, char fill) {
    if (world->cells == NULL) {
        return;
    }

    memset(world->cells, fill, (size_t)world->width * (size_t)world->height);
}

/**
 * @brief Safely assign a single cell if the target coordinates are valid.
 *
 * @param world World to modify.
 * @param x X coordinate inside the world.
 * @param y Y coordinate inside the world.
 * @param value Character to write.
 */
static void set_cell(World *world, int x, int y, char value) {
    if (x < 0 || x >= world->width || y < 0 || y >= world->height) {
        return;
    }

    world->cells[y * world->width + x] = value;
}

/**
 * @brief Stamp an ASCII pattern into the world using LIVE_CELL as the active mark.
 *
 * @param world World to modify.
 * @param origin_x Left position of the pattern.
 * @param origin_y Top position of the pattern.
 * @param pattern Array of C strings representing rows.
 * @param pattern_height Number of rows in the pattern.
 */
static void stamp_pattern(World *world, int origin_x, int origin_y, const char *pattern[], int pattern_height) {
    for (int y = 0; y < pattern_height; ++y) {
        int pattern_width = (int)strlen(pattern[y]);

        for (int x = 0; x < pattern_width; ++x) {
            if (pattern[y][x] == LIVE_CELL) {
                set_cell(world, origin_x + x, origin_y + y, LIVE_CELL);
            }
        }
    }
}

/**
 * @brief Seed the repeatable demo layout shown on startup and after pressing R.
 *
 * @param world World to initialize.
 */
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

    for (int x = center_x - 20; x <= center_x + 20; ++x) {
        if (rand() % 100 < 28) {
            set_cell(world, x, center_y + 10 + (rand() % 6), LIVE_CELL);
        }
    }

    apply_world_border(world);
}

/**
 * @brief Fill the interior of the map with a fresh random pattern.
 *
 * @param world World to randomize.
 */
static void seed_random_map(World *world) {
    for (int y = 1; y < world->height - 1; ++y) {
        for (int x = 1; x < world->width - 1; ++x) {
            world->cells[y * world->width + x] = random_cell();
        }
    }

    apply_world_border(world);
}

/**
 * @brief Grow the world when the console window becomes larger.
 *
 * Existing cells are preserved and only the newly added area is randomized.
 *
 * @param world World to resize.
 * @param visible_width Current console width.
 * @param visible_height Current console height.
 * @return 1 on success, 0 if allocation fails.
 */
static int ensure_world_capacity(World *world, int visible_width, int visible_height) {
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
            if (x < world->width && y < world->height) {
                resized_cells[y * new_width + x] = world->cells[y * world->width + x];
            } else {
                resized_cells[y * new_width + x] = random_cell();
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

/* ========================================================================== */
/* Console And Camera                                                          */
/* ========================================================================== */

/**
 * @brief Query the currently visible console window size from the Windows API.
 *
 * @param console Console output handle.
 * @param size Output structure receiving width and height.
 * @return 1 on success, 0 if the API call fails.
 */
static int get_console_size(HANDLE console, ConsoleSize *size) {
    CONSOLE_SCREEN_BUFFER_INFO info;

    if (!GetConsoleScreenBufferInfo(console, &info)) {
        return 0;
    }

    size->width = (short)(info.srWindow.Right - info.srWindow.Left + 1);
    size->height = (short)(info.srWindow.Bottom - info.srWindow.Top + 1);
    return size->width > 0 && size->height > 0;
}

/**
 * @brief Hide the blinking console cursor so the ASCII view looks cleaner.
 *
 * @param console Console output handle.
 */
static void hide_cursor(HANDLE console) {
    CONSOLE_CURSOR_INFO cursor_info;

    if (GetConsoleCursorInfo(console, &cursor_info)) {
        cursor_info.bVisible = FALSE;
        SetConsoleCursorInfo(console, &cursor_info);
    }
}

/**
 * @brief Clamp one camera axis so the viewport cannot scroll out of bounds.
 *
 * @param value Desired camera coordinate.
 * @param world_size Size of the world on this axis.
 * @param visible_size Size of the viewport on this axis.
 * @return A safe camera coordinate.
 */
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

/**
 * @brief Clamp both camera coordinates against the world bounds.
 *
 * @param camera Camera to clamp.
 * @param world World used as bounds.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void clamp_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = clamp_camera_axis(camera->x, world->width, visible_width);
    camera->y = clamp_camera_axis(camera->y, world->height, visible_height);
}

/**
 * @brief Recenter the viewport onto the middle of the world.
 *
 * @param camera Camera to move.
 * @param world World used for centering.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void center_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = (world->width - visible_width) / 2;
    camera->y = (world->height - visible_height) / 2;
    clamp_camera(camera, world, visible_width, visible_height);
}

/**
 * @brief Read the arrow keys and pan the camera through the larger world.
 *
 * @param camera Camera to update.
 * @param world World used for bounds checking.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void update_camera_from_input(Camera *camera, const World *world, short visible_width, short visible_height) {
    DWORD now = GetTickCount();
    bool moved = false;

    if (now - camera->last_move_at < CAMERA_MOVE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState(VK_LEFT) & 0x8000) {
        camera->x -= 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) {
        camera->x += 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_UP) & 0x8000) {
        camera->y -= 1;
        moved = true;
    }

    if (GetAsyncKeyState(VK_DOWN) & 0x8000) {
        camera->y += 1;
        moved = true;
    }

    if (moved) {
        clamp_camera(camera, world, visible_width, visible_height);
        camera->last_move_at = now;
    }
}

/* ========================================================================== */
/* Simulation                                                                  */
/* ========================================================================== */

/**
 * @brief Count the alive neighbors around one cell.
 *
 * Only LIVE_CELL contributes to Conway's rules; BORDER_CELL is ignored.
 *
 * @param world World to read from.
 * @param x X position of the target cell.
 * @param y Y position of the target cell.
 * @return Number of live neighbors from 0 to 8.
 */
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

/**
 * @brief Calculate one full Conway generation and replace the old world state.
 *
 * @param world World to advance.
 * @return 1 on success, 0 if allocation fails.
 */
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

/**
 * @brief Advance the world only when the configured simulation delay has elapsed.
 *
 * @param world World to simulate.
 * @param simulation Timing state for the simulation.
 * @return 1 on success, 0 if stepping the simulation fails.
 */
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

/* ========================================================================== */
/* Input                                                                       */
/* ========================================================================== */

/**
 * @brief Handle Q/E speed control while keeping changes nicely rate-limited.
 *
 * @param simulation Simulation timing state to modify.
 */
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

/**
 * @brief Restore the original demo map and recenter the viewport.
 *
 * @param world World to reset.
 * @param camera Camera to recenter.
 * @param simulation Simulation state to retime.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void restart_demo_map(
    World *world,
    Camera *camera,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    seed_demo_patterns(world);
    center_camera(camera, world, visible_width, visible_height);
    simulation->last_step_at = GetTickCount();
}

/**
 * @brief Generate a fresh random map and recenter the viewport.
 *
 * @param world World to reset.
 * @param camera Camera to recenter.
 * @param simulation Simulation state to retime.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void restart_random_map(
    World *world,
    Camera *camera,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    seed_random_map(world);
    center_camera(camera, world, visible_width, visible_height);
    simulation->last_step_at = GetTickCount();
}

/**
 * @brief Handle the restart hotkeys R and N with basic debounce timing.
 *
 * @param world World to reset when needed.
 * @param camera Camera to recenter after reset.
 * @param simulation Simulation timing state.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 */
static void update_reset_from_input(
    World *world,
    Camera *camera,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    DWORD now = GetTickCount();

    if (now - simulation->last_reset_at < RESET_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('R') & 0x8000) {
        restart_demo_map(world, camera, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
        return;
    }

    if (GetAsyncKeyState('N') & 0x8000) {
        restart_random_map(world, camera, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
    }
}

/* ========================================================================== */
/* Resize Animation And Rendering                                              */
/* ========================================================================== */

/**
 * @brief Compute the number of character positions on the current screen border.
 *
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 * @return Number of perimeter positions.
 */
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

/**
 * @brief Free the allocated buffer for the resize animation.
 *
 * @param animation Animation state to clear.
 */
static void free_resize_animation(ResizeAnimation *animation) {
    free(animation->ring_chars);
    animation->ring_chars = NULL;
    animation->perimeter_length = 0;
    animation->active = 0;
}

/**
 * @brief Create a fresh spinning border animation after a console resize.
 *
 * @param animation Animation state to initialize.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 * @return 1 on success, 0 if allocation fails or perimeter is invalid.
 */
static int start_resize_animation(ResizeAnimation *animation, short visible_width, short visible_height) {
    int perimeter_length = get_perimeter_length(visible_width, visible_height);

    free_resize_animation(animation);
    if (perimeter_length <= 0) {
        return 0;
    }

    animation->ring_chars = (char *)malloc((size_t)perimeter_length);
    if (animation->ring_chars == NULL) {
        return 0;
    }

    for (int i = 0; i < perimeter_length; ++i) {
        animation->ring_chars[i] = random_edge_char();
    }

    animation->perimeter_length = perimeter_length;
    animation->started_at = GetTickCount();
    animation->active = 1;
    return 1;
}

/**
 * @brief Write one character to a logical border position in the frame buffer.
 *
 * @param frame Output frame buffer.
 * @param visible_width Frame width.
 * @param visible_height Frame height.
 * @param index Perimeter index.
 * @param value Character to draw.
 */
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

/**
 * @brief Draw the animated resize border on top of the current frame.
 *
 * @param frame Output frame buffer.
 * @param visible_width Frame width.
 * @param visible_height Frame height.
 * @param animation Active resize animation state.
 */
static void overlay_resize_animation(
    char *frame,
    short visible_width,
    short visible_height,
    ResizeAnimation *animation) {
    DWORD elapsed_ms;
    int offset;

    if (!animation->active || animation->ring_chars == NULL || animation->perimeter_length <= 0) {
        return;
    }

    elapsed_ms = GetTickCount() - animation->started_at;
    if (elapsed_ms >= RESIZE_ANIMATION_MS) {
        free_resize_animation(animation);
        return;
    }

    offset = (int)((elapsed_ms / FRAME_DELAY_MS) % (DWORD)animation->perimeter_length);
    for (int i = 0; i < animation->perimeter_length; ++i) {
        int source_index = (i + offset) % animation->perimeter_length;
        write_edge_cell(frame, visible_width, visible_height, i, animation->ring_chars[source_index]);
    }
}

/**
 * @brief Render the visible camera region of the world into the console.
 *
 * The function first copies the viewport into a temporary frame buffer and then
 * overlays the resize animation if it is active.
 *
 * @param console Console output handle.
 * @param world World to render.
 * @param visible_width Current viewport width.
 * @param visible_height Current viewport height.
 * @param camera Current viewport position.
 * @param animation Optional resize animation overlay.
 */
static void render_world(
    HANDLE console,
    const World *world,
    short visible_width,
    short visible_height,
    const Camera *camera,
    ResizeAnimation *animation) {
    COORD origin = {0, 0};
    DWORD written = 0;
    int frame_cells = visible_width * visible_height;
    char *frame = (char *)malloc((size_t)frame_cells);

    if (frame == NULL) {
        return;
    }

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

    overlay_resize_animation(frame, visible_width, visible_height, animation);

    SetConsoleCursorPosition(console, origin);
    WriteConsoleOutputCharacterA(console, frame, (DWORD)frame_cells, origin, &written);

    free(frame);
}

/* ========================================================================== */
/* Program Entry                                                               */
/* ========================================================================== */

/**
 * @brief Program entry point.
 *
 * Initializes the console, creates the world, seeds the first map, and then
 * continuously processes resize/input/simulation/rendering in the main loop.
 *
 * @return 0 on normal exit, 1 if initialization or runtime allocation fails.
 */
int main(void) {
    HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
    ConsoleSize console_size;
    ConsoleSize previous_size;
    World world = {0};
    ResizeAnimation resize_animation = {0};
    Camera camera = {0};
    Simulation simulation = {0};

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
    clear_world(&world, DEAD_CELL);
    seed_demo_patterns(&world);
    center_camera(&camera, &world, console_size.width, console_size.height);

    while (1) {
        if (get_console_size(console, &console_size)) {
            if (!ensure_world_capacity(&world, console_size.width, console_size.height)) {
                fprintf(stderr, "Failed to resize the world grid.\n");
                free(world.cells);
                free_resize_animation(&resize_animation);
                return 1;
            }

            if (console_size.width != previous_size.width || console_size.height != previous_size.height) {
                start_resize_animation(&resize_animation, console_size.width, console_size.height);
                previous_size = console_size;
            }

            update_speed_from_input(&simulation);
            update_reset_from_input(&world, &camera, &simulation, console_size.width, console_size.height);
            clamp_camera(&camera, &world, console_size.width, console_size.height);
            update_camera_from_input(&camera, &world, console_size.width, console_size.height);

            if (!try_step_simulation(&world, &simulation)) {
                fprintf(stderr, "Failed to advance the simulation.\n");
                free(world.cells);
                free_resize_animation(&resize_animation);
                return 1;
            }

            render_world(console, &world, console_size.width, console_size.height, &camera, &resize_animation);
        }

        Sleep(FRAME_DELAY_MS);
    }

    free(world.cells);
    free_resize_animation(&resize_animation);
    return 0;
}
