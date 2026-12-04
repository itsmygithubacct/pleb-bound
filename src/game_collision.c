#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static field_collision_box field_feet_box(
    int anchor_x, int anchor_y, int half_width, int height)
{
    field_collision_box box;
    box.left = anchor_x - half_width;
    box.top = anchor_y - height;
    box.right = anchor_x + half_width;
    box.bottom = anchor_y;
    return box;
}

bool pb_field_boxes_intersect(
    field_collision_box left, field_collision_box right)
{
    return left.left < right.right && left.right > right.left &&
           left.top < right.bottom && left.bottom > right.top;
}

/* Ground footprints inside each parked sprite's opaque bounds, measured
 * from maple-loop-bus-v1.png (336x120 at x 974, bottom 516; opaque
 * 983..1301 x 412..497) and maple-loop-car-v1.png (168x70 at x 580, bottom
 * 558; opaque 586..743 x 494..554). The bus roof above y 430 is depth, not
 * ground: the curb row behind it stays walkable and the y-sorted bus is
 * drawn over the party there, so it reads as walking behind the bus. */
static const game_field_vehicle FIELD_VEHICLES[] = {
    {0, 0, 974, 516, 336, 120, 983, 430, 1301, 497},
    {0, 1, 580, 558, 168, 70, 586, 494, 743, 554}
};

size_t game_field_vehicle_count(void)
{
    return sizeof FIELD_VEHICLES / sizeof FIELD_VEHICLES[0];
}

const game_field_vehicle *game_field_vehicle_at(size_t index)
{
    return index < game_field_vehicle_count() ?
           &FIELD_VEHICLES[index] : NULL;
}

static bool field_box_vehicles_clear(
    int area_index, field_collision_box box)
{
    size_t index;
    for (index = 0u; index < game_field_vehicle_count(); ++index) {
        const game_field_vehicle *vehicle = &FIELD_VEHICLES[index];
        field_collision_box solid;
        if (vehicle->area != area_index) continue;
        solid.left = vehicle->solid_left;
        solid.top = vehicle->solid_top;
        solid.right = vehicle->solid_right;
        solid.bottom = vehicle->solid_bottom;
        if (pb_field_boxes_intersect(box, solid)) return false;
    }
    return true;
}

bool game_field_vehicle_blocks_cell(int area, int x, int y)
{
    return !field_box_vehicles_clear(
        area, pb_field_character_box_at_cell(x, y));
}

static int field_floor_tile(int pixels)
{
    if (pixels >= 0) return pixels / GAME_FIELD_TILE_PIXELS;
    return -((-pixels + GAME_FIELD_TILE_PIXELS - 1) /
             GAME_FIELD_TILE_PIXELS);
}

void pb_field_player_anchor(
    const game_state *game, int *anchor_x, int *anchor_y)
{
    if (!game || !anchor_x || !anchor_y) return;
    *anchor_x = game->player_x * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_X + game->player_offset_x;
    *anchor_y = game->player_y * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_Y + game->player_offset_y;
}

field_collision_box pb_field_player_box_at(
    int anchor_x, int anchor_y)
{
    return field_feet_box(
        anchor_x, anchor_y, GAME_FIELD_FEET_HALF_WIDTH,
        GAME_FIELD_FEET_HEIGHT);
}

field_collision_box pb_field_character_box_at_cell(int x, int y)
{
    return pb_field_player_box_at(
        x * GAME_FIELD_TILE_PIXELS + GAME_FIELD_FOOT_ANCHOR_X,
        y * GAME_FIELD_TILE_PIXELS + GAME_FIELD_FOOT_ANCHOR_Y);
}

bool pb_field_object_is_solid(const pleb_object_def *object)
{
    return object && object->kind != PLEB_OBJECT_DOOR;
}

