#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_config.h"
#include "app_types.h"
#include "console_controls.h"
#include "render.h"
#include "simulation.h"
#include "world.h"

static const char *MAIN_MENU_OPTIONS[] = {
    "Start Game",
    "Random Map Gen",
    "Maps",
    "Help",
    "Exit"
};

typedef struct {
    char text[64];
    DWORD expires_at;
} ActionMessage;

/**
 * @brief Store one temporary on-screen action message with automatic expiration.
 *
 * The render layer reads this structure every frame and automatically stops
 * drawing it after `ACTION_MESSAGE_DURATION_MS`.
 */
static void show_action_message(ActionMessage *message, const char *text) {
    snprintf(message->text, sizeof(message->text), "%s", text);
    message->expires_at = GetTickCount() + ACTION_MESSAGE_DURATION_MS;
}

/**
 * @brief Store one formatted temporary action message containing a millisecond value.
 *
 * Used for simulation speed feedback, for example after Q/E changes the step
 * delay.
 */
static void show_action_message_format(ActionMessage *message, const char *prefix, DWORD value_ms) {
    snprintf(message->text, sizeof(message->text), "%s %lums", prefix, (unsigned long)value_ms);
    message->expires_at = GetTickCount() + ACTION_MESSAGE_DURATION_MS;
}

/**
 * @brief Return the currently visible action message text.
 *
 * The function also clears expired messages, so callers can pass the result
 * directly to the render function without managing expiration separately.
 */
static const char *get_visible_action_message(ActionMessage *message) {
    if (message->text[0] == '\0') {
        return NULL;
    }

    if ((LONG)(GetTickCount() - message->expires_at) >= 0) {
        message->text[0] = '\0';
        message->expires_at = 0;
        return NULL;
    }

    return message->text;
}

/**
 * @brief Convert a world action into a short user-facing popup caption.
 *
 * Input-handling functions return enum values instead of UI strings. Keeping
 * the conversion here avoids mixing rendering text into simulation code.
 */
static const char *get_world_action_message(WorldAction action) {
    switch (action) {
        case WORLD_ACTION_RESET:
            return "Map reset";
        case WORLD_ACTION_RANDOM:
            return "New random map";
        case WORLD_ACTION_DOWNSCALE:
            return "World shrunk to current target";
        case WORLD_ACTION_NONE:
        default:
            return NULL;
    }
}

/**
 * @brief Release all runtime-owned buffers before exiting.
 *
 * This is called on normal exit and on fatal allocation/render-step errors.
 */
static void cleanup(World *world, World *saved_world, BorderAnimation *game_animation, BorderAnimation *menu_animation) {
    free_world(world);
    free_world(saved_world);
    free_border_animation(game_animation);
    free_border_animation(menu_animation);
}

/**
 * @brief Allocate the main and saved world buffers for the current console size.
 *
 * The initial map is at least `MIN_WORLD_WIDTH` by `MIN_WORLD_HEIGHT`, but it
 * grows with the console size using `WORLD_SCALE_FACTOR` so the camera has room
 * to move beyond the visible screen.
 */
static int initialize_worlds(World *world, World *saved_world, const ConsoleSize *console_size) {
    int initial_width =
        console_size->width * WORLD_SCALE_FACTOR > MIN_WORLD_WIDTH
            ? console_size->width * WORLD_SCALE_FACTOR
            : MIN_WORLD_WIDTH;
    int initial_height =
        console_size->height * WORLD_SCALE_FACTOR > MIN_WORLD_HEIGHT
            ? console_size->height * WORLD_SCALE_FACTOR
            : MIN_WORLD_HEIGHT;

    if (!create_world(world, initial_width, initial_height)) {
        return 0;
    }

    if (!create_world(saved_world, initial_width, initial_height)) {
        free_world(world);
        return 0;
    }

    return 1;
}

/**
 * @brief Initialize the simulation timing defaults used by the app.
 *
 * The simulation starts paused because the user first enters edit mode. All
 * cooldown timestamps are set to the current tick so held keys do not trigger
 * immediately during startup.
 */
