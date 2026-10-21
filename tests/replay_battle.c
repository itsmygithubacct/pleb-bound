#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static bool target_mode_replay_test(pleb_battle_replay_report *report,
                                    char *error, size_t error_size)
{
    game_state game;
    pleb_psi_def power = {
        .id = "replay",
        .name = "Replay PSI",
        .description = "Exercises target masks.",
        .owner = PLEB_ROLE_KID,
        .unlock_level = 1,
        .power = 1,
        .effect = PLEB_PSI_DAMAGE,
        .target = PLEB_TARGET_NONE
    };
    int mode;
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(&game, 5, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size, "target-mode replay setup failed");
    game.transition_ticks = 0;
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.target_enemy = 1;
    for (mode = PLEB_TARGET_SELF; mode < PLEB_TARGET_MODE_COUNT; ++mode) {
        psi_target_masks masks;
        uint32_t expected_party = 0u;
        uint32_t expected_enemies = 0u;
        power.target = (pleb_target_mode)mode;
        power.effect =
            mode <= PLEB_TARGET_ALL_ALLIES ?
            PLEB_PSI_HEAL : PLEB_PSI_DAMAGE;
        if (mode == PLEB_TARGET_SELF)
            expected_party =
                UINT32_C(1) << (unsigned int)game.active_member;
        else if (mode == PLEB_TARGET_ONE_ALLY)
            expected_party =
                UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR;
        else if (mode == PLEB_TARGET_ALL_ALLIES)
            expected_party = PLEB_PARTY_MASK;
        else if (mode == PLEB_TARGET_ONE_ENEMY)
            expected_enemies = UINT32_C(2);
        else if (mode == PLEB_TARGET_ENEMY_GROUP)
            expected_enemies = UINT32_C(6);
        else if (mode == PLEB_TARGET_ALL_ENEMIES)
            expected_enemies = UINT32_C(7);
        masks = pb_resolve_psi_targets(
            &game, &power, game.selected_party, game.target_enemy);
        if (mode == PLEB_TARGET_RANDOM) {
            if (masks.enemies == 0u ||
                (masks.enemies & (masks.enemies - UINT32_C(1))) != 0u ||
                (masks.enemies & UINT32_C(7)) == 0u)
                return pb_fail_test(error, error_size,
                                 "random target mode was not singular");
        } else if (masks.party != expected_party ||
                   masks.enemies != expected_enemies) {
            return pb_fail_test(error, error_size,
                             "explicit PSI target mask drifted");
        }
        report->target_mode_mask |=
            UINT32_C(1) << (unsigned int)mode;
        report->hash = pb_replay_hash_step(
            report->hash, masks.party | (masks.enemies << 8));
    }
    power.target = PLEB_TARGET_RANDOM;
    power.effect = PLEB_PSI_HEAL;
    {
        psi_target_masks masks = pb_resolve_psi_targets(
            &game, &power, game.selected_party, game.target_enemy);
        if (masks.party == 0u ||
            (masks.party & (masks.party - UINT32_C(1))) != 0u ||
            (masks.party & PLEB_PARTY_MASK) == 0u)
            return pb_fail_test(error, error_size,
                             "random ally target mode was not singular");
    }
    return true;
}

static bool action_order_is_stable(const game_state *game)
{
    uint32_t token_mask = 0u;
    int index;
    if (!game || game->action_order_count < 1 ||
        game->action_order_count > PLEB_ACTION_SLOTS)
        return false;
    for (index = 0; index < game->action_order_count; ++index) {
        int token = game->action_order[index];
        uint32_t bit;
        if (token < 0 || token >= PLEB_ACTION_SLOTS ||
            game->action_scores[index] < 1)
            return false;
        bit = UINT32_C(1) << (unsigned int)token;
        if ((token_mask & bit) != 0u) return false;
        token_mask |= bit;
        if (index > 0 &&
            (game->action_scores[index - 1] <
                 game->action_scores[index] ||
             (game->action_scores[index - 1] ==
                  game->action_scores[index] &&
              game->action_order[index - 1] > token)))
            return false;
    }
    return true;
}

