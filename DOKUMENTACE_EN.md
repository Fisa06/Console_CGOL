# Conway's Game of Life in the Console

Author: Fisa06

## 1. Program Description

This project is a Windows console version of Conway's Game of Life. It renders a large two-dimensional map using ASCII characters, lets the user move a camera around the map, edit cells before starting the simulation, choose prepared patterns, and then run Conway's rules.

Besides the simulation itself, the project also works with a larger dynamically allocated world. It includes resizing based on the console window, a simple text-mode interface, and code split into custom modules.

The map is stored as a one-dimensional character array. Live cells are represented by `#`, dead cells by a space, and the fixed map border by `@`, but these characters and other settings can be changed in `app_config.h`. The border is not counted as a live cell, so it does not affect the Conway simulation.

## 2. Controls

### Main Menu

- `W/S` or arrow keys: move through the menu.
- `Enter`: confirm the selected item.
- `Start Game`: open the editor with the demo map.
- `Random Map Gen`: open the editor with a randomly generated map.
- `Maps`: choose a pre-generated map or pattern.
- `Help`: show the help screen.
- `Exit`: close the program.

### Map Editor

- `W/A/S/D`: move the blinking edit cursor.
- Arrow keys: move the camera around the map.
- `Ctrl + arrow keys`: move the camera faster.
- `Space`: place the currently selected tool or toggle one cell.
- `0`: select the default single-cell cursor.
- `1-9`, numpad, or the Czech top keyboard row: select a basic Conway structure.
- `C`: clear the map interior.
- `R`: return to the saved starting state of the current map.
- `N`: generate a new random map.
- `F`: shrink the world back to the current target size based on the window.
- `H`: show or hide the HUD panel.
- `M`: show or hide the minimap.
- `Ctrl + Plus/Minus` or numpad `+/-`: change the console font size.
- `Enter`: save the current edited map and start the simulation.
- `Esc`: return to the main menu.

### Running Simulation

- Arrow keys: move the camera.
- `Ctrl + arrow keys`: move the camera faster.
- `Q/E`: speed up or slow down the simulation.
- `P`: pause or resume the simulation.
- `R`: reset to the state saved when the current simulation started.
- `N`: generate a new random map.
- `F`: shrink the world back to the current target size based on the window.
- `H`: show or hide the HUD panel.
- `M`: show or hide the minimap.
- `Esc`: pause and return to the editor.

## 3. Solution Overview

The program has three main modes: menu, editor, and running simulation. The main loop in `main.c` continuously reads the console size, key states, and current time. Depending on the active state, it calls the matching menu, editor, or simulation handler.

Rendering is done through a character frame buffer. First, the whole screen is prepared in memory as an array of characters. Then the complete frame is written to the console at once through the Windows API. This reduces flickering and avoids printing every character separately with `printf`.

The world stored in memory is larger than the visible console area. The camera determines which part of the world is currently drawn into the window. When the window size changes, the world grows if needed and the old contents are shifted so they stay roughly centered. Newly created map areas are filled with dead cells.

When the world is shrunk with the `F` key, the program first creates new copies of both the live map and the saved map. Only after both allocations succeed does it discard the old buffers and switch to the new ones. This prevents a broken state where only one of the two maps was resized.

### Program Data Flow

A simplified pass through the main loop looks like this:

1. The program reads the current console size and, if available, the current font size.
2. From the window size and zoom level, it calculates how many world cells should be logically visible.
3. If needed, it grows the live world and the saved starting map.
4. According to the current application state, it handles the menu, editor, or running simulation.
5. The rendering functions prepare a frame buffer in memory.
6. The finished frame buffer is written to the console at once.
7. The loop sleeps briefly so the program does not waste CPU time.

This separation keeps the code easier to follow. Input, simulation, and rendering are not mixed together. For example, changing camera movement does not require touching Conway's rules, and changing the HUD or minimap does not require changing the world data structure.

## 4. Conway Rules

The simulation uses the classic Conway's Game of Life rules:

- A live cell with fewer than two live neighbors dies.
- A live cell with two or three live neighbors survives.
- A live cell with more than three live neighbors dies.
- A dead cell with exactly three live neighbors becomes alive.

Each generation is calculated into a new helper buffer. The program does not overwrite cells directly in the current generation, because doing so would affect neighbor calculations for cells that have not been processed yet.

## 5. Source File Structure

- `main.c`: main program loop, screen switching, world initialization, and high-level behavior.
- `app_config.h`: configurable macros such as timing, world size, cell characters, HUD, and minimap settings.
- `app_types.h`: shared data types such as `World`, `Camera`, `Simulation`, `EditCursor`, and the application state.
- `world.c` / `world.h`: allocation, copying, growing and shrinking the map, cell operations, and pre-generated patterns.
- `simulation.c` / `simulation.h`: Conway rules, simulation speed, map reset, random map, pause, and editor actions.
- `console_controls.c` / `console_controls.h`: Windows console handling, window size, font zoom, camera, and edit cursor.
- `render.c` / `render.h`: frame buffer preparation, map drawing, menu, HUD panels, minimap, and animated border.
- `tests/test_world.c`: a simple automated test for safe world shrinking.

## 6. Important Functions

### World Management

`create_world()` creates the main map data structure. Based on the requested width and height, it allocates an array of `width * height` characters, fills it with dead cells, and calls `apply_world_border()` so the whole map has a visible border. The function returns success or failure because memory allocation can fail.

