#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool pb_role_tutorial_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    game_state automatic;
    const pleb_enemy_def *definition;
    int before;
    int expected;
    int grade;
    int index;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "role tutorial setup failed");
    game.target_enemy = 0;
    definition = pleb_enemy(game.enemies[game.target_enemy].kind);
    if (!definition)
        return pb_fail_test(error, error_size,
                         "role tutorial enemy is unavailable");
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
        game.enemies[index].mood = PLEB_MAX_MOOD;
        game.enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp - 30;
    pb_reset_action_order(&game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.action_order[index] = index;
        game.action_scores[index] = 10000 - index;
    }
    game.action_order_count = PLEB_PARTY_COUNT;
    game.action_order_cursor = 1;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;

    grade = game_timing_grade(&game);
    before = game.enemies[0].hp;
    expected = pb_maximum_int(
        1, 6 +
           game_member_stat(
               &game, PLEB_ROLE_KID, PLEB_STAT_OFFENSE) / 2 +
           grade * 5 -
           definition->defense / 2);
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) ==
            GAME_EVENT_ERROR ||
        game.enemies[0].hp != before - expected ||
        game.enemies[0].mood != PLEB_MAX_MOOD ||
        game.active_member != PLEB_ROLE_PAL ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_KID) ||
        strstr(game.message, "half DEF") == NULL)
        return pb_fail_test(error, error_size,
                         "CURVEBALL tutorial vector drifted");

    before = game.party[PLEB_ROLE_KID].target_hp;
    expected = pb_minimum_int(
        game.party[PLEB_ROLE_KID].max_hp,
        before + 8 +
        game_member_stat(
            &game, PLEB_ROLE_PAL, PLEB_STAT_VITALITY) / 2);
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp != expected ||
        !game.party[PLEB_ROLE_PAL].guarding ||
        game.active_member != PLEB_ROLE_ODDBALL ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_PAL) ||
        strstr(game.message, "MO GUARDS") == NULL)
        return pb_fail_test(error, error_size,
                         "COVER tutorial vector drifted");

    game.rng = UINT32_C(3);
    grade = game_timing_grade(&game);
    before = game.enemies[0].mood;
    expected =
        4 +
        game_member_stat(
            &game, PLEB_ROLE_ODDBALL, PLEB_STAT_INTELLECT) / 4 +
        grade * 2;
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_STATUS ||
        game.enemies[0].mood != before - expected ||
        game.enemies[0].condition != PLEB_ENEMY_CONFUSED ||
        game.active_member != PLEB_ROLE_INVENTOR ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_ODDBALL) ||
        strstr(game.message, "CONFUSED") == NULL)
        return pb_fail_test(error, error_size,
                         "FORECAST tutorial vector drifted");

    grade = game_timing_grade(&game);
    before = game.enemies[0].mood;
    expected =
        4 +
        game_member_stat(
            &game, PLEB_ROLE_INVENTOR, PLEB_STAT_INTELLECT) / 2 +
        grade * 2;
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_STATUS ||
        game.enemies[0].mood != before - expected ||
        game.role_tutorial_mask != PLEB_ROLE_TUTORIAL_ALL ||
        !pb_battle_log_contains(&game, "DIAGNOSE") ||
        !pb_battle_log_contains(&game, "IMM NONE"))
        return pb_fail_test(error, error_size,
                         "DIAGNOSE tutorial vector drifted");

    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (!strstr(game_role_tutorial_prompt(index),
                    game_role_command_name(index)))
            return pb_fail_test(error, error_size,
                             "role tutorial prompt lost its command");

    if (!pb_replay_prepare_four(&automatic, 3))
        return pb_fail_test(error, error_size,
                         "automatic tutorial setup failed");
    for (index = 0; index < automatic.enemy_count; ++index) {
        automatic.enemies[index].max_hp = 500;
        automatic.enemies[index].hp = 500;
        automatic.enemies[index].mood = PLEB_MAX_MOOD;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        automatic.party[index].pp = 0;
    {
        game_event event =
            game_battle_command(&automatic, PLEB_COMMAND_AUTO);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            !automatic.auto_battle ||
            automatic.role_tutorial_mask != 0u)
            return pb_fail_test(error, error_size,
                             "AUTO incorrectly granted role practice");
    }

    if (report) {
        report->tutorial_mask = game.role_tutorial_mask;
        report->hash = pb_replay_hash_step(
            report->hash, report->tutorial_mask);
    }
    return true;
}