static bool action_order_replay_test(pleb_battle_replay_report *report,
                                     char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    game_state repeated;
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t variance_mask = 0u;
    bool tie_seen = false;
    int sample;
    int index;
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size, "action-order replay setup failed");
    game.transition_ticks = 0;
    if (game.action_order_count != PLEB_ACTION_SLOTS ||
        game.action_order_cursor < 1 ||
        game.action_order[game.action_order_cursor - 1] !=
            game.active_member ||
        !action_order_is_stable(&game))
        return pb_fail_test(error, error_size, "action-order cursor is invalid");

    for (sample = 0; sample < 100000; ++sample) {
        game.battle_round = 2;
        game.encounter_advantage = PLEB_ADVANTAGE_NORMAL;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            game.party[index].hp = game.party[index].max_hp;
            game.party[index].target_hp = game.party[index].max_hp;
            game.party[index].condition = PLEB_CONDITION_NONE;
        }
        for (index = 0; index < game.enemy_count; ++index) {
            game.enemies[index].hp = game.enemies[index].max_hp;
            game.enemies[index].condition = PLEB_ENEMY_NORMAL;
        }
        pb_build_action_order(&game);
        if (game.action_order_count != PLEB_ACTION_SLOTS ||
            !action_order_is_stable(&game))
            return pb_fail_test(error, error_size,
                             "seeded action-order property failed");
        for (index = 1; index < game.action_order_count; ++index)
            if (game.action_scores[index - 1] ==
                game.action_scores[index])
                tie_seen = true;
        for (index = 0; index < game.action_order_count; ++index) {
            int token = game.action_order[index];
            int variance =
                game.action_scores[index] -
                pb_action_score_with_variance(&game, token, 0);
            if (variance < -GAME_ACTION_VARIANCE ||
                variance > GAME_ACTION_VARIANCE)
                return pb_fail_test(error, error_size,
                                 "action variance escaped its bound");
            variance_mask |= UINT32_C(1) <<
                (unsigned int)(variance + GAME_ACTION_VARIANCE);
        }
    }
    if (variance_mask != UINT32_C(0x7f) || !tie_seen)
        return pb_fail_test(error, error_size,
                         "action variance or stable ties lacked coverage");

    repeated = game;
    pb_build_action_order(&game);
    pb_build_action_order(&repeated);
    if (game.rng != repeated.rng ||
        memcmp(game.action_order, repeated.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(game.action_scores, repeated.action_scores,
               sizeof game.action_scores) != 0)
        return pb_fail_test(error, error_size,
                         "same-seed action order was not reproducible");

    for (index = PLEB_ADVANTAGE_NORMAL;
         index < PLEB_ADVANTAGE_COUNT; ++index) {
        game_state opening;
        int position;
        game_init(&opening);
        opening.rng = UINT32_C(0x51a7e123);
        if (!game_party_join(&opening, PLEB_ROLE_INVENTOR) ||
            game_begin_group_with_advantage(
                &opening, 4, -1,
                (pleb_encounter_advantage)index) !=
                GAME_EVENT_ENCOUNTER ||
            opening.encounter_advantage !=
                (pleb_encounter_advantage)index ||
            !action_order_is_stable(&opening))
            return pb_fail_test(error, error_size,
                             "advantage encounter setup was not stable");
        if (index == PLEB_ADVANTAGE_PARTY) {
            for (position = 0; position < PLEB_PARTY_COUNT; ++position)
                if (opening.action_order[position] >= PLEB_PARTY_COUNT)
                    return pb_fail_test(error, error_size,
                                     "party opening lost readiness priority");
        } else if (index == PLEB_ADVANTAGE_ENEMY) {
            for (position = 0; position < PLEB_ENEMY_SLOTS; ++position)
                if (opening.action_order[position] < PLEB_PARTY_COUNT)
                    return pb_fail_test(error, error_size,
                                     "enemy ambush lost readiness priority");
        }
        if (report)
            report->advantage_mask |=
                UINT32_C(1) << (unsigned int)index;
    }
    {
        game_state invalid;
        game_init(&invalid);
        if (game_begin_group_with_advantage(
                &invalid, 0, -1, PLEB_ADVANTAGE_COUNT) !=
            GAME_EVENT_NONE)
            return pb_fail_test(error, error_size,
                             "invalid advantage setup was accepted");
    }

    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_STUNNED;
    pb_reset_action_order(&game);
    game.action_order[0] = PLEB_ROLE_KID;
    game.action_scores[0] = 10000;
    game.action_order[1] = PLEB_ROLE_PAL;
    game.action_scores[1] = 9999;
    game.action_order_count = 2;
    game.action_order_cursor = 0;
    pb_advance_action_order(&game);
    if (game.party[PLEB_ROLE_KID].condition != PLEB_CONDITION_NONE ||
        game.active_member != PLEB_ROLE_PAL ||
        game.action_order_cursor != 2)
        return pb_fail_test(error, error_size,
                         "STUNNED actor did not lose exactly one token");

    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    pb_reset_action_order(&game);
    game.action_order[0] = PLEB_ROLE_KID;
    game.action_scores[0] = 10000;
    game.action_order[1] = PLEB_ROLE_PAL;
    game.action_scores[1] = 9999;
    game.action_order_count = 2;
    game.action_order_cursor = 0;
    game.active_member = PLEB_ROLE_KID;
    pb_advance_action_order(&game);
    if (game.active_member != PLEB_ROLE_PAL ||
        game.action_order_cursor != 2)
        return pb_fail_test(error, error_size,
                         "newly unconscious actor kept its token");
    game.party[PLEB_ROLE_KID].hp =
        game.party[PLEB_ROLE_KID].max_hp;
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp;

    game.battle_round = 1;
    game.encounter_advantage = PLEB_ADVANTAGE_PARTY;
    game.rng = UINT32_C(0x51a7e123);
    pb_build_action_order(&game);
    pb_advance_action_order(&game);
    game.run_attempts = 2;
    game.formation[PLEB_ROLE_PAL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_FRONT;
    game.auto_battle = true;
    game.party[PLEB_ROLE_KID].physical_shield = 7;
    game.party[PLEB_ROLE_KID].physical_shield_hits = 2;
    game.party[PLEB_ROLE_PAL].ability_shield = 6;
    game.party[PLEB_ROLE_PAL].ability_shield_rounds = 2;
    game.party[PLEB_ROLE_ODDBALL].counter_power = 5;
    game.party[PLEB_ROLE_ODDBALL].counter_hits = 1;
    game.party[PLEB_ROLE_INVENTOR].reflect_hits = 1;
    game.role_tutorial_mask =
        (UINT32_C(1) << PLEB_ROLE_KID) |
        (UINT32_C(1) << PLEB_ROLE_ODDBALL);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.action_order_count != game.action_order_count ||
        restored.action_order_cursor != game.action_order_cursor ||
        restored.run_attempts != game.run_attempts ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.party[PLEB_ROLE_KID].physical_shield != 7 ||
        restored.party[PLEB_ROLE_KID].physical_shield_hits != 2 ||
        restored.party[PLEB_ROLE_PAL].ability_shield != 6 ||
        restored.party[PLEB_ROLE_PAL].ability_shield_rounds != 2 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_power != 5 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_hits != 1 ||
        restored.party[PLEB_ROLE_INVENTOR].reflect_hits != 1 ||
        restored.role_tutorial_mask != game.role_tutorial_mask ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return pb_fail_test(error, error_size,
                         "version-10 role practice did not survive save");
    pb_put_u32(payload + 4u, GAME_V9_VERSION);
    (void)memset(payload + GAME_V9_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V9_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.role_tutorial_mask != game.role_tutorial_mask ||
        restored.field_encounter_enemy != -1 ||
        memcmp(restored.field_enemies, game.field_enemies,
               sizeof game.field_enemies) != 0)
        return pb_fail_test(error, error_size,
                         "version-9 field-enemy migration failed");
    pb_put_u32(payload + 4u, GAME_V8_VERSION);
    (void)memset(payload + GAME_V8_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V8_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.role_tutorial_mask != 0u ||
        restored.party[PLEB_ROLE_KID].physical_shield != 7 ||
        restored.party[PLEB_ROLE_KID].physical_shield_hits != 2 ||
        restored.party[PLEB_ROLE_PAL].ability_shield != 6 ||
        restored.party[PLEB_ROLE_PAL].ability_shield_rounds != 2 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_power != 5 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_hits != 1 ||
        restored.party[PLEB_ROLE_INVENTOR].reflect_hits != 1 ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return pb_fail_test(error, error_size,
                         "version-8 role-practice migration failed");
    pb_put_u32(payload + 4u, GAME_V7_VERSION);
    (void)memset(payload + GAME_V7_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V7_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.role_tutorial_mask != 0u ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        !pb_member_defenses_clear(&restored.party[PLEB_ROLE_KID]) ||
        !pb_member_defenses_clear(&restored.party[PLEB_ROLE_PAL]) ||
        !pb_member_defenses_clear(&restored.party[PLEB_ROLE_ODDBALL]) ||
        !pb_member_defenses_clear(&restored.party[PLEB_ROLE_INVENTOR]) ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return pb_fail_test(error, error_size,
                         "version-7 defense migration failed");
    pb_put_u32(payload + 4u, GAME_V6_VERSION);
    (void)memset(payload + GAME_V6_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V6_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle ||
        restored.formation[PLEB_ROLE_KID] != PLEB_FORMATION_FRONT ||
        restored.formation[PLEB_ROLE_PAL] != PLEB_FORMATION_FRONT ||
        restored.formation[PLEB_ROLE_ODDBALL] != PLEB_FORMATION_BACK ||
        restored.formation[PLEB_ROLE_INVENTOR] != PLEB_FORMATION_BACK ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return pb_fail_test(error, error_size,
                         "version-6 tactics migration failed");
    pb_put_u32(payload + 4u, GAME_V5_VERSION);
    (void)memset(payload + GAME_V5_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V5_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != PLEB_ADVANTAGE_NORMAL ||
        !action_order_is_stable(&restored))
        return pb_fail_test(error, error_size,
                         "version-5 initiative migration failed");
    pb_put_u32(payload + 4u, GAME_V4_VERSION);
    (void)memset(payload + GAME_V4_USED_BYTES, 0,
                 GAME_V4_BYTES - GAME_V4_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V4_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.action_order_count < 1 ||
        restored.action_order_cursor != 1 ||
        restored.action_order[0] != restored.active_member)
        return pb_fail_test(error, error_size,
                         "version-4 encounter order migration failed");
    if (report) {
        report->order_samples = 100000;
        report->hash = pb_replay_hash_step(report->hash, variance_mask);
        report->hash = pb_replay_hash_step(report->hash, game.rng);
    }
    return true;
}

int pb_replay_psi_with_effect(int member, pleb_psi_effect effect)
{
    size_t index;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index)
        if (PLEB_PSI[index].owner == member &&
            PLEB_PSI[index].effect == effect)
            return (int)index;
    return -1;
}

bool pb_battle_log_contains(const game_state *game,
                                const char *needle)
{
    int index;
    if (!game || !needle) return false;
    for (index = 0; index < game->battle_log_count; ++index)
        if (strstr(game->battle_log[index], needle))
            return true;
    return false;
}

static bool formation_auto_replay_test(pleb_battle_replay_report *report,
                                       char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int target_counts[PLEB_PARTY_COUNT] = {0};
    int front_bash;
    int back_bash;
    int front_damage;
    int back_damage;
    int index;
    int cursor;
    int sleep_psi;
    const pleb_enemy_def *enemy;
    pleb_command command;
    game_event event;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_toggle_formation(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_FORMATION ||
        game_formation_move(&game, 1, 0) != GAME_EVENT_PARTY ||
        game.formation[PLEB_ROLE_KID] != PLEB_FORMATION_BACK ||
        game_formation_move(&game, 0, 1) != GAME_EVENT_CONFIRM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game_formation_move(&game, 1, 0) != GAME_EVENT_ERROR ||
        game.formation[PLEB_ROLE_PAL] != PLEB_FORMATION_FRONT ||
        game_action(&game) != GAME_EVENT_ERROR ||
        game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "formation menu or front-line invariant failed");
    if (report)
        report->formation_mask =
            (UINT32_C(1) << PLEB_FORMATION_FRONT) |
            (UINT32_C(1) << PLEB_FORMATION_BACK);

    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    game.formation[PLEB_ROLE_PAL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_INVENTOR] = PLEB_FORMATION_BACK;
    if (game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size,
                         "formation battle setup failed");
    enemy = pleb_enemy(2);
    if (!enemy) return pb_fail_test(error, error_size,
                                 "formation enemy definition missing");
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    front_bash = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 1);
    front_damage = pb_enemy_damage_against(
        &game, enemy, PLEB_ROLE_KID);
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_BACK;
    back_bash = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 1);
    back_damage = pb_enemy_damage_against(
        &game, enemy, PLEB_ROLE_KID);
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    for (index = 0; index < 6000; ++index) {
        int target = pb_conscious_target_by_roll(
            &game, (uint32_t)index);
        if (target < 0 || target >= PLEB_PARTY_COUNT)
            return pb_fail_test(error, error_size,
                             "formation targeting produced no actor");
        target_counts[target]++;
    }
    if (back_bash != pb_maximum_int(
            1, front_bash * GAME_BACK_ROW_NUMERATOR /
               GAME_BACK_ROW_DENOMINATOR) ||
        back_bash >= front_bash ||
        back_damage != pb_maximum_int(
            1, (front_damage * GAME_BACK_ROW_NUMERATOR +
                GAME_BACK_ROW_DENOMINATOR - 1) /
               GAME_BACK_ROW_DENOMINATOR) ||
        back_damage >= front_damage ||
        target_counts[PLEB_ROLE_KID] != 3000 ||
        target_counts[PLEB_ROLE_PAL] != 1000 ||
        target_counts[PLEB_ROLE_ODDBALL] != 1000 ||
        target_counts[PLEB_ROLE_INVENTOR] != 1000)
        return pb_fail_test(error, error_size,
                         "formation tradeoff vectors drifted");

    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    game.personal_inventory[PLEB_ROLE_KID][0] = 1;
    game.active_member = PLEB_ROLE_KID;
    game.party[PLEB_ROLE_PAL].target_hp = 1;
    command = pb_choose_auto_command(&game, PLEB_ROLE_KID);
    if (command != PLEB_COMMAND_ITEM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game.selected_item != 0)
        return pb_fail_test(error, error_size,
                         "AUTO missed emergency healing");

    game.personal_inventory[PLEB_ROLE_KID][0] = 0;
    game.group_inventory[6] = 1;
    game.party[PLEB_ROLE_PAL].target_hp =
        game.party[PLEB_ROLE_PAL].max_hp - 12;
    game.party[PLEB_ROLE_PAL].hp =
        game.party[PLEB_ROLE_PAL].target_hp;
    game.party[PLEB_ROLE_PAL].pp =
        game.party[PLEB_ROLE_PAL].max_pp;
    command = pb_choose_auto_command(&game, PLEB_ROLE_PAL);
    if (command != PLEB_COMMAND_PSI ||
        pleb_psi(game.selected_psi[PLEB_ROLE_PAL])->effect !=
            PLEB_PSI_HEAL)
        return pb_fail_test(error, error_size,
                         "AUTO missed affordable healing PSI");

    game.party[PLEB_ROLE_PAL].target_hp =
        game.party[PLEB_ROLE_PAL].max_hp;
    game.party[PLEB_ROLE_PAL].hp =
        game.party[PLEB_ROLE_PAL].max_hp;
    game.party[PLEB_ROLE_KID].pp = 5;
    game.enemies[game.target_enemy].mood = PLEB_MAX_MOOD;
    command = pb_choose_auto_command(&game, PLEB_ROLE_KID);
    if (command != PLEB_COMMAND_ROLE ||
        game.group_inventory[6] != 1)
        return pb_fail_test(error, error_size,
                         "AUTO spent its PP reserve or protected key");

    game.enemies[game.target_enemy].mood =
        pleb_enemy(game.enemies[game.target_enemy].kind)
            ->surrender_threshold + 12;
    if (pb_choose_auto_command(&game, PLEB_ROLE_KID) !=
        PLEB_COMMAND_TALK)
        return pb_fail_test(error, error_size,
                         "AUTO missed a surrender opportunity");

    game.enemies[game.target_enemy].mood = PLEB_MAX_MOOD;
    game.enemies[game.target_enemy].kind = 0;
    game.enemies[game.target_enemy].condition = PLEB_ENEMY_NORMAL;
    sleep_psi = pleb_psi_for_member(PLEB_ROLE_ODDBALL, 1);
    if (sleep_psi < 0 || (size_t)sleep_psi >= PLEB_PSI_COUNT)
        return pb_fail_test(error, error_size,
                         "AUTO sleep fixture is unavailable");
    game.party[PLEB_ROLE_ODDBALL].learned_psi =
        UINT32_C(1) << (unsigned int)sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].pp =
        game.party[PLEB_ROLE_ODDBALL].max_pp;
    game.active_member = PLEB_ROLE_ODDBALL;
    game.selected_psi[PLEB_ROLE_ODDBALL] = sleep_psi;
    if ((pleb_enemy(game.enemies[game.target_enemy].kind)
             ->psi_immunities &
         (UINT32_C(1) << PLEB_PSI_SLEEP)) == 0u ||
        pb_choose_auto_command(&game, PLEB_ROLE_ODDBALL) !=
            PLEB_COMMAND_ROLE ||
        pb_apply_psi(&game, pleb_psi(sleep_psi),
                  game.selected_party, game.target_enemy, 0) != 0 ||
        game.enemies[game.target_enemy].condition != PLEB_ENEMY_NORMAL)
        return pb_fail_test(error, error_size,
                         "AUTO or PSI ignored authored immunity");

    if (!pb_replay_prepare_four(&game, 4))
        return pb_fail_test(error, error_size,
                         "persistent AUTO setup failed");
    game.transition_ticks = 0;
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
        game.enemies[index].mood = PLEB_MAX_MOOD;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        game.party[index].pp = 0;
    event = game_battle_command(&game, PLEB_COMMAND_AUTO);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        !game.auto_battle ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !restored.auto_battle ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0)
        return pb_fail_test(error, error_size,
                         "persistent AUTO did not start or save");
    if (report) report->auto_actions++;

    restored.tick = GAME_AUTO_STEP_TICKS - 1u;
    restored.transition_ticks = 0;
    restored.flash_ticks = 0;
    pb_clear_standard_attack(&restored);
    cursor = restored.action_order_cursor;
    game_update(&restored);
    if (!restored.auto_battle ||
        (restored.action_order_cursor == cursor &&
         restored.battle_round == game.battle_round))
        return pb_fail_test(error, error_size,
                         "persistent AUTO did not advance itself");
    if (report) report->auto_actions++;

    cursor = restored.action_order_cursor;
    restored.transition_ticks = 1;
    if (game_battle_command(&restored, PLEB_COMMAND_AUTO) !=
            GAME_EVENT_CANCEL ||
        restored.auto_battle ||
        restored.action_order_cursor != cursor)
        return pb_fail_test(error, error_size,
                         "AUTO toggle did not interrupt without a turn");
    if (report) report->auto_interrupts++;

    restored.transition_ticks = 0;
    event = game_battle_command(&restored, PLEB_COMMAND_AUTO);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        !restored.auto_battle)
        return pb_fail_test(error, error_size,
                         "AUTO could not resume after interruption");
    if (report) report->auto_actions++;
    if (game_target_next(&restored, 1) == GAME_EVENT_NONE ||
        restored.auto_battle)
        return pb_fail_test(error, error_size,
                         "manual targeting did not interrupt AUTO");
    if (report) report->auto_interrupts++;
    return true;
}

