#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int replay_power_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index)
        if (strcmp(PLEB_PSI[index].id, id) == 0)
            return (int)index;
    return -1;
}

static bool prepare_power_world(game_state *game)
{
    int member;
    if (!game) return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    game->story_stage = 20;
    game->known_destinations = pb_destination_mask_all();
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        pb_configure_progression_member(
            game, member, PLEB_MAX_LEVEL, 0, 10);
        game->party[member].pp = game->party[member].max_pp;
        game->party[member].condition = PLEB_CONDITION_NONE;
    }
    game->active_member = PLEB_ROLE_KID;
    game->selected_party = PLEB_ROLE_KID;
    return true;
}

static bool replay_battle_power_fixture(
    const pleb_psi_def *power, uint32_t *signature,
    char *error, size_t error_size)
{
    game_state game;
    psi_application_result application;
    int actor;
    int target;
    int index;
    if (!power || !signature ||
        !pb_psi_allows_context(power, PLEB_POWER_BATTLE) ||
        !pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "battle power fixture setup failed");
    game.story_stage = 20;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pb_configure_progression_member(
            &game, index, PLEB_MAX_LEVEL, 0, 10);
        game.party[index].pp = game.party[index].max_pp;
        game.party[index].condition = PLEB_CONDITION_BLUE;
        game.party[index].target_hp =
            pb_maximum_int(1, game.party[index].max_hp / 2);
    }
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].kind = 3;
        game.enemies[index].max_hp = 1000;
        game.enemies[index].hp = 1000;
        game.enemies[index].mood = 100;
        game.enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    actor = power->owner;
    target = (actor + 1) % PLEB_PARTY_COUNT;
    game.active_member = actor;
    game.selected_party = target;
    game.target_enemy = 0;
    game.rng = UINT32_C(1);
    if (power->effect == PLEB_PSI_REVIVE) {
        game.party[target].hp = 0;
        game.party[target].target_hp = 0;
    } else {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            game.party[index].hp = game.party[index].target_hp;
    }
    if (power->effect == PLEB_PSI_RESTORE_PP)
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (index != actor)
                game.party[index].pp = 0;
    application = pb_apply_psi_detailed(
        &game, power, target, 0, 2);
    if (application.targets < 1 ||
        (pb_psi_effect_targets_allies(power->effect) &&
         application.affected < 1) ||
        (!pb_psi_effect_targets_allies(power->effect) &&
         application.attempted_hits < 1) ||
        ((power->effect == PLEB_PSI_DAMAGE ||
          power->effect == PLEB_PSI_MOOD) &&
         application.amount < 1))
        return pb_fail_test(
            error, error_size,
            "authored battle power did not resolve its category");
    *signature = pb_replay_hash_step(
        *signature, (uint32_t)application.targets);
    *signature = pb_replay_hash_step(
        *signature, (uint32_t)application.affected);
    *signature = pb_replay_hash_step(
        *signature, (uint32_t)application.amount);
    return true;
}

