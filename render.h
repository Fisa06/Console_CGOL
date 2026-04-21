#ifndef RENDER_H
#define RENDER_H

#include "app_types.h"

/** @brief Return the number of cells along a rectangular border perimeter. */
int get_perimeter_length(short visible_width, short visible_height);

/** @brief Free any allocated data owned by a border animation. */
void free_border_animation(BorderAnimation *animation);

/** @brief Start a reusable border animation with configurable characters and speed. */
int start_border_animation(
    BorderAnimation *animation,
    short visible_width,
    short visible_height,
    const char *charset,
    DWORD frame_interval_ms,
    DWORD duration_ms,
    int loop_forever);

/** @brief Draw the current border animation over a frame buffer. */
void overlay_border_animation(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation);

/** @brief Write one text line into a frame buffer. */
void draw_text(char *frame, short frame_width, short frame_height, int x, int y, const char *text);

/** @brief Fill a rectangular region in a frame buffer. */
void fill_rect(char *frame, short frame_width, short frame_height, int x, int y, int width, int height, char fill);

/** @brief Draw a simple boxed panel using ASCII border characters. */
void draw_box(char *frame, short frame_width, short frame_height, int x, int y, int width, int height);

/** @brief Draw a centered bottom status popup over the current frame. */
void draw_action_message_overlay(char *frame, short frame_width, short frame_height, const char *message);

/** @brief Draw multiple centered lines. */
void draw_centered_lines(
    char *frame,
    short frame_width,
    short frame_height,
    const char *lines[],
    int line_count,
    int start_y);

/** @brief Render the world viewport into a character frame buffer. */
void render_world_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_cursor,
    int render_scale);

/** @brief Build the startup or chooser menu into an existing frame buffer. */
void build_menu_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation);

/** @brief Build the edit mode with a blinking cursor and optional HUD into a frame buffer. */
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

/** @brief Build the running simulation viewport into a frame buffer. */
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

/** @brief Push a full frame buffer into the Windows console. */
void present_frame(HANDLE console, const char *frame, short visible_width, short visible_height);

/** @brief Render the startup or chooser menu centered in the window. */
void render_menu_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation);

/** @brief Render the edit mode with a blinking cursor and optional HUD. */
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

/** @brief Render the running simulation viewport. */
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

/** @brief Render the dedicated help screen. */
void render_help_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    BorderAnimation *animation);

/** @brief Overlay one frame of the dripping screen transition onto a prepared frame buffer. */
void overlay_screen_transition_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const int *column_offsets,
    int step,
    const char *charset,
    int reveal_mode);

#endif
