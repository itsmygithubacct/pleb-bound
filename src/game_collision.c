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
    if (!game) return false;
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

static bool field_probe_clear(
    const game_state *game, field_collision_box probe)
{
    return probe.right > probe.left && probe.bottom > probe.top &&
           pb_field_box_static_clear(game, game->area, probe);
}

bool pb_resolve_field_move(
    const game_state *game, int dx, int dy, field_move_result *result)
{
    field_collision_box full_box;
    field_collision_box first_probe;
    field_collision_box second_probe;
    int origin_x;
    int origin_y;
    int full_dx;
    int full_dy;
    int half_dx;
    int half_dy;
    int nudge_dx = 0;
    int nudge_dy = 0;
    int quarter;
    bool first_blocked;
    bool second_blocked;
    if (!game || !result ||
        !(((dx == -1 || dx == 1) && dy == 0) ||
          ((dy == -1 || dy == 1) && dx == 0)))
        return false;
    pb_field_player_anchor(game, &origin_x, &origin_y);
    full_dx = pb_field_step_to_next_center(game->player_offset_x, dx);
    full_dy = pb_field_step_to_next_center(game->player_offset_y, dy);
    if (field_try_player_position(
            game, origin_x + full_dx, origin_y + full_dy,
            result, FIELD_MOVE_FULL, origin_x, origin_y))
        return true;
    half_dx = full_dx / 2;
    half_dy = full_dy / 2;
    if (full_dx != 0 && half_dx == 0) half_dx = full_dx < 0 ? -1 : 1;
    if (full_dy != 0 && half_dy == 0) half_dy = full_dy < 0 ? -1 : 1;
    if (field_try_player_position(
            game, origin_x + half_dx, origin_y + half_dy,
            result, FIELD_MOVE_HALF, origin_x, origin_y))
        return true;

    full_box = pb_field_player_box_at(
        origin_x + full_dx, origin_y + full_dy);
    first_probe = full_box;
    second_probe = full_box;
    if (dx != 0) {
        quarter = (full_box.bottom - full_box.top + 3) / 4;
        if (dx > 0) {
            first_probe.left = full_box.right - 1;
            second_probe.left = full_box.right - 1;
        } else {
            first_probe.right = full_box.left + 1;
            second_probe.right = full_box.left + 1;
        }
        first_probe.bottom = first_probe.top + quarter;
        second_probe.top = second_probe.bottom - quarter;
    } else {
        quarter = (full_box.right - full_box.left + 3) / 4;
        if (dy > 0) {
            first_probe.top = full_box.bottom - 1;
            second_probe.top = full_box.bottom - 1;
        } else {
            first_probe.bottom = full_box.top + 1;
            second_probe.bottom = full_box.top + 1;
        }
        first_probe.right = first_probe.left + quarter;
        second_probe.left = second_probe.right - quarter;
    }
    first_blocked = !field_probe_clear(game, first_probe);
    second_blocked = !field_probe_clear(game, second_probe);
    if (first_blocked == second_blocked) return false;
    if (dx != 0)
        nudge_dy = pb_field_step_to_next_center(
            game->player_offset_y, first_blocked ? 1 : -1);
    else
        nudge_dx = pb_field_step_to_next_center(
            game->player_offset_x, first_blocked ? 1 : -1);
    return field_try_player_position(
        game, origin_x + nudge_dx, origin_y + nudge_dy,
        result, FIELD_MOVE_CORNER_NUDGE, origin_x, origin_y);
}
