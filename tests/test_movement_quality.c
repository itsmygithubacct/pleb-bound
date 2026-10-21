#include "game_internal.h"
#include "input.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "movement quality:%d: %s\n", __LINE__, #c); return false; } } while (0)

static void key(pleb_input_system *input, game_state *game, uint32_t code,
                 kittykb_action action)
{
    kittykb_event physical = {0};
    pleb_input_event translated;
    physical.key = code;
    physical.action = action;
    (void)pleb_input_keyboard_event(input, &physical, game->mode, false, &translated);
}

static bool step(pleb_input_system *input, game_state *game)
{
    pleb_input_event event;
    game->render_alpha = 1.0;
    bool attempted = pleb_input_field_step(input, game, false, &event);
    if (attempted)
        (void)pleb_input_apply_game_action(game, event.action);
    game_update(game);
    return attempted;
}

static void setup(pleb_input_system *input, game_state *game)
{
    game_init(game);
    (void)memset(input, 0, sizeof *input);
    pleb_input_set_defaults(input);
    game->player_x = 18;
    game->player_y = 13;
    game->joined_mask = 15u;
    pb_rejoin_followers(game);
    game_update(game);
    game_field_motion_reset(game);
}

static bool walking(void)
{
    game_state game;
    pleb_input_system input;
    setup(&input, &game);
    key(&input, &game, KITTYKB_KEY_RIGHT, KITTYKB_ACTION_PRESS);
    float previous_x = 18.0f;
    for (unsigned int tick = 0; tick < 4u * GAME_FIELD_STRIDE_TICKS; ++tick) {
        /* Even an OS repeat on every update must not restart a stride. */
        key(&input, &game, KITTYKB_KEY_RIGHT, KITTYKB_ACTION_REPEAT);
        step(&input, &game);
        CHECK(fabsf((game.field_motion[0].x + 0.5f) * GAME_FIELD_TILE_PIXELS -
              game.field_camera_x - (float)GAME_FIELD_VIEW_WIDTH * 0.5f) <=
              GAME_FIELD_CAMERA_DEAD_ZONE_X + 0.001f);
        for (int slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
            const ki_td_motion *motion = &game.field_motion[slot];
            CHECK(fabsf(motion->x - motion->previous_x) +
                  fabsf(motion->y - motion->previous_y) <= 1.0f / (float)GAME_FIELD_STRIDE_TICKS + 0.00001f);
        }
        for (int sample = 0; sample < 2; ++sample) {
            float x, y;
            game.render_alpha = (double)(sample + 1) * 0.5;
            game_field_actor_position(&game, 0, &x, &y);
            if (fabsf(x - previous_x - 1.0f / (2.0f * (float)GAME_FIELD_STRIDE_TICKS)) >= 0.00002f)
                fprintf(stderr, "tick=%u sample=%d previous=%f current=%f target=%f steps=%u mode=%d message=%s\n",
                    tick, sample, previous_x, x, game.field_motion[0].target_x,
                    game.steps, game.mode, game.message);
            CHECK(fabsf(x - previous_x - 1.0f / (2.0f * (float)GAME_FIELD_STRIDE_TICKS)) < 0.00002f);
            CHECK(y == 13.0f);
            previous_x = x;
        }
    }
    CHECK(game.player_x == 22 && game.steps == 4u);
    key(&input, &game, KITTYKB_KEY_RIGHT, KITTYKB_ACTION_RELEASE);
    for (int tick = 0; tick < 18; ++tick) step(&input, &game);
    CHECK(game.steps == 4u && !game_field_motion_busy(&game));

    /* Turns queue at a tile boundary; no sideways snap or lost short tap. */
    key(&input, &game, KITTYKB_KEY_UP, KITTYKB_ACTION_PRESS);
    key(&input, &game, KITTYKB_KEY_UP, KITTYKB_ACTION_RELEASE);
    for (int tick = 0; tick < (int)(2u * GAME_FIELD_STRIDE_TICKS); ++tick) step(&input, &game);
    CHECK(game.player_x == 22 && game.player_y == 12 && game.steps == 5u);
    CHECK(!game_field_motion_busy(&game));
    for (int slot = 0; slot < PLEB_PARTY_COUNT; ++slot) {
        float x, y;
        game_field_actor_position(&game, slot, &x, &y);
        CHECK(x == (float)game.followers[slot].x && y == (float)game.followers[slot].y);
    }

    key(&input, &game, KITTYKB_KEY_LEFT, KITTYKB_ACTION_PRESS);
    step(&input, &game);
    game.mode = GAME_MODE_INVENTORY;
    step(&input, &game);
    game.mode = GAME_MODE_WORLD;
    for (int tick = 0; tick < 18; ++tick) step(&input, &game);
    CHECK(game.steps == 6u); /* Menus clear held input. */

    /* Relocation is a cut, never a long slide through walls. */
    CHECK(pb_relocate_party(&game, 0, 18, 17));
    step(&input, &game);
    CHECK(!game_field_motion_busy(&game));
    CHECK(game.field_motion[0].x == 18.0f && game.field_motion[0].y == 17.0f);
    CHECK(pb_relocate_party(&game, 0, 19, 17));
    CHECK(game.field_motion[0].x == 19.0f && !game_field_motion_busy(&game));
    return true;
}

static bool devices(void)
{
    game_state game;
    pleb_input_system input;
    setup(&input, &game);
    pleb_input_set_controller_connected(&input, true, "Test pad");
    uint16_t right = input.bindings[PLEB_INPUT_RIGHT].controller;
    pleb_input_controller_physical(&input, right, true, game.mode, false);
    for (int tick = 0; tick < (int)(2u * GAME_FIELD_STRIDE_TICKS); ++tick) step(&input, &game);
    CHECK(game.steps == 2u && game.player_x == 20);
    pleb_input_set_controller_connected(&input, false, NULL);
    for (int tick = 0; tick < (int)(2u * GAME_FIELD_STRIDE_TICKS); ++tick) step(&input, &game);
    CHECK(game.steps == 2u);
    key(&input, &game, KITTYKB_KEY_RIGHT, KITTYKB_ACTION_PRESS);
    key(&input, &game, KITTYKB_KEY_LEFT, KITTYKB_ACTION_PRESS);
    for (int tick = 0; tick < (int)GAME_FIELD_STRIDE_TICKS; ++tick) step(&input, &game);
    CHECK(game.player_x == 19);
    key(&input, &game, KITTYKB_KEY_LEFT, KITTYKB_ACTION_RELEASE);
    for (int tick = 0; tick < (int)GAME_FIELD_STRIDE_TICKS; ++tick) step(&input, &game);
    CHECK(game.player_x == 20);
    pleb_input_release_all(&input);
    for (int tick = 0; tick < (int)(2u * GAME_FIELD_STRIDE_TICKS); ++tick) step(&input, &game);
    CHECK(game.player_x == 20);
    CHECK(pb_relocate_party(&game, 0, 25, 11));
    pleb_input_release_all(&input);
    key(&input, &game, KITTYKB_KEY_RIGHT, KITTYKB_ACTION_PRESS);
    int attempts = 0;
    for (int tick = 0; tick < GAME_UPDATE_HZ * 2; ++tick)
        if (step(&input, &game)) attempts++;
    CHECK(attempts <= 10); /* Holding a wall cannot flood error/audio events. */
    return true;
}

int main(void)
{
    if (!walking() || !devices()) return EXIT_FAILURE;
    puts("PASS movement: steady 60Hz samples, followers, turns, taps, releases, menus, controller disconnect, relocation");
    return EXIT_SUCCESS;
}
