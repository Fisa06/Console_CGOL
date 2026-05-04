#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <windows.h>

#include "app_config.h"
#include "console_controls.h"
#include "simulation.h"
#include "world.h"

/*
 * Gameplay rules and gameplay hotkeys live in this module. Rendering is kept
 * out of this file; functions return state/actions that main.c turns into UI.
 */

void update_edit_toggle_from_input(EditCursor *cursor, World *world) {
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

void update_pattern_selection_from_input(EditCursor *cursor) {
    DWORD now = GetTickCount();
    int selected_pattern = -1;
    int ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

    if (now - cursor->last_pattern_select_at < PATTERN_SELECT_DELAY_MS) {
        return;
    }

    if ((GetAsyncKeyState(VK_NUMPAD0) & 0x8000) || (GetAsyncKeyState('0') & 0x8000)) {
        selected_pattern = 0;
    } else if ((GetAsyncKeyState(VK_NUMPAD1) & 0x8000) ||
               (!ctrl_down && (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000))) {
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

int count_live_neighbors(const World *world, int x, int y) {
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

int step_simulation(World *world) {
    char *next_cells = (char *)malloc((size_t)world->width * (size_t)world->height);

    if (next_cells == NULL) {
        return 0;
    }

    memset(next_cells, DEAD_CELL, (size_t)world->width * (size_t)world->height);

    /*
     * Skip the border and calculate into a separate buffer. Updating in place
     * would make earlier cells influence later cells in the same generation.
     */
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

int try_step_simulation(World *world, Simulation *simulation) {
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

void update_speed_from_input(Simulation *simulation) {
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

void restore_saved_map(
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

void restart_random_map(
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

WorldAction update_reset_from_input(
    World *world,
    const World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    DWORD now = GetTickCount();

    if (now - simulation->last_reset_at < RESET_CONTROL_DELAY_MS) {
        return WORLD_ACTION_NONE;
    }

    if (GetAsyncKeyState('R') & 0x8000) {
        restore_saved_map(world, saved_world, camera, cursor, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
        return WORLD_ACTION_RESET;
    }

    if (GetAsyncKeyState('N') & 0x8000) {
        restart_random_map(world, camera, cursor, simulation, visible_width, visible_height);
        simulation->last_reset_at = now;
        return WORLD_ACTION_RANDOM;
    }

    return WORLD_ACTION_NONE;
}

WorldAction update_downscale_from_input(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *cursor,
    Simulation *simulation,
    short visible_width,
    short visible_height) {
    DWORD now = GetTickCount();
    int focus_x;
    int focus_y;
    int offset_x = 0;
    int offset_y = 0;
    World next_world = {0};
    World next_saved_world = {0};

    if (now - simulation->last_downscale_at < DOWNSCALE_CONTROL_DELAY_MS) {
        return WORLD_ACTION_NONE;
    }

    if (!(GetAsyncKeyState('F') & 0x8000)) {
        return WORLD_ACTION_NONE;
    }

    focus_x = camera->x + (visible_width / 2);
    focus_y = camera->y + (visible_height / 2);

    /*
     * Build both shrunken buffers before replacing either live pointer. This
     * keeps the app in a valid old state if the second allocation fails.
     */
    if (!create_shrunk_world_copy(world, &next_world, visible_width, visible_height, focus_x, focus_y, &offset_x, &offset_y)) {
        return WORLD_ACTION_NONE;
    }

    if (!create_shrunk_world_copy(saved_world, &next_saved_world, visible_width, visible_height, focus_x, focus_y, NULL, NULL)) {
        free_world(&next_world);
        return WORLD_ACTION_NONE;
    }

    free_world(world);
    *world = next_world;
    free_world(saved_world);
    *saved_world = next_saved_world;

    camera->x += offset_x;
    camera->y += offset_y;
    clamp_camera(camera, world, visible_width, visible_height);

    cursor->x += offset_x;
    cursor->y += offset_y;
    clamp_edit_cursor(cursor, world);

    simulation->last_downscale_at = now;
    return WORLD_ACTION_DOWNSCALE;
}

void update_pause_from_input(Simulation *simulation) {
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

void update_clear_from_input(World *world, Simulation *simulation) {
    DWORD now = GetTickCount();

    if (now - simulation->last_clear_at < CLEAR_CONTROL_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('C') & 0x8000) {
        clear_map_interior(world);
        simulation->last_clear_at = now;
    }
}

void enter_edit_mode(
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

void capture_run_start(World *saved_world, const World *world, Simulation *simulation) {
    if (resize_world_to_match(saved_world, world)) {
        copy_world_interior(saved_world, world);
    }

    simulation->last_step_at = GetTickCount();
    simulation->paused = 0;
}

void update_hud_toggle_from_input(int *show_hud, DWORD *last_hud_toggle_at) {
    DWORD now = GetTickCount();

    if (now - *last_hud_toggle_at < HUD_TOGGLE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('H') & 0x8000) {
        *show_hud = !*show_hud;
        *last_hud_toggle_at = now;
    }
}

void update_minimap_toggle_from_input(int *show_minimap, DWORD *last_minimap_toggle_at) {
    DWORD now = GetTickCount();

    if (now - *last_minimap_toggle_at < MINIMAP_TOGGLE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('M') & 0x8000) {
        *show_minimap = !*show_minimap;
        *last_minimap_toggle_at = now;
    }
}

void update_menu_selection(int *selected_index, int option_count, DWORD *last_move_at) {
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

int enter_pressed(void) {
    return (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
}
