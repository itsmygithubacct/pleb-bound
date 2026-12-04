#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

typedef struct field_navigation_context {
    const game_state *game;
    int field_index;
    int goal_x;
    int goal_y;
    bool allow_goal;
} field_navigation_context;

int pb_field_distance(int left_x, int left_y, int right_x, int right_y)
{
    int dx = left_x - right_x;
    int dy = left_y - right_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx + dy;
}

bool pb_field_cell_reserved(int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    size_t index;
    if (!area) return true;
    if (area->start_x == x && area->start_y == y) return true;
    if (area->destination_x == x && area->destination_y == y) return true;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        if (object->area == area_index &&
            object->x == x && object->y == y)
            return true;
        if (object->area == area_index &&
            (object->roles & PLEB_OBJECT_ROLE_MOVEMENT) != UINT32_C(0) &&
            object->move_x == x && object->move_y == y)
            return true;
        if (object->script == PLEB_SCRIPT_DOOR &&
            object->target_area == area_index &&
            object->target_x == x && object->target_y == y)
            return true;
    }
    return false;
}

bool pb_field_enemy_active(const pleb_field_enemy_state *field)
{
    return field && field->mode != PLEB_FIELD_DESPAWN;
}

bool pb_field_cells_visible(
    const game_state *game, int area_index, int start_x, int start_y,
    int end_x, int end_y)
{
    int delta_x = start_x < end_x ? end_x - start_x : start_x - end_x;
    int step_x = start_x < end_x ? 1 : -1;
    int delta_y = start_y < end_y ? start_y - end_y : end_y - start_y;
    int step_y = start_y < end_y ? 1 : -1;
    int error = delta_x + delta_y;
    int x = start_x;
    int y = start_y;
    for (;;) {
        int doubled_error;
        if (x == end_x && y == end_y) return true;
        doubled_error = error * 2;
        if (doubled_error >= delta_y) {
            error += delta_y;
            x += step_x;
        }
        if (doubled_error <= delta_x) {
            error += delta_x;
            y += step_y;
        }
        if (x == end_x && y == end_y) return true;
        if (!pb_tile_walkable_for_game(game, area_index, x, y) ||
            pb_field_cell_reserved(area_index, x, y))
            return false;
    }
}

bool pb_field_join_geometry(const game_state *game, int source_index,
                                int candidate_index)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_field_enemy_def *candidate = pleb_field_enemy(candidate_index);
    const pleb_field_enemy_state *source_state;
    const pleb_field_enemy_state *candidate_state;
    if (!game || !source || !candidate || source_index == candidate_index ||
        source->area != candidate->area)
        return false;
    source_state = &game->field_enemies[source_index];
    candidate_state = &game->field_enemies[candidate_index];
    return pb_field_distance(
               source_state->x, source_state->y,
               candidate_state->x, candidate_state->y) <=
           PLEB_FIELD_JOIN_RADIUS &&
           pb_field_cells_visible(
               game, source->area, source_state->x, source_state->y,
               candidate_state->x, candidate_state->y);
}

bool game_field_enemies_can_join(const game_state *game, int source_index,
                                 int candidate_index)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_field_enemy_def *candidate = pleb_field_enemy(candidate_index);
    const pleb_group_def *source_group;
    const pleb_group_def *candidate_group;
    const pleb_field_enemy_state *source_state;
    const pleb_field_enemy_state *candidate_state;
    if (!game || !source || !candidate || source_index == candidate_index)
        return false;
    source_group = pleb_group(
        pleb_field_enemy_group(source_index, game->story_stage));
    candidate_group = pleb_group(
        pleb_field_enemy_group(candidate_index, game->story_stage));
    source_state = &game->field_enemies[source_index];
    candidate_state = &game->field_enemies[candidate_index];
    return source_group && candidate_group &&
           source_group->enemy_count < PLEB_ENEMY_SLOTS &&
           candidate_group->enemy_count > 0 &&
           source_group->join_family && candidate_group->join_family &&
           strcmp(source_group->join_family,
                  candidate_group->join_family) == 0 &&
           pb_field_enemy_active(source_state) &&
           pb_field_enemy_active(candidate_state) &&
           candidate_state->mode != PLEB_FIELD_FLEE &&
           pb_field_join_geometry(game, source_index, candidate_index);
}

static int field_enemy_at(const game_state *game, int area_index, int x, int y,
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
        if (field->x == x && field->y == y) return (int)index;
    }
    return -1;
}

