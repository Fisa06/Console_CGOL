#ifndef SIMULATION_H
#define SIMULATION_H

#include "app_types.h"

/** @brief Identifies which world-management action was just triggered by input. */
typedef enum {
    WORLD_ACTION_NONE,
    WORLD_ACTION_RESET,
    WORLD_ACTION_RANDOM,
    WORLD_ACTION_DOWNSCALE
} WorldAction;

/** @brief Toggle/place the selected edit tool with Space. */
void update_edit_toggle_from_input(EditCursor *cursor, World *world);

/** @brief Update the selected edit pattern using number keys. */
void update_pattern_selection_from_input(EditCursor *cursor);

/** @brief Count Conway live neighbors around one cell. */
int count_live_neighbors(const World *world, int x, int y);

/** @brief Compute one Conway generation. */
int step_simulation(World *world);

/** @brief Advance the simulation when the current delay has elapsed. */
int try_step_simulation(World *world, Simulation *simulation);

/** @brief Handle Q/E simulation speed control. */
void update_speed_from_input(Simulation *simulation);

/** @brief Restore the saved start-of-run map snapshot. */
void restore_saved_map(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/** @brief Generate a new random map while keeping the current flow alive. */
void restart_random_map(
    World *world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/** @brief Handle R/N reset hotkeys during editing or gameplay. */
WorldAction update_reset_from_input(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/** @brief Shrink the world buffers back to the current target size around the active view. */
WorldAction update_downscale_from_input(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height);

/** @brief Toggle simulation pause with P. */
void update_pause_from_input(Simulation *simulation);

/** @brief Clear the edit map with C. */
void update_clear_from_input(World *world, Simulation *simulation);

/** @brief Prepare a selected map and enter edit mode. */
void enter_edit_mode(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height,
    MapSeedType map_seed);

/** @brief Save the current edited map as the start state for the next run. */
void capture_run_start(World *saved_world, const World *world, Simulation *simulation);

/** @brief Toggle the in-editor HUD with H. */
void update_hud_toggle_from_input(int *show_hud, DWORD *last_hud_toggle_at);

/** @brief Toggle the minimap overlay with M. */
void update_minimap_toggle_from_input(int *show_minimap, DWORD *last_minimap_toggle_at);

/** @brief Move a menu selection with W/S or arrow keys. */
void update_menu_selection(int *selected_index, int option_count, DWORD *last_move_at);

/** @brief Return whether Enter is currently pressed. */
int enter_pressed(void);

#endif