static field_collision_box field_object_box(
    const pleb_object_def *object, int x, int y)
{
    int half_width = GAME_FIELD_FEET_HALF_WIDTH;
    int height = GAME_FIELD_FEET_HEIGHT;
    int anchor_x = x * GAME_FIELD_TILE_PIXELS +
                   GAME_FIELD_FOOT_ANCHOR_X;
    int anchor_y = y * GAME_FIELD_TILE_PIXELS +
                   GAME_FIELD_FOOT_ANCHOR_Y;
    if (object) {
        if (object->kind == PLEB_OBJECT_SHOP ||
            object->kind == PLEB_OBJECT_SERVICE) {
            half_width = 28;
            height = 16;
        } else if (object->kind == PLEB_OBJECT_PHONE) {
            half_width = 12;
            height = 16;
        } else if (object->kind == PLEB_OBJECT_PROP ||
                   object->kind == PLEB_OBJECT_ENDING) {
            half_width = 20;
            height = 16;
        }
    }
    return field_feet_box(anchor_x, anchor_y, half_width, height);
}

static bool field_box_tiles_clear(
    const game_state *game, int area_index, field_collision_box box)
{
    int first_x = field_floor_tile(box.left);
    int last_x = field_floor_tile(box.right - 1);
    int first_y = field_floor_tile(box.top);
    int last_y = field_floor_tile(box.bottom - 1);
    int x;
    int y;
    for (y = first_y; y <= last_y; ++y)
        for (x = first_x; x <= last_x; ++x)
            if (!pb_tile_walkable_for_game(game, area_index, x, y))
                return false;
    return true;
}

static bool field_box_objects_clear(
    const game_state *game, int area_index, field_collision_box box)
{
    size_t index;
    if (!game || !field_box_vehicles_clear(area_index, box)) return false;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        int object_x;
        int object_y;
        if (object->area != area_index || !pb_field_object_is_solid(object) ||
            !pleb_object_position(
                object, game->object_flags, &object_x, &object_y))
            continue;
        if (pb_field_boxes_intersect(
                box, field_object_box(object, object_x, object_y)))
            return false;
    }
    return true;
}

bool pb_field_box_static_clear(
    const game_state *game, int area_index, field_collision_box box)
{
    return field_box_tiles_clear(game, area_index, box) &&
           field_box_objects_clear(game, area_index, box);
}

int pb_field_box_enemy_at(
    const game_state *game, int area_index, field_collision_box box,
    int except)
{
    size_t index;
    if (!game) return -1;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if ((int)index == except || definition->area != area_index ||
            !pb_field_enemy_active(field))
            continue;
        if (pb_field_boxes_intersect(
                box, pb_field_character_box_at_cell(field->x, field->y)))
            return (int)index;
    }
    return -1;
}

void pb_field_set_player_anchor(
    game_state *game, int anchor_x, int anchor_y)
{
    int center_x;
    int center_y;
    if (!game) return;
    center_x = game->player_x * GAME_FIELD_TILE_PIXELS +
               GAME_FIELD_FOOT_ANCHOR_X;
    center_y = game->player_y * GAME_FIELD_TILE_PIXELS +
               GAME_FIELD_FOOT_ANCHOR_Y;
    game->player_offset_x = anchor_x - center_x;
    game->player_offset_y = anchor_y - center_y;
    /* A feet box can legally stop just short of the next tile. Keep the
     * logical cell at the last reached center until the anchor reaches the
     * following center; otherwise the cell can name the wall being hugged. */
    while (game->player_offset_x > GAME_FIELD_SUBCELL_LIMIT) {
        game->player_x++;
        game->player_offset_x -= GAME_FIELD_TILE_PIXELS;
    }
    while (game->player_offset_x < -GAME_FIELD_SUBCELL_LIMIT) {
        game->player_x--;
        game->player_offset_x += GAME_FIELD_TILE_PIXELS;
    }
    while (game->player_offset_y > GAME_FIELD_SUBCELL_LIMIT) {
        game->player_y++;
        game->player_offset_y -= GAME_FIELD_TILE_PIXELS;
    }
    while (game->player_offset_y < -GAME_FIELD_SUBCELL_LIMIT) {
        game->player_y--;
        game->player_offset_y += GAME_FIELD_TILE_PIXELS;
    }
}