void pb_keep_followers_clear_of_field_enemies(game_state *game)
{
    static const int offsets[5][2] = {
        {0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    pleb_follower_state predecessor;
    int slot;
    if (!game) return;
    predecessor = pb_follower_leader_state(game);
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        pleb_follower_state *follower = &game->followers[slot];
        int candidate;
        if (!pb_follower_slot_active(game, slot)) {
            *follower = pb_follower_leader_state(game);
            continue;
        }
        if (field_enemy_at(
                game, game->area, follower->x, follower->y, -1) < 0 &&
            pb_tile_walkable_for_game(
                game, game->area, follower->x, follower->y) &&
            pb_field_distance(
                predecessor.x, predecessor.y,
                follower->x, follower->y) <= 1) {
            predecessor = *follower;
            continue;
        }
        for (candidate = 0; candidate < 5; ++candidate) {
            int x = predecessor.x + offsets[candidate][0];
            int y = predecessor.y + offsets[candidate][1];
            if (!pb_tile_walkable_for_game(game, game->area, x, y) ||
                field_enemy_at(game, game->area, x, y, -1) >= 0)
                continue;
            follower->x = x;
            follower->y = y;
            follower->facing = predecessor.facing;
            break;
        }
        predecessor = *follower;
    }
}

static bool field_navigation_walkable(void *context, kilix_world_cell cell)
{
    const field_navigation_context *navigation = context;
    const pleb_field_enemy_def *definition;
    if (!navigation || !navigation->game) return false;
    definition = pleb_field_enemy(navigation->field_index);
    if (!definition ||
        !pb_tile_walkable_for_game(
            navigation->game, definition->area,
            (int)cell.x, (int)cell.y))
        return false;
    if (pb_field_distance(
            (int)cell.x, (int)cell.y,
            definition->x, definition->y) >
        definition->leash_radius)
        return false;
    if (pb_field_hazard_at(
            definition->area, (int)cell.x, (int)cell.y))
        return false;
    if (pb_field_cell_reserved(definition->area, (int)cell.x, (int)cell.y))
        return false;
    if (field_enemy_at(navigation->game, definition->area,
                       (int)cell.x, (int)cell.y,
                       navigation->field_index) >= 0)
        return false;
    if (navigation->allow_goal &&
        (int)cell.x == navigation->goal_x &&
        (int)cell.y == navigation->goal_y)
        return true;
    return !pb_follower_at(
        navigation->game, definition->area, (int)cell.x, (int)cell.y);
}

static bool field_path_step(const game_state *game, int field_index,
                            int goal_x, int goal_y, bool allow_goal,
                            int *next_x, int *next_y)
{
    field_navigation_context context = {
        game, field_index, goal_x, goal_y, allow_goal
    };
    const pleb_field_enemy_state *field;
    const pleb_area_def *area;
    kilix_world_grid grid;
    kilix_world_search search;
    uint32_t heap[GAME_FIELD_CELL_COUNT];
    size_t positions[GAME_FIELD_CELL_COUNT];
    uint32_t distance[GAME_FIELD_CELL_COUNT];
    size_t previous[GAME_FIELD_CELL_COUNT];
    uint8_t closed[GAME_FIELD_CELL_COUNT];
    kilix_world_cell path[GAME_FIELD_CELL_COUNT];
    size_t path_count = 0u;
    if (!game || !next_x || !next_y ||
        field_index < 0 ||
        (size_t)field_index >= PLEB_FIELD_ENEMY_COUNT)
        return false;
    field = &game->field_enemies[field_index];
    area = pleb_area(PLEB_FIELD_ENEMIES[field_index].area);
    if (!area) return false;
    if (kilix_world_grid_init(
            &grid, area->width, area->height, &context,
            field_navigation_walkable, NULL, NULL) != KILIX_WORLD_OK ||
        kilix_world_search_bind(
            &search, heap, positions, distance, previous, closed,
            GAME_FIELD_CELL_COUNT) != KILIX_WORLD_OK ||
        kilix_world_find_path(
            &grid,
            (kilix_world_cell){(int32_t)field->x, (int32_t)field->y},
            (kilix_world_cell){(int32_t)goal_x, (int32_t)goal_y},
            &search, path, GAME_FIELD_CELL_COUNT, &path_count, NULL) !=
            KILIX_WORLD_OK ||
        path_count < 2u)
        return false;
    *next_x = (int)path[1].x;
    *next_y = (int)path[1].y;
    return true;
}

static void field_facing_vector(game_player_facing facing, int *dx, int *dy)
{
    *dx = 0;
    *dy = 0;
    if (facing == GAME_PLAYER_LEFT) *dx = -1;
    else if (facing == GAME_PLAYER_RIGHT) *dx = 1;
    else if (facing == GAME_PLAYER_UP) *dy = -1;
    else if (facing == GAME_PLAYER_DOWN) *dy = 1;
}

game_player_facing pb_field_facing_from_step(
    game_player_facing fallback, int dx, int dy)
{
    if (dx < 0) return GAME_PLAYER_LEFT;
    if (dx > 0) return GAME_PLAYER_RIGHT;
    if (dy < 0) return GAME_PLAYER_UP;
    if (dy > 0) return GAME_PLAYER_DOWN;
    return fallback;
}

int pb_maximum_party_level(const game_state *game)
{
    int level = 1;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            level = pb_maximum_int(level, game->party[index].level);
    return level;
}

static bool party_safe_for_instant_victory(const game_state *game)
{
    bool joined = false;
    int index;
    if (!game) return false;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        joined = true;
        member = &game->party[index];
        if (game_member_vital_state(game, index) != PLEB_VITAL_READY ||
            pb_condition_is_curable(member->condition))
            return false;
    }
    return joined;
}