static void initialize_simulation(Simulation *simulation) {
    simulation->step_delay_ms = INITIAL_SIMULATION_DELAY_MS;
    simulation->last_step_at = GetTickCount();
    simulation->last_speed_change_at = GetTickCount();
    simulation->last_reset_at = GetTickCount();
    simulation->last_downscale_at = GetTickCount();
    simulation->last_pause_toggle_at = GetTickCount();
    simulation->last_clear_at = GetTickCount();
    simulation->paused = 1;
}

/**
 * @brief Recreate animations and preserve view position after a console resize.
 *
 * When the backing world grows, existing cells are shifted toward the new
 * center. The same offsets are applied to the camera and edit cursor so the
 * visible content does not jump unexpectedly.
 */
static void handle_resize(
    const ConsoleSize *console_size,
    short world_view_width,
    short world_view_height,
    ConsoleSize *previous_size,
    AppState app_state,
    BorderAnimation *menu_animation,
    BorderAnimation *game_animation,
    Camera *camera,
    EditCursor *edit_cursor,
    int offset_x,
    int offset_y,
    const World *world) {
    if (console_size->width == previous_size->width && console_size->height == previous_size->height) {
        return;
    }

    start_border_animation(
        menu_animation,
        console_size->width,
        console_size->height,
        MENU_EDGE_CHARSET,
        MENU_EDGE_FRAME_MS,
        0,
        1);

    if (app_state == APP_STATE_EDIT || app_state == APP_STATE_RUNNING) {
        start_border_animation(
            game_animation,
            console_size->width,
            console_size->height,
            GAME_EDGE_CHARSET,
            GAME_EDGE_FRAME_MS,
            GAME_RESIZE_ANIMATION_MS,
            0);
    }

    camera->x += offset_x;
    camera->y += offset_y;
    edit_cursor->x += offset_x;
    edit_cursor->y += offset_y;
    clamp_camera(camera, world, world_view_width, world_view_height);
    clamp_edit_cursor(edit_cursor, world);
    *previous_size = *console_size;
}

/**
 * @brief Seed one map selection and immediately enter edit mode.
 *
 * This small wrapper keeps all menu paths consistent: Start Game, Random Map
 * Gen, and Maps all go through the same editor initialization.
 */
static void open_editor_with_seed(
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *edit_cursor,
    Simulation *simulation,
    short world_view_width,
    short world_view_height,
    AppState *app_state,
    MapSeedType map_seed) {
    enter_edit_mode(
        world,
        saved_world,
        camera,
        edit_cursor,
        simulation,
        world_view_width,
        world_view_height,
        map_seed);
    *app_state = APP_STATE_EDIT;
}

/**
 * @brief Ensure both live and saved world buffers fit the current viewport.
 *
 * The live world offset is returned to the caller because the camera and cursor
 * track live content. The saved world is resized in parallel so R still restores
 * a map with matching dimensions.
 */
static int resize_world_buffers(
    World *world,
    World *saved_world,
    short world_view_width,
    short world_view_height,
    int *offset_x,
    int *offset_y) {
    int saved_offset_x = 0;
    int saved_offset_y = 0;

    if (!ensure_world_capacity_with_offset(world, world_view_width, world_view_height, offset_x, offset_y)) {
        return 0;
    }

    if (!ensure_world_capacity_with_offset(
            saved_world,
            world_view_width,
            world_view_height,
            &saved_offset_x,
            &saved_offset_y)) {
        return 0;
    }

    return 1;
}

/**
 * @brief Compute how often gameplay frames should be redrawn for the current zoom scale.
 *
 * Rendering very large zoomed-out views is more expensive, so larger render
 * scales get a slightly longer redraw interval to keep the app responsive.
 */
static DWORD get_render_interval_ms(int render_scale) {
    if (render_scale < 1) {
        render_scale = 1;
    }

    return BASE_RENDER_DELAY_MS + (DWORD)(render_scale - 1) * RENDER_DELAY_PER_SCALE_MS;
}

/**
 * @brief Handle one main-menu frame.
 *
 * Reads menu movement/Enter, changes `app_state` when an option is selected,
 * and renders the centered menu with its animated border.
 */
