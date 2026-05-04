#ifndef SIMULATION_H
#define SIMULATION_H

#include "app_types.h"

/**
 * @brief Identifies which world-management action was just triggered by input.
 *
 * The main loop converts this value into a short on-screen status message.
 */
typedef enum {
    WORLD_ACTION_NONE,
    WORLD_ACTION_RESET,
    WORLD_ACTION_RANDOM,
    WORLD_ACTION_DOWNSCALE
} WorldAction;

/**
 * @brief Handle Space in edit mode and place the selected tool.
 *
 * The function respects the cursor toggle cooldown, stamps the selected brush,
 * and refreshes the cursor blink state so the user gets immediate feedback.
 */
void update_edit_toggle_from_input(EditCursor *cursor, World *world);

/**
 * @brief Update the selected edit pattern from number-row or numpad input.
 *
 * `Ctrl + Plus` is ignored here so it can be used for zooming without also
 * selecting pattern 1 on Czech keyboard layouts.
 */
void update_pattern_selection_from_input(EditCursor *cursor);

/**
 * @brief Count Conway live neighbors around one cell.
 *
 * Only `LIVE_CELL` counts as alive. Border cells use a different character and
 * therefore do not affect the simulation.
 */
int count_live_neighbors(const World *world, int x, int y);

/**
 * @brief Compute one Conway generation into a new buffer.
 *
 * The function allocates a fresh next-generation buffer, evaluates every
 * interior cell from the previous generation, replaces the old buffer, and
 * reapplies the border.
 *
 * @return Non-zero on success, zero if the next-generation allocation fails.
 */
int step_simulation(World *world);

/**
 * @brief Advance the simulation when the current speed delay has elapsed.
 *
 * @return Non-zero while the simulation can continue, zero on allocation
 * failure inside `step_simulation()`.
 */
int try_step_simulation(World *world, Simulation *simulation);

/**
 * @brief Handle Q/E simulation speed control.
 *
 * Q reduces the generation delay, E increases it. The value is clamped between
 * `MIN_SIMULATION_DELAY_MS` and `MAX_SIMULATION_DELAY_MS`.
 */
void update_speed_from_input(Simulation *simulation);

/**
 * @brief Restore the saved start-of-run map snapshot.
 *
 * Used by R. The saved map is copied back into the live world, the camera is
 * clamped or centered depending on config macros, and the simulation resumes.
 */
void restore_saved_map(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/**
 * @brief Generate a new random map while keeping the current flow alive.
 *
 * Used by N in both editor and running mode. The camera behavior is controlled
 * by `CENTER_CAMERA_AFTER_RANDOM_MAP`.
 */
void restart_random_map(
    World *world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/**
 * @brief Handle R/N reset hotkeys during editing or gameplay.
 *
 * @return A `WorldAction` value describing which visible status message should
 * be shown by the caller.
 */
WorldAction update_reset_from_input(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/**
 * @brief Shrink live and saved world buffers around the active view.
 *
 * The operation is transactional: both shrunken copies must allocate
 * successfully before either live buffer is replaced.
 */
WorldAction update_downscale_from_input(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/** @brief Toggle simulation pause with P and reset step timing when resumed. */
void update_pause_from_input(Simulation *simulation);

/** @brief Clear the edit map with C while respecting the clear cooldown. */
void update_clear_from_input(World *world, Simulation *simulation);

/**
 * @brief Prepare a selected map and enter edit mode.
 *
 * Seeds the world, mirrors that state into `saved_world`, centers the camera,
 * resets the edit cursor, and pauses the simulation.
 */
void enter_edit_mode(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height,
    MapSeedType map_seed);

/**
 * @brief Save the current edited map as the start state for the next run.
 *
 * Called when Enter starts the simulation from editor mode. R restores this
 * saved copy later.
 */
void capture_run_start(World *saved_world, const World *world, Simulation *simulation);

/** @brief Toggle a HUD flag with H while applying a shared input cooldown. */
void update_hud_toggle_from_input(int *show_hud, DWORD *last_hud_toggle_at);

/** @brief Toggle the minimap overlay with M while applying a shared cooldown. */
void update_minimap_toggle_from_input(int *show_minimap, DWORD *last_minimap_toggle_at);

/**
 * @brief Move a menu selection with W/S or arrow keys.
 *
 * Selection wraps around from the last option to the first and back.
 */
void update_menu_selection(int *selected_index, int option_count, DWORD *last_move_at);

/** @brief Return whether Enter is currently pressed. */
int enter_pressed(void);

#endif
