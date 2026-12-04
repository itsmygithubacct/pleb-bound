#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static bool field_navigation_player_walkable(
    void *context, kilix_world_cell cell)
{
    const game_state *game = context;
    return game && pb_field_box_static_clear(
        game, game->area,
        pb_field_character_box_at_cell((int)cell.x, (int)cell.y));
}

static bool follower_replay_walk_to(
    game_state *game, int target_x, int target_y,
    pleb_field_replay_report *report, char *error, size_t error_size)
{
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
    size_t step;
    if (!game || !report || !(area = pleb_area(game->area)) ||
        kilix_world_grid_init(
            &grid, area->width, area->height, game,
            field_navigation_player_walkable, NULL, NULL) !=
            KILIX_WORLD_OK ||
        kilix_world_search_bind(
            &search, heap, positions, distance, previous, closed,
            GAME_FIELD_CELL_COUNT) != KILIX_WORLD_OK ||
        kilix_world_find_path(
            &grid,
            (kilix_world_cell){
                (int32_t)game->player_x, (int32_t)game->player_y
            },
            (kilix_world_cell){(int32_t)target_x, (int32_t)target_y},
            &search, path, GAME_FIELD_CELL_COUNT, &path_count, NULL) !=
            KILIX_WORLD_OK ||
        path_count < 1u)
        return pb_fail_test(error, error_size,
                         "follower stress path could not be built");
    for (step = 1u; step < path_count; ++step) {
        int dx = (int)path[step].x - game->player_x;
        int dy = (int)path[step].y - game->player_y;
        game_event event = game_move(game, dx, dy);
        if (event == GAME_EVENT_ERROR ||
            game->mode != GAME_MODE_WORLD ||
            !pb_follower_train_valid(game) ||
            !game_validate(game, NULL, 0u))
            return pb_fail_test(error, error_size,
                             "follower train failed on a narrow path");
        report->follower_steps++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0xf1000000) |
            (uint32_t)(unsigned int)(game->player_x & 0xff) << 8 |
            (uint32_t)(unsigned int)(game->player_y & 0xff));
    }
    return true;
}

