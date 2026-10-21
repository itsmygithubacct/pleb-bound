#include "game_internal.h"

#include <math.h>

static void actor_target(const game_state *game, int slot, float *x, float *y)
{
    *x = (float)game->followers[slot].x;
    *y = (float)game->followers[slot].y;
    if (slot == PLEB_ROLE_KID) {
        *x = (float)game->player_x + (float)game->player_offset_x / 48.0f;
        *y = (float)game->player_y + (float)game->player_offset_y / 48.0f;
    }
}

void game_field_motion_reset(game_state *game)
{
    if (!game) return;
    for (int slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        float x, y;
        actor_target(game, slot, &x, &y);
        ki_td_motion_reset(&game->field_motion[slot], x, y);
    }
    for (size_t i = 0; i < PLEB_FIELD_ENEMY_COUNT; ++i)
        ki_td_motion_reset(&game->enemy_motion[i],
                            (float)game->field_enemies[i].x,
                            (float)game->field_enemies[i].y);
    game->camera_previous_x = game->field_camera_x;
    game->camera_previous_y = game->field_camera_y;
    game->motion_area = game->area;
    game->motion_ready = true;
    game->render_alpha = 1.0;
}

static void target(ki_td_motion *motion, float x, float y, uint32_t ticks)
{
    /* Portals, rescue and save loads must never glide across the map. */
    if (fabsf(x - motion->target_x) + fabsf(y - motion->target_y) > 2.1f)
        ki_td_motion_reset(motion, x, y);
    else
        ki_td_motion_target(motion, x, y, ticks);
}

void game_field_motion_sync(game_state *game)
{
    if (!game || !game->motion_ready) return;
    if (game->motion_area != game->area) {
        game_field_motion_reset(game);
        return;
    }
    for (int slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        float x, y;
        actor_target(game, slot, &x, &y);
        target(&game->field_motion[slot], x, y, GAME_FIELD_STRIDE_TICKS);
    }
    for (size_t i = 0; i < PLEB_FIELD_ENEMY_COUNT; ++i)
        target(&game->enemy_motion[i], (float)game->field_enemies[i].x,
               (float)game->field_enemies[i].y, GAME_FIELD_STRIDE_TICKS);
}

void game_field_motion_step(game_state *game)
{
    if (!game || !game->motion_ready) return;
    game_field_motion_sync(game);
    for (int slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        ki_td_motion_step(&game->field_motion[slot]);
    for (size_t i = 0; i < PLEB_FIELD_ENEMY_COUNT; ++i)
        ki_td_motion_step(&game->enemy_motion[i]);
}

bool game_field_motion_busy(const game_state *game)
{
    if (!game || !game->motion_ready) return false;
    const ki_td_motion *motion = &game->field_motion[PLEB_ROLE_KID];
    return motion->elapsed < motion->duration;
}

void game_field_actor_position(const game_state *game, int slot, float *x, float *y)
{
    if (!game || !x || !y || slot < 0 || slot >= PLEB_FOLLOWER_SLOTS) return;
    actor_target(game, slot, x, y);
    if (game->motion_ready && game->motion_area == game->area) {
        const ki_td_motion *motion = &game->field_motion[slot];
        if (motion->target_x == *x && motion->target_y == *y)
            ki_td_motion_sample(motion, game->render_alpha, x, y);
    }
}