static void run_main_menu(
    HANDLE console,
    const ConsoleSize *console_size,
    short world_view_width,
    short world_view_height,
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *edit_cursor,
    Simulation *simulation,
    AppState *app_state,
    int *selected_index,
    DWORD *last_move_at,
    DWORD *last_enter_at,
    BorderAnimation *menu_animation) {
    update_menu_selection(
        selected_index,
        (int)(sizeof(MAIN_MENU_OPTIONS) / sizeof(MAIN_MENU_OPTIONS[0])),
        last_move_at);

    if (enter_pressed() && GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();

        if (*selected_index == 0) {
            open_editor_with_seed(
                world, saved_world, camera, edit_cursor, simulation, world_view_width, world_view_height, app_state, MAP_SEED_DEMO);
        } else if (*selected_index == 1) {
            open_editor_with_seed(
                world, saved_world, camera, edit_cursor, simulation, world_view_width, world_view_height, app_state, MAP_SEED_RANDOM);
        } else if (*selected_index == 2) {
            *app_state = APP_STATE_PREGEN_MENU;
        } else if (*selected_index == 3) {
            *app_state = APP_STATE_HELP;
        } else if (*selected_index == 4) {
            *app_state = APP_STATE_EXIT;
        }
    }

    render_menu_screen(
        console,
        console_size->width,
        console_size->height,
        "Main Menu",
        MAIN_MENU_OPTIONS,
        (int)(sizeof(MAIN_MENU_OPTIONS) / sizeof(MAIN_MENU_OPTIONS[0])),
        *selected_index,
        menu_animation);
}

/**
 * @brief Handle one help-screen frame.
 *
 * Enter or Esc returns to the main menu. The help content itself is built by
 * the render module.
 */
static void run_help_screen(
    HANDLE console,
    const ConsoleSize *console_size,
    AppState *app_state,
    DWORD *last_enter_at,
    BorderAnimation *menu_animation) {
    if (((GetAsyncKeyState(VK_ESCAPE) & 0x8000) || enter_pressed()) &&
        GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();
        *app_state = APP_STATE_MENU;
    }

    render_help_screen(
        console,
        console_size->width,
        console_size->height,
        menu_animation);
}

/**
 * @brief Handle one scrollable pre-generated map chooser frame.
 *
 * The full map list can be longer than the visible menu. `scroll_offset` keeps
 * the selected item inside a ten-row window.
 */
static void run_pregen_menu(
    HANDLE console,
    const ConsoleSize *console_size,
    short world_view_width,
    short world_view_height,
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *edit_cursor,
    Simulation *simulation,
    AppState *app_state,
    int *selected_index,
    int *scroll_offset,
    DWORD *last_move_at,
    DWORD *last_enter_at,
    BorderAnimation *menu_animation) {
    const int pregen_map_count = get_pregen_map_option_count();
    const int option_count = pregen_map_count + 1;
    const int max_visible_options = 10;
    const int visible_count = option_count < max_visible_options ? option_count : max_visible_options;
    const char *menu_options[10];

    update_menu_selection(
        selected_index,
        option_count,
        last_move_at);

    if (*selected_index < *scroll_offset) {
        *scroll_offset = *selected_index;
    } else if (*selected_index >= *scroll_offset + visible_count) {
        *scroll_offset = *selected_index - visible_count + 1;
    }

    if (*scroll_offset < 0) {
        *scroll_offset = 0;
    }

    if (*scroll_offset > option_count - visible_count) {
        *scroll_offset = option_count - visible_count;
    }

    for (int i = 0; i < visible_count; ++i) {
        int option_index = *scroll_offset + i;

        if (option_index < pregen_map_count) {
            menu_options[i] = get_pregen_map_option_name(option_index);
        } else {
            menu_options[i] = "Back";
        }
    }

    if (enter_pressed() && GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();

        if (*selected_index < pregen_map_count) {
            open_editor_with_seed(
                world,
                saved_world,
                camera,
                edit_cursor,
                simulation,
                world_view_width,
                world_view_height,
                app_state,
                get_pregen_map_option_seed(*selected_index));
        } else if (*selected_index == pregen_map_count) {
            *app_state = APP_STATE_MENU;
        }
    }

    render_menu_screen(
        console,
        console_size->width,
        console_size->height,
        "Maps",
        menu_options,
        visible_count,
        *selected_index - *scroll_offset,
        menu_animation);
}

