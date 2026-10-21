#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void pb_field_replay_record_mode(
    pleb_field_replay_report *report, const pleb_field_enemy_state *field)
{
    if (!report || !field || field->mode < PLEB_FIELD_IDLE ||
        field->mode >= PLEB_FIELD_MODE_COUNT)
        return;
    report->behavior_mask |=
        UINT32_C(1) << (unsigned int)field->mode;
    report->hash = pb_replay_hash_step(
        report->hash,
        (uint32_t)field->mode |
        (uint32_t)(unsigned int)(field->x & 0xff) << 8 |
        (uint32_t)(unsigned int)(field->y & 0xff) << 16);
}

void pb_field_replay_record_contact(
    pleb_field_replay_report *report, const game_state *game)
{
    if (!report || !game ||
        game->encounter_advantage < PLEB_ADVANTAGE_NORMAL ||
        game->encounter_advantage >= PLEB_ADVANTAGE_COUNT)
        return;
    report->advantage_mask |=
        UINT32_C(1) << (unsigned int)game->encounter_advantage;
    report->contacts++;
    report->hash = pb_replay_hash_step(
        report->hash,
        UINT32_C(0xc0000000) |
        (uint32_t)game->encounter_advantage);
}

void pb_isolate_field_enemy(game_state *game, int field_index)
{
    size_t index;
    if (!game) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        pb_reset_field_enemy(game, (int)index);
        if ((int)index == field_index) continue;
        game->field_enemies[index].mode = PLEB_FIELD_DESPAWN;
        game->field_enemies[index].wait_steps = 0;
        game->field_enemies[index].respawn_steps =
            PLEB_FIELD_ENEMIES[index].respawn_steps;
    }
    game->field_encounter_enemy = -1;
}

void pb_set_field_replay_level(game_state *game, int level)
{
    pleb_party_member *member;
    if (!game) return;
    member = &game->party[PLEB_ROLE_KID];
    member->level = level;
    member->xp = 0;
    member->max_hp = pb_member_max_hp(PLEB_ROLE_KID, level);
    member->max_pp = pb_member_max_pp(PLEB_ROLE_KID, level);
    member->hp = member->max_hp;
    member->target_hp = member->max_hp;
    member->pp = member->max_pp;
    pb_refresh_member_psi(game, PLEB_ROLE_KID);
}

static bool field_replay_safety(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    uint32_t seed = UINT32_C(0x51ee7ed);
    int area_index;
    for (area_index = 0; (size_t)area_index < PLEB_AREA_COUNT;
         ++area_index) {
        const pleb_area_def *area = pleb_area(area_index);
        game_state game;
        int sample;
        if (!area) return false;
        game_init(&game);
        game.area = area_index;
        game.player_x = area->start_x;
        game.player_y = area->start_y;
        for (sample = 0; sample < 128; ++sample) {
            unsigned int start;
            unsigned int attempt;
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            start = seed % UINT32_C(4);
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
                    old_x != game.player_x || old_y != game.player_y)
                    break;
            }
            {
                size_t field_index;
                for (field_index = 0u;
                     field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
                    const pleb_field_enemy_def *definition =
                        &PLEB_FIELD_ENEMIES[field_index];
                    const pleb_field_enemy_state *field =
                        &game.field_enemies[field_index];
                    pb_field_replay_record_mode(report, field);
                    if (pb_field_enemy_active(field) &&
                        pb_field_cell_reserved(
                            definition->area, field->x, field->y))
                        return pb_fail_test(
                            error, error_size,
                            "field enemy occupied a transition or object cell");
                }
            }
            if (!game_validate(&game, error, error_size))
                return false;
            report->safety_samples++;
        }
    }
    return true;
}

bool pb_followers_regrouped(const game_state *game)
{
    int slot;
    if (!game) return false;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (pb_follower_slot_active(game, slot) &&
            (game->followers[slot].x != game->player_x ||
             game->followers[slot].y != game->player_y))
            return false;
    return true;
}