bool pb_combat_formula_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    bash_result miss;
    bash_result low;
    bash_result high;
    bash_result critical;
    bash_result perfect;
    const pleb_enemy_def *definition;
    int accuracy;
    int base;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "combat formula setup failed");
    game.target_enemy = 0;
    game.party[PLEB_ROLE_KID].weapon = -1;
    game.party[PLEB_ROLE_KID].body = -1;
    game.party[PLEB_ROLE_KID].head = -1;
    game.party[PLEB_ROLE_KID].charm = -1;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition)
        return pb_fail_test(error, error_size,
                         "combat formula enemy is unavailable");
    base = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 0);
    accuracy = game_member_accuracy(&game, PLEB_ROLE_KID);
    miss = pb_resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(99), UINT32_C(2), UINT32_C(99));
    low = pb_resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(0), UINT32_C(99));
    high = pb_resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(4), UINT32_C(99));
    critical = pb_resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(2), UINT32_C(0));
    perfect = pb_resolve_bash(
        &game, PLEB_ROLE_KID, 0, 2,
        UINT32_C(99), UINT32_C(2), UINT32_C(99));
    if (miss.hit ||
        miss.hit_chance !=
            pb_clamp_int(accuracy - definition->evasion, 35, 100) ||
        low.variance != -2 || low.damage != pb_maximum_int(1, base - 2) ||
        high.variance != 2 || high.damage != base + 2 ||
        !critical.critical ||
        critical.damage != pb_maximum_int(1, base * 3 / 2) ||
        !perfect.hit || !perfect.critical ||
        perfect.hit_chance != 100 || perfect.critical_chance != 100)
        return pb_fail_test(error, error_size,
                         "Bash golden formula vectors drifted");
    game.party[PLEB_ROLE_KID].weapon = 3;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) != accuracy + 7)
        return pb_fail_test(error, error_size,
                         "equipment accuracy vector drifted");
    if (report) {
        report->formula_mask =
            GAME_REPLAY_FORMULA_ACCURACY |
            GAME_REPLAY_FORMULA_EVASION |
            GAME_REPLAY_FORMULA_VARIANCE |
            GAME_REPLAY_FORMULA_CRITICAL;
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)low.damage);
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)high.damage);
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)critical.damage);
    }
    return true;
}

