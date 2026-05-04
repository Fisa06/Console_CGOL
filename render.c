#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "render.h"
#include "world.h"

/*
 * Rendering is a two-step process: build a full character frame in memory, then
 * present that frame to the console in one write. This reduces visible flicker.
 */

int get_perimeter_length(short visible_width, short visible_height) {
    if (visible_width <= 0 || visible_height <= 0) {
        return 0;
    }

    if (visible_width == 1 && visible_height == 1) {
        return 1;
    }

    if (visible_width == 1) {
        return visible_height;
    }

    if (visible_height == 1) {
        return visible_width;
    }

    return (visible_width * 2) + ((visible_height - 2) * 2);
}

void free_border_animation(BorderAnimation *animation) {
    free(animation->ring_chars);
    animation->ring_chars = NULL;
    animation->perimeter_length = 0;
    animation->active = 0;
}

int start_border_animation(
    BorderAnimation *animation,
    short visible_width,
    short visible_height,
    const char *charset,
    DWORD frame_interval_ms,
    DWORD duration_ms,
    int loop_forever) {
    int perimeter_length = get_perimeter_length(visible_width, visible_height);
    size_t charset_length;

    free_border_animation(animation);
    if (perimeter_length <= 0 || charset == NULL || charset[0] == '\0') {
        return 0;
    }

    animation->ring_chars = (char *)malloc((size_t)perimeter_length);
    if (animation->ring_chars == NULL) {
        return 0;
    }

    charset_length = strlen(charset);
    for (int i = 0; i < perimeter_length; ++i) {
        animation->ring_chars[i] = charset[rand() % charset_length];
    }

    animation->perimeter_length = perimeter_length;
    animation->started_at = GetTickCount();
    animation->duration_ms = duration_ms;
    animation->frame_interval_ms = frame_interval_ms;
    animation->active = 1;
    animation->loop_forever = loop_forever;
    animation->charset = charset;
    return 1;
}

/** @brief Write one character into the frame buffer at a logical border index. */
static void write_edge_cell(char *frame, short visible_width, short visible_height, int index, char value) {
    int x = 0;
    int y = 0;

    if (visible_width == 1 && visible_height == 1) {
        frame[0] = value;
        return;
    }

    if (visible_height == 1) {
        frame[index] = value;
        return;
    }

    if (visible_width == 1) {
        frame[index * visible_width] = value;
        return;
    }

    if (index < visible_width) {
        x = index;
        y = 0;
    } else if (index < visible_width + visible_height - 2) {
        x = visible_width - 1;
        y = index - visible_width + 1;
    } else if (index < (visible_width * 2) + visible_height - 2) {
        x = visible_width - 1 - (index - (visible_width + visible_height - 2));
        y = visible_height - 1;
    } else {
        x = 0;
        y = visible_height - 2 - (index - ((visible_width * 2) + visible_height - 2));
    }

    frame[y * visible_width + x] = value;
}

void overlay_border_animation(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation) {
    DWORD elapsed_ms;
    int offset;

    if (!animation->active || animation->ring_chars == NULL || animation->perimeter_length <= 0) {
        return;
    }

    elapsed_ms = GetTickCount() - animation->started_at;
    if (!animation->loop_forever && elapsed_ms >= animation->duration_ms) {
        free_border_animation(animation);
        return;
    }

    /* Rotating the source index makes the static ring look like it is moving. */
    offset = (int)((elapsed_ms / animation->frame_interval_ms) % (DWORD)animation->perimeter_length);
    for (int i = 0; i < animation->perimeter_length; ++i) {
        int source_index = (i + offset) % animation->perimeter_length;
        write_edge_cell(frame, visible_width, visible_height, i, animation->ring_chars[source_index]);
    }
}

void draw_text(char *frame, short frame_width, short frame_height, int x, int y, const char *text) {
    int length;

    if (text == NULL || y < 0 || y >= frame_height) {
        return;
    }

    length = (int)strlen(text);
    for (int i = 0; i < length; ++i) {
        int draw_x = x + i;

        if (draw_x >= 0 && draw_x < frame_width) {
            frame[y * frame_width + draw_x] = text[i];
        }
    }
}

void fill_rect(char *frame, short frame_width, short frame_height, int x, int y, int width, int height, char fill) {
    for (int row = 0; row < height; ++row) {
        int draw_y = y + row;

        if (draw_y < 0 || draw_y >= frame_height) {
            continue;
        }

        for (int col = 0; col < width; ++col) {
            int draw_x = x + col;

            if (draw_x < 0 || draw_x >= frame_width) {
                continue;
            }

            frame[draw_y * frame_width + draw_x] = fill;
        }
    }
}

