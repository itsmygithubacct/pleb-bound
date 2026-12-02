#ifndef PLEB_BOUND_GRAPHICS_H
#define PLEB_BOUND_GRAPHICS_H

#include "cinematics.h"
#include "kilix_top_down.h"

#include <stdbool.h>
#include <stddef.h>

#define GAME_GRAPHICS_EXPECTED_IMAGE_COUNT (20u + GAME_CINEMATIC_COUNT)
#define GAME_HERO_MOTION_VARIANT_COUNT 5

typedef enum game_graphics_atlas {
    GAME_GRAPHICS_CHARACTERS = 0,
    GAME_GRAPHICS_NPCS,
    GAME_GRAPHICS_ENEMIES,
    GAME_GRAPHICS_ENVIRONMENT,
    GAME_GRAPHICS_INTERFACE,
    GAME_GRAPHICS_ITEMS_EFFECTS,
    GAME_GRAPHICS_PORTRAITS,
    GAME_GRAPHICS_BUS,
    GAME_GRAPHICS_CAR,
    GAME_GRAPHICS_WORLD_GROUNDS,
    GAME_GRAPHICS_WORLD_WALLS,
    GAME_GRAPHICS_WORLD_PROPS,
    GAME_GRAPHICS_WORLD_DECALS,
    GAME_GRAPHICS_WORLD_DOORS,
    GAME_GRAPHICS_ATLAS_COUNT
} game_graphics_atlas;

typedef enum game_hero_motion_variant {
    GAME_HERO_MOTION_DOWN_A = 0,
    GAME_HERO_MOTION_DOWN_B = 1,
    GAME_HERO_MOTION_UP_STEP = 2,
    GAME_HERO_MOTION_MIRRORED_SIDE = 3,
    GAME_HERO_MOTION_MIRRORED_WALK = 4
} game_hero_motion_variant;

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
ki_td_rgba8 game_graphics_hero_motion_cell(
    const game_graphics *graphics, int row,
    game_hero_motion_variant variant);
ki_td_rgba8 game_graphics_backdrop(const game_graphics *graphics, int area);
/* Opaque, precomposed battle scenery for integer-scale views. */
ki_td_rgba8 game_graphics_battle_backdrop(
    const game_graphics *graphics, int environment, bool high_contrast);
ki_td_rgba8 game_graphics_world_map(const game_graphics *graphics, int area);
ki_td_rgba8 game_graphics_cinematic(const game_graphics *graphics, int index);
/* 768x672 title key art; invalid when unavailable. */
ki_td_rgba8 game_graphics_title_art(const game_graphics *graphics);

bool game_graphics_assets_selftest(size_t *loaded_images);

#endif