`free_world()` is the safe opposite of allocation. It frees the `cells` buffer, sets the pointer to `NULL`, and resets dimensions to zero. This makes it clear that the structure no longer owns memory and helps prevent accidental double-free bugs.

`apply_world_border()` overwrites the outer rows and columns of the map with `@`. This function is called after clearing, resizing, shrinking, and calculating a generation. The border is only a visual helper, and Conway's rules skip it.

`copy_world_interior()` copies only the inner part of the map, meaning the area without the border. This is important for reset and saved starting states, because the border is always rebuilt separately. The function first clears the destination map, then copies the overlapping interior area, and finally restores the border.

`ensure_world_capacity_with_offset()` handles growing the world when the window or zoom level requires more space. It calculates the target size using `WORLD_SCALE_FACTOR`, allocates a new buffer, copies the old contents into the center, and fills the rest with dead cells. Through `offset_x` and `offset_y`, it returns how far the old content moved so the camera and cursor can stay on the same map area.

`create_shrunk_world_copy()` performs the opposite operation for the `F` key. It does not immediately replace the original map. Instead, it creates a new shrunken copy around the current camera center. This allows the program to safely prepare both the live map and the saved starting map before switching to them.

### Editing and Pre-Generated Maps

`stamp_pattern()` places an ASCII structure into the map. The `#` character means a live cell, while other characters are treated as spacing and do not overwrite anything. This allows patterns to be placed onto an existing map.

`stamp_edit_pattern()` is a higher-level layer above `stamp_pattern()`. If pattern `0` is selected, it toggles one cell like a classic cursor. If pattern `1-9` is selected, it places the matching structure, such as a block, blinker, or glider.

`seed_map()` is the common entry point used by the menu. The menu does not need to know individual seeding functions; it only passes a `MapSeedType` value. The function then uses a `switch` to call the demo map, random map, or a specific Life Lexicon pattern.

### Simulation

`count_live_neighbors()` checks the 3x3 area around one cell and counts only neighbors with the `#` character. Because the map border uses `@`, it is not counted as a live cell and does not distort results near the edges.

`step_simulation()` calculates one generation. It does not write the result directly into the old map, because that would influence cells that have not yet been processed. Instead, it creates a new helper array, stores the result according to Conway's rules, frees the old array, and makes the world point to the new generation.

`try_step_simulation()` controls simulation timing. It compares the current time with `last_step_at` and `step_delay_ms`. If the configured delay has not elapsed yet, it does nothing. If enough time has passed, it calls `step_simulation()`.

`update_speed_from_input()` handles the `Q` and `E` keys. It changes the delay between generations, but clamps it between `MIN_SIMULATION_DELAY_MS` and `MAX_SIMULATION_DELAY_MS` so the simulation is neither too fast nor unnecessarily slow.

### Controls and Application State

`update_camera_from_input()` moves the camera around the map using arrow keys. The camera does not change the map contents; it only decides which part of the map is visible. Holding Ctrl uses the faster `FAST_CAMERA_STEP`.

`update_edit_cursor_from_input()` moves the edit cursor using `W/A/S/D`. After every movement, the cursor is clamped with `clamp_edit_cursor()` so it stays inside the map and does not overwrite the border.

`run_main_menu()`, `run_pregen_menu()`, `run_edit_mode()`, and `run_running_mode()` are the main state functions in `main.c`. Each function represents one program screen. It handles input, optionally changes `AppState`, and calls the rendering function for that screen.

### Rendering

`render_world_frame()` converts the part of the world visible through the camera into the frame buffer. It respects `render_scale`, so one logical world cell can occupy multiple console characters when zoomed. In editor mode, it also draws the blinking cursor.

`build_edit_frame()`, `build_running_frame()`, and `build_menu_frame()` prepare the complete screen inside an existing buffer. These functions do not send anything to the console; they only compose the frame in memory.

`present_frame()` is the final rendering step. It moves the console cursor to the beginning of the window and writes the whole character buffer at once using the Windows API. This method is smoother than printing individual characters with `printf`.

`draw_action_message_overlay()`, `draw_minimap_overlay()`, and the HUD panel functions draw overlay elements above the map. They first fill a rectangle with spaces so map cells do not show through, then draw text and a border.

## 7. Dynamic Memory Allocation

The project uses dynamic memory allocation mainly for the world map and helper buffers. The `World` structure contains a `cells` pointer, which points to an allocated array of `width * height` characters. When calculating the next generation, the program creates a new `next_cells` array where the result is stored. After the calculation is complete, the old array is freed and the map starts pointing to the new one.

Dynamic allocation is also used for the border animation buffer and temporary map copies during world shrinking. All of these buffers are released when the program exits so unnecessary memory leaks are avoided.

## 8. Building and Testing

The project is built with CMake. In CLion, it is enough to open the project and run the `Console_CGOL` target. For a manual build, use:

```powershell
cmake --build cmake-build-debug
```

The project also includes a simple test target, `Console_CGOL_tests`, which verifies world copying and shrinking:

```powershell
cmake --build cmake-build-debug
.\cmake-build-debug\Console_CGOL_tests.exe
```

## 9. Sources Used

Pre-generated patterns such as pulsar, pentadecathlon, acorn, R-pentomino, and Gosper glider gun are based on `playgameoflife.com/lexicon`, which publishes Stephen A. Silver's Life Lexicon under the CC BY-SA 3.0 license.