bool pb_resistance_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result attack;
    psi_application_result psi_result;
    const pleb_enemy_def *definition;
    const pleb_psi_def *sleep;
    pleb_party_member *pip;
    int base_accuracy;
    int base_evasion;
    int base_resistance;
    int chance;
    int applied = 0;
    int original_enemy_kind;
    int successes = 0;
    int roll;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "resistance replay setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->weapon = -1;
    pip->body = -1;
    pip->head = -1;
    pip->charm = -1;
    pip->condition = PLEB_CONDITION_NONE;
    base_accuracy = game_member_accuracy(&game, PLEB_ROLE_KID);
    base_evasion = game_member_evasion(&game, PLEB_ROLE_KID);
    base_resistance = game_member_resistance(&game, PLEB_ROLE_KID);
    pip->level++;
    if (game_member_resistance(&game, PLEB_ROLE_KID) !=
        base_resistance + 1)
        return pb_fail_test(error, error_size,
                         "level resistance vector drifted");
    pip->level--;
    pip->bond++;
    if (game_member_resistance(&game, PLEB_ROLE_KID) !=
        base_resistance + 1)
        return pb_fail_test(error, error_size,
                         "bond resistance vector drifted");
    pip->bond--;
    pip->body = 4;
    if (game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 2 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 10 ||
        !game_member_condition_immune(
            &game, PLEB_ROLE_KID, PLEB_CONDITION_BLUE))
        return pb_fail_test(error, error_size,
                         "Raincoat resistance vector drifted");
    pip->charm = 5;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) !=
            base_accuracy + 2 ||
        game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 5 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 18 ||
        !game_member_condition_immune(
            &game, PLEB_ROLE_KID, PLEB_CONDITION_HOMESICK))
        return pb_fail_test(error, error_size,
                         "Friendship Pin resistance vector drifted");
    pip->condition = PLEB_CONDITION_INSPIRED;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) !=
            base_accuracy + 7 ||
        game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 10 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 28)
        return pb_fail_test(error, error_size,
                         "Inspired combat-stat vector drifted");

    for (chance = 0; chance <= 100; ++chance) {
        successes = 0;
        for (roll = 0; roll < 100; ++roll)
            if (pb_percent_roll_succeeds(chance, (uint32_t)roll))
                successes++;
        if (successes != chance)
            return pb_fail_test(error, error_size,
                             "percent probability boundary drifted");
    }

    pip->body = -1;
    pip->head = -1;
    pip->charm = -1;
    pip->condition = PLEB_CONDITION_NONE;
    original_enemy_kind = game.enemies[1].kind;
    game.enemies[1].kind = 1;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return pb_fail_test(error, error_size,
                         "resistance enemy is unavailable");
    chance = pb_enemy_status_chance_against(
        &game, definition, PLEB_ROLE_KID);
    game.enemies[1].max_hp = 500;
    game.enemies[1].hp = 500;
    for (roll = 0; roll < 100; ++roll) {
        pip->target_hp = pip->max_hp;
        pip->condition = PLEB_CONDITION_NONE;
        attack = pb_resolve_enemy_hit(
            &game, 1, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(1), (uint32_t)roll,
            UINT32_C(99));
        if (!attack.status_attempted)
            return pb_fail_test(error, error_size,
                             "party resistance attempt disappeared");
        if (attack.status_applied) applied++;
    }
    if (applied != chance)
        return pb_fail_test(error, error_size,
                         "party resistance probability drifted");
    pip->target_hp = pip->max_hp;
    pip->condition = PLEB_CONDITION_NONE;
    pip->charm = 5;
    attack = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(0), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &attack);
    if (!attack.status_immune || attack.status_applied ||
        pip->condition != PLEB_CONDITION_NONE ||
        !pb_battle_log_contains(&game, "IMMUNE (equipment)"))
        return pb_fail_test(error, error_size,
                         "equipment immunity did not bypass probability");
    game.enemies[1].kind = original_enemy_kind;

    sleep = pleb_psi(7);
    if (!sleep || sleep->effect != PLEB_PSI_SLEEP)
        return pb_fail_test(error, error_size,
                         "enemy resistance PSI is unavailable");
    pip->charm = -1;
    game.active_member = PLEB_ROLE_ODDBALL;
    game.target_enemy = 1;
    game.enemies[1].condition = PLEB_ENEMY_NORMAL;
    chance = pb_psi_accuracy_against(&game, sleep, 1, 0);
    successes = 0;
    for (roll = 0; roll < 100; ++roll)
        if (pb_percent_roll_succeeds(chance, (uint32_t)roll))
            successes++;
    if (successes != chance)
        return pb_fail_test(error, error_size,
                         "enemy resistance probability drifted");
    game.rng = UINT32_C(1);
    psi_result = pb_apply_psi_detailed(
        &game, sleep, game.selected_party, 1, 0);
    pb_set_psi_result_message(
        &game, sleep, PLEB_ROLE_ODDBALL, &psi_result);
    pb_push_battle_log(&game);
    if (psi_result.resisted != 1 ||
        !pb_battle_log_contains(&game, "RESIST"))
        return pb_fail_test(error, error_size,
                         "enemy resistance log drifted");
    game.enemies[1].condition = PLEB_ENEMY_NORMAL;
    game.rng = UINT32_C(3);
    psi_result = pb_apply_psi_detailed(
        &game, sleep, game.selected_party, 1, 0);
    if (psi_result.affected != 1 ||
        game.enemies[1].condition != PLEB_ENEMY_ASLEEP)
        return pb_fail_test(error, error_size,
                         "enemy resistance success boundary drifted");

    if (report) {
        report->resistance_mask =
            GAME_REPLAY_RESISTANCE_STAT |
            GAME_REPLAY_RESISTANCE_EQUIPMENT |
            GAME_REPLAY_RESISTANCE_EFFECT |
            GAME_REPLAY_RESISTANCE_IMMUNITY |
            GAME_REPLAY_RESISTANCE_ENEMY;
        report->battle_log_mask |= GAME_REPLAY_LOG_RESIST;
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)chance);
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)applied);
    }
    return true;
}