bool pb_group_allows_instant_victory(const pleb_group_def *group)
{
    return group && !group->boss && !group->dangerous &&
           !group->status_critical;
}

bool game_field_instant_victory_eligible(
    const game_state *game, int field_index,
    pleb_encounter_advantage advantage)
{
    const pleb_field_enemy_def *field = pleb_field_enemy(field_index);
    const pleb_group_def *group;
    if (!game || !field || game->mode != GAME_MODE_WORLD ||
        advantage < PLEB_ADVANTAGE_NORMAL ||
        advantage >= PLEB_ADVANTAGE_COUNT ||
        advantage == PLEB_ADVANTAGE_ENEMY ||
        !pb_field_enemy_active(&game->field_enemies[field_index]) ||
        !party_safe_for_instant_victory(game))
        return false;
    group = pleb_group(
        pleb_field_enemy_group(field_index, game->story_stage));
    return pb_group_allows_instant_victory(group) &&
           pb_maximum_party_level(game) >=
               field->flee_level + PLEB_FIELD_INSTANT_LEVEL_MARGIN;
}

int pb_proportional_group_reward(int reward, int enemy_count)
{
    if (reward <= 0 || enemy_count <= 0) return 0;
    return (reward + enemy_count - 1) / enemy_count;
}

static bool build_field_encounter_plan(
    const game_state *game, int source_index,
    pleb_encounter_advantage advantage, field_encounter_plan *plan)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_group_def *source_group;
    size_t index;
    int enemy;
    int source_group_index;
    if (!game || !source || !plan) return false;
    source_group_index =
        pleb_field_enemy_group(source_index, game->story_stage);
    source_group = pleb_group(source_group_index);
    if (!source_group || source_group->enemy_count < 1 ||
        source_group->enemy_count > PLEB_ENEMY_SLOTS)
        return false;
    (void)memset(plan, 0, sizeof *plan);
    for (enemy = 0; enemy < PLEB_ENEMY_SLOTS; ++enemy)
        plan->enemy_kinds[enemy] = -1;
    plan->source_index = source_index;
    plan->group_index = source_group_index;
    plan->enemy_count = source_group->enemy_count;
    for (enemy = 0; enemy < source_group->enemy_count; ++enemy)
        plan->enemy_kinds[enemy] = source_group->enemies[enemy];
    plan->cash_reward = source_group->cash;
    plan->xp_reward = source_group->xp;
    plan->actor_mask =
        UINT32_C(1) << (unsigned int)source_index;
    plan->actor_count = 1;
    plan->instant_victory =
        game_field_instant_victory_eligible(
            game, source_index, advantage);
    for (index = 0u;
         index < PLEB_FIELD_ENEMY_COUNT &&
         plan->actor_count < PLEB_FIELD_ENCOUNTER_ACTOR_CAP &&
         plan->enemy_count < PLEB_ENEMY_SLOTS;
         ++index) {
        const pleb_group_def *candidate_group;
        int contribution;
        if ((int)index == source_index ||
            !game_field_enemies_can_join(
                game, source_index, (int)index))
            continue;
        candidate_group = pleb_group(
            pleb_field_enemy_group((int)index, game->story_stage));
        if (!candidate_group) return false;
        contribution = candidate_group->enemies[0];
        if (!pleb_enemy(contribution)) return false;
        plan->enemy_kinds[plan->enemy_count++] = contribution;
        plan->cash_reward = pb_capped_add(
            plan->cash_reward,
            pb_proportional_group_reward(
                candidate_group->cash, candidate_group->enemy_count),
            PLEB_MAX_CASH);
        plan->xp_reward = pb_capped_add(
            plan->xp_reward,
            pb_proportional_group_reward(
                candidate_group->xp, candidate_group->enemy_count),
            PLEB_MAX_XP);
        plan->actor_mask |=
            UINT32_C(1) << (unsigned int)index;
        plan->actor_count++;
        if (!game_field_instant_victory_eligible(
                game, (int)index, advantage))
            plan->instant_victory = false;
    }
    return true;
}

