#ifndef PLEB_BOUND_GRAPHICS_H
#define PLEB_BOUND_GRAPHICS_H

#include "kilix_top_down.h"

#include <stdbool.h>
#include <stddef.h>

#define GAME_GRAPHICS_EXPECTED_IMAGE_COUNT 10u

typedef enum game_graphics_atlas {
    GAME_GRAPHICS_CHARACTERS = 0,
    GAME_GRAPHICS_ENEMIES,
    GAME_GRAPHICS_ENVIRONMENT,
    GAME_GRAPHICS_INTERFACE,
    GAME_GRAPHICS_ITEMS_EFFECTS,
    GAME_GRAPHICS_PORTRAITS,
    GAME_GRAPHICS_ATLAS_COUNT
} game_graphics_atlas;

typedef struct game_graphics {
    void *implementation;
} game_graphics;

/* A zero-initialized catalog may be partially populated. The return value is
 * true only when every runtime image is available; renderers can still query
 * a partial catalog and fall back for any invalid descriptor. */
bool game_graphics_init(game_graphics *graphics);
void game_graphics_destroy(game_graphics *graphics);
bool game_graphics_is_ready(const game_graphics *graphics);
size_t game_graphics_loaded_images(const game_graphics *graphics);

ki_td_rgba8 game_graphics_cell(const game_graphics *graphics,
                               game_graphics_atlas atlas,
                               int row, int column);
ki_td_rgba8 game_graphics_backdrop(const game_graphics *graphics, int area);

bool game_graphics_assets_selftest(size_t *loaded_images);

#endif