bool pb_combat_interaction_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result first;
    enemy_attack_result second;
    enemy_attack_result total = {0};
    enemy_attack_result status_total = {0};
    psi_application_result psi_result;
    pleb_party_member *pip;
    const pleb_enemy_def *definition;
    const pleb_psi_def *ping;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "multi-hit interaction setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->ability_shield = 6;
    pip->ability_shield_rounds = 2;
    pip->reflect_hits = 1;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition || definition->hits != 2 ||
        definition->dispel != PLEB_DISPEL_ABILITY)
        return pb_fail_test(error, error_size,
                         "multi-hit authored vector drifted");
    first = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    second = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    total.hits_planned = 2;
    pb_merge_enemy_attack_result(&total, &first);
    pb_merge_enemy_attack_result(&total, &second);
    if (first.reflected <= 0 || first.damage != 0 ||
        second.absorbed != 6 || second.damage <= 0 ||
        (second.dispelled_mask &
         PB_DISPEL_ABILITY_SHIELD) == 0u ||
        pip->ability_shield_rounds != 0 ||
        total.hits_attempted != 2 || total.hits_landed != 2)
        return pb_fail_test(error, error_size,
                         "reflect/shield/dispel multi-hit order drifted");
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &total);
    if (!pb_battle_log_contains(&game, "x2") ||
        !pb_battle_log_contains(&game, "REFLECT") ||
        !pb_battle_log_contains(&game, "SHIELD") ||
        !pb_battle_log_contains(&game, "DISPEL ABILITY"))
        return pb_fail_test(error, error_size,
                         "multi-hit defense explanation drifted");

    pb_clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    pip->target_hp = pip->max_hp;
    game.enemies[0].hp = 500;
    first = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    second = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    status_total.hits_planned = 2;
    pb_merge_enemy_attack_result(&status_total, &first);
    pb_merge_enemy_attack_result(&status_total, &second);
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &status_total);
    if (!status_total.status_applied || !status_total.status_resisted ||
        !pb_battle_log_contains(&game, "APPLIED; roll 0 <"))
        return pb_fail_test(error, error_size,
                         "multi-hit status explanation lost its causal roll");

    pip->ability_shield = 6;
    pip->ability_shield_rounds = 2;
    pip->reflect_hits = 1;
    first = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(99), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &first);
    if (first.misses != 1 || pip->reflect_hits != 1 ||
        pip->ability_shield_rounds != 2 ||
        !pb_battle_log_contains(&game, "MISS"))
        return pb_fail_test(error, error_size,
                         "miss incorrectly consumed a defense");

    if (!pb_replay_prepare_four(&game, 2))
        return pb_fail_test(error, error_size,
                         "physical dispel setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->physical_shield = 7;
    pip->physical_shield_hits = 2;
    pip->counter_power = 5;
    pip->counter_hits = 2;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    first = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (!definition ||
        definition->dispel != PLEB_DISPEL_PHYSICAL ||
        first.countered != 5 + first.damage / 2 ||
        (first.dispelled_mask & PB_DISPEL_PHYSICAL_SHIELD) == 0u ||
        (first.dispelled_mask & PB_DISPEL_COUNTER) == 0u ||
        pip->physical_shield_hits != 0 || pip->counter_hits != 0)
        return pb_fail_test(error, error_size,
                         "counter-before-dispel ordering drifted");
    pip->physical_shield = GAME_MAX_DEFENSE_POWER;
    pip->physical_shield_hits = 2;
    pip->counter_power = 5;
    pip->counter_hits = 2;
    pip->condition = PLEB_CONDITION_NONE;
    first = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    if (first.damage != 0 || first.status_attempted ||
        first.countered != 0 || first.dispelled_mask != 0u ||
        pip->physical_shield_hits != 1 || pip->counter_hits != 2)
        return pb_fail_test(error, error_size,
                         "full shield interaction ordering drifted");

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "multi-hit PSI setup failed");
    ping = pleb_psi(9);
    if (!ping || ping->effect != PLEB_PSI_DAMAGE || ping->hits != 2)
        return pb_fail_test(error, error_size,
                         "multi-hit PSI authored vector drifted");
    game.active_member = PLEB_ROLE_INVENTOR;
    game.party[PLEB_ROLE_INVENTOR].level = PLEB_MAX_LEVEL;
    game.party[PLEB_ROLE_INVENTOR].bond = 10;
    game.target_enemy = 0;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    psi_result = pb_apply_psi_detailed(
        &game, ping, game.selected_party, 0, 2);
    if (psi_result.attempted_hits != 2 ||
        psi_result.landed_hits != 2 ||
        psi_result.amount !=
            ping->power +
            game_member_stat(
                &game, PLEB_ROLE_INVENTOR,
                PLEB_STAT_INTELLECT) / 2 +
            2 * 3 ||
        game.enemies[0].hp != 500 - psi_result.amount)
        return pb_fail_test(error, error_size,
                         "multi-hit PSI split vector drifted");

    if (report) {
        report->interaction_mask =
            GAME_REPLAY_INTERACTION_MULTI_HIT |
            GAME_REPLAY_INTERACTION_DISPEL |
            GAME_REPLAY_INTERACTION_COUNTER |
            GAME_REPLAY_INTERACTION_STATUS;
        report->battle_log_mask |=
            GAME_REPLAY_LOG_MISS |
            GAME_REPLAY_LOG_DISPEL |
            GAME_REPLAY_LOG_MULTI_HIT;
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)total.damage);
        report->hash = pb_replay_hash_step(
            report->hash, (uint32_t)psi_result.amount);
    }
    return true;
}