bool pb_follower_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int waypoints[][2] = {
        {18, 9}, {18, 4}, {10, 4}, {10, 2},
        {2, 2}, {2, 7}, {10, 7}, {18, 7}, {2, 9}
    };
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    const pleb_object_def *mart_door =
        pleb_object(pleb_object_index("mart_door"));
    const pleb_object_def *mart_exit =
        pleb_object(pleb_object_index("mart_exit"));
    int cycle;
    int slot;
    size_t waypoint;
    if (!report) return false;

    if (!mart_door || !mart_exit ||
        mart_door->target_area != mart_exit->area ||
        mart_exit->target_area != mart_door->area)
        return pb_fail_test(error, error_size,
                         "transition follower doors are incomplete");
    game_init(&game);
    game.area = 1;
    game.player_x = 2;
    game.player_y = 9;
    pb_rejoin_followers(&game);
    {
        const pleb_hazard_def *condition_hazard =
            pleb_hazard_for_tile('?');
        if (!condition_hazard ||
            condition_hazard->protection_item < 0)
            return pb_fail_test(error, error_size,
                             "follower route hazard protection is missing");
        game.group_inventory[condition_hazard->protection_item] = 1;
    }
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return pb_fail_test(error, error_size,
                         "full follower train could not form");
    for (cycle = 0; cycle < 4; ++cycle) {
        if (game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_WORLD)
            return pb_fail_test(error, error_size,
                             "follower train could not spread");
        report->follower_steps++;
    }
    if (game.player_x != 6 || game.player_y != 9 ||
        game.followers[PLEB_ROLE_PAL].x != 5 ||
        game.followers[PLEB_ROLE_ODDBALL].x != 4 ||
        game.followers[PLEB_ROLE_INVENTOR].x != 3 ||
        game.followers[PLEB_GUEST_FOLLOWER_SLOT].x != 2 ||
        !pb_follower_train_valid(&game))
        return pb_fail_test(error, error_size,
                         "followers did not form an ordered train");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_TRAIN;

    for (cycle = 0; cycle < 3; ++cycle)
        for (waypoint = 0u;
             waypoint < sizeof waypoints / sizeof waypoints[0];
             ++waypoint)
            if (!follower_replay_walk_to(
                    &game, waypoints[waypoint][0],
                    waypoints[waypoint][1],
                    report, error, error_size))
                return false;
    if (report->follower_steps < 128)
        return pb_fail_test(error, error_size,
                         "follower narrow-path stress was incomplete");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_NARROW;

    if (!game_party_leave(&game, PLEB_ROLE_PAL) ||
        !pb_follower_train_valid(&game) ||
        !game_party_join(&game, PLEB_ROLE_PAL) ||
        !pb_follower_train_valid(&game) ||
        !game_guest_leave(&game) ||
        !pb_follower_train_valid(&game) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        !pb_follower_train_valid(&game) ||
        game.joined_mask != PLEB_PARTY_MASK)
        return pb_fail_test(error, error_size,
                         "party changes broke follower ordering");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_LIFECYCLE;

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        pb_get_u32(payload + 4u) != (uint32_t)GAME_SAVE_VERSION ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !pb_follower_train_valid(&restored))
        return pb_fail_test(error, error_size,
                         "follower train did not survive save/load");
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (restored.followers[slot].x != game.followers[slot].x ||
            restored.followers[slot].y != game.followers[slot].y ||
            restored.followers[slot].facing !=
                game.followers[slot].facing)
            return pb_fail_test(error, error_size,
                             "follower save changed a trail cell");
    pb_put_u32(payload + GAME_V11_USED_BYTES, UINT32_C(0));
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "blocked follower save cell was accepted");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_SAVE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return pb_fail_test(error, error_size,
                         "transition follower train could not form");
    /* Odd cycles walk through the doorways; even cycles use Enter from the
     * step in front of them. Both must regroup the whole train. */
    game.area = mart_door->area;
    game.player_x = mart_door->x;
    game.player_y = mart_door->y + 1;
    pb_rejoin_followers(&game);
    for (cycle = 0; cycle < 32; ++cycle) {
        bool walk_in = (cycle & 1) != 0;
        if ((walk_in ?
                game_move(&game, 0, -1) != GAME_EVENT_DOOR :
                game_action(&game) != GAME_EVENT_DIALOGUE ||
                game_action(&game) != GAME_EVENT_DOOR) ||
            game.area != mart_door->target_area ||
            game.player_x != mart_door->target_x ||
            game.player_y != mart_door->target_y ||
            game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
            !pb_followers_regrouped(&game) ||
            !game_validate(&game, NULL, 0u))
            return pb_fail_test(error, error_size,
                             "followers failed an interior transition");
        report->follower_steps++;
        report->follower_transitions++;
        if ((walk_in ?
                game_move(
                    &game,
                    mart_exit->x - game.player_x,
                    mart_exit->y - game.player_y) != GAME_EVENT_DOOR :
                game_action(&game) != GAME_EVENT_DIALOGUE ||
                game_action(&game) != GAME_EVENT_DOOR) ||
            game.area != mart_exit->target_area ||
            game.player_x != mart_exit->target_x ||
            game.player_y != mart_exit->target_y ||
            game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
            !pb_followers_regrouped(&game) ||
            !game_validate(&game, NULL, 0u))
            return pb_fail_test(error, error_size,
                             "followers failed an exterior transition");
        report->follower_steps++;
        report->follower_transitions++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0xf2000000) |
            (uint32_t)(unsigned int)report->follower_transitions);
    }
    report->follower_mask |= GAME_REPLAY_FOLLOWER_TRANSITION;

    game_init(&game);
    pb_isolate_field_enemy(&game, -1);
    game.field_enemies[0].respawn_steps = 2;
    game.player_x = PLEB_FIELD_ENEMIES[0].x + 1;
    game.player_y = PLEB_FIELD_ENEMIES[0].y;
    pb_rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game.followers[PLEB_ROLE_PAL].x !=
            PLEB_FIELD_ENEMIES[0].x ||
        game.followers[PLEB_ROLE_PAL].y !=
            PLEB_FIELD_ENEMIES[0].y ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_enemies[0].respawn_steps != 1 ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "field actor collided with a follower trail");
    report->follower_steps += 2;
    report->follower_mask |= GAME_REPLAY_FOLLOWER_COLLISION;
    return true;
}

