#include "game_internal.h"
#include "input.h"
#include "replay_internal.h"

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

static bool interrupts(void)
{
    game_state game;
    pleb_input_system input;
    pleb_input_event event;
    kittykb_event key_event = {.key = 0x0441u, .base_layout_key = 'c',
                               .modifiers = KITTYKB_MOD_CTRL, .action = KITTYKB_ACTION_PRESS};
    setup(&input, &game);
    pleb_input_route route;
    char prompt[192];
    const game_mode play[] = {
        GAME_MODE_WORLD, GAME_MODE_ENCOUNTER, GAME_MODE_DIALOGUE,
        GAME_MODE_CAMPAIGN, GAME_MODE_CINEMATIC
    };
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    key_event.action = KITTYKB_ACTION_RELEASE;
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    key_event = (kittykb_event){.key = 3u, .action = KITTYKB_ACTION_PRESS};
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    key_event.key = 'c';
    key_event.modifiers = KITTYKB_MOD_CTRL;
    input.capture = true;
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    CHECK(input.capture);
    /* A collision must not put the reserved Escape key on Move Up. */
    input.binding_cursor = PLEB_INPUT_CANCEL;
    input.binding_column = 0;
    key_event.key = 'w';
    key_event.modifiers = 0;
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    CHECK(input.capture && input.bindings[PLEB_INPUT_UP].keyboard[1] == 'w');
    CHECK(input.bindings[PLEB_INPUT_CANCEL].keyboard[0] == KITTYKB_KEY_ESCAPE);
    key_event.key = KITTYKB_KEY_ESCAPE;
    CHECK(!pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    CHECK(!input.capture);
    key_event.key = 'c';
    CHECK(pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    CHECK(event.action == PLEB_INPUT_CHECK);
    /* An old binding swap could put Escape on a direction. */
    input.bindings[PLEB_INPUT_CANCEL].keyboard[0] = 'w';
    input.bindings[PLEB_INPUT_UP].keyboard[1] = KITTYKB_KEY_ESCAPE;
    key_event.key = KITTYKB_KEY_ESCAPE;
    CHECK(pleb_input_keyboard_event(&input, &key_event, game.mode, false, &event));
    CHECK(event.action == PLEB_INPUT_SYSTEM);
    CHECK(!input.field_keyboard_down[PLEB_INPUT_UP][1]);
    pleb_input_set_defaults(&input);
    for (size_t i = 0; i < sizeof play / sizeof play[0]; ++i) {
        key_event.key = KITTYKB_KEY_ESCAPE;
        CHECK(pleb_input_keyboard_event(&input, &key_event, play[i], false, &event));
        CHECK(event.action == PLEB_INPUT_SYSTEM);
        CHECK(pleb_input_route_event(&input, &event, &route));
        CHECK(input.overlay_page == PLEB_INPUT_OVERLAY_SYSTEM);
        key_event.action = KITTYKB_ACTION_REPEAT;
        CHECK(!pleb_input_keyboard_event(&input, &key_event, play[i], false, &event));
        key_event.action = KITTYKB_ACTION_PRESS;
        CHECK(pleb_input_keyboard_event(&input, &key_event, play[i], false, &event));
        CHECK(event.action == PLEB_INPUT_CANCEL);
        CHECK(pleb_input_route_event(&input, &event, &route));
        CHECK(input.overlay_page == PLEB_INPUT_OVERLAY_CLOSED);
        key_event.key = KITTYKB_KEY_BACKSPACE;
        CHECK(pleb_input_keyboard_event(&input, &key_event, play[i], false, &event));
        CHECK(event.action == PLEB_INPUT_CANCEL);
    }
    key_event.key = KITTYKB_KEY_ESCAPE;
    CHECK(pleb_input_keyboard_event(&input, &key_event, GAME_MODE_INVENTORY, false, &event));
    CHECK(event.action == PLEB_INPUT_CANCEL);
    CHECK(pleb_input_keyboard_event(&input, &key_event, game.mode, true, &event));
    CHECK(event.action == PLEB_INPUT_CANCEL);
    pleb_input_prompt(&input, GAME_MODE_WORLD, false, prompt, sizeof prompt);
    CHECK(strstr(prompt, "ESC SYSTEM") != NULL);
    pleb_input_prompt(&input, GAME_MODE_ENCOUNTER, false, prompt, sizeof prompt);
    CHECK(strstr(prompt, "RUN BKSP") != NULL);
    input.bindings[PLEB_INPUT_CANCEL].keyboard[1] = 'y';
    pleb_input_prompt(&input, GAME_MODE_ENCOUNTER, false, prompt, sizeof prompt);
    CHECK(strstr(prompt, "RUN Y") != NULL);
    key_event.key = 'y';
    CHECK(pleb_input_keyboard_event(&input, &key_event, GAME_MODE_ENCOUNTER, false, &event));
    CHECK(event.action == PLEB_INPUT_CANCEL);
    return true;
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

/* 0.2.4 play-test regressions: the parked bus and car were walk-through,
 * Maple Loop's buildings could not be entered, and partial steps left the
 * party off the grid. */

static void place(game_state *game, int area, int x, int y)
{
    game_init(game);
    pb_isolate_field_enemy(game, -1);
    game->area = area;
    game->player_x = x;
    game->player_y = y;
    game->story_stage = 20;
    pb_field_reset_player_subcell(game);
    pb_rejoin_followers(game);
}

static bool feet_clear_of_vehicles(const game_state *game)
{
    int anchor_x, anchor_y;
    field_collision_box feet;
    pb_field_player_anchor(game, &anchor_x, &anchor_y);
    feet = pb_field_player_box_at(anchor_x, anchor_y);
    for (size_t index = 0u; index < game_field_vehicle_count(); ++index) {
        const game_field_vehicle *vehicle = game_field_vehicle_at(index);
        field_collision_box solid = {
            vehicle->solid_left, vehicle->solid_top,
            vehicle->solid_right, vehicle->solid_bottom};
        if (vehicle->area == game->area &&
            pb_field_boxes_intersect(feet, solid))
            return false;
    }
    return true;
}

static bool vehicles(void)
{
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    game_state game;
    int blocked_cells = 0;
    CHECK(game_field_vehicle_count() == 2u);
    for (size_t index = 0u; index < game_field_vehicle_count(); ++index) {
        const game_field_vehicle *vehicle = game_field_vehicle_at(index);
        const pleb_area_def *area = pleb_area(vehicle->area);
        int x0 = vehicle->solid_left / GAME_FIELD_TILE_PIXELS - 2;
        int x1 = vehicle->solid_right / GAME_FIELD_TILE_PIXELS + 2;
        int y0 = vehicle->solid_top / GAME_FIELD_TILE_PIXELS - 2;
        int y1 = vehicle->solid_bottom / GAME_FIELD_TILE_PIXELS + 2;
        CHECK(area != NULL);
        /* The solid footprint stays inside the drawn sprite. */
        CHECK(vehicle->solid_left >= vehicle->draw_x &&
              vehicle->solid_right <= vehicle->draw_x + vehicle->draw_width &&
              vehicle->solid_bottom <= vehicle->draw_bottom &&
              vehicle->solid_top >= vehicle->draw_bottom - vehicle->draw_height);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                if (game_field_vehicle_blocks_cell(vehicle->area, x, y)) {
                    blocked_cells++;
                    CHECK(!pb_tile_walkable_for_game(NULL, vehicle->area, x, y));
                    continue;
                }
                if (!pb_tile_walkable_for_game(NULL, vehicle->area, x, y) ||
                    pleb_object_near_state(vehicle->area, x, y, 0u) >= 0)
                    continue;
                /* From every open cell around it, three pushes each way
                 * never put the party's feet inside the vehicle. */
                for (int d = 0; d < 4; ++d) {
                    place(&game, vehicle->area, x, y);
                    for (int push = 0; push < 3 && game.mode == GAME_MODE_WORLD &&
                                       game.area == vehicle->area; ++push) {
                        (void)game_move(&game, dirs[d][0], dirs[d][1]);
                        CHECK(game.player_offset_x == 0 && game.player_offset_y == 0);
                        if (game.area != vehicle->area) break;
                        CHECK(feet_clear_of_vehicles(&game));
                        CHECK(!game_field_vehicle_blocks_cell(
                            game.area, game.player_x, game.player_y));
                    }
                }
            }
    }
    if (blocked_cells != 11)
        fprintf(stderr, "vehicle-blocked cells: %d\n", blocked_cells);
    CHECK(blocked_cells == 11); /* bus: row 9 cols 20-26; car: row 10 cols 12-15 */
    /* The bus body fills row 9 between the crossing and the shop block:
     * walking into it from the street or from the curb behind it stops. */
    place(&game, 0, 24, 11);
    for (int push = 0; push < 5; ++push) (void)game_move(&game, 0, -1);
    CHECK(game.player_y == 10 && game.player_x == 24);
    place(&game, 0, 24, 7);
    for (int push = 0; push < 5; ++push) (void)game_move(&game, 0, 1);
    CHECK(game.player_y == 8 && game.player_x == 24);
    for (int x = 23; x <= 26; ++x)
        CHECK(game_field_vehicle_blocks_cell(0, x, 9));
    place(&game, 0, 13, 9);
    for (int push = 0; push < 5; ++push) (void)game_move(&game, 0, 1);
    CHECK(game.player_y == 9 && game.player_x == 13);
    return true;
}

static bool door_approach(const game_state *probe, const pleb_object_def *door,
                          int *dx, int *dy)
{
    static const int dirs[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    for (int d = 0; d < 4; ++d) {
        int wall_x = door->x + dirs[d][0], wall_y = door->y + dirs[d][1];
        int from_x = door->x - dirs[d][0], from_y = door->y - dirs[d][1];
        if (!pb_tile_walkable_for_game(probe, door->area, wall_x, wall_y) &&
            pb_tile_walkable_for_game(probe, door->area, from_x, from_y)) {
            *dx = dirs[d][0];
            *dy = dirs[d][1];
            return true;
        }
    }
    return false;
}

static bool solid_object_at(int area_index, int x, int y)
{
    for (size_t index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        if (object->area == area_index && object->x == x && object->y == y &&
            pb_field_object_is_solid(object))
            return true;
    }
    return false;
}

static bool reachable(const game_state *probe, int area_index, int from_x,
                      int from_y, int goal_x, int goal_y)
{
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    bool seen[GAME_WORLD_ROWS][GAME_WORLD_COLUMNS] = {{false}};
    int queue[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS][2];
    int head = 0, tail = 0;
    const pleb_area_def *area = pleb_area(area_index);
    if (!area) return false;
    queue[tail][0] = from_x;
    queue[tail++][1] = from_y;
    seen[from_y][from_x] = true;
    while (head < tail) {
        int x = queue[head][0], y = queue[head++][1];
        if (x == goal_x && y == goal_y) return true;
        for (int d = 0; d < 4; ++d) {
            int nx = x + dirs[d][0], ny = y + dirs[d][1];
            if (nx < 0 || ny < 0 || nx >= area->width || ny >= area->height ||
                seen[ny][nx] ||
                !pb_tile_walkable_for_game(probe, area_index, nx, ny) ||
                (solid_object_at(area_index, nx, ny) &&
                 !(nx == goal_x && ny == goal_y)))
                continue;
            seen[ny][nx] = true;
            queue[tail][0] = nx;
            queue[tail++][1] = ny;
        }
    }
    return false;
}

static bool doors(void)
{
    game_state game;
    int walked = 0, talked = 0, open_doors = 0;
    for (int index = 0; index < (int)PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *door = pleb_object(index);
        const pleb_area_def *area;
        int dx, dy;
        game_event event = GAME_EVENT_NONE;
        if (!door || door->script != PLEB_SCRIPT_DOOR) continue;
        area = pleb_area(door->area);
        CHECK(area != NULL);
        place(&game, door->area, area->start_x, area->start_y);
        bool in_wall = door_approach(&game, door, &dx, &dy);
        if (!in_wall) {
            /* A free-standing stop or gate is used with Enter only. */
            static const int dirs[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            bool found = false;
            for (int d = 0; d < 4 && !found; ++d)
                if (pb_tile_walkable_for_game(&game, door->area,
                        door->x - dirs[d][0], door->y - dirs[d][1]) &&
                    !solid_object_at(door->area, door->x - dirs[d][0],
                                     door->y - dirs[d][1])) {
                    dx = dirs[d][0];
                    dy = dirs[d][1];
                    found = true;
                }
            CHECK(found);
        }
        if (!reachable(&game, door->area, area->start_x, area->start_y,
                       door->x - dx, door->y - dy)) {
            fprintf(stderr, "door %s cannot be reached from %s's start\n",
                    door->id, area->id);
            return false;
        }
        /* Walking in: one step onto the doorway toward its wall. */
        place(&game, door->area, door->x - dx, door->y - dy);
        event = in_wall ? game_move(&game, dx, dy) : GAME_EVENT_DOOR;
        if (!in_wall) {
            CHECK(game_move(&game, dx, dy) != GAME_EVENT_DOOR &&
                  game.area == door->area);
            place(&game, door->target_area, door->target_x, door->target_y);
        }
        if (event != GAME_EVENT_DOOR || game.area != door->target_area ||
            game.player_x != door->target_x || game.player_y != door->target_y ||
            !game_validate(&game, NULL, 0u)) {
            fprintf(stderr, "walking into %s gave event=%d area=%d at %d,%d: %s\n",
                    door->id, event, game.area, game.player_x, game.player_y,
                    game.message);
            return false;
        }
        if (in_wall) walked++;
        else open_doors++;
        /* Pressing Enter on the step in front, facing it. */
        place(&game, door->area, door->x - dx, door->y - dy);
        game.player_facing = dx < 0 ? GAME_PLAYER_LEFT :
                             dx > 0 ? GAME_PLAYER_RIGHT :
                             dy < 0 ? GAME_PLAYER_UP : GAME_PLAYER_DOWN;
        for (int line = 0; line < 8 && event != GAME_EVENT_ERROR &&
                           game.area == door->area; ++line)
            event = game_action(&game);
        if (game.area != door->target_area ||
            game.player_x != door->target_x || game.player_y != door->target_y) {
            fprintf(stderr, "Enter at %s gave area=%d: %s\n", door->id,
                    game.area, game.message);
            return false;
        }
        talked++;
        /* Crossing a doorway sideways (when that is possible) does not
         * use it. */
        if (pb_tile_walkable_for_game(NULL, door->area, door->x - dy, door->y - dx) &&
            pb_tile_walkable_for_game(NULL, door->area, door->x + dy, door->y + dx) &&
            (dx != 0 || dy != 0)) {
            place(&game, door->area, door->x - dy, door->y - dx);
            event = game_move(&game, dy, dx);
            CHECK(event != GAME_EVENT_DOOR && game.area == door->area);
        }
    }
    CHECK(walked >= 70 && open_doors <= 4 && talked == walked + open_doors);

    /* Maple Loop's four buildings open from their painted doorways. */
    static const struct { const char *id; int x, y; } painted[] = {
        {"maple_mailroom_door", 8, 5}, {"mart_door", 29, 5},
        {"mall_door", 7, 14}, {"hydrant_assembly_hall_door", 31, 14}};
    for (size_t i = 0; i < sizeof painted / sizeof painted[0]; ++i) {
        const pleb_object_def *door = pleb_object(pleb_object_index(painted[i].id));
        CHECK(door && door->area == 0 && door->x == painted[i].x &&
              door->y == painted[i].y);
        CHECK(game_world_tile(NULL, 0, door->x, door->y) == 'D');
        CHECK(game_world_tile(NULL, 0, door->x, door->y - 1) == '#');
        CHECK(pb_tile_walkable_for_game(NULL, 0, door->x, door->y + 1));
    }
    /* A chapter-gated door says so instead of opening. */
    {
        const pleb_object_def *mall = pleb_object(pleb_object_index("mall_door"));
        place(&game, 0, mall->x, mall->y + 1);
        game.story_stage = 0;
        CHECK(game_move(&game, 0, -1) != GAME_EVENT_DOOR);
        CHECK(game.area == 0 && strstr(game.message, "chapter") != NULL);
        CHECK(game_move(&game, 0, -1) == GAME_EVENT_ERROR && game.area == 0);
        game.story_stage = mall->required_stage;
        CHECK(game_move(&game, 0, -1) == GAME_EVENT_DOOR &&
              game.area == mall->target_area);
    }
    return true;
}

static bool grid_alignment(void)
{
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    game_state game;
    uint32_t seed = UINT32_C(0x5eed1234);
    for (int area = 0; area < (int)PLEB_AREA_COUNT; ++area) {
        const pleb_area_def *definition = pleb_area(area);
        place(&game, area, definition->start_x, definition->start_y);
        for (int move = 0; move < 400; ++move) {
            int x = game.player_x, y = game.player_y;
            uint32_t before = game.steps;
            game_event event;
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            if (game.area != area) break;
            if (game.mode != GAME_MODE_WORLD) {
                /* A random encounter interrupts; resume on the same cell. */
                place(&game, area, x, y);
                before = game.steps;
            }
            event = game_move(&game, dirs[seed >> 30][0], dirs[seed >> 30][1]);
            CHECK(game.player_offset_x == 0 && game.player_offset_y == 0);
            if (game.area != area) break;
            /* Every accepted step is exactly one cell; a refusal is none. */
            if (event == GAME_EVENT_ERROR)
                CHECK(game.steps == before);
            else if (game.steps == before + 1u)
                CHECK(abs(game.player_x - x) + abs(game.player_y - y) == 1);
        }
    }
    /* A save from the old sub-cell model snaps back onto the grid. */
    place(&game, 0, 18, 13);
    game.player_offset_y = -24;
    (void)game_move(&game, 1, 0);
    CHECK(game.player_offset_x == 0 && game.player_offset_y == 0 &&
          game.player_x == 19 && game.player_y == 13);
    /* Pressing up one cell beside the house path slides onto it. */
    place(&game, 0, 9, 7);
    CHECK(game_move(&game, 0, -1) != GAME_EVENT_ERROR);
    CHECK(game.player_x == 8 && game.player_y == 7);
    CHECK(game_move(&game, 0, -1) != GAME_EVENT_ERROR && game.player_y == 6);
    CHECK(game_move(&game, 0, -1) == GAME_EVENT_DOOR && game.area == 12);
    return true;
}

int main(void)
{
    if (!interrupts() || !walking() || !devices() || !vehicles() || !doors() ||
        !grid_alignment())
        return EXIT_FAILURE;
    puts("PASS movement: steady 60Hz samples, followers, turns, taps, releases, menus, controller disconnect, relocation, solid vehicles, every door walked and entered, grid-aligned steps, corner slide");
    return EXIT_SUCCESS;
}