static bool field_regional_actor_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}
    };
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    size_t field_index;
    if (!report) return false;
    for (field_index = GAME_LEGACY_FIELD_ENEMY_SLOTS;
         field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[field_index];
        game_state game;
        game_state restored;
        uint32_t source_bit =
            UINT32_C(1) << (unsigned int)field_index;
        int direction;
        int dx = 0;
        int dy = 0;
        bool staged = false;
        game_event contact;
        game_init(&game);
        pb_isolate_field_enemy(&game, (int)field_index);
        for (direction = 0; direction < 4; ++direction) {
            int candidate_x =
                definition->x - directions[direction][0];
            int candidate_y =
                definition->y - directions[direction][1];
            if (!pb_tile_walkable_for_game(
                    &game, definition->area,
                    candidate_x, candidate_y) ||
                pb_field_hazard_at(
                    definition->area,
                    candidate_x, candidate_y) ||
                pb_field_cell_reserved(
                    definition->area,
                    candidate_x, candidate_y) ||
                !pb_relocate_party(
                    &game, definition->area,
                    candidate_x, candidate_y))
                continue;
            dx = directions[direction][0];
            dy = directions[direction][1];
            staged = true;
            break;
        }
        if (!staged || !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "regional field actor has no safe contact approach");
        game.field_enemies[field_index].facing =
            pb_field_facing_from_step(
                game.field_enemies[field_index].facing, -dx, -dy);
        contact = game_move(&game, dx, dy);
        if (contact == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER ||
            game.field_encounter_enemy != (int)field_index ||
            game.field_encounter_mask != source_bit ||
            game.encounter_group != pleb_field_enemy_group(
                (int)field_index, game.story_stage) ||
            game.field_enemies[field_index].mode !=
                PLEB_FIELD_DESPAWN ||
            game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.field_encounter_enemy != (int)field_index ||
            restored.field_encounter_mask != source_bit ||
            restored.encounter_group != pleb_field_enemy_group(
                (int)field_index, restored.story_stage) ||
            memcmp(
                restored.field_enemies, game.field_enemies,
                sizeof game.field_enemies) != 0 ||
            game_save_encode(&restored, roundtrip) !=
                GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "regional field actor %s contact=%d mode=%d "
                    "area=%d group=%d expected=%d mask=%08" PRIx32,
                    definition->id, contact, game.mode, game.area,
                    game.encounter_group,
                    pleb_field_enemy_group(
                        (int)field_index, game.story_stage),
                    game.field_encounter_mask);
            return false;
        }
        report->regional_actor_mask |= source_bit;
        report->regional_roundtrips++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0xe5000000) |
            (uint32_t)(unsigned int)field_index << 8 |
            (uint32_t)(unsigned int)definition->area << 4 |
            (uint32_t)(unsigned int)pleb_field_enemy_group(
                (int)field_index, game.story_stage));
    }
    return true;
}

static bool field_group_pool_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    bool represented[PLEB_GROUP_COUNT];
    size_t field_index;
    size_t group_index;
    int ordinary_groups = 0;
    if (!report || PLEB_GROUP_COUNT == 0u) return false;
    (void)memset(represented, 0, sizeof represented);
    for (field_index = 0u;
         field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
        const pleb_field_enemy_def *field =
            &PLEB_FIELD_ENEMIES[field_index];
        int slot;
        for (slot = 0; slot < field->group_count; ++slot) {
            int selected = pleb_field_enemy_group(
                (int)field_index, slot);
            const pleb_group_def *group = pleb_group(selected);
            if (selected != field->groups[slot] || !group ||
                group->boss) {
                if (error && error_size)
                    (void)snprintf(
                        error, error_size,
                        "field actor %s pool slot %d is invalid",
                        field->id, slot);
                return false;
            }
            represented[selected] = true;
            report->field_group_slots++;
            report->hash = pb_replay_hash_step(
                report->hash,
                UINT32_C(0xe6000000) |
                (uint32_t)(unsigned int)field_index << 12 |
                (uint32_t)(unsigned int)slot << 8 |
                (uint32_t)(unsigned int)selected);
        }
    }
    for (group_index = 0u;
         group_index < PLEB_GROUP_COUNT; ++group_index) {
        if (PLEB_GROUPS[group_index].boss) continue;
        ordinary_groups++;
        if (!represented[group_index]) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "ordinary group %s is absent from field pools",
                    PLEB_GROUPS[group_index].id);
            return false;
        }
        report->pooled_groups++;
    }
    return report->pooled_groups == ordinary_groups;
}