bool pb_replay_prepare_four(game_state *game, int group)
{
    int index;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(game, group, -1) != GAME_EVENT_ENCOUNTER)
        return false;
    game->transition_ticks = 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game->party[index].hp = game->party[index].max_hp;
        game->party[index].target_hp = game->party[index].max_hp;
        game->party[index].pp = game->party[index].max_pp;
        game->party[index].condition = PLEB_CONDITION_NONE;
    }
    return true;
}

bool game_battle_replay_test(pleb_battle_replay_report *report,
                             char *error, size_t error_size)
{
    static const pleb_command common_commands[] = {
        PLEB_COMMAND_BASH, PLEB_COMMAND_PSI, PLEB_COMMAND_ITEM,
        PLEB_COMMAND_TALK, PLEB_COMMAND_GUARD, PLEB_COMMAND_AUTO
    };
    const uint32_t expected_commands =
        (UINT32_C(1) << PLEB_COMMAND_COUNT) - UINT32_C(1);
    const uint32_t expected_roles =
        (UINT32_C(1) << PLEB_PARTY_COUNT) - UINT32_C(1);
    const uint32_t expected_targets =
        (UINT32_C(1) << PLEB_TARGET_MODE_COUNT) - UINT32_C(1);
    const uint32_t expected_outcomes =
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_VICTORY) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_SURRENDER) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_ESCAPE) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_DEFEAT);
    const uint32_t expected_advantages =
        (UINT32_C(1) << PLEB_ADVANTAGE_COUNT) - UINT32_C(1);
    const uint32_t expected_formations =
        (UINT32_C(1) << PLEB_FORMATION_COUNT) - UINT32_C(1);
    const uint32_t expected_defenses =
        PB_DISPEL_PHYSICAL_SHIELD |
        PB_DISPEL_ABILITY_SHIELD |
        PB_DISPEL_COUNTER |
        PB_DISPEL_REFLECT;
    const uint32_t expected_battle_log =
        GAME_REPLAY_LOG_DAMAGE |
        GAME_REPLAY_LOG_SHIELD |
        GAME_REPLAY_LOG_REFLECT |
        GAME_REPLAY_LOG_IMMUNITY |
        GAME_REPLAY_LOG_RESIST |
        GAME_REPLAY_LOG_MISS |
        GAME_REPLAY_LOG_DISPEL |
        GAME_REPLAY_LOG_MULTI_HIT;
    const uint32_t expected_formulas =
        GAME_REPLAY_FORMULA_ACCURACY |
        GAME_REPLAY_FORMULA_EVASION |
        GAME_REPLAY_FORMULA_VARIANCE |
        GAME_REPLAY_FORMULA_CRITICAL;
    const uint32_t expected_resistance =
        GAME_REPLAY_RESISTANCE_STAT |
        GAME_REPLAY_RESISTANCE_EQUIPMENT |
        GAME_REPLAY_RESISTANCE_EFFECT |
        GAME_REPLAY_RESISTANCE_IMMUNITY |
        GAME_REPLAY_RESISTANCE_ENEMY;
    const uint32_t expected_interactions =
        GAME_REPLAY_INTERACTION_MULTI_HIT |
        GAME_REPLAY_INTERACTION_DISPEL |
        GAME_REPLAY_INTERACTION_COUNTER |
        GAME_REPLAY_INTERACTION_STATUS;
    pleb_battle_replay_report result = {0};
    game_state game;
    int guard;
    size_t index;
    result.hash = UINT32_C(2166136261);
    if (!game_rolling_hp_replay_test(NULL, error, error_size) ||
        !target_mode_replay_test(&result, error, error_size) ||
        !action_order_replay_test(&result, error, error_size) ||
        !pb_role_tutorial_replay_test(&result, error, error_size) ||
        !pb_combat_formula_replay_test(&result, error, error_size) ||
        !pb_resistance_replay_test(&result, error, error_size) ||
        !pb_combat_interaction_replay_test(&result, error, error_size) ||
        !pb_defense_log_replay_test(&result, error, error_size) ||
        !pb_battle_usability_replay_test(
            &result, error, error_size) ||
        !formation_auto_replay_test(&result, error, error_size))
        return false;

    if (!pb_replay_prepare_four(&game, 4))
        return pb_fail_test(error, error_size, "four-member replay setup failed");
    for (guard = 0; guard < 32 && result.role_mask != expected_roles;
         ++guard) {
        int actor = game.active_member;
        int enemy;
        game_event event;
        for (index = 0u; index < PLEB_PARTY_COUNT; ++index) {
            game.party[index].hp = game.party[index].max_hp;
            game.party[index].target_hp = game.party[index].max_hp;
            game.party[index].condition = PLEB_CONDITION_NONE;
        }
        for (enemy = 0; enemy < game.enemy_count; ++enemy) {
            game.enemies[enemy].max_hp = 500;
            game.enemies[enemy].hp = 500;
            game.enemies[enemy].mood = PLEB_MAX_MOOD;
            game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
        }
        event = game_battle_command(&game, PLEB_COMMAND_ROLE);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER)
            return pb_fail_test(error, error_size,
                             "role command replay stopped early");
        result.command_mask |=
            UINT32_C(1) << (unsigned int)PLEB_COMMAND_ROLE;
        result.role_mask |= UINT32_C(1) << (unsigned int)actor;
        result.hash = pb_replay_hash_step(
            result.hash, UINT32_C(0x100) | (uint32_t)actor);
        result.actions++;
    }
    if (result.role_mask != expected_roles)
        return pb_fail_test(error, error_size,
                         "replay did not exercise every role command");

    for (index = 0u;
         index < sizeof common_commands / sizeof common_commands[0];
         ++index) {
        pleb_command command = common_commands[index];
        int actor = game.active_member;
        game_event event;
        int enemy;
        for (enemy = 0; enemy < game.enemy_count; ++enemy) {
            game.enemies[enemy].max_hp = 500;
            game.enemies[enemy].hp = 500;
            game.enemies[enemy].mood = PLEB_MAX_MOOD;
            game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
        }
        game.party[actor].hp = game.party[actor].max_hp;
        game.party[actor].target_hp = game.party[actor].max_hp;
        game.party[actor].pp = game.party[actor].max_pp;
        game.party[actor].condition = PLEB_CONDITION_NONE;
        if (command == PLEB_COMMAND_ITEM) {
            game.selected_party = actor;
            game.party[actor].target_hp =
                pb_maximum_int(0, game.party[actor].max_hp - 20);
            game.selected_item = 0;
            game.personal_inventory[actor][0] = pb_maximum_int(
                1, game.personal_inventory[actor][0]);
        }
        event = game_battle_command(&game, command);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER)
            return pb_fail_test(error, error_size,
                             "common command replay stopped early");
        result.command_mask |= UINT32_C(1) << (unsigned int)command;
        result.hash = pb_replay_hash_step(result.hash, (uint32_t)command);
        result.actions++;
    }
    for (guard = 0; guard < game.enemy_count; ++guard) {
        game.enemies[guard].hp = guard == game.target_enemy ? 1 : 0;
        game.enemies[guard].condition = PLEB_ENEMY_NORMAL;
    }
    if (game_battle_command(&game, PLEB_COMMAND_BASH) == GAME_EVENT_NONE ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_VICTORY)
        return pb_fail_test(error, error_size, "victory replay failed");
    result.command_mask |=
        UINT32_C(1) << (unsigned int)PLEB_COMMAND_BASH;
    result.actions++;
    result.rounds += game.battle_round;
    pb_replay_record_outcome(&result, game.last_battle_outcome);

    if (!pb_replay_prepare_four(&game, 0))
        return pb_fail_test(error, error_size, "surrender replay setup failed");
    for (guard = 0; guard < 16 && game.mode == GAME_MODE_ENCOUNTER;
         ++guard) {
        int target = pb_first_active_enemy(&game);
        if (target < 0) break;
        game.target_enemy = target;
        game.enemies[target].mood = 0;
        game.party[game.active_member].condition = PLEB_CONDITION_NONE;
        if (game_battle_command(&game, PLEB_COMMAND_TALK) ==
            GAME_EVENT_ERROR)
            return pb_fail_test(error, error_size, "surrender command failed");
        result.command_mask |=
            UINT32_C(1) << (unsigned int)PLEB_COMMAND_TALK;
        result.actions++;
    }
    if (game.last_battle_outcome != PLEB_BATTLE_OUTCOME_SURRENDER)
        return pb_fail_test(error, error_size, "surrender replay did not resolve");
    result.rounds += game.battle_round;
    pb_replay_record_outcome(&result, game.last_battle_outcome);

    if (!pb_replay_prepare_four(&game, 0))
        return pb_fail_test(error, error_size, "escape replay setup failed");
    {
        int initial_chance = game_escape_chance(&game);
        game.run_attempts = 1;
        if (initial_chance <= 0 ||
            game_escape_chance(&game) !=
                pb_minimum_int(100, initial_chance + 15))
            return pb_fail_test(error, error_size,
                             "escape chance formula drifted");
        game.run_attempts = 0;
        game.encounter_advantage = PLEB_ADVANTAGE_PARTY;
        if (game_escape_chance(&game) !=
            pb_minimum_int(100, initial_chance + 20))
            return pb_fail_test(error, error_size,
                             "party-opening escape bonus drifted");
        game.encounter_advantage = PLEB_ADVANTAGE_ENEMY;
        if (game_escape_chance(&game) !=
            pb_maximum_int(5, initial_chance - 20))
            return pb_fail_test(error, error_size,
                             "enemy-ambush escape penalty drifted");
        game.encounter_advantage = PLEB_ADVANTAGE_NORMAL;
        game.run_attempts = 99;
        if (game_escape_chance(&game) != 100)
            return pb_fail_test(error, error_size,
                             "escalating escape never became guaranteed");
        game.run_attempts = 0;
    }
    game.rng = UINT32_C(1);
    if (game_battle_command(&game, PLEB_COMMAND_RUN) != GAME_EVENT_STATUS ||
        game.run_attempts != 1 ||
        game.mode != GAME_MODE_ENCOUNTER)
        return pb_fail_test(error, error_size, "failed escape replay drifted");
    result.command_mask |=
        UINT32_C(1) << (unsigned int)PLEB_COMMAND_RUN;
    result.actions++;
    game.run_attempts = 5;
    game.rng = UINT32_C(1);
    if (game_battle_command(&game, PLEB_COMMAND_RUN) != GAME_EVENT_CANCEL ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_ESCAPE)
        return pb_fail_test(error, error_size, "successful escape replay failed");
    result.actions++;
    result.rounds += game.battle_round;
    pb_replay_record_outcome(&result, game.last_battle_outcome);

    if (!pb_replay_prepare_four(&game, 5) ||
        game_escape_chance(&game) != 0)
        return pb_fail_test(error, error_size,
                         "boss escape lock formula drifted");

    if (!pb_replay_prepare_four(&game, 5))
        return pb_fail_test(error, error_size, "defeat replay setup failed");
    for (guard = 0; guard < PLEB_PARTY_COUNT; ++guard) {
        game.party[guard].hp = 1;
        game.party[guard].target_hp = 0;
    }
    game_update(&game);
    game_update(&game);
    if (game.mode != GAME_MODE_WORLD ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_DEFEAT)
        return pb_fail_test(error, error_size, "defeat replay did not resolve");
    result.rounds += game.battle_round;
    pb_replay_record_outcome(&result, game.last_battle_outcome);

    result.hash = pb_replay_hash_step(result.hash, result.command_mask);
    result.hash = pb_replay_hash_step(result.hash, result.role_mask);
    result.hash = pb_replay_hash_step(result.hash, result.target_mode_mask);
    result.hash = pb_replay_hash_step(result.hash, result.outcome_mask);
    result.hash = pb_replay_hash_step(result.hash, result.advantage_mask);
    result.hash = pb_replay_hash_step(result.hash, result.formation_mask);
    result.hash = pb_replay_hash_step(result.hash, result.defense_mask);
    result.hash = pb_replay_hash_step(result.hash, result.battle_log_mask);
    result.hash = pb_replay_hash_step(result.hash, result.tutorial_mask);
    result.hash = pb_replay_hash_step(result.hash, result.formula_mask);
    result.hash = pb_replay_hash_step(result.hash, result.resistance_mask);
    result.hash = pb_replay_hash_step(result.hash, result.interaction_mask);
    result.hash = pb_replay_hash_step(result.hash, result.usability_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.order_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.auto_actions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.auto_interrupts);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.usability_questions);
    if (result.command_mask != expected_commands ||
        result.role_mask != expected_roles ||
        result.target_mode_mask != expected_targets ||
        result.outcome_mask != expected_outcomes ||
        result.advantage_mask != expected_advantages ||
        result.formation_mask != expected_formations ||
        result.defense_mask != expected_defenses ||
        result.battle_log_mask != expected_battle_log ||
        result.tutorial_mask != PLEB_ROLE_TUTORIAL_ALL ||
        result.formula_mask != expected_formulas ||
        result.resistance_mask != expected_resistance ||
        result.interaction_mask != expected_interactions ||
        result.usability_mask != GAME_REPLAY_USABILITY_ALL ||
        result.order_samples != 100000 ||
        result.auto_actions != 3 ||
        result.auto_interrupts != 2 ||
        result.usability_questions != 10)
        return pb_fail_test(error, error_size,
                         "battle replay coverage is incomplete");
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