/**
 * @brief Run one editor-mode frame.
 *
 * This function combines editor input, world actions, cursor blinking, optional
 * overlays, and the transition into running mode. It only renders when the main
 * loop says a redraw is needed or when a world action forces immediate feedback.
 */
static void run_edit_mode(
    HANDLE console,
    const ConsoleSize *console_size,
    short world_view_width,
    short world_view_height,
    int render_scale,
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *edit_cursor,
    Simulation *simulation,
    AppState *app_state,
    DWORD *last_enter_at,
    int *show_edit_hud,
    DWORD *last_hud_toggle_at,
    int *show_minimap,
    DWORD *last_minimap_toggle_at,
    ActionMessage *action_message,
    int should_render,
    BorderAnimation *game_animation) {
    int downscale_changed;
    WorldAction reset_action;
    const char *action_text;

    reset_action = update_reset_from_input(
        world,
        saved_world,
        camera,
        edit_cursor,
        simulation,
        world_view_width,
        world_view_height);
    clamp_camera(camera, world, world_view_width, world_view_height);
    update_camera_from_input(camera, world, world_view_width, world_view_height);
    update_edit_cursor_from_input(edit_cursor, world);
    update_pattern_selection_from_input(edit_cursor);
    update_edit_toggle_from_input(edit_cursor, world);
    update_clear_from_input(world, simulation);
    update_hud_toggle_from_input(show_edit_hud, last_hud_toggle_at);
    update_minimap_toggle_from_input(show_minimap, last_minimap_toggle_at);
    downscale_changed = update_downscale_from_input(
        world,
        saved_world,
        camera,
        edit_cursor,
        simulation,
        world_view_width,
        world_view_height);
    action_text = get_world_action_message(reset_action);
    if (action_text != NULL) {
        show_action_message(action_message, action_text);
    }
    action_text = get_world_action_message(downscale_changed);
    if (action_text != NULL) {
        show_action_message(action_message, action_text);
    }
    update_cursor_blink(edit_cursor);

    if (enter_pressed() && GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();
        capture_run_start(saved_world, world, simulation);
        *app_state = APP_STATE_RUNNING;
    }

    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) &&
        GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();
        *app_state = APP_STATE_MENU;
    }

    if (should_render || downscale_changed) {
        render_edit_screen(
            console,
            console_size->width,
            console_size->height,
            world,
            camera,
            edit_cursor,
            *show_edit_hud,
            *show_minimap,
            get_visible_action_message(action_message),
            render_scale,
            game_animation);
    }
}

/**
 * @brief Run one live-simulation frame.
 *
 * Handles speed, pause, reset/downscale, camera movement, optional Conway step,
 * and rendering. Returning zero means the simulation could not allocate the
 * next generation and the app should exit with an error.
 */
static int run_running_mode(
    HANDLE console,
    const ConsoleSize *console_size,
    short world_view_width,
    short world_view_height,
    int render_scale,
    World *world,
    World *saved_world,
    Camera *camera,
    EditCursor *edit_cursor,
    Simulation *simulation,
    AppState *app_state,
    DWORD *last_enter_at,
    int *show_edit_hud,
    DWORD *last_hud_toggle_at,
    int *show_minimap,
    DWORD *last_minimap_toggle_at,
    ActionMessage *action_message,
    int should_render,
    BorderAnimation *game_animation) {
    int downscale_changed;
    WorldAction reset_action;
    const char *action_text;
    DWORD previous_delay = simulation->step_delay_ms;

    update_speed_from_input(simulation);
    if (simulation->step_delay_ms != previous_delay) {
        show_action_message_format(action_message, "Speed:", simulation->step_delay_ms);
    }
    update_pause_from_input(simulation);
    update_hud_toggle_from_input(show_edit_hud, last_hud_toggle_at);
    update_minimap_toggle_from_input(show_minimap, last_minimap_toggle_at);
    reset_action = update_reset_from_input(
        world,
        saved_world,
        camera,
        edit_cursor,
        simulation,
        world_view_width,
        world_view_height);
    downscale_changed = update_downscale_from_input(
        world,
        saved_world,
        camera,
        edit_cursor,
        simulation,
        world_view_width,
        world_view_height);
    action_text = get_world_action_message(reset_action);
    if (action_text != NULL) {
        show_action_message(action_message, action_text);
    }
    action_text = get_world_action_message(downscale_changed);
    if (action_text != NULL) {
        show_action_message(action_message, action_text);
    }
    clamp_camera(camera, world, world_view_width, world_view_height);
    update_camera_from_input(camera, world, world_view_width, world_view_height);

    if (!simulation->paused) {
        if (!try_step_simulation(world, simulation)) {
            return 0;
        }
    }

    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) &&
        GetTickCount() - *last_enter_at > MENU_MOVE_DELAY_MS) {
        *last_enter_at = GetTickCount();
        simulation->paused = 1;
        *app_state = APP_STATE_EDIT;
    }

    if (should_render || downscale_changed) {
        render_running_screen(
            console,
            console_size->width,
            console_size->height,
            world,
            camera,
            *show_edit_hud,
            *show_minimap,
            get_visible_action_message(action_message),
            render_scale,
            game_animation);
    }
    return 1;
}