static void despawn_field_encounter_actors(
    game_state *game, const field_encounter_plan *plan)
{
    size_t index;
    if (!game || !plan) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        pleb_field_enemy_state *field;
        if ((plan->actor_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        field = &game->field_enemies[index];
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps =
            PLEB_FIELD_ENEMIES[index].respawn_steps;
    }
}

void pb_reset_field_enemy(game_state *game, int field_index)
{
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field;
    if (!game || !definition || field_index < 0 ||
        field_index >= PLEB_FIELD_ENEMY_SLOTS)
        return;
    field = &game->field_enemies[field_index];
    (void)memset(field, 0, sizeof *field);
    field->x = definition->x;
    field->y = definition->y;
    field->facing = (game_player_facing)(field_index % 4);
    field->mode = PLEB_FIELD_IDLE;
}

void pb_initialize_field_enemies(game_state *game)
{
    size_t index;
    if (!game) return;
    (void)memset(game->field_enemies, 0, sizeof game->field_enemies);
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index)
        pb_reset_field_enemy(game, (int)index);
    game->field_encounter_enemy = -1;
    game->field_encounter_mask = UINT32_C(0);
}

void pb_defer_legacy_field_spawn_conflicts(game_state *game)
{
    size_t index;
    if (!game) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area != game->area ||
            field->x != game->player_x || field->y != game->player_y)
            continue;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = 1;
    }
}

void pb_migrate_pre_expansion_maple_field_enemies(game_state *game)
{
    static const int old_home_x[2] = {17, 12};
    static const int old_home_y[2] = {3, 3};
    int index;
    if (!game) return;
    for (index = 0; index < 2; ++index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        int candidate_x =
            definition->x + field->x - old_home_x[index];
        int candidate_y =
            definition->y + field->y - old_home_y[index];
        bool candidate_valid =
            pb_field_distance(
                candidate_x, candidate_y,
                definition->x, definition->y) <=
                definition->leash_radius &&
            pb_tile_walkable_for_game(
                game, definition->area, candidate_x, candidate_y) &&
            (field->mode == PLEB_FIELD_DESPAWN ||
             (!pb_field_hazard_at(
                  definition->area, candidate_x, candidate_y) &&
              !pb_field_cell_reserved(
                  definition->area, candidate_x, candidate_y)));
        field->x = candidate_valid ? candidate_x : definition->x;
        field->y = candidate_valid ? candidate_y : definition->y;
    }
}

static bool maple_collision_revision_cell(int x, int y)
{
    return
        (x >= 5 && x <= 14 && y >= 1 && y <= 6) ||
        (x >= 21 && x <= 31 && y >= 1 && y <= 6) ||
        (x >= 4 && x <= 10 && y >= 10 && y <= 15) ||
        (x >= 27 && x <= 37 && y >= 9 && y <= 15) ||
        (y == 18 && x >= 12 && x <= 24) ||
        ((y == 19 || y == 20) && x >= 11 && x <= 24) ||
        (y == 21 && x >= 12 && x <= 23);
}

static bool maple_migration_destination(
    const game_state *game, int origin_x, int origin_y,
    int *destination_x, int *destination_y)
{
    const pleb_area_def *area = pleb_area(0);
    int distance;
    if (!game || !area || !destination_x || !destination_y)
        return false;
    for (distance = 1;
         distance < area->width + area->height;
         ++distance) {
        int vertical;
        for (vertical = -distance;
             vertical <= distance;
             ++vertical) {
            int horizontal =
                distance - (vertical < 0 ? -vertical : vertical);
            int side;
            for (side = 0; side < (horizontal == 0 ? 1 : 2); ++side) {
                int candidate_x =
                    origin_x + (side == 0 ? -horizontal : horizontal);
                int candidate_y = origin_y + vertical;
                if (candidate_x < 0 || candidate_x >= area->width ||
                    candidate_y < 0 || candidate_y >= area->height ||
                    !pb_tile_walkable_for_game(
                        game, 0, candidate_x, candidate_y) ||
                    pb_field_hazard_at(0, candidate_x, candidate_y) ||
                    pb_field_cell_reserved(0, candidate_x, candidate_y))
                    continue;
                *destination_x = candidate_x;
                *destination_y = candidate_y;
                return true;
            }
        }
    }
    return false;
}

