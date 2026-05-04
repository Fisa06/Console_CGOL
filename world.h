#ifndef WORLD_H
#define WORLD_H

#include "app_types.h"

#define EDIT_PATTERN_COUNT 10

/**
 * @brief Return the edit-mode brush pattern for a selection index.
 *
 * @param pattern_index Number selected by the user; invalid values fall back to
 * the single-cell cursor tool.
 * @return Pointer to a static pattern definition owned by the world module.
 */
const PatternDef *get_edit_pattern(int pattern_index);

/**
 * @brief Return how many selectable pre-generated maps are available.
 *
 * @return Number of entries in the map chooser, excluding the extra "Back"
 * option added by the menu code.
 */
int get_pregen_map_option_count(void);

/**
 * @brief Return the display name for one pre-generated map option.
 *
 * @param option_index Index inside the pre-generated map list.
 * @return Human-readable menu label, or "Unknown" for an invalid index.
 */
const char *get_pregen_map_option_name(int option_index);

/**
 * @brief Return the seed type for one pre-generated map option.
 *
 * @param option_index Index inside the pre-generated map list.
 * @return Matching seed enum; invalid indices fall back to the demo map.
 */
MapSeedType get_pregen_map_option_seed(int option_index);

/**
 * @brief Rebuild the non-simulated outer border of the world.
 *
 * The border is drawn with `BORDER_CELL` and is applied after operations that
 * clear, resize, shrink, or simulate the world. Conway logic skips this border.
 *
 * @param world World whose outer cells should become border cells.
 */
void apply_world_border(World *world);

/**
 * @brief Fill the whole allocated world buffer with one character.
 *
 * This writes every cell, including the border. Call `apply_world_border()`
 * afterwards when the map should be playable again.
 *
 * @param world Target world.
 * @param fill Character to write to every cell.
 */
void clear_world(World *world, char fill);

/**
 * @brief Safely set one cell when the coordinates are inside the world.
 *
 * Out-of-range coordinates are ignored. This helper is used by pattern stamping
 * so patterns can be placed near borders without crashing.
 *
 * @param world Target world.
 * @param x Horizontal cell coordinate.
 * @param y Vertical cell coordinate.
 * @param value Character to store.
 */
void set_cell(World *world, int x, int y, char value);

/**
 * @brief Toggle one interior cell between `LIVE_CELL` and `DEAD_CELL`.
 *
 * Border cells are intentionally ignored so the editor cannot erase the visible
 * map outline.
 */
void toggle_edit_cell(World *world, int x, int y);

/**
 * @brief Copy only the playable interior from one world to another.
 *
 * The destination is cleared first, then the overlapping interior area is
 * copied. The destination border is rebuilt afterwards.
 */
void copy_world_interior(World *destination, const World *source);

/**
 * @brief Allocate and initialize a world buffer.
 *
 * The new cells are filled with dead cells and the border is applied.
 *
 * @return Non-zero on success, zero when allocation fails.
 */
int create_world(World *world, int width, int height);

/**
 * @brief Release a world buffer and reset the structure to an empty state.
 *
 * Safe to call with a partially initialized world or a world whose `cells`
 * pointer is already `NULL`.
 */
void free_world(World *world);

/**
 * @brief Grow the world when the visible viewport needs more backing cells.
 *
 * The old interior is copied into the center of the new larger buffer, new
 * areas are dead cells, and the border is rebuilt. The optional offsets tell
 * camera/cursor code how far the old content moved.
 *
 * @return Non-zero on success, zero on allocation failure.
 */
int ensure_world_capacity_with_offset(World *world, int visible_width, int visible_height, int *offset_x, int *offset_y);

/**
 * @brief Create a shrunken copy around a focused world coordinate.
 *
 * The source world is not modified. The destination takes ownership of a new
 * buffer sized from the current viewport and `WORLD_SCALE_FACTOR`. Offsets
 * describe how camera/cursor coordinates should be adjusted after replacing
 * the old world with this copy.
 *
 * @return Non-zero on success, zero on invalid input or allocation failure.
 */
int create_shrunk_world_copy(
    const World *source,
    World *destination,
    int visible_width,
    int visible_height,
    int focus_x,
    int focus_y,
    int *offset_x,
    int *offset_y);

/**
 * @brief Resize one world buffer to exactly match another world's dimensions.
 *
 * This only changes allocation and dimensions; it does not copy cell contents.
 * Call `copy_world_interior()` after this when content should be restored.
 */
int resize_world_to_match(World *destination, const World *source);

/**
 * @brief Stamp an ASCII pattern into the world.
 *
 * `#` characters become live cells. Other characters are treated as transparent
 * spacing, which lets patterns keep their shape without clearing old cells.
 */
void stamp_pattern(World *world, int origin_x, int origin_y, const char *const pattern[], int pattern_height);

/**
 * @brief Stamp the currently selected editor brush into the world.
 *
 * Pattern zero is special: it toggles one cell. Other patterns are stamped from
 * the static edit-pattern table.
 */
void stamp_edit_pattern(World *world, int origin_x, int origin_y, int pattern_index);

/** @brief Clear the world and seed a small mixed demo near the center. */
void seed_demo_patterns(World *world);

/** @brief Fill the playable interior with random live/dead cells. */
void seed_random_map(World *world);

/** @brief Clear the editable interior while preserving the border. */
void clear_map_interior(World *world);

/** @brief Seed repeated gliders across the map for camera movement testing. */
void seed_glider_lane(World *world);

/** @brief Seed several oscillators around the map center. */
void seed_oscillator_garden(World *world);

/** @brief Seed a pulsar pattern from the Life Lexicon. */
void seed_pulsar(World *world);

/** @brief Seed a pentadecathlon pattern from the Life Lexicon. */
void seed_pentadecathlon(World *world);

/** @brief Seed a century pattern from the Life Lexicon. */
void seed_century(World *world);

/** @brief Seed an acorn pattern from the Life Lexicon. */
void seed_acorn(World *world);

/** @brief Seed an R-pentomino pattern from the Life Lexicon. */
void seed_r_pentomino(World *world);

/** @brief Seed a Gosper glider gun pattern from the Life Lexicon. */
void seed_gosper_glider_gun(World *world);

/** @brief Seed a B-heptomino pattern from the Life Lexicon. */
void seed_b_heptomino(World *world);

/** @brief Seed a pi-heptomino pattern from the Life Lexicon. */
void seed_pi_heptomino(World *world);

/** @brief Seed a C-heptomino pattern from the Life Lexicon. */
void seed_c_heptomino(World *world);

/** @brief Seed an X-pentomino pattern from the Life Lexicon. */
void seed_x_pentomino(World *world);

/**
 * @brief Seed the world according to one selected map type.
 *
 * This is the single entry point used by menu code. It hides the individual
 * seed functions behind the `MapSeedType` enum.
 */
void seed_map(World *world, MapSeedType map_seed);

#endif