bool pb_defense_log_replay_test(pleb_battle_replay_report *report,
                                    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result result;
    pleb_party_member *pip;
    const pleb_enemy_def *definition;
    int physical_psi;
    int ability_psi;
    int counter_psi;
    int reflect_psi;
    int defense_psis[PLEB_PARTY_COUNT];
    int sleep_psi;
    int before_target;
    int before_enemy;
    int expected;
    int index;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "defense interaction setup failed");
    physical_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_KID, PLEB_PSI_PHYSICAL_SHIELD);
    counter_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_PAL, PLEB_PSI_COUNTER);
    ability_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_ODDBALL, PLEB_PSI_ABILITY_SHIELD);
    reflect_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_INVENTOR, PLEB_PSI_REFLECT);
    if (physical_psi < 0 || counter_psi < 0 ||
        ability_psi < 0 || reflect_psi < 0)
        return pb_fail_test(error, error_size,
                         "defense PSI fixture is unavailable");
    defense_psis[PLEB_ROLE_KID] = physical_psi;
    defense_psis[PLEB_ROLE_PAL] = counter_psi;
    defense_psis[PLEB_ROLE_ODDBALL] = ability_psi;
    defense_psis[PLEB_ROLE_INVENTOR] = reflect_psi;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].learned_psi =
            UINT32_C(1) << (unsigned int)defense_psis[index];
        game.party[index].pp = game.party[index].max_pp;
        game.active_member = index;
        game.selected_party = PLEB_ROLE_INVENTOR;
        if (pb_choose_auto_command(&game, index) != PLEB_COMMAND_PSI ||
            game.selected_psi[index] != defense_psis[index] ||
            game.selected_party != PLEB_ROLE_KID)
            return pb_fail_test(error, error_size,
                             "AUTO missed a matching defensive PSI");
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].physical_shield = 1;
        game.party[index].physical_shield_hits = 1;
    }
    game.active_member = PLEB_ROLE_KID;
    if (pb_choose_auto_command(&game, PLEB_ROLE_KID) !=
        PLEB_COMMAND_ROLE)
        return pb_fail_test(error, error_size,
                         "AUTO refreshed a fully protected party");
    pb_clear_battle_defenses(&game);
    game.enemies[0].hp = 0;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_INVENTOR;
    if (pb_choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        game.selected_party != PLEB_ROLE_INVENTOR)
        return pb_fail_test(error, error_size,
                         "AUTO chose reflection without an ability attack");

    game.active_member = PLEB_ROLE_KID;
    if (pb_apply_psi(&game, pleb_psi(physical_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) !=
        PLEB_PARTY_COUNT)
        return pb_fail_test(error, error_size,
                         "physical shield target application failed");
    game.active_member = PLEB_ROLE_PAL;
    if (pb_apply_psi(&game, pleb_psi(counter_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) != 1)
        return pb_fail_test(error, error_size,
                         "counter target application failed");
    game.active_member = PLEB_ROLE_ODDBALL;
    if (pb_apply_psi(&game, pleb_psi(ability_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) !=
        PLEB_PARTY_COUNT)
        return pb_fail_test(error, error_size,
                         "ability shield target application failed");
    game.active_member = PLEB_ROLE_INVENTOR;
    if (pb_apply_psi(&game, pleb_psi(reflect_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) != 1)
        return pb_fail_test(error, error_size,
                         "reflection target application failed");
    pip = &game.party[PLEB_ROLE_KID];
    if (pip->physical_shield != 7 ||
        pip->physical_shield_hits != 2 ||
        pip->ability_shield != 6 ||
        pip->ability_shield_rounds != 2 ||
        pip->counter_power != 5 || pip->counter_hits != 1 ||
        pip->reflect_hits != 1)
        return pb_fail_test(error, error_size,
                         "defense PSI metadata drifted");

    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
    }
    before_target = pip->target_hp;
    before_enemy = game.enemies[1].hp;
    result = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    expected = pb_minimum_int(result.incoming, 7);
    if (result.incoming <= 7 || result.absorbed != expected ||
        result.damage != result.incoming - expected ||
        result.countered != 5 + result.damage / 2 ||
        pip->target_hp != before_target - result.damage ||
        pip->physical_shield_hits != 1 ||
        pip->counter_hits != 0 || pip->counter_power != 0 ||
        game.enemies[1].hp != before_enemy - result.countered)
        return pb_fail_test(error, error_size,
                         "physical shield or counter ordering drifted");
    result = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    if (result.absorbed != pb_minimum_int(result.incoming, 7) ||
        pip->physical_shield != 0 ||
        pip->physical_shield_hits != 0 || result.countered != 0)
        return pb_fail_test(error, error_size,
                         "hit-count shield did not expire exactly");

    before_target = pip->target_hp;
    before_enemy = game.enemies[0].hp;
    result = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (result.reflected != result.incoming ||
        result.damage != 0 || result.absorbed != 0 ||
        pip->target_hp != before_target ||
        pip->reflect_hits != 0 ||
        pip->ability_shield_rounds != 2 ||
        game.enemies[0].hp != before_enemy - result.reflected)
        return pb_fail_test(error, error_size,
                         "ability reflection ordering drifted");
    result = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (result.absorbed != pb_minimum_int(result.incoming, 6) ||
        result.damage != result.incoming - result.absorbed ||
        (result.dispelled_mask & PB_DISPEL_ABILITY_SHIELD) == 0u ||
        pip->ability_shield_rounds != 0)
        return pb_fail_test(error, error_size,
                         "ability shield dispel ordering drifted");
    pip->ability_shield = GAME_MAX_DEFENSE_POWER;
    pip->ability_shield_rounds = 2;
    pip->condition = PLEB_CONDITION_NONE;
    result = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    if (result.damage != 0 || result.status_applied ||
        pip->condition != PLEB_CONDITION_NONE)
        return pb_fail_test(error, error_size,
                         "full shield did not block attached status");
    pb_finish_battle_round(&game);
    if (pip->ability_shield_rounds != 1)
        return pb_fail_test(error, error_size,
                         "duration shield expired too early");
    pb_finish_battle_round(&game);
    if (pip->ability_shield != 0 ||
        pip->ability_shield_rounds != 0)
        return pb_fail_test(error, error_size,
                         "duration shield did not expire on schedule");

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(error, error_size,
                         "battle log setup failed");
    for (index = 1; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].hp = 0;
        game.party[index].target_hp = 0;
    }
    pip = &game.party[PLEB_ROLE_KID];
    pip->physical_shield = 7;
    pip->physical_shield_hits = 1;
    pip->counter_power = 5;
    pip->counter_hits = 1;
    game.enemies[1].max_hp = 500;
    game.enemies[1].hp = 500;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return pb_fail_test(error, error_size,
                         "physical log enemy is unavailable");
    result = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!pb_battle_log_contains(&game, "SHIELD") ||
        !pb_battle_log_contains(&game, "COUNTER"))
        return pb_fail_test(error, error_size,
                         "battle log omitted shield or counter cause");
    pip->reflect_hits = 1;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition)
        return pb_fail_test(error, error_size,
                         "ability log enemy is unavailable");
    result = pb_resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!pb_battle_log_contains(&game, "REFLECT") ||
        !pb_battle_log_contains(&game, "0 rolling HP"))
        return pb_fail_test(error, error_size,
                         "battle log omitted reflection result");
    pb_clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    definition = pleb_enemy(game.enemies[1].kind);
    result = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(0), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!pb_battle_log_contains(&game, "rolling HP") ||
        !pb_battle_log_contains(&game, "APPLIED") ||
        pip->condition != definition->inflicts)
        return pb_fail_test(error, error_size,
                         "battle log omitted rolling damage or status cause");

    if (!pb_replay_prepare_four(&game, 0))
        return pb_fail_test(error, error_size,
                         "immunity log setup failed");
    sleep_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_ODDBALL, PLEB_PSI_SLEEP);
    if (sleep_psi < 0)
        return pb_fail_test(error, error_size,
                         "immunity log PSI is unavailable");
    game.active_member = PLEB_ROLE_ODDBALL;
    game.target_enemy = 0;
    game.selected_psi[PLEB_ROLE_ODDBALL] = sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].learned_psi |=
        UINT32_C(1) << (unsigned int)sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].pp =
        game.party[PLEB_ROLE_ODDBALL].max_pp;
    if (pb_battle_command(&game, PLEB_COMMAND_PSI, false) !=
            GAME_EVENT_PSI ||
        !pb_battle_log_contains(&game, "IMMUNE"))
        return pb_fail_test(error, error_size,
                         "battle log omitted authored immunity");

    if (report) {
        report->defense_mask |=
            PB_DISPEL_PHYSICAL_SHIELD |
            PB_DISPEL_ABILITY_SHIELD |
            PB_DISPEL_COUNTER |
            PB_DISPEL_REFLECT;
        report->battle_log_mask |=
            GAME_REPLAY_LOG_DAMAGE |
            GAME_REPLAY_LOG_SHIELD |
            GAME_REPLAY_LOG_REFLECT |
            GAME_REPLAY_LOG_IMMUNITY;
    }
    return true;
}