void pb_migrate_maple_collision_revision(game_state *game)
{
    bool regroup = false;
    size_t index;
    int migrated_x;
    int migrated_y;
    if (!game) return;
    if (game->area == 0 &&
        !pb_tile_walkable_for_game(
            game, 0, game->player_x, game->player_y) &&
        maple_collision_revision_cell(
            game->player_x, game->player_y) &&
        maple_migration_destination(
            game, game->player_x, game->player_y,
            &migrated_x, &migrated_y)) {
        game->player_x = migrated_x;
        game->player_y = migrated_y;
        pb_field_reset_player_subcell(game);
        regroup = true;
    }
    if (game->area == 0)
        for (index = 0u;
             index < PLEB_FOLLOWER_SLOTS;
             ++index)
            if (!pb_tile_walkable_for_game(
                    game, 0,
                    game->followers[index].x,
                    game->followers[index].y) &&
                maple_collision_revision_cell(
                    game->followers[index].x,
                    game->followers[index].y))
                regroup = true;
    if (regroup) pb_rejoin_followers(game);
    if (game->checkpoint_area == 0 &&
        !pb_tile_walkable_for_game(
            game, 0, game->checkpoint_x, game->checkpoint_y) &&
        maple_collision_revision_cell(
            game->checkpoint_x, game->checkpoint_y) &&
        maple_migration_destination(
            game, game->checkpoint_x, game->checkpoint_y,
            &migrated_x, &migrated_y)) {
        game->checkpoint_x = migrated_x;
        game->checkpoint_y = migrated_y;
    }
    for (index = 0u;
         index < PLEB_FIELD_ENEMY_COUNT;
         ++index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area != 0 ||
            pb_tile_walkable_for_game(
                game, 0, field->x, field->y) ||
            !maple_collision_revision_cell(field->x, field->y))
            continue;
        field->x = definition->x;
        field->y = definition->y;
        if (field->mode == PLEB_FIELD_DESPAWN) {
            field->wait_steps = 0;
            if (field->respawn_steps < 1 ||
                field->respawn_steps > definition->respawn_steps)
                field->respawn_steps = 1;
        } else {
            field->respawn_steps = 0;
        }
    }
    for (index = 0u;
         index < PLEB_FIELD_ENEMY_COUNT;
         ++index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area != game->area ||
            field->mode == PLEB_FIELD_DESPAWN ||
            ((field->x != game->player_x ||
              field->y != game->player_y) &&
             !pb_follower_at(
                 game, game->area, field->x, field->y)))
            continue;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = 1;
    }
}

void pb_clear_field_encounter(game_state *game)
{
    if (!game) return;
    game->field_encounter_enemy = -1;
    game->field_encounter_mask = UINT32_C(0);
    game->encounter_cash_reward = 0;
    game->encounter_xp_reward = 0;
}

pleb_encounter_advantage pb_field_player_contact_advantage(
    const pleb_field_enemy_state *field, int dx, int dy)
{
    int facing_x;
    int facing_y;
    if (!field) return PLEB_ADVANTAGE_NORMAL;
    field_facing_vector(field->facing, &facing_x, &facing_y);
    return dx == facing_x && dy == facing_y ?
           PLEB_ADVANTAGE_PARTY : PLEB_ADVANTAGE_NORMAL;
}

static pleb_encounter_advantage field_enemy_contact_advantage(
    const game_state *game, int dx, int dy)
{
    int facing_x;
    int facing_y;
    if (!game) return PLEB_ADVANTAGE_NORMAL;
    field_facing_vector(game->player_facing, &facing_x, &facing_y);
    return dx == facing_x && dy == facing_y ?
           PLEB_ADVANTAGE_ENEMY : PLEB_ADVANTAGE_NORMAL;
}