void pb_field_reset_player_subcell(game_state *game)
{
    if (!game) return;
    game->player_offset_x = 0;
    game->player_offset_y = 0;
    game->walk_dx_pixels = 0;
    game->walk_dy_pixels = 0;
    game->walk_ticks = 0u;
    game->walk_phase = 0u;
}

int pb_field_step_to_next_center(int offset, int direction)
{
    if (direction > 0)
        return offset < 0 ? -offset : GAME_FIELD_TILE_PIXELS - offset;
    if (direction < 0)
        return offset > 0 ? -offset : -GAME_FIELD_TILE_PIXELS - offset;
    return 0;
}

static bool field_try_player_position(
    const game_state *game, int anchor_x, int anchor_y,
    field_move_result *result, field_move_kind kind,
    int origin_x, int origin_y)
{
    field_collision_box box = pb_field_player_box_at(anchor_x, anchor_y);
    if (!game || !result ||
        !pb_field_box_static_clear(game, game->area, box))
        return false;
    result->anchor_x = anchor_x;
    result->anchor_y = anchor_y;
    result->dx_pixels = anchor_x - origin_x;
    result->dy_pixels = anchor_y - origin_y;
    result->enemy_index = pb_field_box_enemy_at(
        game, game->area, box, -1);
    result->kind = kind;
    return true;
}

static bool field_cell_move_clear(
    const game_state *game, int x, int y)
{
    return pb_field_box_static_clear(
        game, game->area, pb_field_character_box_at_cell(x, y));
}

/* Field movement is a grid: every accepted step ends on a cell center, so
 * the logical cell, the drawn feet and every interaction distance agree.
 * Partial steps used to let the party creep half a cell into walls above it
 * and then walk along the half row, which read as snagging and changed the
 * stride length. A blocked step instead slides around a corner when exactly
 * one side offers a way forward (the side cell and the cell ahead of it are
 * both open), so pressing toward a doorway one cell off still gets there. */
bool pb_resolve_field_move(
    const game_state *game, int dx, int dy, field_move_result *result)
{
    int origin_x;
    int origin_y;
    int full_dx;
    int full_dy;
    int cell_x;
    int cell_y;
    int side;
    int slide = 0;
    int open_sides = 0;
    if (!game || !result ||
        !(((dx == -1 || dx == 1) && dy == 0) ||
          ((dy == -1 || dy == 1) && dx == 0)))
        return false;
    pb_field_player_anchor(game, &origin_x, &origin_y);
    /* A saved sub-cell offset (older saves) snaps back onto the grid with
     * the first step: the perpendicular axis returns to its center too. */
    full_dx = dx != 0 ?
        pb_field_step_to_next_center(game->player_offset_x, dx) :
        -game->player_offset_x;
    full_dy = dy != 0 ?
        pb_field_step_to_next_center(game->player_offset_y, dy) :
        -game->player_offset_y;
    if (field_try_player_position(
            game, origin_x + full_dx, origin_y + full_dy,
            result, FIELD_MOVE_FULL, origin_x, origin_y))
        return true;
    if (game->player_offset_x != 0 || game->player_offset_y != 0)
        return false;
    cell_x = game->player_x;
    cell_y = game->player_y;
    for (side = -1; side <= 1; side += 2) {
        int side_x = cell_x + (dx == 0 ? side : 0);
        int side_y = cell_y + (dy == 0 ? side : 0);
        if (field_cell_move_clear(game, side_x, side_y) &&
            field_cell_move_clear(game, side_x + dx, side_y + dy)) {
            open_sides++;
            slide = side;
        }
    }
    if (open_sides != 1) return false;
    return field_try_player_position(
        game,
        origin_x + (dx == 0 ? slide * GAME_FIELD_TILE_PIXELS : 0),
        origin_y + (dy == 0 ? slide * GAME_FIELD_TILE_PIXELS : 0),
        result, FIELD_MOVE_CORNER_NUDGE, origin_x, origin_y);
}
