#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static uint32_t field_fuzz_random(uint32_t *state)
{
    if (!state) return UINT32_C(0);
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static bool field_fuzz_roundtrip(
    game_state *game, pleb_field_replay_report *report,
    char *error, size_t error_size)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    game_state restored;
    if (!game || !report ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !game_validate(&restored, error, error_size) ||
        game_save_encode(&restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(payload, restored_payload, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "field fuzz state did not round-trip atomically");
    *game = restored;
    report->fuzz_roundtrips++;
    report->hash = pb_replay_hash_step(
        report->hash, kilixstate_crc32(payload, sizeof payload));
    return true;
}

static bool field_fuzz_escape_available(const game_state *game)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    int direction;
    if (!game || game->mode != GAME_MODE_WORLD) return false;
    for (direction = 0; direction < 4; ++direction) {
        game_state probe = *game;
        int old_x = probe.player_x;
        int old_y = probe.player_y;
        game_event event = game_move(
            &probe, directions[direction][0], directions[direction][1]);
        if (event != GAME_EVENT_ERROR ||
            probe.player_x != old_x || probe.player_y != old_y ||
            probe.mode != GAME_MODE_WORLD)
            return true;
    }
    return false;
}

bool pb_field_spawn_loop_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    int field_index;
    if (!report) return false;
    for (field_index = 0;
         (size_t)field_index < PLEB_FIELD_ENEMY_COUNT;
         ++field_index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[field_index];
        game_state game;
        pleb_field_enemy_state *field;
        int initial_timer;
        int blocked_cycles;
        int sample;
        game_init(&game);
        pb_isolate_field_enemy(&game, field_index);
        field = &game.field_enemies[field_index];
        initial_timer =
            1 + field_index % definition->respawn_steps;
        blocked_cycles = 3 + field_index % 5;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = initial_timer;
        if (!pb_relocate_party(
                &game, definition->area,
                definition->x, definition->y) ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "field fuzz could not occupy a deferred spawn home");
        for (sample = 0;
             sample < initial_timer + blocked_cycles - 1;
             ++sample) {
            int previous_timer = field->respawn_steps;
            pb_respawn_field_enemies(&game);
            if (previous_timer == 1) {
                if (field->mode != PLEB_FIELD_DESPAWN ||
                    field->respawn_steps != 1)
                    return pb_fail_test(
                        error, error_size,
                        "occupied field spawn did not remain deferred");
                report->spawn_deferrals++;
            }
            if (!game_validate(&game, error, error_size))
                return false;
        }
        if (field->mode != PLEB_FIELD_DESPAWN ||
            field->respawn_steps != 1 ||
            !pb_relocate_party(
                &game, definition->area,
                PLEB_AREAS[definition->area].start_x,
                PLEB_AREAS[definition->area].start_y))
            return pb_fail_test(
                error, error_size,
                "field fuzz could not clear a deferred spawn home");
        pb_respawn_field_enemies(&game);
        if (field->mode != PLEB_FIELD_IDLE ||
            field->respawn_steps != 0 ||
            field->x != definition->x || field->y != definition->y ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "field enemy did not recover after a blocked spawn loop");
        report->fuzz_respawns++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0x5a000000) |
            (uint32_t)(unsigned int)field_index << 8 |
            (uint32_t)(unsigned int)blocked_cycles);
    }
    return true;
}

static int field_fuzz_door_count(void)
{
    int count = 0;
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if (PLEB_OBJECTS[index].script == PLEB_SCRIPT_DOOR)
            count++;
    return count;
}

static int field_fuzz_door_at(int ordinal)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        if (PLEB_OBJECTS[index].script != PLEB_SCRIPT_DOOR)
            continue;
        if (ordinal == 0) return (int)index;
        ordinal--;
    }
    return -1;
}

