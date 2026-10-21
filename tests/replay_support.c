#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void pb_finish_dialogue(game_state *game)
{
    int guard = 0;
    while (game->mode == GAME_MODE_DIALOGUE && guard++ < 8)
        (void)game_action(game);
}

bool pb_interact_object_for_test(game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    if (!object ||
        !pb_relocate_party(
            game, object->area, object->x, object->y))
        return false;
    if (game_action(game) == GAME_EVENT_ERROR) return false;
    pb_finish_dialogue(game);
    return game->mode != GAME_MODE_DIALOGUE;
}

bool pb_settle_test_battle(game_state *game)
{
    int guard = 0;
    while (game->mode == GAME_MODE_ENCOUNTER && guard++ < 64) {
        int target;
        game->transition_ticks = 0;
        target = pb_first_active_enemy(game);
        if (target < 0) break;
        game->target_enemy = target;
        game->enemies[target].mood = 0;
        (void)game_battle_command(game, PLEB_COMMAND_TALK);
    }
    return game->mode != GAME_MODE_ENCOUNTER;
}

bool pb_settle_campaign_event_for_test(
    game_state *game, bool peaceful_battles)
{
    int guard = 0;
    while (game && game->campaign_program >= 0 && guard++ < 512) {
        if (game->mode == GAME_MODE_DIALOGUE ||
            game->mode == GAME_MODE_CINEMATIC) {
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_CAMPAIGN) {
            if (game->campaign_wait_ticks > 0)
                game_update(game);
            else
                (void)game_action(game);
        } else if (game->mode == GAME_MODE_ENCOUNTER) {
            game->transition_ticks = 0;
            if (peaceful_battles) {
                int target = pb_first_active_enemy(game);
                if (target < 0) return false;
                game->target_enemy = target;
                game->enemies[target].mood = 0;
                (void)game_battle_command(
                    game, PLEB_COMMAND_TALK);
            } else {
                int enemy;
                game_event event;
                for (enemy = 0; enemy < game->enemy_count; ++enemy) {
                    game->enemies[enemy].hp = 0;
                    game->enemies[enemy].condition =
                        PLEB_ENEMY_NORMAL;
                }
                event = pb_complete_battle(game);
                if (event == GAME_EVENT_NONE ||
                    event == GAME_EVENT_ERROR)
                    return false;
            }
        } else if (game->mode == GAME_MODE_ROLE) {
            (void)game_back(game);
        } else if (game->mode == GAME_MODE_INVENTORY &&
                   game->return_mode == GAME_MODE_CAMPAIGN) {
            game->inventory_verb = PLEB_INVENTORY_DROP;
            if (game_action(game) == GAME_EVENT_ERROR ||
                game_toggle_inventory(game) !=
                    GAME_EVENT_CANCEL)
                return false;
        } else {
            return false;
        }
    }
    return game && game->campaign_program == -1;
}