bool game_power_replay_test(
    pleb_power_replay_report *report,
    char *error, size_t error_size)
{
    pleb_power_replay_report result = {0};
    int category_counts[PLEB_POWER_CATEGORY_COUNT] = {0};
    int category_fixtures[PLEB_POWER_CATEGORY_COUNT] = {0};
    int owner_counts[PLEB_PARTY_COUNT] = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    int family_count = 0;
    int member;
    int index;
    result.hash = UINT32_C(2166136261);
    if (PLEB_PSI_COUNT != 32u ||
        !pleb_content_validate(NULL, 0u))
        return pb_fail_test(
            error, error_size,
            "the 32-record power catalog is invalid");
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        bool first_family = true;
        int other;
        if (power->owner < 0 || power->owner >= PLEB_PARTY_COUNT ||
            power->category < PLEB_POWER_OFFENSE ||
            power->category >= PLEB_POWER_CATEGORY_COUNT ||
            power->resource != PLEB_POWER_RESOURCE_PP ||
            power->cost < 1 || power->tier < 1 || power->tier > 4 ||
            power->unlock_stage < 0 || power->unlock_stage > 20 ||
            power->contexts == UINT32_C(0) ||
            strcmp(
                game_power_category_name((int)power->category), "?") == 0)
            return pb_fail_test(
                error, error_size,
                "power catalog lost explicit runtime metadata");
        owner_counts[power->owner]++;
        category_counts[power->category]++;
        for (other = 0; other < index; ++other)
            if (strcmp(PLEB_PSI[other].family, power->family) == 0) {
                first_family = false;
                break;
            }
        if (first_family) family_count++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)power->owner |
            (uint32_t)power->category << 4 |
            (uint32_t)power->tier << 8 |
            power->contexts << 12);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)power->power |
            (uint32_t)power->accuracy << 16);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)power->cost |
            (uint32_t)power->unlock_level << 12 |
            (uint32_t)power->unlock_bond << 20 |
            (uint32_t)power->unlock_stage << 24);
        result.powers++;
    }
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (owner_counts[member] != 8)
            return pb_fail_test(
                error, error_size,
                "power ownership is not eight records per member");
    for (index = 0; index < PLEB_POWER_CATEGORY_COUNT; ++index) {
        if (category_counts[index] < 2)
            return pb_fail_test(
                error, error_size,
                "a required power category has fewer than two records");
        result.categories++;
    }
    result.families = family_count;
    result.coverage_mask |=
        GAME_REPLAY_POWER_CATALOG |
        GAME_REPLAY_POWER_CATEGORIES |
        GAME_REPLAY_POWER_UI;

    {
        static const char *const tier_ids[4] = {
            "pulse_a", "pulse_b", "pulse_c", "pulse_d"
        };
        static const pleb_target_mode expected_targets[4] = {
            PLEB_TARGET_ONE_ENEMY,
            PLEB_TARGET_ENEMY_GROUP,
            PLEB_TARGET_ALL_ENEMIES,
            PLEB_TARGET_ALL_ENEMIES
        };
        static const int expected_target_counts[4] = {1, 2, 3, 3};
        const pleb_psi_def *previous = NULL;
        for (index = 0; index < 4; ++index) {
            int power_index = replay_power_index(tier_ids[index]);
            const pleb_psi_def *power = pleb_psi(power_index);
            psi_application_result application;
            int enemy;
            if (!power || power->tier != index + 1 ||
                power->target != expected_targets[index] ||
                strcmp(power->family, "curb_pulse") != 0 ||
                (previous &&
                 (power->power <= previous->power ||
                  power->accuracy <= previous->accuracy ||
                  power->cost <= previous->cost)))
                return pb_fail_test(
                    error, error_size,
                    "four-tier power family metadata regressed");
            if (!pb_replay_prepare_four(&game, 3))
                return pb_fail_test(
                    error, error_size,
                    "four-tier runtime setup failed");
            game.story_stage = 20;
            pb_configure_progression_member(
                &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL, 0, 10);
            game.active_member = PLEB_ROLE_KID;
            game.target_enemy = 0;
            game.enemy_count = 3;
            for (enemy = 0; enemy < 3; ++enemy) {
                game.enemies[enemy].kind = enemy < 2 ? 3 : 4;
                game.enemies[enemy].max_hp = 2000;
                game.enemies[enemy].hp = 2000;
                game.enemies[enemy].mood = 100;
                game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
            }
            game.rng = UINT32_C(1);
            application = pb_apply_psi_detailed(
                &game, power, PLEB_ROLE_KID, 0, 2);
            if (application.targets != expected_target_counts[index] ||
                application.amount < 1)
                return pb_fail_test(
                    error, error_size,
                    "four-tier target breadth or effect did not grow");
            result.hash = pb_replay_hash_step(
                result.hash,
                (uint32_t)application.targets |
                (uint32_t)application.amount << 8);
            result.tier_samples++;
            previous = power;
        }
    }
    result.coverage_mask |= GAME_REPLAY_POWER_FAMILIES;

    if (!prepare_power_world(&game))
        return pb_fail_test(
            error, error_size,
            "power unlock matrix setup failed");
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        game.story_stage = power->unlock_stage;
        pb_configure_progression_member(
            &game, power->owner, power->unlock_level,
            0, power->unlock_bond);
        if ((game.party[power->owner].learned_psi & bit) == UINT32_C(0))
            return pb_fail_test(
                error, error_size,
                "power failed its exact unlock boundary");
        result.unlock_samples++;
        if (power->unlock_level > 1) {
            pb_configure_progression_member(
                &game, power->owner, power->unlock_level - 1,
                0, power->unlock_bond);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return pb_fail_test(
                    error, error_size,
                    "power ignored its level prerequisite");
            result.unlock_samples++;
        }
        if (power->unlock_bond > 0) {
            pb_configure_progression_member(
                &game, power->owner, power->unlock_level,
                0, power->unlock_bond - 1);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return pb_fail_test(
                    error, error_size,
                    "power ignored its Bond prerequisite");
            result.unlock_samples++;
        }
        if (power->unlock_stage > 0) {
            game.story_stage = power->unlock_stage - 1;
            pb_configure_progression_member(
                &game, power->owner, power->unlock_level,
                0, power->unlock_bond);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return pb_fail_test(
                    error, error_size,
                    "power ignored its story-stage prerequisite");
            result.unlock_samples++;
        }
        result.hash = pb_replay_hash_step(
            result.hash,
            bit ^ (uint32_t)result.unlock_samples);
    }
    result.coverage_mask |= GAME_REPLAY_POWER_UNLOCKS;

    for (index = 0; index < PLEB_POWER_CATEGORY_COUNT; ++index) {
        int power_index;
        if (index == PLEB_POWER_FIELD ||
            index == PLEB_POWER_TELEPORT)
            continue;
        for (power_index = 0;
             (size_t)power_index < PLEB_PSI_COUNT &&
             category_fixtures[index] < 2;
             ++power_index) {
            const pleb_psi_def *power = &PLEB_PSI[power_index];
            if ((int)power->category != index ||
                !pb_psi_allows_context(power, PLEB_POWER_BATTLE))
                continue;
            if (!replay_battle_power_fixture(
                    power, &result.hash, error, error_size))
                return false;
            category_fixtures[index]++;
            result.battle_samples++;
        }
        if (category_fixtures[index] != 2)
            return pb_fail_test(
                error, error_size,
                "battle category lacks two runtime fixtures");
    }
    result.coverage_mask |= GAME_REPLAY_POWER_BATTLE;

    {
        int sidewalk = replay_power_index("sidewalk_patch");
        int weather = replay_power_index("weather_break");
        int revival = replay_power_index("revival_receipt");
        int recall = replay_power_index("curb_recall");
        int route = replay_power_index("route_fold");
        int open_channel = replay_power_index("open_channel");
        int pulse = replay_power_index("pulse_a");
        int quiet = replay_power_index("hypnosis");
        int before_pp;
        int before_target;
        int before_area;
        psi_application_result application;
        if (sidewalk < 0 || weather < 0 || revival < 0 ||
            recall < 0 || route < 0 || open_channel < 0 ||
            pulse < 0 || quiet < 0)
            return pb_fail_test(
                error, error_size,
                "power behavior fixtures are unavailable");

        if (!prepare_power_world(&game) ||
            game_toggle_power(&game) != GAME_EVENT_CONFIRM ||
            game.mode != GAME_MODE_POWER ||
            !strstr(game.message, "TELEPORT") ||
            !strstr(game.message, "T1"))
            return pb_fail_test(
                error, error_size,
                "field power menu did not expose category and tier");
        result.field_samples++;
        game.active_member = PLEB_ROLE_INVENTOR;
        game.selected_psi[PLEB_ROLE_INVENTOR] = sidewalk;
        game.selected_party = PLEB_ROLE_KID;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != before_pp ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "no-effect field healing spent PP");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp - 30;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].hp;
        before_target = game.party[PLEB_ROLE_KID].target_hp;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_HEAL ||
            game.party[PLEB_ROLE_KID].target_hp <= before_target ||
            game.party[PLEB_ROLE_INVENTOR].pp !=
                before_pp - PLEB_PSI[sidewalk].cost)
            return pb_fail_test(
                error, error_size,
                "field healing effect or PP cost failed");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_FIELD]++;

        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp - 20;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].hp;
        game.party[PLEB_ROLE_INVENTOR].pp = 0;
        before_target = game.party[PLEB_ROLE_KID].target_hp;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != 0 ||
            game.party[PLEB_ROLE_KID].target_hp != before_target ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "zero-PP field recovery changed its target or resource");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        game.party[PLEB_ROLE_INVENTOR].pp =
            game.party[PLEB_ROLE_INVENTOR].max_pp;

        game.selected_psi[PLEB_ROLE_INVENTOR] = weather;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            game.party[member].condition = PLEB_CONDITION_BLUE;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_STATUS ||
            game.party[PLEB_ROLE_INVENTOR].pp !=
                before_pp - PLEB_PSI[weather].cost)
            return pb_fail_test(
                error, error_size,
                "field all-party cure failed");
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            if (game.party[member].condition != PLEB_CONDITION_NONE)
                return pb_fail_test(
                    error, error_size,
                    "field cure left a joined condition");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_FIELD]++;

        game.active_member = PLEB_ROLE_PAL;
        game.selected_psi[PLEB_ROLE_PAL] = revival;
        game.selected_party = PLEB_ROLE_ODDBALL;
        game.party[PLEB_ROLE_ODDBALL].hp = 0;
        game.party[PLEB_ROLE_ODDBALL].target_hp = 0;
        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_HEAL ||
            game.party[PLEB_ROLE_ODDBALL].hp != 1 ||
            game.party[PLEB_ROLE_ODDBALL].target_hp <= 1 ||
            game.party[PLEB_ROLE_PAL].pp !=
                before_pp - PLEB_PSI[revival].cost)
            return pb_fail_test(
                error, error_size,
                "field revival boundary failed");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_PAL].pp != before_pp ||
            !strstr(game.message, "target is not legal") ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "invalid revival target spent PP or hid its cause");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return pb_fail_test(
                error, error_size,
                "field recall setup failed");
        if (!pb_transition_party(
                &game, 1, PLEB_AREAS[1].destination_x,
                PLEB_AREAS[1].destination_y))
            return pb_fail_test(
                error, error_size,
                "field recall could not leave its checkpoint");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = recall;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_DOOR ||
            game.area != game.checkpoint_area ||
            game.player_x != game.checkpoint_x ||
            game.player_y != game.checkpoint_y ||
            game.party[PLEB_ROLE_KID].pp !=
                before_pp - PLEB_PSI[recall].cost)
            return pb_fail_test(
                error, error_size,
                "checkpoint recall did not land atomically");
        result.field_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_TELEPORT]++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = recall;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].pp != before_pp ||
            !strstr(game.message, "already at") ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "same-landing recall spent PP or hid its cause");
        result.field_samples++;
        result.cost_samples++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = 2;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_DOOR ||
            game.area != 2 ||
            game.party[PLEB_ROLE_ODDBALL].pp !=
                before_pp - PLEB_PSI[route].cost)
            return pb_fail_test(
                error, error_size,
                "visited-route power did not land atomically");
        result.field_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_TELEPORT]++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = (int)PLEB_AREA_COUNT;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        before_area = game.area;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.area != before_area ||
            game.party[PLEB_ROLE_ODDBALL].pp != before_pp ||
            !strstr(game.message, "not known") ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "unknown-route power moved, spent PP, or hid its cause");
        result.field_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return pb_fail_test(
                error, error_size,
                "interrupted route setup failed");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = 1;
        game.field_enemies[0].mode = PLEB_FIELD_NOTICE;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        before_area = game.area;
        if (pb_use_field_power(&game) != GAME_EVENT_NOTICE ||
            game.area != before_area ||
            game.party[PLEB_ROLE_ODDBALL].pp != before_pp ||
            !strstr(game.message, "no PP spent"))
            return pb_fail_test(
                error, error_size,
                "interrupted teleport moved or spent PP");
        result.field_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return pb_fail_test(
                error, error_size,
                "field context rejection setup failed");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = pulse;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (pb_use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].pp != before_pp)
            return pb_fail_test(
                error, error_size,
                "battle-only power resolved in the field");
        result.field_samples++;
        result.cost_samples++;

        if (!pb_replay_prepare_four(&game, 3))
            return pb_fail_test(
                error, error_size,
                "battle context rejection setup failed");
        game.story_stage = 20;
        pb_configure_progression_member(
            &game, PLEB_ROLE_INVENTOR, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_INVENTOR].pp =
            game.party[PLEB_ROLE_INVENTOR].max_pp;
        game.active_member = PLEB_ROLE_INVENTOR;
        game.selected_psi[PLEB_ROLE_INVENTOR] = sidewalk;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (pb_battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != before_pp)
            return pb_fail_test(
                error, error_size,
                "field-only power resolved in battle");
        result.battle_samples++;
        result.cost_samples++;

        if (!pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "on-cast power cost setup failed");
        game.story_stage = 20;
        pb_configure_progression_member(
            &game, PLEB_ROLE_ODDBALL, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_ODDBALL].pp =
            game.party[PLEB_ROLE_ODDBALL].max_pp;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = quiet;
        game.target_enemy = 0;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        if (pb_battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_PSI ||
            game.party[PLEB_ROLE_ODDBALL].pp !=
                before_pp - PLEB_PSI[quiet].cost)
            return pb_fail_test(
                error, error_size,
                "on-cast PP policy did not charge an immune cast");
        result.battle_samples++;
        result.cost_samples++;

        if (!pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "on-effect battle cost setup failed");
        game.story_stage = 20;
        pb_configure_progression_member(
            &game, PLEB_ROLE_PAL, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_PAL].pp =
            game.party[PLEB_ROLE_PAL].max_pp;
        game.active_member = PLEB_ROLE_PAL;
        game.selected_psi[PLEB_ROLE_PAL] = 3;
        game.selected_party = PLEB_ROLE_KID;
        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].max_hp;
        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (pb_battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_PSI ||
            game.party[PLEB_ROLE_PAL].pp != before_pp)
            return pb_fail_test(
                error, error_size,
                "on-effect battle no-op spent PP");
        result.battle_samples++;
        result.cost_samples++;

        if (!pb_replay_prepare_four(&game, 3))
            return pb_fail_test(
                error, error_size,
                "PP recovery setup failed");
        game.story_stage = 20;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            pb_configure_progression_member(
                &game, member, PLEB_MAX_LEVEL, 0, 10);
            game.party[member].pp =
                member == PLEB_ROLE_ODDBALL ?
                game.party[member].max_pp : 0;
        }
        game.active_member = PLEB_ROLE_ODDBALL;
        application = pb_apply_psi_detailed(
            &game, &PLEB_PSI[open_channel],
            PLEB_ROLE_KID, 0, 0);
        if (application.affected != 3 ||
            application.amount != 3 * PLEB_PSI[open_channel].power)
            return pb_fail_test(
                error, error_size,
                "all-party PP recovery did not respect its cap");
        result.battle_samples++;
        result.recovery_samples++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)application.amount |
            (uint32_t)application.affected << 16);
    }
    if (category_fixtures[PLEB_POWER_FIELD] != 2 ||
        category_fixtures[PLEB_POWER_TELEPORT] != 2)
        return pb_fail_test(
            error, error_size,
            "field categories lack two runtime fixtures");
    result.coverage_mask |=
        GAME_REPLAY_POWER_FIELD |
        GAME_REPLAY_POWER_RECOVERY |
        GAME_REPLAY_POWER_COST;

    if (!prepare_power_world(&game))
        return pb_fail_test(
            error, error_size,
            "power save normalization setup failed");
    game.mode = GAME_MODE_POWER;
    game.return_mode = GAME_MODE_WORLD;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_psi[PLEB_ROLE_INVENTOR] =
        replay_power_index("sidewalk_patch");
    game.selected_party = PLEB_ROLE_KID;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_WORLD ||
        restored.return_mode != GAME_MODE_WORLD ||
        restored.selected_psi[PLEB_ROLE_INVENTOR] !=
            game.selected_psi[PLEB_ROLE_INVENTOR] ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "transient power menu did not normalize in v17");
    result.roundtrips++;
    result.hash = pb_replay_hash_step(
        result.hash, kilixstate_crc32(payload, sizeof payload));
    result.coverage_mask |= GAME_REPLAY_POWER_SAVE;

    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.powers);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.categories);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.families);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.tier_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.battle_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.field_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.recovery_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.cost_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_POWER_ALL ||
        result.powers != 32 ||
        result.categories != PLEB_POWER_CATEGORY_COUNT ||
        result.families != 28 ||
        result.tier_samples != 4 ||
        result.unlock_samples != 104 ||
        result.battle_samples != 16 ||
        result.field_samples != 13 ||
        result.recovery_samples != 7 ||
        result.cost_samples != 15 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_POWER_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "power replay mismatch mask=%08" PRIx32
                " powers=%d categories=%d families=%d tiers=%d "
                "unlocks=%d battle=%d field=%d recovery=%d "
                "costs=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.powers,
                result.categories, result.families,
                result.tier_samples, result.unlock_samples,
                result.battle_samples, result.field_samples,
                result.recovery_samples, result.cost_samples,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