bool pb_field_hazard_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    const pleb_hazard_def *damage = pleb_hazard_for_tile('!');
    const pleb_hazard_def *condition = pleb_hazard_for_tile('?');
    const pleb_hazard_def *cure = pleb_hazard_for_tile('+');
    game_state game;
    game_state restored;
    game_state clear;
    uint8_t payload[GAME_SAVE_BYTES];
    game_event event;
    int index;
    int step;
    if (!report || !damage || !condition || !cure ||
        damage->effect != PLEB_HAZARD_DAMAGE_CONDITION ||
        damage->condition != PLEB_CONDITION_CHILLED ||
        condition->effect != PLEB_HAZARD_CONDITION ||
        condition->condition != PLEB_CONDITION_DIZZY ||
        cure->effect != PLEB_HAZARD_CURE ||
        damage->protection_item < 0 ||
        condition->protection_item < 0)
        return pb_fail_test(error, error_size,
                         "authored field hazard definitions are incomplete");

    game_init(&game);
    game.area = 1;
    game.player_x = 4;
    game.player_y = 9;
    pb_rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        game_move(&game, 1, 0) != GAME_EVENT_HIT)
        return pb_fail_test(error, error_size,
                         "field damage hazard did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp !=
                game.party[index].max_hp - damage->power ||
            game.party[index].condition != PLEB_CONDITION_CHILLED)
            return pb_fail_test(error, error_size,
                             "freezer runoff missed damage or CHILLED");
    if (game.guest.hp != game.guest.max_hp - damage->power ||
        !pb_follower_train_valid(&game) ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "field damage corrupted the traveling party");
    report->hazard_mask |= GAME_REPLAY_HAZARD_DAMAGE;

    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "party could not leave a field hazard");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].target_hp = game.party[index].max_hp;
        game.party[index].condition = PLEB_CONDITION_NONE;
    }
    game.guest.hp = game.guest.max_hp;
    game.party[PLEB_ROLE_KID].body = damage->protection_item;
    if (game_move(&game, 1, 0) != GAME_EVENT_HIT ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        !strstr(game.message, "1 protected"))
        return pb_fail_test(error, error_size,
                         "equipped hazard protection was ignored");
    report->hazard_activations++;
    for (index = 1; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp !=
                game.party[index].max_hp - damage->power ||
            game.party[index].condition != PLEB_CONDITION_CHILLED)
            return pb_fail_test(error, error_size,
                             "hazard protection leaked to another member");
    if (game.party[PLEB_ROLE_KID].condition != PLEB_CONDITION_NONE)
        return pb_fail_test(error, error_size,
                         "Raincoat failed to block CHILLED");
    report->hazard_mask |= GAME_REPLAY_HAZARD_PROTECTION;

    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "protected party could not leave a hazard");
    game.party[PLEB_ROLE_KID].body = -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].target_hp = 2;
        game.party[index].condition = PLEB_CONDITION_NONE;
    }
    game.guest.hp = 2;
    if (game_move(&game, 1, 0) != GAME_EVENT_HIT ||
        game.guest.hp != 1 ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "field damage crossed the one-HP safety floor");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp != 1)
            return pb_fail_test(error, error_size,
                             "core member crossed the hazard safety floor");
    report->hazard_mask |= GAME_REPLAY_HAZARD_SAFETY;

    game_init(&game);
    game.area = 1;
    game.player_x = 8;
    game.player_y = 9;
    pb_rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_move(&game, 1, 0) != GAME_EVENT_STATUS)
        return pb_fail_test(error, error_size,
                         "condition hazard did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition != PLEB_CONDITION_DIZZY)
            return pb_fail_test(error, error_size,
                             "condition hazard missed a joined member");

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.player_x != 9 || restored.player_y != 9)
        return pb_fail_test(error, error_size,
                         "field condition did not survive save/load");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (restored.party[index].condition != PLEB_CONDITION_DIZZY)
            return pb_fail_test(error, error_size,
                             "saved field condition changed");
    report->hazard_mask |= GAME_REPLAY_HAZARD_SAVE;

    clear = restored;
    clear.area = 0;
    clear.player_x = PLEB_FIELD_ENEMIES[0].x - 2;
    clear.player_y = PLEB_FIELD_ENEMIES[0].y;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        clear.party[index].condition = PLEB_CONDITION_NONE;
    pb_rejoin_followers(&clear);
    pb_isolate_field_enemy(&clear, 0);
    clear.field_enemies[0].x = PLEB_FIELD_ENEMIES[0].x - 1;
    clear.field_enemies[0].y = PLEB_FIELD_ENEMIES[0].y;
    clear.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    pb_set_field_replay_level(
        &clear,
        PLEB_FIELD_ENEMIES[0].flee_level +
        PLEB_FIELD_INSTANT_LEVEL_MARGIN);
    if (!game_field_instant_victory_eligible(
            &clear, 0, PLEB_ADVANTAGE_PARTY))
        return pb_fail_test(error, error_size,
                         "safe encounter baseline was not instant");
    game = clear;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        game.party[index].condition = PLEB_CONDITION_DIZZY;
    if (game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_PARTY) ||
        game_move(&game, 0, -1) != GAME_EVENT_PARTY_ADVANTAGE ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_PARTY)
        return pb_fail_test(error, error_size,
                         "field condition did not change encounter policy");
    report->hazard_mask |= GAME_REPLAY_HAZARD_ENCOUNTER;

    game = restored;
    game.party[PLEB_ROLE_PAL].condition = PLEB_CONDITION_INSPIRED;
    for (step = 0; step < 4; ++step) {
        event = game_move(&game, 0, -1);
        if (event == GAME_EVENT_ERROR)
            return pb_fail_test(error, error_size,
                             "DIZZY control could not reach its cure route");
        if (step == 0 &&
            (game.player_x != 10 || game.player_y != 9))
            return pb_fail_test(error, error_size,
                             "DIZZY did not rotate field control");
    }
    report->hazard_activations++;
    if (event != GAME_EVENT_HEAL ||
        game.player_x != 13 || game.player_y != 9)
        return pb_fail_test(error, error_size,
                         "walking cure tile did not activate");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition !=
            (index == PLEB_ROLE_PAL ?
             PLEB_CONDITION_INSPIRED : PLEB_CONDITION_NONE))
            return pb_fail_test(error, error_size,
                             "walking cure missed a joined member");
    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game.player_x != 12 || game.player_y != 9 ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "cured controls did not return to normal");
    report->hazard_mask |=
        GAME_REPLAY_HAZARD_CONTROL | GAME_REPLAY_HAZARD_CURE;

    game_init(&game);
    game.area = 1;
    game.player_x = 8;
    game.player_y = 9;
    game.group_inventory[condition->protection_item] = 1;
    pb_rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_move(&game, 1, 0) != GAME_EVENT_STEP)
        return pb_fail_test(error, error_size,
                         "carried hazard protection did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition != PLEB_CONDITION_NONE)
            return pb_fail_test(error, error_size,
                             "carried protection missed a joined member");

    report->hash = pb_replay_hash_step(
        report->hash,
        UINT32_C(0xf3000000) |
        (uint32_t)(unsigned int)report->hazard_activations);
    return true;
}