void draw_box(char *frame, short frame_width, short frame_height, int x, int y, int width, int height) {
    if (width < 2 || height < 2) {
        return;
    }

    for (int col = 0; col < width; ++col) {
        int top_x = x + col;
        int bottom_x = x + col;
        int top_y = y - 1;

        if (top_x >= 0 && top_x < frame_width && top_y >= 0 && top_y < frame_height) {
            frame[top_y * frame_width + top_x] = '_';
        }
        if (bottom_x >= 0 && bottom_x < frame_width && y + height - 1 >= 0 && y + height - 1 < frame_height) {
            frame[(y + height - 1) * frame_width + bottom_x] = '_';
        }
    }

    for (int row = 0; row < height; ++row) {
        int draw_y = y + row;

        if (draw_y < 0 || draw_y >= frame_height) {
            continue;
        }

        if (x >= 0 && x < frame_width) {
            frame[draw_y * frame_width + x] = '|';
        }
        if (x + width - 1 >= 0 && x + width - 1 < frame_width) {
            frame[draw_y * frame_width + (x + width - 1)] = '|';
        }
    }
}

/** @brief Return the longest visible text width in a panel title and body. */
static int get_panel_content_width(const char *title, const char *const lines[], int line_count) {
    int max_width = title == NULL ? 0 : (int)strlen(title);

    for (int i = 0; i < line_count; ++i) {
        int line_width = lines[i] == NULL ? 0 : (int)strlen(lines[i]);

        if (line_width > max_width) {
            max_width = line_width;
        }
    }

    return max_width;
}

/** @brief Draw a filled HUD-style panel sized from its title and text lines. */
static void draw_text_panel(
    char *frame,
    short frame_width,
    short frame_height,
    int x,
    int y,
    const char *title,
    const char *const lines[],
    int line_count) {
    int panel_width;
    int panel_height;

    if (frame == NULL || lines == NULL || line_count < 0) {
        return;
    }

    panel_width = get_panel_content_width(title, lines, line_count) + 4;
    panel_height = line_count + 4;

    if (panel_width > frame_width) {
        panel_width = frame_width;
    }
    if (panel_width < 2) {
        return;
    }

    fill_rect(frame, frame_width, frame_height, x, y, panel_width, panel_height, ' ');
    draw_box(frame, frame_width, frame_height, x, y, panel_width, panel_height);

    if (title != NULL) {
        draw_text(frame, frame_width, frame_height, x + 2, y + 1, title);
    }

    for (int i = 0; i < line_count; ++i) {
        draw_text(frame, frame_width, frame_height, x + 2, y + 3 + i, lines[i]);
    }
}

void draw_action_message_overlay(char *frame, short frame_width, short frame_height, const char *message) {
    int message_width;
    int panel_width;
    int panel_height = 4;
    int panel_x;
    int panel_y;

    if (frame == NULL || message == NULL || message[0] == '\0') {
        return;
    }

    message_width = (int)strlen(message);
    panel_width = message_width + 4;
    panel_x = (frame_width - panel_width) / 2;
    panel_y = frame_height - panel_height - 1;

    if (panel_x < 0) {
        panel_x = 0;
    }
    if (panel_y < 1) {
        panel_y = 1;
    }
    if (panel_width > frame_width) {
        panel_width = frame_width;
    }

    fill_rect(frame, frame_width, frame_height, panel_x, panel_y, panel_width, panel_height, ' ');
    draw_box(frame, frame_width, frame_height, panel_x, panel_y, panel_width, panel_height);
    draw_text(frame, frame_width, frame_height, panel_x + 2, panel_y + 1, message);
}

void draw_centered_lines(
    char *frame,
    short frame_width,
    short frame_height,
    const char *lines[],
    int line_count,
    int start_y) {
    for (int i = 0; i < line_count; ++i) {
        int line_length = (int)strlen(lines[i]);
        int line_x = (frame_width - line_length) / 2;

        draw_text(frame, frame_width, frame_height, line_x, start_y + i, lines[i]);
    }
}