static bool field_interior_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    size_t area_index;
    if (!report || !travel || travel->required_item < 0) return false;
    for (area_index = 0u; area_index < PLEB_AREA_COUNT; ++area_index) {
        const pleb_area_def *area = &PLEB_AREAS[area_index];
        const pleb_object_def *entry = NULL;
        const pleb_object_def *exit = NULL;
        game_state game;
        game_state restored;
        uint8_t payload[GAME_SAVE_BYTES];
        uint8_t roundtrip[GAME_SAVE_BYTES];
        uint32_t expected_destinations;
        int entry_index = -1;
        int exit_index = -1;
        int room_interactions = 0;
        size_t object_index;
        if (!area->public_interior) continue;
        report->public_interiors++;
        if (area->major_region) continue;
        for (object_index = 0u;
             object_index < PLEB_OBJECT_COUNT; ++object_index) {
            const pleb_object_def *object = &PLEB_OBJECTS[object_index];
            if (object->script == PLEB_SCRIPT_DOOR &&
                object->target_area == (int)area_index &&
                object->area == area->region) {
                if (entry) return pb_fail_test(
                    error, error_size,
                    "public interior has more than one exterior entrance");
                entry = object;
                entry_index = (int)object_index;
            }
            if (object->area != (int)area_index) continue;
            room_interactions++;
            if (object->script == PLEB_SCRIPT_DOOR &&
                object->target_area == area->region) {
                if (exit) return pb_fail_test(
                    error, error_size,
                    "public interior has more than one regional exit");
                exit = object;
                exit_index = (int)object_index;
            }
        }
        if (!entry || !exit || entry_index < 0 || exit_index < 0 ||
            room_interactions < 6)
            return pb_fail_test(
                error, error_size,
                "public interior is missing a door or interaction set");

        game_init(&game);
        game.story_stage = 20;
        game.group_inventory[travel->required_item] = 1;
        if (!pb_relocate_party(
                &game, entry->area, exit->target_x, exit->target_y) ||
            game_action(&game) == GAME_EVENT_ERROR) {
            return pb_fail_test(
                error, error_size,
                "public interior entrance could not be approached");
        }
        pb_finish_dialogue(&game);
        expected_destinations =
            UINT32_C(1) |
            (UINT32_C(1) << (unsigned int)area->region);
        if (game.mode != GAME_MODE_WORLD ||
            game.area != (int)area_index ||
            game.player_x != entry->target_x ||
            game.player_y != entry->target_y ||
            game.known_destinations != expected_destinations ||
            game_destination_known(&game, (int)area_index) ||
            !pb_followers_regrouped(&game)) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "public interior %s entrance identity "
                    "area=%d position=%d,%d known=%08" PRIx32,
                    area->id, game.area, game.player_x, game.player_y,
                    game.known_destinations);
            return false;
        }
        report->interior_interactions++;

        for (object_index = 0u;
             object_index < PLEB_OBJECT_COUNT; ++object_index) {
            const pleb_object_def *object = &PLEB_OBJECTS[object_index];
            if (object->area != (int)area_index ||
                object->script == PLEB_SCRIPT_DOOR)
                continue;
            if (!pb_interact_object_for_test(
                    &game, (int)object_index) ||
                (game.mode == GAME_MODE_ENCOUNTER &&
                 !pb_settle_test_battle(&game)) ||
                game.mode != GAME_MODE_WORLD ||
                game.area != (int)area_index)
                return pb_fail_test(
                    error, error_size,
                    "public interior interaction did not resolve");
            if (object->script == PLEB_SCRIPT_BOSS)
                report->interior_battles++;
            report->interior_interactions++;
        }

        game.selected_destination = area->region;
        if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
            game.mode != GAME_MODE_TRAVEL ||
            game_toggle_travel(&game) != GAME_EVENT_CANCEL ||
            game.mode != GAME_MODE_WORLD ||
            game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            !game_validate(&restored, error, error_size) ||
            game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0)
            return pb_fail_test(
                error, error_size,
                "public interior travel or save round-trip failed");
        game = restored;
        if (!pb_interact_object_for_test(&game, exit_index) ||
            game.mode != GAME_MODE_WORLD ||
            game.area != area->region ||
            game.player_x != exit->target_x ||
            game.player_y != exit->target_y ||
            !pb_followers_regrouped(&game) ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "public interior exit did not restore its region");
        report->interior_interactions++;
        report->interior_roundtrips++;
        report->hash = pb_replay_hash_step(
            report->hash,
            UINT32_C(0x1a000000) |
            (uint32_t)(unsigned int)area_index << 8 |
            (uint32_t)(unsigned int)room_interactions);
        report->hash = pb_replay_hash_step(
            report->hash, kilixstate_crc32(payload, sizeof payload));
    }
    return true;
}

