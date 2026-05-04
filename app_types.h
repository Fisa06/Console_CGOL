#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <windows.h>

/**
 * @brief Owns the complete Conway world grid.
 *
 * The cells are stored as one flat row-major buffer: `cells[y * width + x]`.
 * The buffer includes the outer border, so gameplay code usually iterates
 * from `1` to `width - 2` and from `1` to `height - 2`.
 */
typedef struct {
    int width;
    int height;
    char *cells;
} World;

/**
 * @brief Stores the currently visible Windows console dimensions.
 *
 * These values are measured in console character cells, not pixels. They are
 * used as the size of the frame buffer that is written to the console.
 */
typedef struct {
    short width;
    short height;
} ConsoleSize;

/**
 * @brief Tracks the top-left world cell currently visible in the viewport.
 *
 * `last_move_at` throttles keyboard repeat so holding an arrow key moves the
 * camera at a controlled speed instead of once per main-loop frame.
 */
typedef struct {
    int x;
    int y;
    DWORD last_move_at;
} Camera;

/**
 * @brief Holds Conway simulation timing and action cooldown state.
 *
 * The structure keeps all time-based gameplay state together: generation
 * timing, speed changes, reset/downscale delays, pause toggling, and clear
 * actions. Times are Windows `GetTickCount()` values in milliseconds.
 */
typedef struct {
    DWORD last_step_at;
    DWORD last_speed_change_at;
    DWORD step_delay_ms;
    DWORD last_reset_at;
    DWORD last_downscale_at;
    DWORD last_pause_toggle_at;
    DWORD last_clear_at;
    int paused;
} Simulation;

/**
 * @brief Stores the movable edit cursor used before the simulation starts.
 *
 * The cursor can either toggle one cell or stamp one selected pattern. It also
 * owns its blink timer, input cooldowns, and currently selected edit pattern.
 */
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

/**
 * @brief Describes a reusable rotating border animation.
 *
 * `ring_chars` stores one generated character per border cell. Rendering
 * rotates the read offset over time, which creates the illusion that the
 * characters spin around the edge of the console.
 */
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

/**
 * @brief Identifies the current high-level screen or gameplay state.
 *
 * The main loop switches on this enum and delegates input/rendering to the
 * matching screen function.
 */
typedef enum {
    APP_STATE_MENU,
    APP_STATE_HELP,
    APP_STATE_PREGEN_MENU,
    APP_STATE_EDIT,
    APP_STATE_RUNNING,
    APP_STATE_EXIT
} AppState;

/**
 * @brief Defines how a newly selected map should be seeded.
 *
 * Menu choices are converted into this enum first, then `seed_map()` applies
 * the matching random/demo/Life-Lexicon pattern.
 */
typedef enum {
    MAP_SEED_DEMO,
    MAP_SEED_RANDOM,
    MAP_SEED_GLIDER_LANE,
    MAP_SEED_OSCILLATOR_GARDEN,
    MAP_SEED_PULSAR,
    MAP_SEED_PENTADECA,
    MAP_SEED_CENTURY,
    MAP_SEED_ACORN,
    MAP_SEED_R_PENTOMINO,
    MAP_SEED_GOSPER_GUN,
    MAP_SEED_B_HEPTOMINO,
    MAP_SEED_PI_HEPTOMINO,
    MAP_SEED_C_HEPTOMINO,
    MAP_SEED_X_PENTOMINO
} MapSeedType;

/**
 * @brief Describes one placeable Conway structure used in edit mode.
 *
 * `rows` uses `#` for live cells and any other character as empty space. A
 * height of zero means the default cursor tool, which toggles one cell.
 */
typedef struct {
    const char *name;
    const char *rows[5];
    int height;
} PatternDef;

#endif