game_event pb_begin_field_encounter(
    game_state *game, int field_index, pleb_encounter_advantage advantage)
{
    field_encounter_plan plan;
    game_state previous;
    game_event event;
    size_t index;
    int joined_index = -1;
    if (!game || game->mode != GAME_MODE_WORLD ||
        !build_field_encounter_plan(
            game, field_index, advantage, &plan))
        return GAME_EVENT_NONE;
    previous = *game;
    despawn_field_encounter_actors(game, &plan);
    if (plan.instant_victory) {
        event = pb_complete_instant_field_encounter(game, &plan);
        if (event != GAME_EVENT_INSTANT_VICTORY) *game = previous;
        return event;
    }
    event = pb_begin_composite_group(
        game, plan.group_index, -1, advantage,
        plan.enemy_kinds, plan.enemy_count,
        plan.cash_reward, plan.xp_reward);
    if (event != GAME_EVENT_ENCOUNTER) {
        *game = previous;
        return event;
    }
    game->field_encounter_enemy = field_index;
    game->field_encounter_mask = plan.actor_mask;
    game->encounter_cash_reward = plan.cash_reward;
    game->encounter_xp_reward = plan.xp_reward;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index)
        if ((int)index != field_index &&
            (plan.actor_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u) {
            joined_index = (int)index;
            break;
        }
    if (joined_index >= 0) {
        const pleb_group_def *joined_group = pleb_group(
            pleb_field_enemy_group(joined_index, game->story_stage));
        const pleb_enemy_def *joined_enemy =
            joined_group && joined_group->enemy_count > 0 ?
            pleb_enemy(joined_group->enemies[0]) : NULL;
        const char *opening =
            advantage == PLEB_ADVANTAGE_PARTY ? "PARTY OPENING" :
            advantage == PLEB_ADVANTAGE_ENEMY ? "ENEMY AMBUSH" :
                                                "EVEN OPENING";
        (void)snprintf(
            game->message, sizeof game->message,
            "ENEMY JOIN! %s joins the %s (%d complaints).",
            joined_enemy ? joined_enemy->name : "A nearby grievance",
            opening, game->enemy_count);
        pb_clear_battle_log(game);
        pb_push_battle_log(game);
        return GAME_EVENT_ENEMY_JOIN;
    }
    if (advantage == PLEB_ADVANTAGE_PARTY)
        return GAME_EVENT_PARTY_ADVANTAGE;
    if (advantage == PLEB_ADVANTAGE_ENEMY)
        return GAME_EVENT_ENEMY_ADVANTAGE;
    return GAME_EVENT_ENCOUNTER;
}

static game_event move_field_enemy(game_state *game, int field_index,
                                   int next_x, int next_y)
{
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    field_collision_box player_box;
    field_collision_box next_box;
    int player_anchor_x;
    int player_anchor_y;
    int dx = next_x - field->x;
    int dy = next_y - field->y;
    field->facing = pb_field_facing_from_step(field->facing, dx, dy);
    if (game->area == PLEB_FIELD_ENEMIES[field_index].area) {
        pb_field_player_anchor(game, &player_anchor_x, &player_anchor_y);
        player_box = pb_field_player_box_at(player_anchor_x, player_anchor_y);
        next_box = pb_field_character_box_at_cell(next_x, next_y);
        if (pb_field_boxes_intersect(player_box, next_box))
            return pb_begin_field_encounter(
                game, field_index,
                field_enemy_contact_advantage(game, dx, dy));
    }
    field->x = next_x;
    field->y = next_y;
    return GAME_EVENT_NONE;
}

static bool field_neighbor_available(const game_state *game, int field_index,
                                     int x, int y)
{
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    return definition &&
           pb_tile_walkable_for_game(game, definition->area, x, y) &&
           !pb_field_hazard_at(definition->area, x, y) &&
           !pb_field_cell_reserved(definition->area, x, y) &&
           field_enemy_at(game, definition->area, x, y, field_index) < 0 &&
           !pb_follower_at(game, definition->area, x, y);
}

static void patrol_field_enemy(game_state *game, int field_index)
{
    static const int directions[4][2] = {
        {0, -1}, {-1, 0}, {1, 0}, {0, 1}
    };
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    unsigned int start = pb_next_random(game) % UINT32_C(4);
    unsigned int offset;
    for (offset = 0u; offset < 4u; ++offset) {
        unsigned int direction = (start + offset) % 4u;
        int next_x = field->x + directions[direction][0];
        int next_y = field->y + directions[direction][1];
        if (pb_field_distance(next_x, next_y,
                           definition->x, definition->y) >
                definition->patrol_radius ||
            !field_neighbor_available(game, field_index, next_x, next_y))
            continue;
        (void)move_field_enemy(game, field_index, next_x, next_y);
        break;
    }
    field->mode = PLEB_FIELD_IDLE;
    field->wait_steps = 0;
}