bool game_field_replay_test(pleb_field_replay_report *report,
                            char *error, size_t error_size)
{
    const uint32_t expected_behaviors =
        (UINT32_C(1) << PLEB_FIELD_MODE_COUNT) - UINT32_C(1);
    const uint32_t expected_advantages =
        (UINT32_C(1) << PLEB_ADVANTAGE_COUNT) - UINT32_C(1);
    const uint32_t expected_joins =
        GAME_REPLAY_JOIN_RANGE | GAME_REPLAY_JOIN_WALL |
        GAME_REPLAY_JOIN_CAP | GAME_REPLAY_JOIN_INCOMPATIBLE |
        GAME_REPLAY_JOIN_CLEANUP;
    const uint32_t expected_instants =
        GAME_REPLAY_INSTANT_ELIGIBLE |
        GAME_REPLAY_INSTANT_LOW_LEVEL |
        GAME_REPLAY_INSTANT_DANGEROUS |
        GAME_REPLAY_INSTANT_STATUS |
        GAME_REPLAY_INSTANT_BOSS |
        GAME_REPLAY_INSTANT_AMBUSH |
        GAME_REPLAY_INSTANT_REWARDS;
    const uint32_t expected_regional_actors =
        ((UINT32_C(1) << (unsigned int)PLEB_FIELD_ENEMY_COUNT) -
         UINT32_C(1)) &
        ~((UINT32_C(1) <<
           (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS) -
          UINT32_C(1));
    const uint32_t expected_followers =
        GAME_REPLAY_FOLLOWER_TRAIN |
        GAME_REPLAY_FOLLOWER_NARROW |
        GAME_REPLAY_FOLLOWER_LIFECYCLE |
        GAME_REPLAY_FOLLOWER_TRANSITION |
        GAME_REPLAY_FOLLOWER_SAVE |
        GAME_REPLAY_FOLLOWER_COLLISION;
    const uint32_t expected_hazards =
        GAME_REPLAY_HAZARD_DAMAGE |
        GAME_REPLAY_HAZARD_CONTROL |
        GAME_REPLAY_HAZARD_PROTECTION |
        GAME_REPLAY_HAZARD_CURE |
        GAME_REPLAY_HAZARD_ENCOUNTER |
        GAME_REPLAY_HAZARD_SAFETY |
        GAME_REPLAY_HAZARD_SAVE;
    const uint32_t expected_movement =
        GAME_REPLAY_MOVEMENT_ELIGIBILITY |
        GAME_REPLAY_MOVEMENT_FAST_STEP |
        GAME_REPLAY_MOVEMENT_COLLISION |
        GAME_REPLAY_MOVEMENT_DISMOUNT |
        GAME_REPLAY_MOVEMENT_DISCOVERY |
        GAME_REPLAY_MOVEMENT_TRAVEL |
        GAME_REPLAY_MOVEMENT_INTERRUPT |
        GAME_REPLAY_MOVEMENT_SAVE |
        GAME_REPLAY_MOVEMENT_CAMERA;
    const int field_home_x = PLEB_FIELD_ENEMIES[0].x;
    const int field_home_y = PLEB_FIELD_ENEMIES[0].y;
    const int notice_x = field_home_x - 3;
    const int approach_x = field_home_x - 2;
    const int contact_x = field_home_x - 1;
    const int join_contact_x =
        field_home_x - PLEB_FIELD_ENEMIES[0].leash_radius;
    const int join_approach_x = join_contact_x - 1;
    const int join_candidate_x = join_contact_x + 2;
    const int join_candidate_y = field_home_y + 1;
    pleb_field_replay_report result = {0};
    game_state game;
    game_state legacy;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int old_x;
    int old_y;
    int old_distance;
    int old_cash;
    int old_xp;
    int old_item;
    int guard;
    game_event event;
    result.hash = UINT32_C(2166136261);

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    (void)pb_advance_field_enemies(&game);
    (void)pb_advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_PATROL)
        return pb_fail_test(error, error_size,
                         "idle field enemy did not enter patrol");
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    old_x = game.field_enemies[0].x;
    old_y = game.field_enemies[0].y;
    (void)pb_advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_IDLE ||
        (game.field_enemies[0].x == old_x &&
         game.field_enemies[0].y == old_y))
        return pb_fail_test(error, error_size,
                         "field patrol did not take a deterministic step");

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = notice_x;
    game.player_y = field_home_y;
    event = pb_advance_field_enemies(&game);
    if (event != GAME_EVENT_NOTICE ||
        game.field_enemies[0].mode != PLEB_FIELD_NOTICE)
        return pb_fail_test(error, error_size,
                         "field notice tell did not trigger");
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    (void)pb_advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_CHASE)
        return pb_fail_test(error, error_size,
                         "field notice did not become a chase");
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    old_distance = pb_field_distance(
        game.field_enemies[0].x, game.field_enemies[0].y,
        game.player_x, game.player_y);
    (void)pb_advance_field_enemies(&game);
    if (pb_field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.player_x, game.player_y) >= old_distance)
        return pb_fail_test(error, error_size,
                         "field chase did not close path distance");

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_set_field_replay_level(&game, PLEB_FIELD_ENEMIES[0].flee_level);
    game.player_x = notice_x;
    game.player_y = field_home_y;
    if (pb_advance_field_enemies(&game) != GAME_EVENT_NOTICE ||
        game.field_enemies[0].mode != PLEB_FIELD_FLEE)
        return pb_fail_test(error, error_size,
                         "strong party did not trigger field avoidance");
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    old_distance = pb_field_distance(
        game.field_enemies[0].x, game.field_enemies[0].y,
        game.player_x, game.player_y);
    (void)pb_advance_field_enemies(&game);
    if (pb_field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.player_x, game.player_y) <= old_distance)
        return pb_fail_test(error, error_size,
                         "fleeing field enemy did not increase distance");
    game.player_x = PLEB_AREAS[0].start_x;
    game.player_y = PLEB_AREAS[0].start_y;
    (void)pb_advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_RETURN)
        return pb_fail_test(error, error_size,
                         "field enemy did not return after losing notice");
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    for (guard = 0; guard < 32 &&
         (game.field_enemies[0].mode != PLEB_FIELD_IDLE ||
          game.field_enemies[0].x != PLEB_FIELD_ENEMIES[0].x ||
          game.field_enemies[0].y != PLEB_FIELD_ENEMIES[0].y); ++guard)
        (void)pb_advance_field_enemies(&game);
    if (guard >= 32)
        return pb_fail_test(error, error_size,
                         "returning field enemy did not reach its home");

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    event = game_move(&game, 1, 0);
    if (event != GAME_EVENT_PARTY_ADVANTAGE ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_PARTY ||
        game.field_encounter_enemy != 0 ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN)
        return pb_fail_test(error, error_size,
                         "rear player contact did not grant party opening");
    pb_field_replay_record_contact(&result, &game);
    pb_field_replay_record_mode(&result, &game.field_enemies[0]);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_encounter_enemy != 0 ||
        restored.field_encounter_mask != UINT32_C(1) ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.encounter_advantage != PLEB_ADVANTAGE_PARTY ||
        restored.encounter_cash_reward != PLEB_GROUPS[0].cash ||
        restored.encounter_xp_reward != PLEB_GROUPS[0].xp ||
        game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size,
                         "field encounter did not round-trip atomically");
    (void)pb_escape_battle(&restored);
    restored.player_x = PLEB_AREAS[0].start_x;
    restored.player_y = PLEB_AREAS[0].start_y;
    restored.field_enemies[0].respawn_steps = 1;
    (void)pb_advance_field_enemies(&restored);
    if (restored.field_enemies[0].mode != PLEB_FIELD_IDLE ||
        restored.field_enemies[0].x != PLEB_FIELD_ENEMIES[0].x ||
        restored.field_enemies[0].y != PLEB_FIELD_ENEMIES[0].y ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0)
        return pb_fail_test(error, error_size,
                         "despawned field enemy did not safely respawn");
    result.respawns++;

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[0].facing = GAME_PLAYER_LEFT;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_NORMAL)
        return pb_fail_test(error, error_size,
                         "front field contact did not produce even opening");
    pb_field_replay_record_contact(&result, &game);

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[0].facing = GAME_PLAYER_UP;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_NORMAL)
        return pb_fail_test(error, error_size,
                         "side field contact did not produce even opening");
    pb_field_replay_record_contact(&result, &game);

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = field_home_x;
    game.player_y = field_home_y;
    game.player_facing = GAME_PLAYER_RIGHT;
    game.field_enemies[0].x = approach_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    if (pb_advance_field_enemies(&game) != GAME_EVENT_ENEMY_ADVANTAGE ||
        game.encounter_advantage != PLEB_ADVANTAGE_ENEMY ||
        game.field_encounter_enemy != 0)
        return pb_fail_test(error, error_size,
                         "rear enemy contact did not grant enemy opening");
    pb_field_replay_record_contact(&result, &game);

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_reset_field_enemy(&game, 1);
    pb_set_field_replay_level(&game, 2);
    game.player_x = join_approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = join_contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[1].x = join_candidate_x;
    game.field_enemies[1].y = join_candidate_y;
    if (!game_field_enemies_can_join(&game, 0, 1) ||
        game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.enemy_count != PLEB_ENEMY_SLOTS ||
        game.enemies[0].kind != PLEB_GROUPS[0].enemies[0] ||
        game.enemies[1].kind != PLEB_GROUPS[0].enemies[1] ||
        game.enemies[2].kind != PLEB_GROUPS[1].enemies[0] ||
        game.field_encounter_enemy != 0 ||
        game.field_encounter_mask != UINT32_C(3) ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_enemies[1].mode != PLEB_FIELD_DESPAWN ||
        game.encounter_cash_reward !=
            PLEB_GROUPS[0].cash +
            pb_proportional_group_reward(
                PLEB_GROUPS[1].cash, PLEB_GROUPS[1].enemy_count) ||
        game.encounter_xp_reward !=
            PLEB_GROUPS[0].xp +
            pb_proportional_group_reward(
                PLEB_GROUPS[1].xp, PLEB_GROUPS[1].enemy_count))
        return pb_fail_test(error, error_size,
                         "compatible nearby field enemy did not join");
    result.join_mask |= GAME_REPLAY_JOIN_RANGE;
    result.joins++;
    pb_field_replay_record_contact(&result, &game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_encounter_mask != UINT32_C(3) ||
        restored.enemy_count != PLEB_ENEMY_SLOTS ||
        restored.encounter_cash_reward != game.encounter_cash_reward ||
        restored.encounter_xp_reward != game.encounter_xp_reward)
        return pb_fail_test(error, error_size,
                         "joined field encounter did not round-trip");
    legacy = game;
    legacy.story_stage = 1;
    if (!game_validate(&legacy, error, error_size) ||
        game_save_encode(&legacy, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&legacy, payload, sizeof payload) ||
        legacy.story_stage != 1 ||
        legacy.encounter_group != 0 ||
        legacy.enemies[PLEB_ENEMY_SLOTS - 1].kind !=
            PLEB_GROUPS[1].enemies[0])
        return pb_fail_test(
            error, error_size,
            "pre-pool joined field encounter did not remain loadable");
    old_cash = restored.cash;
    old_xp = restored.party[PLEB_ROLE_KID].xp;
    old_item = game_inventory_quantity(
        &restored, restored.active_member, 0);
    for (guard = 0; guard < restored.enemy_count; ++guard) {
        restored.enemies[guard].hp = 0;
        restored.enemies[guard].condition = PLEB_ENEMY_NORMAL;
    }
    if (pb_complete_battle(&restored) != GAME_EVENT_VICTORY ||
        restored.mode != GAME_MODE_WORLD ||
        restored.cash != old_cash + 23 ||
        restored.party[PLEB_ROLE_KID].xp != old_xp + 24 ||
        game_inventory_quantity(
            &restored, restored.active_member, 0) != old_item + 1 ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0 ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.field_enemies[1].mode != PLEB_FIELD_DESPAWN ||
        !game_validate(&restored, error, error_size))
        return pb_fail_test(error, error_size,
                         "joined field encounter cleanup or rewards failed");
    result.join_mask |= GAME_REPLAY_JOIN_CLEANUP;

    game_init(&game);
    game.field_enemies[0].x = field_home_x;
    game.field_enemies[0].y = field_home_y - 1;
    game.field_enemies[1].x = field_home_x - 7;
    game.field_enemies[1].y = field_home_y - 1;
    if (pb_field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) <=
            PLEB_FIELD_JOIN_RADIUS ||
        !pb_field_cells_visible(
            &game, 0, game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) ||
        game_field_enemies_can_join(&game, 0, 1))
        return pb_fail_test(error, error_size,
                         "out-of-range field enemy was allowed to join");
    result.join_mask |= GAME_REPLAY_JOIN_RANGE;

    game_init(&game);
    game.field_enemies[0].x = 20;
    game.field_enemies[0].y = 8;
    game.field_enemies[1].x = 20;
    game.field_enemies[1].y = 10;
    if (pb_field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) >
            PLEB_FIELD_JOIN_RADIUS ||
        pb_field_cells_visible(
            &game, 0, game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) ||
        game_field_enemies_can_join(&game, 0, 1))
        return pb_fail_test(error, error_size,
                         "wall did not block field enemy joining");
    result.join_mask |= GAME_REPLAY_JOIN_WALL;

    game_init(&game);
    game.field_enemies[4].x = 13;
    game.field_enemies[4].y = 9;
    game.field_enemies[7].x = 17;
    game.field_enemies[7].y = 9;
    if (!pb_field_join_geometry(&game, 4, 7) ||
        strcmp(
            PLEB_GROUPS[pleb_field_enemy_group(4, game.story_stage)]
                .join_family,
            PLEB_GROUPS[pleb_field_enemy_group(7, game.story_stage)]
                .join_family) != 0 ||
        PLEB_GROUPS[4].enemy_count != PLEB_ENEMY_SLOTS ||
        game_field_enemies_can_join(&game, 4, 7))
        return pb_fail_test(error, error_size,
                         "full encounter ignored the joining cap");
    result.join_mask |= GAME_REPLAY_JOIN_CAP;

    game_init(&game);
    game.field_enemies[2].x = 5;
    game.field_enemies[2].y = 5;
    game.field_enemies[4].x = 9;
    game.field_enemies[4].y = 5;
    if (!pb_field_join_geometry(&game, 2, 4) ||
        strcmp(PLEB_GROUPS[2].join_family,
               PLEB_GROUPS[4].join_family) == 0 ||
        game_field_enemies_can_join(&game, 2, 4))
        return pb_fail_test(error, error_size,
                         "incompatible field groups were allowed to join");
    result.join_mask |= GAME_REPLAY_JOIN_INCOMPATIBLE;

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_set_field_replay_level(
        &game, PLEB_FIELD_ENEMIES[0].flee_level +
                   PLEB_FIELD_INSTANT_LEVEL_MARGIN - 1);
    if (game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_NORMAL))
        return pb_fail_test(error, error_size,
                         "underleveled party received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_LOW_LEVEL;

    pb_set_field_replay_level(
        &game, PLEB_FIELD_ENEMIES[0].flee_level +
                   PLEB_FIELD_INSTANT_LEVEL_MARGIN);
    if (!game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_NORMAL) ||
        game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_ENEMY))
        return pb_fail_test(error, error_size,
                         "instant victory level or ambush formula failed");
    result.instant_mask |=
        GAME_REPLAY_INSTANT_ELIGIBLE |
        GAME_REPLAY_INSTANT_AMBUSH;
    game.player_x = approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = contact_x;
    game.field_enemies[0].y = field_home_y;
    old_cash = game.cash;
    old_xp = game.party[PLEB_ROLE_KID].xp;
    old_item = game_inventory_quantity(
        &game, PLEB_ROLE_KID, 0);
    if (game_move(&game, 1, 0) !=
            GAME_EVENT_INSTANT_VICTORY ||
        game.mode != GAME_MODE_WORLD ||
        game.player_x != contact_x ||
        game.player_y != field_home_y ||
        game.steps != 1u ||
        game.cash != old_cash + PLEB_GROUPS[0].cash ||
        game.party[PLEB_ROLE_KID].xp !=
            old_xp + PLEB_GROUPS[0].xp ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, 0) != old_item + 1 ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_VICTORY ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_encounter_enemy != -1 ||
        game.field_encounter_mask != UINT32_C(0) ||
        game.encounter_group != -1 ||
        !game_validate(&game, error, error_size))
        return pb_fail_test(error, error_size,
                         "instant field victory did not grant safe rewards");
    result.instant_mask |= GAME_REPLAY_INSTANT_REWARDS;
    result.instant_victories++;

    game_init(&game);
    pb_set_field_replay_level(&game, PLEB_MAX_LEVEL);
    if (game_field_instant_victory_eligible(
            &game, 2, PLEB_ADVANTAGE_NORMAL))
        return pb_fail_test(error, error_size,
                         "dangerous group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_DANGEROUS;
    if (game_field_instant_victory_eligible(
            &game, 1, PLEB_ADVANTAGE_NORMAL))
        return pb_fail_test(error, error_size,
                         "status-critical group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_STATUS;
    if (pb_group_allows_instant_victory(pleb_group(5)))
        return pb_fail_test(error, error_size,
                         "boss group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_BOSS;

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_reset_field_enemy(&game, 1);
    pb_set_field_replay_level(&game, PLEB_MAX_LEVEL);
    game.player_x = join_approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = join_contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[1].x = join_candidate_x;
    game.field_enemies[1].y = join_candidate_y;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.field_encounter_mask != UINT32_C(3))
        return pb_fail_test(error, error_size,
                         "status-critical join did not block instant victory");
    result.joins++;
    (void)pb_escape_battle(&game);

    game_init(&game);
    game.field_enemies[0].x = PLEB_AREAS[0].start_x;
    game.field_enemies[0].y = PLEB_AREAS[0].start_y;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "reserved transition accepted a field enemy");
    game_init(&game);
    game.player_x = PLEB_AREAS[0].start_x;
    game.player_y = PLEB_AREAS[0].start_y;
    game.field_enemies[0].x = field_home_x - 5;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[1].x = field_home_x - 5;
    game.field_enemies[1].y = field_home_y;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "overlapping field enemies were accepted");
    game_init(&game);
    game.field_encounter_enemy = 0;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "inactive field encounter link was accepted");
    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    pb_reset_field_enemy(&game, 1);
    game.player_x = join_approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = join_contact_x;
    game.field_enemies[0].y = field_home_y;
    game.field_enemies[1].x = join_candidate_x;
    game.field_enemies[1].y = join_candidate_y;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN)
        return pb_fail_test(error, error_size,
                         "joined-link corruption setup failed");
    game.field_encounter_mask = UINT32_C(1);
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "partial joined encounter link was accepted");
    game_init(&game);
    game.field_enemies[0].x = 1;
    game.field_enemies[0].y = 10;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "field enemy outside its leash was accepted");

    game_init(&game);
    pb_isolate_field_enemy(&game, 0);
    game.player_x = approach_x;
    game.player_y = field_home_y;
    game.field_enemies[0].x = contact_x;
    game.field_enemies[0].y = field_home_y;
    old_x = game.player_x;
    old_y = game.player_y;
    for (guard = 0; guard < PLEB_PARTY_COUNT; ++guard)
        if ((game.joined_mask &
             (UINT32_C(1) << (unsigned int)guard)) != 0u) {
            game.party[guard].hp = 0;
            game.party[guard].target_hp = 0;
        }
    if (game_move(&game, 1, 0) != GAME_EVENT_NONE ||
        game.player_x != old_x || game.player_y != old_y ||
        game.field_enemies[0].mode == PLEB_FIELD_DESPAWN)
        return pb_fail_test(error, error_size,
                         "failed field encounter did not roll back contact");

    game_init(&game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size,
                         "legacy overlap migration setup failed");
    pb_put_u32(payload + 4u, GAME_V9_VERSION);
    pb_put_u32(payload + 12u, (uint32_t)PLEB_FIELD_ENEMIES[0].x);
    pb_put_u32(payload + 16u, (uint32_t)PLEB_FIELD_ENEMIES[0].y);
    (void)memset(payload + GAME_V9_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V9_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.player_x != PLEB_FIELD_ENEMIES[0].x ||
        restored.player_y != PLEB_FIELD_ENEMIES[0].y ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.field_enemies[0].respawn_steps != 1 ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0)
        return pb_fail_test(error, error_size,
                         "legacy field-home overlap was not deferred");

    game_init(&game);
    if (!pb_relocate_party(
            &game,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].area,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].x,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].y))
        return pb_fail_test(
            error, error_size,
            "v18 regional actor migration could not stage its landing");
    game.field_enemies[GAME_LEGACY_FIELD_ENEMY_SLOTS].mode =
        PLEB_FIELD_DESPAWN;
    game.field_enemies[GAME_LEGACY_FIELD_ENEMY_SLOTS].respawn_steps = 1;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(
            error, error_size,
            "v18 regional actor migration could not encode its prefix");
    pb_put_u32(payload + 4u, GAME_V18_VERSION);
    (void)memset(
        payload + GAME_V18_USED_BYTES, 0,
        GAME_SAVE_BYTES - GAME_V18_USED_BYTES);
    if (!game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_enemies[
            GAME_LEGACY_FIELD_ENEMY_SLOTS].mode !=
            PLEB_FIELD_DESPAWN ||
        restored.field_enemies[
            GAME_LEGACY_FIELD_ENEMY_SLOTS].respawn_steps != 1)
        return pb_fail_test(
            error, error_size,
            "v18 regional actor home overlap was not deferred");
    pb_put_u32(
        payload + GAME_V10_USED_BYTES,
        UINT32_C(1) <<
            (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(
            error, error_size,
            "v18 accepted a participant outside its actor prefix");
    result.hash = pb_replay_hash_step(
        result.hash, UINT32_C(0xe4180008));

    if (!pb_follower_replay_test(&result, error, error_size) ||
        !pb_field_hazard_replay_test(&result, error, error_size) ||
        !pb_field_movement_replay_test(&result, error, error_size) ||
        !field_group_pool_replay(&result, error, error_size) ||
        !field_regional_actor_replay(&result, error, error_size) ||
        !field_interior_replay(&result, error, error_size) ||
        !field_replay_safety(&result, error, error_size) ||
        !pb_field_spawn_loop_fuzz(&result, error, error_size) ||
        !pb_field_transition_fuzz(&result, error, error_size) ||
        !pb_field_simulation_fuzz(&result, error, error_size))
        return false;
    result.hash = pb_replay_hash_step(result.hash, result.behavior_mask);
    result.hash = pb_replay_hash_step(result.hash, result.advantage_mask);
    result.hash = pb_replay_hash_step(result.hash, result.join_mask);
    result.hash = pb_replay_hash_step(result.hash, result.instant_mask);
    result.hash = pb_replay_hash_step(result.hash, result.follower_mask);
    result.hash = pb_replay_hash_step(result.hash, result.hazard_mask);
    result.hash = pb_replay_hash_step(result.hash, result.movement_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.regional_actor_mask);
    result.hash = pb_replay_hash_step(result.hash, (uint32_t)result.contacts);
    result.hash = pb_replay_hash_step(result.hash, (uint32_t)result.joins);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.instant_victories);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.follower_steps);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.follower_transitions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.hazard_activations);
    result.hash = pb_replay_hash_step(result.hash, (uint32_t)result.travels);
    result.hash = pb_replay_hash_step(result.hash, (uint32_t)result.respawns);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.safety_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fuzz_seeds);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fuzz_actions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fuzz_transitions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fuzz_respawns);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fuzz_roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.spawn_deferrals);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.trap_checks);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.regional_roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.field_group_slots);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.pooled_groups);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.public_interiors);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.interior_roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.interior_interactions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.interior_battles);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.plate_collision_samples);
    if (result.behavior_mask != expected_behaviors ||
        result.advantage_mask != expected_advantages ||
        result.join_mask != expected_joins ||
        result.instant_mask != expected_instants ||
        result.follower_mask != expected_followers ||
        result.hazard_mask != expected_hazards ||
        result.movement_mask != expected_movement ||
        result.regional_actor_mask != expected_regional_actors ||
        result.contacts < 5 || result.joins != 2 ||
        result.instant_victories != 1 || result.respawns != 1 ||
        result.follower_steps < 128 ||
        result.follower_transitions != 64 ||
        result.hazard_activations != 6 ||
        result.travels != 1 ||
        result.safety_samples != (int)(PLEB_AREA_COUNT * 128u) ||
        result.fuzz_seeds != FIELD_FUZZ_SEED_COUNT ||
        result.fuzz_actions !=
            FIELD_FUZZ_SEED_COUNT * FIELD_FUZZ_ACTIONS_PER_SEED ||
        result.fuzz_transitions !=
            FIELD_FUZZ_TRANSITION_CYCLES +
            FIELD_FUZZ_SEED_COUNT *
                (FIELD_FUZZ_ACTIONS_PER_SEED /
                 FIELD_FUZZ_TRANSITION_INTERVAL) ||
        result.fuzz_respawns < (int)PLEB_FIELD_ENEMY_COUNT ||
        result.fuzz_roundtrips !=
            FIELD_FUZZ_TRANSITION_CYCLES +
            FIELD_FUZZ_SEED_COUNT *
                (FIELD_FUZZ_ACTIONS_PER_SEED /
                 FIELD_FUZZ_ROUNDTRIP_INTERVAL) ||
        result.spawn_deferrals != FIELD_FUZZ_EXPECTED_DEFERRALS ||
        result.regional_roundtrips !=
            (int)(PLEB_FIELD_ENEMY_COUNT -
                  GAME_LEGACY_FIELD_ENEMY_SLOTS) ||
        result.field_group_slots != 92 ||
        result.pooled_groups != 89 ||
        result.public_interiors != 30 ||
        result.interior_roundtrips != 27 ||
        result.interior_interactions != 201 ||
        result.interior_battles != 8 ||
        result.plate_collision_samples != 5 ||
        result.trap_checks !=
            FIELD_FUZZ_SEED_COUNT *
                ((FIELD_FUZZ_ACTIONS_PER_SEED +
                  FIELD_FUZZ_TRAP_INTERVAL - 1) /
                 FIELD_FUZZ_TRAP_INTERVAL) ||
        result.hash != GAME_EXPECTED_FIELD_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "field replay mismatch hash=%08" PRIx32
                " contacts=%d joins=%d instant=%d followers=%d/%d "
                "hazards=%d travel=%d respawns=%d fuzz=%d/%d/%d "
                "deferrals=%d traps=%d regional=%08" PRIx32 "/%d "
                "pools=%d/%d interiors=%d/%d/%d battles=%d",
                result.hash, result.contacts, result.joins,
                result.instant_victories, result.follower_steps,
                result.follower_transitions, result.hazard_activations,
                result.travels, result.respawns, result.fuzz_actions,
                result.fuzz_roundtrips, result.fuzz_respawns,
                result.spawn_deferrals, result.trap_checks,
                result.regional_actor_mask,
                result.regional_roundtrips,
                result.pooled_groups,
                result.field_group_slots,
                result.public_interiors,
                result.interior_roundtrips,
                result.interior_interactions,
                result.interior_battles);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