bool pb_field_movement_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const struct {
        int player_x;
        int player_y;
        int dx;
        int dy;
        char blocked_tile;
    } plate_collision_cases[] = {
        {5, 7, 0, -1, '#'},
        {20, 6, 1, 0, '#'},
        {11, 15, -1, 0, '#'},
        {26, 15, 1, 0, '#'},
        {12, 17, 0, 1, '~'}
    };
    const pleb_movement_mode_def *walk =
        pleb_movement_mode_definition(PLEB_MOVEMENT_WALK);
    const pleb_movement_mode_def *mount =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    uint32_t old_steps;
    int old_area;
    int old_x;
    int old_y;
    size_t collision_index;
    if (!report || !walk || !mount || !travel ||
        walk->kind != PLEB_MOVEMENT_KIND_WALK ||
        walk->steps_per_input != 1 ||
        mount->kind != PLEB_MOVEMENT_KIND_MOUNT ||
        mount->steps_per_input != 2 ||
        mount->required_item < 0 ||
        travel->kind != PLEB_MOVEMENT_KIND_TRAVEL ||
        travel->steps_per_input != 0 ||
        travel->required_item < 0)
        return pb_fail_test(error, error_size,
                         "authored movement modes are incomplete");

    for (collision_index = 0u;
         collision_index <
             sizeof plate_collision_cases /
             sizeof plate_collision_cases[0];
         ++collision_index) {
        const int player_x =
            plate_collision_cases[collision_index].player_x;
        const int player_y =
            plate_collision_cases[collision_index].player_y;
        const int dx = plate_collision_cases[collision_index].dx;
        const int dy = plate_collision_cases[collision_index].dy;
        game_event movement = GAME_EVENT_NONE;
        int attempt;
        game_init(&game);
        pb_isolate_field_enemy(&game, -1);
        game.player_x = player_x;
        game.player_y = player_y;
        pb_rejoin_followers(&game);
        old_steps = game.steps;
        /* One push into the obstacle either stops on the same cell or
         * slides one cell around its corner; it never enters it. */
        for (attempt = 0; attempt < 1; ++attempt) {
            int anchor_x;
            int anchor_y;
            movement = game_move(&game, dx, dy);
            pb_field_player_anchor(&game, &anchor_x, &anchor_y);
            if (!pb_field_box_static_clear(
                    &game, game.area,
                    pb_field_player_box_at(anchor_x, anchor_y)))
                break;
        }
        if (game_world_tile(
                &game, 0, player_x + dx, player_y + dy) !=
                plate_collision_cases[collision_index].blocked_tile ||
            (movement == GAME_EVENT_ERROR ?
                game.player_x != player_x ||
                game.player_y != player_y ||
                game.steps != old_steps :
                (dx != 0 ?
                    game.player_x != player_x ||
                    (game.player_y != player_y - 1 &&
                     game.player_y != player_y + 1) :
                    game.player_y != player_y ||
                    (game.player_x != player_x - 1 &&
                     game.player_x != player_x + 1)) ||
                game.steps != old_steps + UINT32_C(1)) ||
            game.player_offset_x != 0 || game.player_offset_y != 0 ||
            !pb_follower_train_valid(&game))
            return pb_fail_test(
                error, error_size,
                "painted Maple Loop obstacle did not block movement");
        report->plate_collision_samples++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0xf5000000) |
            (uint32_t)(unsigned int)(player_x & 0xff) << 8 |
            (uint32_t)(unsigned int)(player_y & 0xff));
    }

    game_init(&game);
    pb_isolate_field_enemy(&game, -1);
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "scooter ignored its story eligibility");
    game.story_stage = mount->required_stage;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "scooter ignored its required item");
    game.group_inventory[mount->required_item] = 1;
    if (!pb_relocate_party(
            &game, 1, PLEB_AREAS[1].destination_x,
            PLEB_AREAS[1].destination_y) ||
        game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "scooter ignored its authored area");
    if (!pb_relocate_party(
            &game, 0, PLEB_AREAS[0].destination_x,
            PLEB_AREAS[0].destination_y))
        return pb_fail_test(error, error_size,
                         "scooter eligibility could not return home");
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_DIZZY;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return pb_fail_test(error, error_size,
                         "unsteady rider mounted the scooter");
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM ||
        game.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER)
        return pb_fail_test(error, error_size,
                         "eligible rider could not mount the scooter");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_ELIGIBILITY;

    old_steps = game.steps;
    if (game_move(&game, 1, 0) != GAME_EVENT_STEP ||
        game.player_x != PLEB_AREAS[0].destination_x + 2 ||
        game.player_y != PLEB_AREAS[0].destination_y ||
        game.steps != old_steps + 2u ||
        game.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER ||
        !pb_follower_train_valid(&game))
        return pb_fail_test(error, error_size,
                         "scooter did not resolve two safe field cells");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_FAST_STEP;

    if (game_toggle_movement_mode(&game) != GAME_EVENT_CANCEL ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
        return pb_fail_test(error, error_size,
                         "manual scooter dismount was not reversible");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_DISMOUNT;
    game.player_x = PLEB_AREAS[0].width - 3;
    game.player_y = PLEB_AREAS[0].height - 2;
    pb_rejoin_followers(&game);
    old_steps = game.steps;
    if (game_move(&game, 1, 0) != GAME_EVENT_ERROR ||
        game.player_x != PLEB_AREAS[0].width - 2 ||
        game.player_y != PLEB_AREAS[0].height - 2 ||
        game.steps != old_steps + 1u ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        !pb_follower_train_valid(&game))
        return pb_fail_test(error, error_size,
                         "scooter collision did not stop and dismount safely");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_COLLISION;

    game_init(&game);
    pb_isolate_field_enemy(&game, -1);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return pb_fail_test(error, error_size,
                         "travel party could not assemble");
    game.story_stage = travel->required_stage;
    game.group_inventory[travel->required_item] = 1;
    if (game.known_destinations != UINT32_C(1) ||
        !pb_relocate_party(
            &game, 1, PLEB_AREAS[1].destination_x,
            PLEB_AREAS[1].destination_y) ||
        !pb_relocate_party(
            &game, 2, PLEB_AREAS[2].destination_x,
            PLEB_AREAS[2].destination_y) ||
        game.known_destinations != UINT32_C(7) ||
        game_destination_known(&game, 3))
        return pb_fail_test(error, error_size,
                         "destination discovery did not require a visit");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_DISCOVERY;
    game.selected_destination = 2;
    if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_TRAVEL ||
        game_travel_move(&game, 1) != GAME_EVENT_CONFIRM ||
        game.selected_destination != 0 ||
        game_action(&game) != GAME_EVENT_DOOR ||
        game.mode != GAME_MODE_WORLD || game.area != 0 ||
        game.player_x != PLEB_AREAS[0].destination_x ||
        game.player_y != PLEB_AREAS[0].destination_y ||
        game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
        !pb_followers_regrouped(&game) ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "known destination travel did not land safely");
    report->travels++;
    report->movement_mask |= GAME_REPLAY_MOVEMENT_TRAVEL;

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.story_stage = travel->required_stage;
    game.group_inventory[travel->required_item] = 1;
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    old_area = game.area;
    old_x = game.player_x;
    old_y = game.player_y;
    if (game_toggle_travel(&game) != GAME_EVENT_NOTICE ||
        game.mode != GAME_MODE_WORLD ||
        game.area != old_area || game.player_x != old_x ||
        game.player_y != old_y)
        return pb_fail_test(error, error_size,
                         "alerted enemy did not interrupt travel setup");
    game.field_enemies[0].mode = PLEB_FIELD_IDLE;
    if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM)
        return pb_fail_test(error, error_size,
                         "safe destination fold did not open");
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    if (game_action(&game) != GAME_EVENT_NOTICE ||
        game.mode != GAME_MODE_WORLD ||
        game.area != old_area || game.player_x != old_x ||
        game.player_y != old_y)
        return pb_fail_test(error, error_size,
                         "new threat did not interrupt open travel");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_INTERRUPT;

    game_init(&game);
    pb_isolate_field_enemy(&game, -1);
    game.story_stage = travel->required_stage;
    game.group_inventory[mount->required_item] = 1;
    game.group_inventory[travel->required_item] = 1;
    game.known_destinations = UINT32_C(7);
    game.selected_destination = 2;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER ||
        restored.known_destinations != UINT32_C(7) ||
        restored.selected_destination != 2 ||
        game_save_encode(&restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(payload, restored_payload, sizeof payload) != 0)
        return pb_fail_test(error, error_size,
                         "mounted movement state did not round-trip");
    restored.selected_destination = 0;
    if (game_toggle_travel(&restored) != GAME_EVENT_CONFIRM ||
        game_travel_move(&restored, 1) != GAME_EVENT_CONFIRM ||
        restored.selected_destination != 1 ||
        game_save_encode(&restored, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&game, payload, sizeof payload) ||
        game.mode != GAME_MODE_TRAVEL ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        game.known_destinations != UINT32_C(7) ||
        game.selected_destination != 1)
        return pb_fail_test(error, error_size,
                         "open destination selection did not round-trip");
    pb_put_u32(
        payload + GAME_V12_USED_BYTES,
        (uint32_t)PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (game_save_decode(&game, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "invalid active travel movement was accepted");
    if (game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size,
                         "travel corruption fixture could not reset");
    pb_put_u32(payload + GAME_V12_USED_BYTES + 4u, UINT32_C(0));
    if (game_save_decode(&game, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "empty destination discovery was accepted");
    if (game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size,
                         "destination corruption fixture could not reset");
    pb_put_u32(payload + GAME_V12_USED_BYTES + 8u, UINT32_C(3));
    if (game_save_decode(&game, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "unknown selected destination was accepted");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_SAVE;

    game_init(&game);
    pb_isolate_field_enemy(&game, -1);
    if (PLEB_AREAS[game.area].width * GAME_FIELD_TILE_PIXELS <
            GAME_FIELD_VIEW_WIDTH ||
        PLEB_AREAS[game.area].height * GAME_FIELD_TILE_PIXELS <
            GAME_FIELD_VIEW_HEIGHT)
        return pb_fail_test(error, error_size,
                         "opening field must scroll along both axes");
    game.player_x = 10;
    game.player_y = 6;
    pb_rejoin_followers(&game);
    game_update(&game);
    if (!game.field_camera_ready ||
        game.field_camera_area != game.area ||
        game.field_camera_x < 119.5f ||
        game.field_camera_x > 120.5f ||
        game.field_camera_y != 0.0f)
        return pb_fail_test(error, error_size,
                         "field camera did not initialize at its focus");
    {
        float initial_camera_x = game.field_camera_x;
        int tick;
        game.player_x = 11;
        game.player_facing = GAME_PLAYER_RIGHT;
        game.walk_ticks = UINT32_C(12);
        for (tick = 0; tick < 4; ++tick)
            game_update(&game);
        if (game.field_camera_x != initial_camera_x)
            return pb_fail_test(error, error_size,
                             "field camera ignored its horizontal dead zone");
        for (; tick < 12; ++tick)
            game_update(&game);
        if (game.field_camera_x <= initial_camera_x ||
            game.field_camera_x > initial_camera_x + 24.0f)
            return pb_fail_test(error, error_size,
                             "field camera did not ease after the dead zone");
    }
    game.reduced_motion = true;
    game.player_x = PLEB_AREAS[game.area].width - 2;
    game.player_y = PLEB_AREAS[game.area].height - 2;
    game.walk_ticks = UINT32_C(0);
    game_update(&game);
    if (game.field_camera_x !=
        (float)(PLEB_AREAS[game.area].width *
                GAME_FIELD_TILE_PIXELS -
                GAME_FIELD_VIEW_WIDTH) ||
        game.field_camera_y !=
        (float)(PLEB_AREAS[game.area].height *
                GAME_FIELD_TILE_PIXELS -
                GAME_FIELD_VIEW_HEIGHT))
        return pb_fail_test(error, error_size,
                         "reduced-motion camera did not reach field extent");
    report->hash = pb_replay_hash_step(
        report->hash,
        (uint32_t)(unsigned int)PLEB_AREAS[game.area].width << 16 |
        (uint32_t)(unsigned int)PLEB_AREAS[game.area].height);
    game.player_x = 1;
    game.player_y = 1;
    game_update(&game);
    if (game.field_camera_x != 0.0f ||
        game.field_camera_y != 0.0f)
        return pb_fail_test(error, error_size,
                         "reduced-motion camera did not reach field origin");
    if (!pb_relocate_party(
            &game, 1,
            PLEB_AREAS[1].start_x,
            PLEB_AREAS[1].start_y))
        return pb_fail_test(error, error_size,
                         "field camera landing fixture was invalid");
    game_update(&game);
    if (!game.field_camera_ready ||
        game.field_camera_area != 1 ||
        game.field_camera_x != 0.0f)
        return pb_fail_test(error, error_size,
                         "field camera did not reset across an area landing");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_camera_ready)
        return pb_fail_test(error, error_size,
                         "transient field camera leaked into a save");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_CAMERA;
    report->hash = pb_replay_hash_step(
        report->hash,
        UINT32_C(0xca000000) |
        (uint32_t)(unsigned int)
            ((int)game.field_camera_y & 0xffff));

    report->hash = pb_replay_hash_step(
        report->hash,
        UINT32_C(0xf4000000) |
        (uint32_t)(unsigned int)report->travels);
    return true;
}