static void flee_field_enemy(game_state *game, int field_index)
{
    static const int directions[4][2] = {
        {0, -1}, {-1, 0}, {1, 0}, {0, 1}
    };
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    unsigned int start = pb_next_random(game) % UINT32_C(4);
    int best_x = field->x;
    int best_y = field->y;
    int best_distance =
        pb_field_distance(field->x, field->y, game->player_x, game->player_y);
    unsigned int offset;
    for (offset = 0u; offset < 4u; ++offset) {
        unsigned int direction = (start + offset) % 4u;
        int next_x = field->x + directions[direction][0];
        int next_y = field->y + directions[direction][1];
        int distance;
        if (pb_field_distance(next_x, next_y,
                           definition->x, definition->y) >
                definition->leash_radius ||
            !field_neighbor_available(game, field_index, next_x, next_y))
            continue;
        distance =
            pb_field_distance(next_x, next_y, game->player_x, game->player_y);
        if (distance > best_distance) {
            best_x = next_x;
            best_y = next_y;
            best_distance = distance;
        }
    }
    if (best_x == field->x && best_y == field->y) {
        field->mode = PLEB_FIELD_RETURN;
        field->wait_steps = 0;
    } else {
        (void)move_field_enemy(game, field_index, best_x, best_y);
    }
}

void pb_respawn_field_enemies(game_state *game)
{
    size_t index;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        pleb_field_enemy_state *field = &game->field_enemies[index];
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        if (field->mode != PLEB_FIELD_DESPAWN) continue;
        if (field->respawn_steps > 0) field->respawn_steps--;
        if (field->respawn_steps > 0) continue;
        if (field_enemy_at(game, definition->area,
                           definition->x, definition->y, (int)index) >= 0 ||
            pb_follower_at(
                game, definition->area, definition->x, definition->y)) {
            field->respawn_steps = 1;
            continue;
        }
        pb_reset_field_enemy(game, (int)index);
    }
}

game_event pb_advance_field_enemies(game_state *game)
{
    game_event notice_event = GAME_EVENT_NONE;
    size_t index;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    pb_ensure_follower_leader_synced(game);
    pb_respawn_field_enemies(game);
    pb_keep_followers_clear_of_field_enemies(game);
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        int distance;
        int next_x;
        int next_y;
        game_event event;
        if (definition->area != game->area || !pb_field_enemy_active(field))
            continue;
        distance = pb_field_distance(
            field->x, field->y, game->player_x, game->player_y);
        if ((field->mode == PLEB_FIELD_IDLE ||
             field->mode == PLEB_FIELD_PATROL ||
             field->mode == PLEB_FIELD_RETURN) &&
            distance <= definition->notice_radius) {
            field->wait_steps = 0;
            field->facing = pb_field_facing_from_step(
                field->facing, game->player_x - field->x,
                game->player_y - field->y);
            if (pb_maximum_party_level(game) >= definition->flee_level) {
                field->mode = PLEB_FIELD_FLEE;
                if (notice_event == GAME_EVENT_NONE)
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s notices the party and decides elsewhere is safer.",
                        pleb_enemy(
                            PLEB_GROUPS[pleb_field_enemy_group(
                                (int)index, game->story_stage)]
                                .enemies[0])->name);
            } else {
                field->mode = PLEB_FIELD_NOTICE;
                if (notice_event == GAME_EVENT_NONE)
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s notices the party!",
                        pleb_enemy(
                            PLEB_GROUPS[pleb_field_enemy_group(
                                (int)index, game->story_stage)]
                                .enemies[0])->name);
            }
            notice_event = GAME_EVENT_NOTICE;
            continue;
        }
        if (field->mode == PLEB_FIELD_IDLE) {
            field->wait_steps++;
            if (field->wait_steps >= definition->pace) {
                field->mode = PLEB_FIELD_PATROL;
                field->wait_steps = 0;
            }
        } else if (field->mode == PLEB_FIELD_PATROL) {
            patrol_field_enemy(game, (int)index);
        } else if (field->mode == PLEB_FIELD_NOTICE) {
            field->mode = PLEB_FIELD_CHASE;
            field->wait_steps = 0;
        } else if (field->mode == PLEB_FIELD_CHASE) {
            if (pb_field_distance(field->x, field->y,
                               definition->x, definition->y) >=
                    definition->leash_radius) {
                field->mode = PLEB_FIELD_RETURN;
                field->wait_steps = 0;
                continue;
            }
            if (field_path_step(
                    game, (int)index, game->player_x, game->player_y,
                    true, &next_x, &next_y)) {
                event = move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (event != GAME_EVENT_NONE) {
                    pb_keep_followers_clear_of_field_enemies(game);
                    return event;
                }
            }
            if (game->mode == GAME_MODE_WORLD &&
                pb_field_distance(field->x, field->y,
                               definition->x, definition->y) <
                    definition->leash_radius &&
                field_path_step(
                    game, (int)index, game->player_x, game->player_y,
                    true, &next_x, &next_y)) {
                event = move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (event != GAME_EVENT_NONE) {
                    pb_keep_followers_clear_of_field_enemies(game);
                    return event;
                }
            }
        } else if (field->mode == PLEB_FIELD_FLEE) {
            if (distance > definition->notice_radius + 1 ||
                pb_field_distance(field->x, field->y,
                               definition->x, definition->y) >=
                    definition->leash_radius) {
                field->mode = PLEB_FIELD_RETURN;
                field->wait_steps = 0;
            } else {
                flee_field_enemy(game, (int)index);
            }
        } else if (field->mode == PLEB_FIELD_RETURN) {
            if (field->x == definition->x &&
                field->y == definition->y) {
                field->mode = PLEB_FIELD_IDLE;
                field->wait_steps = 0;
            } else if (field_path_step(
                           game, (int)index,
                           definition->x, definition->y,
                           false, &next_x, &next_y)) {
                (void)move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (field->x == definition->x &&
                    field->y == definition->y) {
                    field->mode = PLEB_FIELD_IDLE;
                    field->wait_steps = 0;
                }
            }
        }
    }
    pb_keep_followers_clear_of_field_enemies(game);
    return notice_event;
}