/** @brief Draw a scale-independent minimap panel using normalized world and camera coordinates. */
static void draw_minimap_overlay(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    int render_scale) {
    int panel_width = MINIMAP_WIDTH + 2;
    int panel_height = MINIMAP_HEIGHT + 3;
    int panel_x = 0;
    int panel_y = visible_height - panel_height;

    if (frame == NULL || world == NULL || camera == NULL || panel_y < 1) {
        return;
    }

    fill_rect(frame, visible_width, visible_height, panel_x, panel_y, panel_width, panel_height, ' ');
    draw_box(frame, visible_width, visible_height, panel_x, panel_y, panel_width, panel_height);
    draw_text(frame, visible_width, visible_height, panel_x + 2, panel_y + 1, "MINIMAP");

    for (int map_y = 0; map_y < MINIMAP_HEIGHT; ++map_y) {
        int start_y = (map_y * world->height) / MINIMAP_HEIGHT;
        int end_y = ((map_y + 1) * world->height) / MINIMAP_HEIGHT;

        if (end_y <= start_y) {
            end_y = start_y + 1;
        }

        for (int map_x = 0; map_x < MINIMAP_WIDTH; ++map_x) {
            int start_x = (map_x * world->width) / MINIMAP_WIDTH;
            int end_x = ((map_x + 1) * world->width) / MINIMAP_WIDTH;
            int live_count = 0;
            int sample_count = 0;
            char sample = ' ';

            if (end_x <= start_x) {
                end_x = start_x + 1;
            }

            for (int world_y = start_y; world_y < end_y && world_y < world->height; ++world_y) {
                for (int world_x = start_x; world_x < end_x && world_x < world->width; ++world_x) {
                    char cell = world->cells[world_y * world->width + world_x];

                    if (cell == BORDER_CELL) {
                        sample = BORDER_CELL;
                    } else if (cell == LIVE_CELL) {
                        live_count += 1;
                    }
                    sample_count += 1;
                }
            }

            if (sample != BORDER_CELL && live_count > 0) {
                sample = (live_count * 2 >= sample_count) ? LIVE_CELL : '+';
            } else if (sample != BORDER_CELL) {
                sample = DEAD_CELL;
            }

            frame[(panel_y + 2 + map_y) * visible_width + (panel_x + 1 + map_x)] = sample;
        }
    }

    {
        int view_x = (camera->x * MINIMAP_WIDTH) / world->width;
        int view_y = (camera->y * MINIMAP_HEIGHT) / world->height;
        int logical_view_width = visible_width / render_scale;
        int logical_view_height = visible_height / render_scale;
        int view_w = (logical_view_width * MINIMAP_WIDTH) / world->width;
        int view_h = (logical_view_height * MINIMAP_HEIGHT) / world->height;

        if (view_w < 1) {
            view_w = 1;
        }
        if (view_h < 1) {
            view_h = 1;
        }
        if (view_x < 0) {
            view_x = 0;
        }
        if (view_y < 0) {
            view_y = 0;
        }
        if (view_x + view_w > MINIMAP_WIDTH) {
            view_w = MINIMAP_WIDTH - view_x;
        }
        if (view_y + view_h > MINIMAP_HEIGHT) {
            view_h = MINIMAP_HEIGHT - view_y;
        }

        for (int x = 0; x < view_w; ++x) {
            frame[(panel_y + 2 + view_y) * visible_width + (panel_x + 1 + view_x + x)] = 'X';
            frame[(panel_y + 2 + view_y + view_h - 1) * visible_width + (panel_x + 1 + view_x + x)] = 'X';
        }

        for (int y = 0; y < view_h; ++y) {
            frame[(panel_y + 2 + view_y + y) * visible_width + (panel_x + 1 + view_x)] = 'X';
            frame[(panel_y + 2 + view_y + y) * visible_width + (panel_x + 1 + view_x + view_w - 1)] = 'X';
        }
    }
}