bool pb_battle_usability_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result attack;
    const pleb_enemy_def *definition;
    pleb_party_member *pip;
    int sleep_psi;
    int target;
    int mood_before;
    int cash_before;
    int cash_reward;
    int index;
    char mood_flow[32];
    game_event event;

    if (!report)
        return pb_fail_test(
            error, error_size,
            "battle usability report is required");

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "damage readability setup failed");
    game.active_member = PLEB_ROLE_KID;
    game.target_enemy = 0;
    game.timing_pattern = PLEB_TIMING_CENTER;
    game.tick = UINT32_C(30);
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
    }
    event = pb_battle_command(&game, PLEB_COMMAND_BASH, false);
    if ((event != GAME_EVENT_HIT &&
         event != GAME_EVENT_CRITICAL) ||
        !pb_battle_log_contains(&game, "BASH >") ||
        !pb_battle_log_contains(&game, "VAR") ||
        !pb_battle_log_contains(&game, "HP; ACC"))
        return pb_fail_test(
            error, error_size,
            "damage log did not answer amount and accuracy");
    report->usability_mask |= GAME_REPLAY_USABILITY_DAMAGE;
    report->usability_questions++;
    report->hash = pb_replay_hash_step(
        report->hash,
        kilixstate_crc32(
            game.battle_log[0], strlen(game.battle_log[0])));

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "resistance readability setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pb_clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return pb_fail_test(
            error, error_size,
            "resistance readability enemy is unavailable");
    attack = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &attack);
    if (!attack.status_resisted ||
        !pb_battle_log_contains(&game, "RESIST; roll") ||
        !pb_battle_log_contains(&game, "base-") ||
        !pb_battle_log_contains(&game, "RES="))
        return pb_fail_test(
            error, error_size,
            "resistance log did not expose its causal roll");
    report->usability_mask |= GAME_REPLAY_USABILITY_RESISTANCE;
    report->usability_questions++;

    if (!pb_replay_prepare_four(&game, 0))
        return pb_fail_test(
            error, error_size,
            "immunity readability setup failed");
    sleep_psi = pb_replay_psi_with_effect(
        PLEB_ROLE_ODDBALL, PLEB_PSI_SLEEP);
    if (sleep_psi < 0)
        return pb_fail_test(
            error, error_size,
            "immunity readability PSI is unavailable");
    game.active_member = PLEB_ROLE_ODDBALL;
    game.target_enemy = 0;
    game.selected_psi[PLEB_ROLE_ODDBALL] = sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].learned_psi |=
        UINT32_C(1) << (unsigned int)sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].pp =
        game.party[PLEB_ROLE_ODDBALL].max_pp;
    if (pb_battle_command(&game, PLEB_COMMAND_PSI, false) !=
            GAME_EVENT_PSI ||
        !pb_battle_log_contains(&game, "IMMUNE") ||
        !pb_battle_log_contains(&game, "authored immunity"))
        return pb_fail_test(
            error, error_size,
            "immunity log did not identify its authored cause");
    report->usability_mask |= GAME_REPLAY_USABILITY_IMMUNITY;
    report->usability_questions++;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "defense readability setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->physical_shield = 7;
    pip->physical_shield_hits = 1;
    pip->counter_power = 5;
    pip->counter_hits = 1;
    game.enemies[1].max_hp = 500;
    game.enemies[1].hp = 500;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return pb_fail_test(
            error, error_size,
            "defense readability enemy is unavailable");
    attack = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &attack);
    if (attack.absorbed <= 0 || attack.countered <= 0 ||
        !pb_battle_log_contains(&game, "DEFENSE: SHIELD") ||
        !pb_battle_log_contains(&game, "COUNTER"))
        return pb_fail_test(
            error, error_size,
            "defense log did not quantify shield and counter");
    report->usability_mask |= GAME_REPLAY_USABILITY_DEFENSE;
    report->usability_questions++;

    if (attack.damage <= 0 ||
        pip->hp <= pip->target_hp ||
        !pb_battle_log_contains(&game, "rolling HP"))
        return pb_fail_test(
            error, error_size,
            "rolling-HP log did not expose pending danger");
    report->usability_mask |= GAME_REPLAY_USABILITY_ROLLING_HP;
    report->usability_questions++;

    pb_clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    pip->target_hp = pip->max_hp;
    attack = pb_resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(0), UINT32_C(99));
    pb_push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &attack);
    if (!attack.status_applied ||
        !pb_battle_log_contains(&game, "APPLIED; roll") ||
        !pb_battle_log_contains(&game, "base-") ||
        !pb_battle_log_contains(&game, "RES="))
        return pb_fail_test(
            error, error_size,
            "status log did not expose application and resistance");
    report->usability_mask |= GAME_REPLAY_USABILITY_STATUS;
    report->usability_questions++;

    if (game.battle_log_count != PLEB_BATTLE_LOG_LINES ||
        strstr(game.battle_log[0], "APPLIED") == NULL ||
        strstr(game.battle_log[1], "rolling HP") == NULL ||
        strstr(game.battle_log[2], "RESIST") == NULL ||
        strcmp(game.battle_log[0], game.battle_log[1]) == 0 ||
        strcmp(game.battle_log[1], game.battle_log[2]) == 0)
        return pb_fail_test(
            error, error_size,
            "battle history did not retain newest-first causal lines");
    for (index = 0; index < game.battle_log_count; ++index)
        if (game.battle_log[index][0] == '\0' ||
            memchr(
                game.battle_log[index], '\0',
                sizeof game.battle_log[index]) == NULL)
            return pb_fail_test(
                error, error_size,
                "battle history contains an unreadable line");
    report->usability_mask |= GAME_REPLAY_USABILITY_HISTORY;
    report->usability_questions++;
    for (index = 0; index < game.battle_log_count; ++index)
        report->hash = pb_replay_hash_step(
            report->hash,
            kilixstate_crc32(
                game.battle_log[index],
                strlen(game.battle_log[index])));

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "Mood readability setup failed");
    target = 0;
    game.target_enemy = target;
    definition = pleb_enemy(game.enemies[target].kind);
    if (!definition)
        return pb_fail_test(
            error, error_size,
            "Mood readability enemy is unavailable");
    game.active_member = PLEB_ROLE_KID;
    game.party[PLEB_ROLE_KID].bond = 0;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    game.timing_pattern = PLEB_TIMING_CENTER;
    game.tick = 0u;
    game.enemies[target].max_hp = 500;
    game.enemies[target].hp = 500;
    game.enemies[target].mood =
        definition->surrender_threshold + 30;
    mood_before = game.enemies[target].mood;
    if (pb_battle_command(&game, PLEB_COMMAND_TALK, false) !=
            GAME_EVENT_DIALOGUE ||
        game.enemies[target].condition != PLEB_ENEMY_NORMAL)
        return pb_fail_test(
            error, error_size,
            "Mood explanation resolved before its threshold");
    (void)snprintf(
        mood_flow, sizeof mood_flow, "%d>%d",
        mood_before, game.enemies[target].mood);
    if (!pb_battle_log_contains(&game, "TALK>") ||
        !pb_battle_log_contains(&game, mood_flow) ||
        !pb_battle_log_contains(&game, "threshold at"))
        return pb_fail_test(
            error, error_size,
            "Mood log did not show before, after, and threshold");
    report->usability_mask |= GAME_REPLAY_USABILITY_MOOD;
    report->usability_questions++;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "surrender readability setup failed");
    target = 0;
    game.target_enemy = target;
    definition = pleb_enemy(game.enemies[target].kind);
    if (!definition || game.enemy_count < 2)
        return pb_fail_test(
            error, error_size,
            "surrender readability group is unavailable");
    game.active_member = PLEB_ROLE_KID;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    game.enemies[target].mood =
        definition->surrender_threshold;
    game.enemies[target].max_hp = 500;
    game.enemies[target].hp = 500;
    if (pb_battle_command(&game, PLEB_COMMAND_TALK, false) !=
            GAME_EVENT_DIALOGUE ||
        game.enemies[target].condition != PLEB_ENEMY_SURRENDERED ||
        !pb_battle_log_contains(&game, "SURRENDER at"))
        return pb_fail_test(
            error, error_size,
            "surrender log did not expose the Mood threshold");
    report->usability_mask |= GAME_REPLAY_USABILITY_SURRENDER;
    report->usability_questions++;

    if (!pb_replay_prepare_four(&game, 0))
        return pb_fail_test(
            error, error_size,
            "reward readability setup failed");
    for (index = 0; index < game.enemy_count; ++index)
        game.enemies[index].condition = PLEB_ENEMY_SURRENDERED;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        game.party[index].bond = 0;
    cash_before = game.cash;
    cash_reward = game.encounter_cash_reward;
    if (pb_complete_battle(&game) != GAME_EVENT_VICTORY ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_SURRENDER ||
        game.cash != cash_before + cash_reward ||
        game.party[PLEB_ROLE_KID].bond != 1 ||
        strstr(game.message, "BACK DOWN: base") == NULL ||
        strstr(game.message, "XP, $") == NULL ||
        strstr(game.message, "+1 Bond") == NULL)
        return pb_fail_test(
            error, error_size,
            "reward summary did not answer XP, cash, and Bond");
    report->usability_mask |= GAME_REPLAY_USABILITY_REWARDS;
    report->usability_questions++;
    report->hash = pb_replay_hash_step(
        report->hash,
        kilixstate_crc32(game.message, strlen(game.message)));

    if (report->usability_mask != GAME_REPLAY_USABILITY_ALL ||
        report->usability_questions != 10)
        return pb_fail_test(
            error, error_size,
            "battle usability questionnaire is incomplete");
    return true;
}
