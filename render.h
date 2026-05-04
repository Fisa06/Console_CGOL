#ifndef RENDER_H
#define RENDER_H

#include "app_types.h"

/**
 * @brief Return the number of cells along a rectangular border perimeter.
 *
 * Used to allocate one animated character for each edge cell. Handles tiny
 * console sizes such as 1xN and Nx1 without double-counting corners.
 */
int get_perimeter_length(short visible_width, short visible_height);

/** @brief Free any allocated data owned by a border animation and deactivate it. */
void free_border_animation(BorderAnimation *animation);

/**
 * @brief Start a reusable border animation with configurable characters and speed.
 *
 * The function generates a random ring of characters from `charset`. Rendering
 * later rotates that ring around the console edge.
 *
 * @return Non-zero when the animation buffer was allocated successfully.
 */
int start_border_animation(
    BorderAnimation *animation,
    short visible_width,
    short visible_height,
    const char *charset,
    DWORD frame_interval_ms,
    DWORD duration_ms,
    int loop_forever);

/**
 * @brief Draw the current border animation over a frame buffer.
 *
 * The overlay is applied after the main frame is built, so animated edge
 * characters can temporarily cover menu/world content at the border.
 */
void overlay_border_animation(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation);

/**
 * @brief Write one text line into a frame buffer.
 *
 * Characters outside the frame are clipped. The function does not add a null
 * terminator because the frame is not a C string.
 */
void draw_text(char *frame, short frame_width, short frame_height, int x, int y, const char *text);

/** @brief Fill a clipped rectangular region in a frame buffer. */
void fill_rect(char *frame, short frame_width, short frame_height, int x, int y, int width, int height, char fill);

/** @brief Draw a simple clipped boxed panel using `|` sides and `_` edges. */
void draw_box(char *frame, short frame_width, short frame_height, int x, int y, int width, int height);

/** @brief Draw a centered bottom status popup over the current frame. */
void draw_action_message_overlay(char *frame, short frame_width, short frame_height, const char *message);

/** @brief Draw multiple centered text lines starting at one vertical position. */
void draw_centered_lines(
    char *frame,
    short frame_width,
    short frame_height,
    const char *lines[],
    int line_count,
    int start_y);

/**
 * @brief Render the world viewport into a character frame buffer.
 *
 * The camera selects the world area, `render_scale` controls how many console
 * cells one world cell occupies, and the optional edit cursor can blink over
 * the world in editor mode.
 */
void render_world_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_cursor,
    int render_scale);

/**
 * @brief Build the startup or chooser menu into an existing frame buffer.
 *
 * The menu is centered every frame, so it stays centered after console resize.
 */
void build_menu_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation);

/**
 * @brief Build the edit mode with a blinking cursor and optional overlays.
 *
 * This creates the complete frame but does not write it to the console. That
 * separation makes testing and future transition effects easier.
 */
void build_edit_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_hud,
    int show_minimap,
    const char *action_message,
    int render_scale,
    BorderAnimation *animation);

/**
 * @brief Build the running simulation viewport into a frame buffer.
 *
 * Similar to edit mode, but without the edit cursor and with running-mode HUD
 * text.
 */
void build_running_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    int show_hud,
    int show_minimap,
    const char *action_message,
    int render_scale,
    BorderAnimation *animation);

/** @brief Build the dedicated help screen into a frame buffer. */
void build_help_frame(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation);

/**
 * @brief Push a full frame buffer into the Windows console.
 *
 * The cursor is moved to the top-left and the whole prepared frame is written
 * with one Windows API call, which reduces flickering compared to many prints.
 */
void present_frame(HANDLE console, const char *frame, short visible_width, short visible_height);

/** @brief Allocate, build, present, and free one menu frame. */
void render_menu_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation);

/** @brief Allocate, build, present, and free one editor frame. */
void render_edit_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_hud,
    int show_minimap,
    const char *action_message,
    int render_scale,
    BorderAnimation *animation);

/** @brief Allocate, build, present, and free one running-simulation frame. */
void render_running_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    int show_hud,
    int show_minimap,
    const char *action_message,
    int render_scale,
    BorderAnimation *animation);

/** @brief Allocate, build, present, and free one help frame. */
void render_help_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    BorderAnimation *animation);

#endif
