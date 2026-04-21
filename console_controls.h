#ifndef CONSOLE_CONTROLS_H
#define CONSOLE_CONTROLS_H

#include "app_types.h"

/** @brief Query the current visible console size through the Windows API. */
int get_console_size(HANDLE console, ConsoleSize *size);

/** @brief Hide the blinking terminal cursor for a cleaner full-screen look. */
void hide_cursor(HANDLE console);

/** @brief Try to zoom the classic console font in or out using Ctrl+Plus/Minus or numpad +/- . */
void update_console_zoom_from_input(HANDLE console, DWORD *last_zoom_change_at);

/** @brief Read the current classic console font cell size when available. */
int get_console_font_size(HANDLE console, short *font_width, short *font_height);

/** @brief Convert the current console font size into an integer world render scale. */
int get_world_render_scale(short base_font_width, short base_font_height, short font_width, short font_height);

/** @brief Convert visible character width into visible world-cell width for the current render scale. */
short get_world_view_size(short visible_size, int render_scale);

/** @brief Clamp one camera axis so the viewport never leaves the world. */
int clamp_camera_axis(int value, int world_size, int visible_size);

/** @brief Clamp the full camera coordinates against the world bounds. */
void clamp_camera(Camera *camera, const World *world, short visible_width, short visible_height);

/** @brief Recenter the viewport on the middle of the world. */
void center_camera(Camera *camera, const World *world, short visible_width, short visible_height);

/** @brief Move the camera using WASD while keeping it in bounds. */
void update_camera_from_input(Camera *camera, const World *world, short visible_width, short visible_height);

/** @brief Reset the edit cursor to the center of the world. */
void reset_edit_cursor(EditCursor *cursor, const World *world);

/** @brief Update the blinking state of the edit cursor. */
void update_cursor_blink(EditCursor *cursor);

/** @brief Move the edit cursor using arrow keys. */
void update_edit_cursor_from_input(EditCursor *cursor, const World *world);

#endif
