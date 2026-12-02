#ifndef PLEB_BOUND_AREA_ART_H
#define PLEB_BOUND_AREA_ART_H

#include "game.h"
#include "graphics.h"
#include "kilix_top_down.h"

#include <stdbool.h>
#include <stdint.h>

/* A composed area plate: the area's static ground, walls, furniture props,
 * liquid and floor decals painted once from the world kit and aligned to
 * the collision grid. Doors, objects, hazards and actors are drawn on top
 * by the renderer. origin_x/origin_y is the world position of the plate's
 * top-left pixel (negative when the plate carries a surround margin for a
 * map smaller than the field view). */
typedef struct pleb_area_plate {
    ki_td_rgba8 image;
    int origin_x;
    int origin_y;
    int area;
    uint32_t key;
} pleb_area_plate;

/* Returns false when the area has its own painted plate, has no theme, or
 * the world kit is unavailable; the renderer then keeps its tile path.
 * Composition happens only when the area or its tile layout changes and
 * uses static storage, so steady-state rendering allocates nothing. */
bool pleb_area_art_plate(const game_graphics *graphics,
                         const game_state *game, pleb_area_plate *plate);

/* World-doors atlas cell (row-major, 4 columns) for the doorway at x,y
 * in the current area, or -1 when the area keeps its legacy door tile.
 * Outdoor doors show the building they lead into. */
int pleb_area_art_door_cell(const game_state *game, int x, int y);

/* Theme metadata for tests and tooling. */
int pleb_area_art_theme_count(void);
bool pleb_area_art_has_theme(int area);

#endif
