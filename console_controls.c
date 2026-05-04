#include <stdbool.h>
#include <string.h>

#include "app_config.h"
#include "console_controls.h"

/*
 * Console-specific input and Windows API calls are isolated here so simulation
 * and rendering code do not need to know virtual-key or font API details.
 */

/** @brief Clamp one short value between the provided minimum and maximum bounds. */
static short clamp_short(short value, short minimum, short maximum) {
    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

/** @brief Clamp one integer between the provided minimum and maximum bounds. */
static int clamp_int(int value, int minimum, int maximum) {
    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

/**
 * @brief Change the classic console font size to approximate a zoom step.
 *
 * Windows console zooming is really font resizing. Width and height are changed
 * together so character cells stay reasonably proportional.
 */
static void adjust_console_zoom(HANDLE console, int delta) {
    CONSOLE_FONT_INFOEX font_info;
    short next_width;
    short next_height;

    if (console == INVALID_HANDLE_VALUE) {
        return;
    }

    memset(&font_info, 0, sizeof(font_info));
    font_info.cbSize = sizeof(font_info);

    if (!GetCurrentConsoleFontEx(console, FALSE, &font_info)) {
        return;
    }

    next_width = (short)(font_info.dwFontSize.X + delta);
    next_height = (short)(font_info.dwFontSize.Y + (delta * 2));

    next_width = clamp_short(next_width, CONSOLE_FONT_MIN_WIDTH, CONSOLE_FONT_MAX_WIDTH);
    next_height = clamp_short(next_height, CONSOLE_FONT_MIN_HEIGHT, CONSOLE_FONT_MAX_HEIGHT);

    if (next_width == font_info.dwFontSize.X && next_height == font_info.dwFontSize.Y) {
        return;
    }

    font_info.dwFontSize.X = next_width;
    font_info.dwFontSize.Y = next_height;
    SetCurrentConsoleFontEx(console, FALSE, &font_info);
}

int get_console_font_size(HANDLE console, short *font_width, short *font_height) {
    CONSOLE_FONT_INFOEX font_info;

    if (console == INVALID_HANDLE_VALUE || font_width == NULL || font_height == NULL) {
        return 0;
    }

    memset(&font_info, 0, sizeof(font_info));
    font_info.cbSize = sizeof(font_info);

    if (!GetCurrentConsoleFontEx(console, FALSE, &font_info)) {
        return 0;
    }

    *font_width = font_info.dwFontSize.X;
    *font_height = font_info.dwFontSize.Y;
    return 1;
}

int get_world_render_scale(short base_font_width, short base_font_height, short font_width, short font_height) {
    int width_ratio;
    int height_ratio;

    if (base_font_width <= 0 || base_font_height <= 0 || font_width <= 0 || font_height <= 0) {
        return 1;
    }

    width_ratio = (base_font_width + (font_width / 2)) / font_width;
    height_ratio = (base_font_height + (font_height / 2)) / font_height;

    return clamp_int(width_ratio < height_ratio ? width_ratio : height_ratio, 1, MAX_RENDER_SCALE);
}

short get_world_view_size(short visible_size, int render_scale) {
    int logical_size;

    if (render_scale < 1) {
        render_scale = 1;
    }

    logical_size = visible_size / render_scale;
    if (logical_size < 1) {
        logical_size = 1;
    }

    return (short)logical_size;
}

int get_console_size(HANDLE console, ConsoleSize *size) {
    CONSOLE_SCREEN_BUFFER_INFO info;

    if (!GetConsoleScreenBufferInfo(console, &info)) {
        return 0;
    }

    size->width = (short)(info.srWindow.Right - info.srWindow.Left + 1);
    size->height = (short)(info.srWindow.Bottom - info.srWindow.Top + 1);
    return size->width > 0 && size->height > 0;
}

void hide_cursor(HANDLE console) {
    CONSOLE_CURSOR_INFO cursor_info;

    if (GetConsoleCursorInfo(console, &cursor_info)) {
        cursor_info.bVisible = FALSE;
        SetConsoleCursorInfo(console, &cursor_info);
    }
}

void update_console_zoom_from_input(HANDLE console, DWORD *last_zoom_change_at) {
    DWORD now = GetTickCount();
    int ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;

    if (now - *last_zoom_change_at < ZOOM_CONTROL_DELAY_MS) {
        return;
    }

    if ((GetAsyncKeyState(VK_ADD) & 0x8000) ||
        (ctrl_down && (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000))) {
        adjust_console_zoom(console, 1);
        *last_zoom_change_at = now;
        return;
    }

    if ((GetAsyncKeyState(VK_SUBTRACT) & 0x8000) ||
        (ctrl_down && (GetAsyncKeyState(VK_OEM_MINUS) & 0x8000))) {
        adjust_console_zoom(console, -1);
        *last_zoom_change_at = now;
    }
}

int clamp_camera_axis(int value, int world_size, int visible_size) {
    int max_offset = world_size - visible_size;

    if (max_offset < 0) {
        max_offset = 0;
    }

    if (value < 0) {
        return 0;
    }

    if (value > max_offset) {
        return max_offset;
    }

    return value;
}

void clamp_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = clamp_camera_axis(camera->x, world->width, visible_width);
    camera->y = clamp_camera_axis(camera->y, world->height, visible_height);
}

void center_camera(Camera *camera, const World *world, short visible_width, short visible_height) {
    camera->x = (world->width - visible_width) / 2;
    camera->y = (world->height - visible_height) / 2;
    clamp_camera(camera, world, visible_width, visible_height);
}

void update_camera_from_input(Camera *camera, const World *world, short visible_width, short visible_height) {
    DWORD now = GetTickCount();
    bool moved = false;
    int step = (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? FAST_CAMERA_STEP : CAMERA_STEP;

    if (now - camera->last_move_at < CAMERA_MOVE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState(VK_LEFT) & 0x8000) {
        camera->x -= step;
        moved = true;
    }

    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) {
        camera->x += step;
        moved = true;
    }

    if (GetAsyncKeyState(VK_UP) & 0x8000) {
        camera->y -= step;
        moved = true;
    }

    if (GetAsyncKeyState(VK_DOWN) & 0x8000) {
        camera->y += step;
        moved = true;
    }

    if (moved) {
        clamp_camera(camera, world, visible_width, visible_height);
        camera->last_move_at = now;
    }
}

void reset_edit_cursor(EditCursor *cursor, const World *world) {
    cursor->x = world->width / 2;
    cursor->y = world->height / 2;
    cursor->last_move_at = GetTickCount();
    cursor->last_toggle_at = GetTickCount();
    cursor->last_blink_at = GetTickCount();
    cursor->last_pattern_select_at = GetTickCount();
    cursor->visible = 1;
    cursor->selected_pattern = 0;
}

void clamp_edit_cursor(EditCursor *cursor, const World *world) {
    if (cursor == NULL || world == NULL) {
        return;
    }

    if (world->width < 3 || world->height < 3) {
        cursor->x = 0;
        cursor->y = 0;
        return;
    }

    cursor->x = clamp_int(cursor->x, 1, world->width - 2);
    cursor->y = clamp_int(cursor->y, 1, world->height - 2);
}

void update_cursor_blink(EditCursor *cursor) {
    DWORD now = GetTickCount();

    if (now - cursor->last_blink_at >= CURSOR_BLINK_DELAY_MS) {
        cursor->visible = !cursor->visible;
        cursor->last_blink_at = now;
    }
}

void update_edit_cursor_from_input(EditCursor *cursor, const World *world) {
    DWORD now = GetTickCount();
    bool moved = false;

    if (now - cursor->last_move_at < EDIT_CURSOR_MOVE_DELAY_MS) {
        return;
    }

    if (GetAsyncKeyState('A') & 0x8000) {
        cursor->x -= 1;
        moved = true;
    }

    if (GetAsyncKeyState('D') & 0x8000) {
        cursor->x += 1;
        moved = true;
    }

    if (GetAsyncKeyState('W') & 0x8000) {
        cursor->y -= 1;
        moved = true;
    }

    if (GetAsyncKeyState('S') & 0x8000) {
        cursor->y += 1;
        moved = true;
    }

    if (moved) {
        clamp_edit_cursor(cursor, world);
        cursor->last_move_at = now;
        cursor->visible = 1;
        cursor->last_blink_at = now;
    }
}
