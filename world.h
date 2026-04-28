#ifndef WORLD_H
#define WORLD_H

#include "app_types.h"

#define EDIT_PATTERN_COUNT 10

/** @brief Return the currently defined edit-mode pattern for a selection index. */
const PatternDef *get_edit_pattern(int pattern_index);

/** @brief Return how many selectable pre-generated maps are available. */
int get_pregen_map_option_count(void);

/** @brief Return the display name for one pre-generated map option. */
const char *get_pregen_map_option_name(int option_index);

/** @brief Return the selected seed type for one pre-generated map option. */
MapSeedType get_pregen_map_option_seed(int option_index);

/** @brief Set the outer world border to the border character. */
void apply_world_border(World *world);

/** @brief Fill the whole world with a single character. */
void clear_world(World *world, char fill);

/** @brief Safely set one cell inside the world bounds. */
void set_cell(World *world, int x, int y, char value);

/** @brief Toggle a single editable cell between alive and dead. */
void toggle_edit_cell(World *world, int x, int y);

/** @brief Copy only the editable interior from one world to another. */
void copy_world_interior(World *destination, const World *source);

/** @brief Allocate the persistent world buffer. */
int create_world(World *world, int width, int height);

/** @brief Grow the world when the console gets larger. */
int ensure_world_capacity(World *world, int visible_width, int visible_height);

/** @brief Grow the world and report how far the old contents shifted toward the new center. */
int ensure_world_capacity_with_offset(World *world, int visible_width, int visible_height, int *offset_x, int *offset_y);

/** @brief Shrink one world around a focused area to the current target size. */
int shrink_world_to_focus(
    World *world,
    int visible_width,
    int visible_height,
    int focus_x,
    int focus_y,
    int *offset_x,
    int *offset_y);

/** @brief Build a shrunken copy of one world around a focused area without modifying the source world. */
int create_shrunk_world_copy(
    const World *source,
    World *destination,
    int visible_width,
    int visible_height,
    int focus_x,
    int focus_y,
    int *offset_x,
    int *offset_y);

/** @brief Resize one world to exactly match another world. */
int resize_world_to_match(World *destination, const World *source);

/** @brief Stamp an ASCII pattern into the world. */
void stamp_pattern(World *world, int origin_x, int origin_y, const char *const pattern[], int pattern_height);

/** @brief Stamp the currently selected edit pattern into the world. */
void stamp_edit_pattern(World *world, int origin_x, int origin_y, int pattern_index);

/** @brief Seed the default demo map. */
void seed_demo_patterns(World *world);

/** @brief Seed a random map. */
void seed_random_map(World *world);

/** @brief Clear the editable interior while preserving the border. */
void clear_map_interior(World *world);

/** @brief Seed the glider lane preset. */
void seed_glider_lane(World *world);

/** @brief Seed the oscillator garden preset. */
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

/** @brief Seed the world according to one selected map type. */
void seed_map(World *world, MapSeedType map_seed);

#endif