void render_world_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const World *world,
    const Camera *camera,
    const EditCursor *cursor,
    int show_cursor,
    int render_scale) {
    if (render_scale < 1) {
        render_scale = 1;
    }

    /*
     * render_scale maps one world cell onto an N by N block of console cells.
     * This keeps camera math in world coordinates while zoom changes the view.
     */
    for (short y = 0; y < visible_height; ++y) {
        int world_y = camera->y + (y / render_scale);

        if (world_y >= world->height) {
            world_y = world->height - 1;
        }

        for (short x = 0; x < visible_width; ++x) {
            int world_x = camera->x + (x / render_scale);

            if (world_x >= world->width) {
                world_x = world->width - 1;
            }

            frame[y * visible_width + x] = world->cells[world_y * world->width + world_x];
        }
    }

    if (show_cursor && cursor != NULL && cursor->visible) {
        const PatternDef *pattern = get_edit_pattern(cursor->selected_pattern);

        if (pattern->height <= 0) {
            int cursor_screen_x = (cursor->x - camera->x) * render_scale;
            int cursor_screen_y = (cursor->y - camera->y) * render_scale;

            for (int block_y = 0; block_y < render_scale; ++block_y) {
                for (int block_x = 0; block_x < render_scale; ++block_x) {
                    int draw_x = cursor_screen_x + block_x;
                    int draw_y = cursor_screen_y + block_y;

                    if (draw_x >= 0 && draw_x < visible_width &&
                        draw_y >= 0 && draw_y < visible_height) {
                        frame[draw_y * visible_width + draw_x] = CURSOR_ON_CHAR;
                    }
                }
            }
        } else {
            for (int pattern_y = 0; pattern_y < pattern->height; ++pattern_y) {
                int pattern_width = (int)strlen(pattern->rows[pattern_y]);

                for (int pattern_x = 0; pattern_x < pattern_width; ++pattern_x) {
                    int screen_x;
                    int screen_y;

                    if (pattern->rows[pattern_y][pattern_x] != '#') {
                        continue;
                    }

                    screen_x = (cursor->x + pattern_x - camera->x) * render_scale;
                    screen_y = (cursor->y + pattern_y - camera->y) * render_scale;

                    for (int block_y = 0; block_y < render_scale; ++block_y) {
                        for (int block_x = 0; block_x < render_scale; ++block_x) {
                            int draw_x = screen_x + block_x;
                            int draw_y = screen_y + block_y;

                            if (draw_x >= 0 && draw_x < visible_width &&
                                draw_y >= 0 && draw_y < visible_height) {
                                frame[draw_y * visible_width + draw_x] = CURSOR_ON_CHAR;
                            }
                        }
                    }
                }
            }
        }
    }
}

void present_frame(HANDLE console, const char *frame, short visible_width, short visible_height) {
    COORD origin = {0, 0};
    DWORD written = 0;
    int frame_cells = visible_width * visible_height;

    SetConsoleCursorPosition(console, origin);
    WriteConsoleOutputCharacterA(console, frame, (DWORD)frame_cells, origin, &written);
}

void build_menu_frame(
    char *frame,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation) {
    static const char *title_art[] = {
        "  ____    _    __  __ _____    ___  _____   _     ___ _____ _____ ",
        " / ___|  / \\  |  \\/  | ____|  / _ \\|  ___| | |   |_ _|  ___| ____|",
        "| |  _  / _ \\ | |\\/| |  _|   | | | | |_    | |    | || |_  |  _|  ",
        "| |_| |/ ___ \\| |  | | |___  | |_| |  _|   | |___ | ||  _| | |___ ",
        " \\____/_/   \\_\\_|  |_|_____|  \\___/|_|     |_____|___|_|   |_____|"
    };
    int art_count = (int)(sizeof(title_art) / sizeof(title_art[0]));
    int block_height = art_count + option_count + 8;
    int top_y = (visible_height - block_height) / 2;

    if (frame == NULL) {
        return;
    }

    memset(frame, ' ', (size_t)(visible_width * visible_height));

    draw_centered_lines(frame, visible_width, visible_height, title_art, art_count, top_y);
    draw_text(frame, visible_width, visible_height, (visible_width - 14) / 2, top_y + art_count + 1, "Author: Fisa06");
    draw_text(frame, visible_width, visible_height, (visible_width - (int)strlen(menu_title)) / 2, top_y + art_count + 4, menu_title);

    for (int i = 0; i < option_count; ++i) {
        char line[128];
        int line_y = top_y + art_count + 6 + i;

        snprintf(line, sizeof(line), "%s %s %s", i == selected_index ? ">" : " ", options[i], i == selected_index ? "<" : " ");
        draw_text(frame, visible_width, visible_height, (visible_width - (int)strlen(line)) / 2, line_y, line);
    }

    overlay_border_animation(frame, visible_width, visible_height, animation);
}