/**
 * @brief Program entry point containing menu, edit mode, and running simulation flow.
 *
 * The main loop continuously reads console size/font information, updates world
 * capacity, preserves camera center through zoom/resize, dispatches the active
 * screen, and sleeps briefly to avoid burning CPU.
 */
int main(void) {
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
    int pregen_menu_scroll_offset = 0;
    DWORD menu_last_move_at = 0;
    DWORD pregen_last_move_at = 0;
    DWORD last_enter_at = 0;
    DWORD last_hud_toggle_at = 0;
    DWORD last_minimap_toggle_at = 0;
    DWORD last_zoom_change_at = 0;
    DWORD last_game_render_at = 0;
    int resize_offset_x = 0;
    int resize_offset_y = 0;
    short base_font_width = 0;
    short base_font_height = 0;
    short previous_world_view_width = 0;
    short previous_world_view_height = 0;
    int show_edit_hud = 0;
    int show_minimap = 0;
    AppState previous_app_state = APP_STATE_EXIT;
    ActionMessage action_message = {0};

    if (console == INVALID_HANDLE_VALUE || !get_console_size(console, &console_size)) {
        fprintf(stderr, "Failed to read the console size.\n");
        return 1;
    }

    srand((unsigned int)time(NULL));
    hide_cursor(console);
    previous_size = console_size;
    previous_world_view_width = console_size.width;
    previous_world_view_height = console_size.height;
    initialize_simulation(&simulation);
    get_console_font_size(console, &base_font_width, &base_font_height);

    if (!initialize_worlds(&world, &saved_world, &console_size)) {
        fprintf(stderr, "Failed to allocate the world grids.\n");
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
        short current_font_width = base_font_width;
        short current_font_height = base_font_height;
        int render_scale = 1;
        short world_view_width;
        short world_view_height;
        int zoom_view_changed;
        int center_x_before_zoom;
        int center_y_before_zoom;
        int console_size_changed;
        int force_render;
        int should_render_gameplay;
        DWORD render_interval_ms;

        if (!get_console_size(console, &console_size)) {
            Sleep(FRAME_DELAY_MS);
            continue;
        }

        update_console_zoom_from_input(console, &last_zoom_change_at);
        get_console_size(console, &console_size);
        if (get_console_font_size(console, &current_font_width, &current_font_height)) {
            render_scale = get_world_render_scale(
                base_font_width,
                base_font_height,
                current_font_width,
                current_font_height);
        }
        world_view_width = get_world_view_size(console_size.width, render_scale);
        world_view_height = get_world_view_size(console_size.height, render_scale);
        zoom_view_changed =
            (world_view_width != previous_world_view_width) ||
            (world_view_height != previous_world_view_height);
        center_x_before_zoom = camera.x + (previous_world_view_width / 2);
        center_y_before_zoom = camera.y + (previous_world_view_height / 2);
        render_interval_ms = get_render_interval_ms(render_scale);
        console_size_changed =
            (console_size.width != previous_size.width) ||
            (console_size.height != previous_size.height);

        resize_offset_x = 0;
        resize_offset_y = 0;
        if (!resize_world_buffers(
                &world,
                &saved_world,
                world_view_width,
                world_view_height,
                &resize_offset_x,
                &resize_offset_y)) {
            fprintf(stderr, "Failed to resize the world grids.\n");
            cleanup(&world, &saved_world, &game_animation, &menu_animation);
            return 1;
        }

        handle_resize(
            &console_size,
            world_view_width,
            world_view_height,
            &previous_size,
            app_state,
            &menu_animation,
            &game_animation,
            &camera,
            &edit_cursor,
            resize_offset_x,
            resize_offset_y,
            &world);

        if (zoom_view_changed) {
            center_x_before_zoom += resize_offset_x;
            center_y_before_zoom += resize_offset_y;
            camera.x = center_x_before_zoom - (world_view_width / 2);
            camera.y = center_y_before_zoom - (world_view_height / 2);
            clamp_camera(&camera, &world, world_view_width, world_view_height);
        }

        force_render =
            (app_state != previous_app_state) ||
            console_size_changed ||
            zoom_view_changed ||
            resize_offset_x != 0 ||
            resize_offset_y != 0;

        should_render_gameplay =
            force_render ||
            (GetTickCount() - last_game_render_at >= render_interval_ms);

        switch (app_state) {
            case APP_STATE_MENU:
                run_main_menu(
                    console,
                    &console_size,
                    world_view_width,
                    world_view_height,
                    &world,
                    &saved_world,
                    &camera,
                    &edit_cursor,
                    &simulation,
                    &app_state,
                    &main_menu_selected,
                    &menu_last_move_at,
                    &last_enter_at,
                    &menu_animation);
                break;

            case APP_STATE_HELP:
                run_help_screen(
                    console,
                    &console_size,
                    &app_state,
                    &last_enter_at,
                    &menu_animation);
                break;

            case APP_STATE_PREGEN_MENU:
                run_pregen_menu(
                    console,
                    &console_size,
                    world_view_width,
                    world_view_height,
                    &world,
                    &saved_world,
                    &camera,
                    &edit_cursor,
                    &simulation,
                    &app_state,
                    &pregen_menu_selected,
                    &pregen_menu_scroll_offset,
                    &pregen_last_move_at,
                    &last_enter_at,
                    &menu_animation);
                break;

            case APP_STATE_EDIT:
                run_edit_mode(
                    console,
                    &console_size,
                    world_view_width,
                    world_view_height,
                    render_scale,
                    &world,
                    &saved_world,
                    &camera,
                    &edit_cursor,
                    &simulation,
                    &app_state,
                    &last_enter_at,
                    &show_edit_hud,
                    &last_hud_toggle_at,
                    &show_minimap,
                    &last_minimap_toggle_at,
                    &action_message,
                    should_render_gameplay,
                    &game_animation);
                if (should_render_gameplay) {
                    last_game_render_at = GetTickCount();
                }
                break;

            case APP_STATE_RUNNING:
                if (!run_running_mode(
                        console,
                        &console_size,
                        world_view_width,
                        world_view_height,
                        render_scale,
                        &world,
                        &saved_world,
                        &camera,
                        &edit_cursor,
                        &simulation,
                        &app_state,
                        &last_enter_at,
                        &show_edit_hud,
                        &last_hud_toggle_at,
                        &show_minimap,
                        &last_minimap_toggle_at,
                        &action_message,
                        should_render_gameplay,
                        &game_animation)) {
                    fprintf(stderr, "Failed to advance the simulation.\n");
                    cleanup(&world, &saved_world, &game_animation, &menu_animation);
                    return 1;
                }
                if (should_render_gameplay) {
                    last_game_render_at = GetTickCount();
                }
                break;

            case APP_STATE_EXIT:
            default:
                break;
        }

        previous_app_state = app_state;
        previous_world_view_width = world_view_width;
        previous_world_view_height = world_view_height;

        Sleep(FRAME_DELAY_MS);
    }

    cleanup(&world, &saved_world, &game_animation, &menu_animation);
    return 0;
}