static bool field_fuzz_prepare_party(game_state *game, int variant)
{
    const pleb_movement_mode_def *scooter =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (!game || !scooter || !travel) return false;
    game->story_stage = 5;
    if (scooter && scooter->required_item >= 0)
        game->group_inventory[scooter->required_item] = 1;
    if (travel && travel->required_item >= 0)
        game->group_inventory[travel->required_item] = 1;
    game->known_destinations = pb_destination_mask_all();
    game->selected_destination = 0;
    game->reduced_motion = (variant & 8) != 0;
    if ((variant & 1) != 0 &&
        !game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    if ((variant & 2) != 0 &&
        !game_guest_join(
            game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return false;
    if ((variant & 4) != 0 &&
        !game_party_leave(game, PLEB_ROLE_ODDBALL))
        return false;
    return
        (((game->joined_mask &
           (UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR)) != 0u) ==
         ((variant & 1) != 0)) &&
        (game->guest.active == ((variant & 2) != 0)) &&
        (((game->joined_mask &
           (UINT32_C(1) << (unsigned int)PLEB_ROLE_ODDBALL)) != 0u) ==
         ((variant & 4) == 0));
}

bool pb_field_transition_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    int door_count = field_fuzz_door_count();
    int cycle;
    if (!report || door_count < 1) return false;
    for (cycle = 0; cycle < FIELD_FUZZ_TRANSITION_CYCLES; ++cycle) {
        game_state game;
        const pleb_area_def *landing = NULL;
        uint32_t previous_serial;
        int expected_area = -1;
        int expected_x = -1;
        int expected_y = -1;
        int kind = cycle % 3;
        int update;
        game_init(&game);
        if (!field_fuzz_prepare_party(&game, cycle))
            return pb_fail_test(
                error, error_size,
                "field transition fuzz could not prepare a party shape");
        if (kind == 0) {
            int door_index =
                field_fuzz_door_at((cycle / 3) % door_count);
            const pleb_object_def *door = pleb_object(door_index);
            if (!door ||
                !pb_relocate_party(
                    &game, door->area, door->x, door->y))
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz could not stage a door");
            if (door->area == 0 && (cycle & 16) != 0 &&
                game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz could not mount before a door");
            previous_serial = game.event_serial;
            if (pb_resolve_object(&game, door_index) != GAME_EVENT_DOOR)
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz door did not resolve");
            expected_area = door->target_area;
            expected_x = door->target_x;
            expected_y = door->target_y;
        } else if (kind == 1) {
            int source =
                cycle % (int)PLEB_AREA_COUNT;
            int destination_count = pb_fast_travel_destination_count();
            int destination = destination_count > 0 ?
                pb_fast_travel_destination_at(
                    (cycle / 3 + source + 1) % destination_count) :
                -1;
            const pleb_area_def *source_area = pleb_area(source);
            if (!source_area || destination_count < 1 ||
                destination < 0 ||
                !pb_relocate_party(
                    &game, source,
                    source_area->start_x, source_area->start_y))
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz could not stage travel");
            if (source == 0 && (cycle & 16) != 0 &&
                game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz could not mount before travel");
            game.selected_destination = destination;
            previous_serial = game.event_serial;
            if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
                game_action(&game) != GAME_EVENT_DOOR)
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz destination did not resolve");
            landing = pleb_area(destination);
            expected_area = destination;
            expected_x = landing ? landing->destination_x : -1;
            expected_y = landing ? landing->destination_y : -1;
        } else {
            int source =
                cycle % (int)PLEB_AREA_COUNT;
            const pleb_area_def *source_area = pleb_area(source);
            int member;
            if (!source_area ||
                !pb_relocate_party(
                    &game, source,
                    source_area->destination_x,
                    source_area->destination_y) ||
                game_begin_group(&game, 0, -1) !=
                    GAME_EVENT_ENCOUNTER)
                return pb_fail_test(
                    error, error_size,
                    "field transition fuzz could not stage recovery");
            game.checkpoint_area = source;
            game.checkpoint_x = source_area->start_x;
            game.checkpoint_y = source_area->start_y;
            previous_serial = game.event_serial;
            for (member = 0; member < PLEB_PARTY_COUNT; ++member)
                if ((game.joined_mask &
                     (UINT32_C(1) << (unsigned int)member)) != 0u) {
                    game.party[member].hp = 0;
                    game.party[member].target_hp = 0;
                }
            if (game.guest.active) game.guest.hp = 0;
            pb_recover_party(&game);
            expected_area = source;
            expected_x = source_area->start_x;
            expected_y = source_area->start_y;
        }
        if (game.mode != GAME_MODE_WORLD ||
            game.return_mode != GAME_MODE_WORLD ||
            game.area != expected_area ||
            game.player_x != expected_x || game.player_y != expected_y ||
            game.movement_mode != PLEB_MOVEMENT_WALK ||
            game.event_serial != previous_serial + UINT32_C(1) ||
            game.transition_ticks != 12 ||
            !pb_followers_regrouped(&game) ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "field transition fuzz produced a corrupt landing");
        report->fuzz_transitions++;
        if (!field_fuzz_roundtrip(
                &game, report, error, error_size))
            return false;
        for (update = 0; update < 12; ++update)
            game_update(&game);
        if (game.transition_ticks != 0 ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "field transition fuzz did not settle safely");
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0x74000000) |
            (uint32_t)(unsigned int)kind << 20 |
            (uint32_t)(unsigned int)expected_area << 16 |
            (uint32_t)(unsigned int)(expected_x & 0xff) << 8 |
            (uint32_t)(unsigned int)(expected_y & 0xff));
    }
    return true;
}

bool pb_field_simulation_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    int seed_index;
    if (!report) return false;
    for (seed_index = 0;
         seed_index < FIELD_FUZZ_SEED_COUNT;
         ++seed_index) {
        game_state game;
        uint32_t decision =
            UINT32_C(0x9e3779b9) ^
            (uint32_t)(unsigned int)(seed_index + 1) *
                UINT32_C(0x85ebca6b);
        int initial_area =
            seed_index % (int)PLEB_AREA_COUNT;
        const pleb_area_def *area = pleb_area(initial_area);
        int action;
        game_init(&game);
        game.story_stage = seed_index % 6;
        game.rng = field_fuzz_random(&decision);
        game.reduced_motion = (seed_index & 1) != 0;
        if (((seed_index & 2) != 0 &&
             !game_party_join(&game, PLEB_ROLE_INVENTOR)) ||
            ((seed_index & 4) != 0 &&
             !game_guest_join(
                 &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER)) ||
            ((seed_index & 8) != 0 &&
             !game_party_leave(&game, PLEB_ROLE_ODDBALL)))
            return pb_fail_test(
                error, error_size,
                "field fuzz could not prepare a party shape");
        if ((seed_index & 16) != 0)
            pb_set_field_replay_level(&game, PLEB_MAX_LEVEL);
        if ((seed_index & 32) != 0)
            game.party[PLEB_ROLE_KID].condition =
                PLEB_CONDITION_DIZZY;
        if (!area ||
            !pb_relocate_party(
                &game, initial_area, area->start_x, area->start_y) ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "field fuzz seed could not initialize");
        report->fuzz_seeds++;
        for (action = 0;
             action < FIELD_FUZZ_ACTIONS_PER_SEED;
             ++action) {
            bool was_despawn[PLEB_FIELD_ENEMY_SLOTS] = {false};
            unsigned int start;
            unsigned int attempt;
            size_t field_index;
            bool moved = false;
            if ((action + 1) % FIELD_FUZZ_TRANSITION_INTERVAL == 0) {
                uint32_t choice = field_fuzz_random(&decision);
                int destination =
                    (int)(choice % (uint32_t)PLEB_AREA_COUNT);
                const pleb_area_def *destination_area =
                    pleb_area(destination);
                int landing_x;
                int landing_y;
                if (!destination_area)
                    return pb_fail_test(
                        error, error_size,
                        "field fuzz selected an invalid transition area");
                if ((choice & UINT32_C(0x100)) != 0u) {
                    landing_x = destination_area->destination_x;
                    landing_y = destination_area->destination_y;
                } else {
                    landing_x = destination_area->start_x;
                    landing_y = destination_area->start_y;
                }
                if (!pb_transition_party(
                        &game, destination, landing_x, landing_y) ||
                    !pb_followers_regrouped(&game))
                    return pb_fail_test(
                        error, error_size,
                        "field fuzz transition failed to regroup the party");
                report->fuzz_transitions++;
            }
            if (action % FIELD_FUZZ_TRAP_INTERVAL == 0) {
                if (!field_fuzz_escape_available(&game))
                    return pb_fail_test(
                        error, error_size,
                        "field fuzz found a trapped walkable cell");
                report->trap_checks++;
            }
            for (field_index = 0u;
                 field_index < PLEB_FIELD_ENEMY_COUNT;
                 ++field_index)
                was_despawn[field_index] =
                    game.field_enemies[field_index].mode ==
                    PLEB_FIELD_DESPAWN;
            start = field_fuzz_random(&decision) % UINT32_C(4);
            for (attempt = 0u; attempt < 4u; ++attempt) {
                unsigned int direction = (start + attempt) % 4u;
                int old_x = game.player_x;
                int old_y = game.player_y;
                game_event event = game_move(
                    &game, directions[direction][0],
                    directions[direction][1]);
                if (game.mode == GAME_MODE_ENCOUNTER) {
                    pb_field_replay_record_contact(report, &game);
                    (void)pb_escape_battle(&game);
                }
                if (event != GAME_EVENT_ERROR ||
                    old_x != game.player_x || old_y != game.player_y) {
                    moved = true;
                    break;
                }
            }
            if (!moved)
                return pb_fail_test(
                    error, error_size,
                    "field fuzz could not leave a walkable cell");
            for (field_index = 0u;
                 field_index < PLEB_FIELD_ENEMY_COUNT;
                 ++field_index) {
                const pleb_field_enemy_state *field =
                    &game.field_enemies[field_index];
                if (was_despawn[field_index] &&
                    pb_field_enemy_active(field))
                    report->fuzz_respawns++;
                pb_field_replay_record_mode(report, field);
            }
            game_update(&game);
            if (!game_validate(&game, error, error_size))
                return false;
            report->fuzz_actions++;
            if ((action + 1) % FIELD_FUZZ_ROUNDTRIP_INTERVAL == 0 &&
                !field_fuzz_roundtrip(
                    &game, report, error, error_size))
                return false;
        }
        report->hash = pb_replay_hash_step(
            report->hash,
            (uint32_t)(unsigned int)game.area << 24 |
            (uint32_t)(unsigned int)(game.player_x & 0xff) << 16 |
            (uint32_t)(unsigned int)(game.player_y & 0xff) << 8 |
            (game.rng & UINT32_C(0xff)));
    }
    return true;
}