static bool walk_to_cell_for_test(
    game_state *game, int x, int y, int *steps)
{
    const pleb_area_def *area;
    static const int dx[4] = {1, 0, -1, 0};
    static const int dy[4] = {0, 1, 0, -1};
    int parent[GAME_WORLD_ROWS][GAME_WORLD_COLUMNS];
    int queue_x[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int queue_y[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int path[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int head = 0;
    int tail = 0;
    int length = 0;
    int current_x;
    int current_y;
    int row;
    int column;
    if (!game || game->mode != GAME_MODE_WORLD)
        return false;
    area = pleb_area(game->area);
    if (!area ||
        x < 0 || x >= area->width ||
        y < 0 || y >= area->height ||
        !pb_tile_walkable_for_game(game, game->area, x, y))
        return false;
    for (row = 0; row < area->height; ++row)
        for (column = 0; column < area->width; ++column)
            parent[row][column] = -2;
    current_x = game->player_x;
    current_y = game->player_y;
    parent[current_y][current_x] = -1;
    queue_x[tail] = current_x;
    queue_y[tail++] = current_y;
    while (head < tail && parent[y][x] == -2) {
        int direction;
        current_x = queue_x[head];
        current_y = queue_y[head++];
        for (direction = 0; direction < 4; ++direction) {
            int next_x = current_x + dx[direction];
            int next_y = current_y + dy[direction];
            if (next_x < 0 || next_x >= area->width ||
                next_y < 0 || next_y >= area->height ||
                parent[next_y][next_x] != -2 ||
                !pb_field_box_static_clear(
                    game, game->area,
                    pb_field_character_box_at_cell(next_x, next_y)))
                continue;
            parent[next_y][next_x] = direction;
            queue_x[tail] = next_x;
            queue_y[tail++] = next_y;
        }
    }
    if (parent[y][x] == -2) return false;
    current_x = x;
    current_y = y;
    while (parent[current_y][current_x] >= 0) {
        int direction = parent[current_y][current_x];
        if (length >= area->height * area->width)
            return false;
        path[length++] = direction;
        current_x -= dx[direction];
        current_y -= dy[direction];
    }
    while (length > 0) {
        int direction = path[length - 1];
        int old_x = game->player_x;
        int old_y = game->player_y;
        game_event event = game_move(
            game, dx[direction], dy[direction]);
        if (event == GAME_EVENT_ERROR)
            return false;
        if (game->mode == GAME_MODE_ENCOUNTER &&
            !pb_settle_test_battle(game))
            return false;
        if (game->mode != GAME_MODE_WORLD)
            return false;
        if (game->player_x == old_x && game->player_y == old_y)
            continue;
        length--;
        if (steps) (*steps)++;
    }
    return game->player_x == x && game->player_y == y;
}

static bool walk_and_interact_for_test(
    game_state *game, const char *id, int *steps)
{
    static const int dx[5] = {0, 1, 0, -1, 0};
    static const int dy[5] = {0, 0, 1, 0, -1};
    int object_index = pleb_object_index(id);
    const pleb_object_def *object = pleb_object(object_index);
    int direction;
    if (!game || !object || game->area != object->area) return false;
    for (direction = pb_field_object_is_solid(object) ? 1 : 0;
         direction < 5; ++direction) {
        game_state trial = *game;
        int trial_steps = steps ? *steps : 0;
        int x = object->x + dx[direction];
        int y = object->y + dy[direction];
        if (pleb_object_near_state(
                object->area, x, y, game->object_flags) != object_index ||
            !walk_to_cell_for_test(&trial, x, y, &trial_steps) ||
            game_action(&trial) == GAME_EVENT_ERROR)
            continue;
        pb_finish_dialogue(&trial);
        if (trial.campaign_program >= 0 &&
            !pb_settle_campaign_event_for_test(&trial, true))
            continue;
        *game = trial;
        if (steps) *steps = trial_steps;
        return true;
    }
    return false;
}

bool pb_audit_premature_campaign_gates(
    int *gate_checks, char *error, size_t error_size)
{
    size_t index;
    int checks = 0;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *door = &PLEB_OBJECTS[index];
        game_state probe;
        int source_area;
        if (door->script != PLEB_SCRIPT_DOOR ||
            door->required_stage <= 0)
            continue;
        game_init(&probe);
        probe.story_stage = door->required_stage - 1;
        if (!pb_relocate_party(
                &probe, door->area, door->x, door->y))
            return pb_fail_test(
                error, error_size,
                "campaign gate audit could not stage a gated door");
        source_area = probe.area;
        if (game_action(&probe) != GAME_EVENT_ERROR ||
            probe.area != source_area ||
            probe.mode != GAME_MODE_WORLD)
            return pb_fail_test(
                error, error_size,
                "campaign gate opened before its required chapter");
        checks++;
    }
    if (gate_checks) *gate_checks = checks;
    return checks > 0;
}

bool pb_run_authored_campaign_route(
    game_state *game, uint32_t *area_mask, int *traversal_steps)
{
    uint32_t visited = UINT32_C(1);
    int steps = 0;
    if (!game) return false;
    game_init(game);
    if (!pb_interact_object_for_test(
            game, pleb_object_index("beryl")) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mart_door")) ||
        game->area != 1)
        return false;
    visited |= UINT32_C(1) << 1;
    if (!pb_interact_object_for_test(
            game, pleb_object_index("mart_exit")) ||
        game->area != 0 ||
        !pb_interact_object_for_test(
            game, pleb_object_index("voting_hydrant")) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mall_door")) ||
        game->area != 2)
        return false;
    visited |= UINT32_C(1) << 2;
    if (!pb_interact_object_for_test(
            game, pleb_object_index("mall_cop")) ||
        !pb_settle_test_battle(game) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("moon_escalator")) ||
        game->area != 3)
        return false;
    visited |= UINT32_C(1) << 3;
    if (!pb_interact_object_for_test(
            game, pleb_object_index("moon_principal")) ||
        !pb_settle_test_battle(game) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("laundry_console")) ||
        !pb_settle_campaign_event_for_test(game, true) ||
        game->area != 4 || game->story_stage != 6)
        return false;
    visited |= UINT32_C(1) << 4;

    if (!walk_and_interact_for_test(
            game, "raincheck_bus", &steps) ||
        game->area != 5)
        return false;
    visited |= UINT32_C(1) << 5;
    if (!walk_and_interact_for_test(
            game, "raincheck_ledger", &steps) ||
        game->story_stage != 7 ||
        !walk_and_interact_for_test(
            game, "glasshouse_gate", &steps) ||
        game->area != 6)
        return false;
    visited |= UINT32_C(1) << 6;
    if (!walk_and_interact_for_test(
            game, "plain_forecast_console", &steps) ||
        game->story_stage != 8 ||
        !walk_and_interact_for_test(
            game, "dead_air_path", &steps) ||
        game->area != 7)
        return false;
    visited |= UINT32_C(1) << 7;
    if (!walk_and_interact_for_test(
            game, "library_road", &steps) ||
        game->area != 8)
        return false;
    visited |= UINT32_C(1) << 8;
    if (!walk_and_interact_for_test(
            game, "overdue_slot", &steps) ||
        game->area != 9 || game->story_stage != 9)
        return false;
    visited |= UINT32_C(1) << 9;
    if (!walk_and_interact_for_test(
            game, "second_plan_booth", &steps) ||
        game->story_stage != 10 ||
        !walk_and_interact_for_test(
            game, "office_gate", &steps) ||
        game->area != 10)
        return false;
    visited |= UINT32_C(1) << 10;
    if (!walk_and_interact_for_test(
            game, "public_comment_terminal", &steps) ||
        game->area != 11 || game->story_stage != 11)
        return false;
    visited |= UINT32_C(1) << 11;
    if (!walk_and_interact_for_test(
            game, "dead_letter_sorter", &steps) ||
        game->story_stage != 12 ||
        !walk_and_interact_for_test(
            game, "listening_machine", &steps))
        return false;
    if (!game->campaign_complete ||
        game->mode != GAME_MODE_COMPLETE ||
        game->milestone_flags != pb_campaign_milestone_mask_all())
        return false;
    if (area_mask) *area_mask = visited;
    if (traversal_steps) *traversal_steps = steps;
    return true;
}

bool pb_run_authored_campaign(game_state *game)
{
    return pb_run_authored_campaign_route(game, NULL, NULL);
}

uint32_t pb_replay_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    return hash * UINT32_C(16777619);
}