/* Cells that were open in earlier releases and are blocked now: Maple
 * Loop's old doorway corridors (walled when the doors moved onto the painted
 * doorways in 0.2.4) and everything under the now-solid parked vehicles. */
static bool cell_closed_by_layout_change(int area_index, int x, int y)
{
    static const int maple_closed[][2] = {
        {9, 5}, {10, 5}, {9, 6}, {5, 13}, {5, 14}, {5, 15}, {6, 13},
        {33, 13}, {33, 14}, {33, 15}, {34, 13}
    };
    size_t index;
    if (game_field_vehicle_blocks_cell(area_index, x, y)) return true;
    if (area_index != 0) return false;
    for (index = 0u;
         index < sizeof maple_closed / sizeof maple_closed[0]; ++index)
        if (maple_closed[index][0] == x && maple_closed[index][1] == y)
            return true;
    return false;
}

static bool settle_nearest_walkable(
    const game_state *game, int area_index, int *x, int *y)
{
    const pleb_area_def *area = pleb_area(area_index);
    int radius;
    if (!game || !area || !x || !y) return false;
    if (pb_tile_walkable_for_game(game, area_index, *x, *y)) return true;
    for (radius = 1; radius < area->width + area->height; ++radius) {
        int dy;
        for (dy = -radius; dy <= radius; ++dy) {
            int span = radius - (dy < 0 ? -dy : dy);
            int candidates[2];
            int count = span == 0 ? 1 : 2;
            int pick;
            candidates[0] = *x - span;
            candidates[1] = *x + span;
            for (pick = 0; pick < count; ++pick) {
                int cx = candidates[pick];
                int cy = *y + dy;
                if (pb_tile_walkable_for_game(game, area_index, cx, cy) &&
                    !pb_field_hazard_at(area_index, cx, cy)) {
                    *x = cx;
                    *y = cy;
                    return true;
                }
            }
        }
    }
    return false;
}

/* Maps change between releases (Maple Loop's doors moved onto the painted
 * doorways; the parked bus and car became solid). A save taken on a cell
 * that is no longer walkable settles onto the nearest open cell instead of
 * being rejected as corrupt. Saves on still-open cells are untouched. */
void pb_settle_saved_positions(game_state *game)
{
    size_t index;
    bool moved = false;
    if (!game || !pleb_area(game->area)) return;
    if (cell_closed_by_layout_change(
            game->area, game->player_x, game->player_y) &&
        settle_nearest_walkable(
            game, game->area, &game->player_x, &game->player_y)) {
        pb_field_reset_player_subcell(game);
        moved = true;
    }
    if (pleb_area(game->checkpoint_area) &&
        cell_closed_by_layout_change(
            game->checkpoint_area, game->checkpoint_x, game->checkpoint_y))
        (void)settle_nearest_walkable(
            game, game->checkpoint_area,
            &game->checkpoint_x, &game->checkpoint_y);
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        if (!cell_closed_by_layout_change(
                definition->area, field->x, field->y))
            continue;
        field->x = definition->x;
        field->y = definition->y;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = 1;
    }
    for (index = 0u; !moved && index < PLEB_FOLLOWER_SLOTS; ++index)
        if (cell_closed_by_layout_change(
                game->area, game->followers[index].x,
                game->followers[index].y))
            moved = true;
    if (moved) {
        pb_rejoin_followers(game);
        pb_defer_legacy_field_spawn_conflicts(game);
    }
}