void render_menu_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    const char *menu_title,
    const char *options[],
    int option_count,
    int selected_index,
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    build_menu_frame(frame, visible_width, visible_height, menu_title, options, option_count, selected_index, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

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
    BorderAnimation *animation) {
    if (frame == NULL) {
        return;
    }

    render_world_frame(frame, visible_width, visible_height, world, camera, cursor, 1, render_scale);

    if (show_hud) {
        char tool_line[64];
        const char *hud_lines[] = {
            "WASD   : Move cursor",
            "Arrows : Move camera",
            "Space  : Place tool",
            "C      : Clear map",
            "Ctrl+Ar: Fast camera",
            "H      : Toggle HUD",
            "M      : Toggle map",
            "Ctrl+/-: Zoom text",
            "F      : Shrink world",
            "Enter  : Start sim",
            "Esc    : Main menu",
            "",
            tool_line
        };

        snprintf(tool_line, sizeof(tool_line), "Tool   : %s", get_edit_pattern(cursor->selected_pattern)->name);
        draw_text_panel(
            frame,
            visible_width,
            visible_height,
            0,
            1,
            "EDIT HUD",
            hud_lines,
            (int)(sizeof(hud_lines) / sizeof(hud_lines[0])));
    }

    if (show_minimap) {
        draw_minimap_overlay(frame, visible_width, visible_height, world, camera, render_scale);
    }

    draw_action_message_overlay(frame, visible_width, visible_height, action_message);

    overlay_border_animation(frame, visible_width, visible_height, animation);
}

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
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    build_edit_frame(
        frame,
        visible_width,
        visible_height,
        world,
        camera,
        cursor,
        show_hud,
        show_minimap,
        action_message,
        render_scale,
        animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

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
    BorderAnimation *animation) {
    if (frame == NULL) {
        return;
    }

    render_world_frame(frame, visible_width, visible_height, world, camera, NULL, 0, render_scale);

    if (show_hud) {
        const char *hud_lines[] = {
            "Arrows : Move camera",
            "Q / E  : Speed up/down",
            "P      : Pause toggle",
            "R      : Reset map",
            "N      : New random",
            "Ctrl+Ar: Fast camera",
            "M      : Toggle map",
            "H      : Toggle HUD",
            "Ctrl+/-: Zoom text",
            "F      : Shrink world",
            "Esc    : Back to edit"
        };

        draw_text_panel(
            frame,
            visible_width,
            visible_height,
            0,
            1,
            "RUN HUD",
            hud_lines,
            (int)(sizeof(hud_lines) / sizeof(hud_lines[0])));
    }

    if (show_minimap) {
        draw_minimap_overlay(frame, visible_width, visible_height, world, camera, render_scale);
    }
    draw_action_message_overlay(frame, visible_width, visible_height, action_message);
    overlay_border_animation(frame, visible_width, visible_height, animation);
}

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
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    build_running_frame(
        frame,
        visible_width,
        visible_height,
        world,
        camera,
        show_hud,
        show_minimap,
        action_message,
        render_scale,
        animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}

void build_help_frame(
    char *frame,
    short visible_width,
    short visible_height,
    BorderAnimation *animation) {
    static const char *help_lines[] = {
        "MAIN MENU",
        "W / S or Arrow Keys : Move through menu items",
        "Enter               : Open selected item",
        "",
        "EDITOR",
        "W A S D             : Move blinking edit cursor",
        "Arrow Keys          : Move the camera around the map",
        "Ctrl + Arrow Keys   : Move the camera faster",
        "Space               : Place selected tool or toggle current cell",
        "0 / Num0 / CZ 'e'   : Select default single-cell cursor",
        "1-9 / Numpad / CZ row: Select Conway structure brush",
        "C                   : Clear the editable map area",
        "H                   : Show or hide the editor HUD",
        "M                   : Show or hide the minimap",
        "Ctrl + Plus/Minus   : Zoom console text in or out",
        "F                   : Shrink world back to current target size",
        "Enter               : Save current edit state and start the simulation",
        "Esc                 : Return to the main menu",
        "",
        "RUNNING SIMULATION",
        "Arrow Keys          : Move the camera",
        "Ctrl + Arrow Keys   : Move the camera faster",
        "Q / E               : Speed up / slow down simulation",
        "P                   : Pause or resume simulation",
        "M                   : Show or hide the minimap",
        "H                   : Show or hide the running HUD",
        "Ctrl + Plus/Minus   : Zoom console text in or out",
        "F                   : Shrink world back to current target size",
        "R                   : Reset to saved start state of current run",
        "N                   : Generate a new random map",
        "Esc                 : Pause and jump back to the editor",
        "",
        "Press Esc or Enter to go back"
    };
    int line_count = (int)(sizeof(help_lines) / sizeof(help_lines[0]));
    int start_y = 3;

    if (frame == NULL) {
        return;
    }

    memset(frame, ' ', (size_t)(visible_width * visible_height));

    for (int i = 0; i < line_count; ++i) {
        draw_text(frame, visible_width, visible_height, 4, start_y + i, help_lines[i]);
    }

    overlay_border_animation(frame, visible_width, visible_height, animation);
}

void render_help_screen(
    HANDLE console,
    short visible_width,
    short visible_height,
    BorderAnimation *animation) {
    char *frame;
    int frame_cells = visible_width * visible_height;

    frame = (char *)malloc((size_t)frame_cells);
    if (frame == NULL) {
        return;
    }

    build_help_frame(frame, visible_width, visible_height, animation);
    present_frame(console, frame, visible_width, visible_height);
    free(frame);
}
