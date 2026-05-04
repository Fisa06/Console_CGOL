#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* World sizing and initial content density. */
#define WORLD_SCALE_FACTOR 5
#define MIN_WORLD_WIDTH 120
#define MIN_WORLD_HEIGHT 60
#define RANDOM_FILL_PERCENT 38

/* Characters used inside the world buffer. */
#define LIVE_CELL '#'
#define DEAD_CELL ' '
#define BORDER_CELL '@'
#define CURSOR_ON_CHAR 'X'

/* Main loop, rendering, and simulation timing. */
#define FRAME_DELAY_MS 33
#define BASE_RENDER_DELAY_MS 33
#define RENDER_DELAY_PER_SCALE_MS 20
#define INITIAL_SIMULATION_DELAY_MS 180
#define MIN_SIMULATION_DELAY_MS 10
#define MAX_SIMULATION_DELAY_MS 500
#define SIMULATION_DELAY_STEP_MS 20

/* Input repeat delays and movement steps. */
#define CAMERA_MOVE_DELAY_MS 25
#define CAMERA_STEP 1
#define FAST_CAMERA_STEP 20
#define EDIT_CURSOR_MOVE_DELAY_MS 50
#define ZOOM_CONTROL_DELAY_MS 120
#define CENTER_CAMERA_AFTER_RESET 0
#define CENTER_CAMERA_AFTER_RANDOM_MAP 0
#define MENU_MOVE_DELAY_MS 140
#define SPEED_CONTROL_DELAY_MS 50
#define RESET_CONTROL_DELAY_MS 160
#define DOWNSCALE_CONTROL_DELAY_MS 220
#define PAUSE_CONTROL_DELAY_MS 160
#define TOGGLE_CONTROL_DELAY_MS 120
#define CLEAR_CONTROL_DELAY_MS 160
#define HUD_TOGGLE_DELAY_MS 160
#define MINIMAP_TOGGLE_DELAY_MS 160
#define PATTERN_SELECT_DELAY_MS 160
#define CURSOR_BLINK_DELAY_MS 260
#define ACTION_MESSAGE_DURATION_MS 2000

/* Overlay sizes. */
#define MINIMAP_WIDTH 22
#define MINIMAP_HEIGHT 8

/* Console font zoom limits and render scaling. */
#define CONSOLE_FONT_MIN_WIDTH 4
#define CONSOLE_FONT_MIN_HEIGHT 6
#define CONSOLE_FONT_MAX_WIDTH 24
#define CONSOLE_FONT_MAX_HEIGHT 48
#define MAX_RENDER_SCALE 4

/* Animated borders used after resize and in menus. */
#define GAME_RESIZE_ANIMATION_MS 2000
#define GAME_EDGE_CHARSET "_/->"
#define GAME_EDGE_FRAME_MS 45

#define MENU_EDGE_CHARSET "|/-\\<>*+"
#define MENU_EDGE_FRAME_MS 90

#endif
