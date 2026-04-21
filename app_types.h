#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <windows.h>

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
    DWORD last_downscale_at;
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

/** @brief Describes one placeable Conway structure used in edit mode. */
typedef struct {
    const char *name;
    const char *rows[5];
    int height;
} PatternDef;

#endif
