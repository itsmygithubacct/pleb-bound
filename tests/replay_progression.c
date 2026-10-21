#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void pb_configure_progression_member(
    game_state *game, int member_index, int level, int xp, int bond)
{
    pleb_party_member *member;
    if (!game || member_index < 0 ||
        member_index >= PLEB_PARTY_COUNT ||
        level < 1 || level > PLEB_MAX_LEVEL)
        return;
    member = &game->party[member_index];
    member->level = level;
    member->xp = level == PLEB_MAX_LEVEL ? 0 : xp;
    member->max_hp = pb_member_max_hp(member_index, level);
    member->max_pp = pb_member_max_pp(member_index, level);
    member->hp = member->max_hp;
    member->target_hp = member->max_hp;
    member->pp = member->max_pp;
    member->bond = bond;
    member->condition = PLEB_CONDITION_NONE;
    member->guarding = false;
    member->learned_psi = UINT32_C(0);
    member->weapon = -1;
    member->body = -1;
    member->head = -1;
    member->charm = -1;
    pb_clear_member_defenses(member);
    game->selected_psi[member_index] =
        pleb_psi_for_member(member_index, 0);
    pb_refresh_member_psi(game, member_index);
}

bool game_progression_replay_test(
    pleb_progression_replay_report *report,
    char *error, size_t error_size)
{
    static const int prior_hp_base[PLEB_PARTY_COUNT] = {
        82, 96, 74, 88
    };
    static const int prior_hp_gain[PLEB_PARTY_COUNT] = {
        8, 9, 7, 8
    };
    static const int prior_pp_base[PLEB_PARTY_COUNT] = {
        20, 12, 28, 24
    };
    static const int prior_pp_gain[PLEB_PARTY_COUNT] = {
        4, 3, 5, 4
    };
    pleb_progression_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    char content_error[128];
    int previous_xp = 0;
    int member_index;
    int level;
    int stat;

    result.hash = UINT32_C(0x811c9dc5);
    if (!pleb_content_validate(
            content_error, sizeof content_error))
        return pb_fail_test(error, error_size, content_error);
    if (PLEB_MEMBER_COUNT != PLEB_PARTY_COUNT ||
        PLEB_PROGRESSION.max_level != PLEB_MAX_LEVEL ||
        PLEB_PROGRESSION.unconscious_xp_percent != 50 ||
        PLEB_PROGRESSION.catch_up_level_gap != 2 ||
        PLEB_PROGRESSION.catch_up_xp_percent != 150)
        return pb_fail_test(
            error, error_size,
            "authored progression policy drifted");

    for (level = 1; level <= PLEB_MAX_LEVEL; ++level) {
        int required = pleb_xp_for_level(level);
        if (required <= previous_xp ||
            (level == 1 &&
             required != PLEB_PROGRESSION.xp.base) ||
            (level == PLEB_MAX_LEVEL &&
             required != PLEB_PROGRESSION.xp.base +
                         PLEB_PROGRESSION.xp.gain))
            return pb_fail_test(
                error, error_size,
                "XP growth curve endpoint or monotonicity failed");
        previous_xp = required;
        result.level_samples++;
        result.hash = pb_replay_hash_step(
            result.hash, (uint32_t)required);
    }

    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        const pleb_member_def *definition =
            pleb_member(member_index);
        int previous[PLEB_STAT_COUNT] = {0};
        if (!definition ||
            strcmp(game_party_name(member_index),
                   definition->name) != 0 ||
            strcmp(game_role_name(member_index),
                   definition->role) != 0 ||
            strcmp(game_role_command_name(member_index),
                   definition->command) != 0 ||
            !definition->field_trait[0])
            return pb_fail_test(
                error, error_size,
                "authored party identity did not reach runtime");
        for (level = 1; level <= PLEB_MAX_LEVEL; ++level) {
            int hp;
            int pp;
            for (stat = 0; stat < PLEB_STAT_COUNT; ++stat) {
                const pleb_growth_curve *curve =
                    &definition->stats[stat];
                int value = game_member_stat_at_level(
                    member_index, (pleb_stat)stat, level);
                if (value < previous[stat] ||
                    (level == 1 && value != curve->base) ||
                    (level == PLEB_MAX_LEVEL &&
                     value != curve->base + curve->gain))
                    return pb_fail_test(
                        error, error_size,
                        "member stat growth endpoint or monotonicity failed");
                previous[stat] = value;
                result.stat_samples++;
                result.hash = pb_replay_hash_step(
                    result.hash, (uint32_t)value);
            }
            hp = pb_member_max_hp(member_index, level);
            pp = pb_member_max_pp(member_index, level);
            if (hp !=
                    definition->hp_base +
                    definition->hp_per_vitality *
                    game_member_stat_at_level(
                        member_index, PLEB_STAT_VITALITY, level) ||
                pp !=
                    definition->pp_base +
                    definition->pp_per_intellect *
                    game_member_stat_at_level(
                        member_index, PLEB_STAT_INTELLECT, level) ||
                hp <
                    prior_hp_base[member_index] +
                    prior_hp_gain[member_index] * level ||
                pp <
                    prior_pp_base[member_index] +
                    prior_pp_gain[member_index] * level)
                return pb_fail_test(
                    error, error_size,
                    "resource derivation or v17 ceiling compatibility failed");
            result.derived_samples += 2;
            result.level_samples++;
            result.hash = pb_replay_hash_step(
                result.hash, (uint32_t)hp);
            result.hash = pb_replay_hash_step(
                result.hash, (uint32_t)pp);
        }
    }
    result.coverage_mask |=
        GAME_REPLAY_PROGRESSION_CURVES |
        GAME_REPLAY_PROGRESSION_DERIVED;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "progression mechanic setup failed");
    game.party[PLEB_ROLE_KID].bond = 0;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    game.party[PLEB_ROLE_KID].weapon = -1;
    game.party[PLEB_ROLE_KID].body = -1;
    game.party[PLEB_ROLE_KID].head = -1;
    game.party[PLEB_ROLE_KID].charm = -1;
    {
        const pleb_enemy_def *enemy =
            pleb_enemy(game.enemies[0].kind);
        const pleb_member_def *pip =
            pleb_member(PLEB_ROLE_KID);
        int offense = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_OFFENSE);
        int speed = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_SPEED);
        int nerve = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_NERVE);
        int luck = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_LUCK);
        int resistance = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_RESISTANCE);
        if (!enemy || !pip ||
            game_standard_bash_damage(
                &game, PLEB_ROLE_KID, 0, 0) !=
                pb_maximum_int(1, offense - enemy->defense) ||
            pb_enemy_damage_against(
                &game, enemy, PLEB_ROLE_KID) !=
                pb_maximum_int(
                    1, enemy->attack -
                    (enemy->attack_kind == PLEB_ATTACK_ABILITY ?
                     game_member_defense(
                         &game, PLEB_ROLE_KID) / 2 :
                     game_member_defense(
                         &game, PLEB_ROLE_KID))) ||
            game_member_speed(&game, PLEB_ROLE_KID) != speed ||
            pb_action_token_speed(&game, PLEB_ROLE_KID) != speed ||
            game_member_critical_chance(
                &game, PLEB_ROLE_KID, 0) !=
                pb_clamp_int(5 + nerve / 2, 5, 35) ||
            game_member_survival_chance(
                &game, PLEB_ROLE_KID) !=
                pb_clamp_int(nerve / 2, 0, 30) ||
            game.party[PLEB_ROLE_KID].max_hp !=
                pip->hp_base +
                pip->hp_per_vitality *
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_VITALITY) ||
            game.party[PLEB_ROLE_KID].max_pp !=
                pip->pp_base +
                pip->pp_per_intellect *
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_INTELLECT) ||
            game_member_accuracy(&game, PLEB_ROLE_KID) !=
                pb_clamp_int(75 + luck, 25, 100) ||
            game_member_evasion(&game, PLEB_ROLE_KID) !=
                pb_clamp_int(
                    luck / 2 + speed / 8 +
                    pip->evasion_bias, 0, 75) ||
            game_member_resistance(&game, PLEB_ROLE_KID) !=
                pb_clamp_int(resistance, 0, 90))
            return pb_fail_test(
                error, error_size,
                "a visible stat lost its documented mechanic");
    }
    result.derived_samples += PLEB_STAT_COUNT;
    result.coverage_mask |=
        GAME_REPLAY_PROGRESSION_STATS |
        GAME_REPLAY_PROGRESSION_UI;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "reward matrix could not join the full party");
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 10, 0, 0);
    pb_configure_progression_member(
        &game, PLEB_ROLE_PAL, 10, 0, 0);
    pb_configure_progression_member(
        &game, PLEB_ROLE_ODDBALL, 8, 0, 0);
    pb_configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, 8, 0, 0);
    game.party[PLEB_ROLE_PAL].hp = 0;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    game.party[PLEB_ROLE_INVENTOR].hp = 0;
    game.party[PLEB_ROLE_INVENTOR].target_hp = 0;
    if (pb_member_reward_xp(&game, PLEB_ROLE_KID, 40, 10) != 40 ||
        pb_member_reward_xp(&game, PLEB_ROLE_PAL, 40, 10) != 20 ||
        pb_member_reward_xp(
            &game, PLEB_ROLE_ODDBALL, 40, 10) != 60 ||
        pb_member_reward_xp(
            &game, PLEB_ROLE_INVENTOR, 40, 10) != 30)
        return pb_fail_test(
            error, error_size,
            "conscious, unconscious, or catch-up XP policy failed");
    result.reward_samples += 4;
    game.joined_mask &=
        ~(UINT32_C(1) << PLEB_ROLE_INVENTOR);
    if (pb_member_reward_xp(
            &game, PLEB_ROLE_INVENTOR, 40, 10) != 0)
        return pb_fail_test(
            error, error_size,
            "absent member received battle XP");
    result.reward_samples++;
    game.joined_mask |= UINT32_C(1) << PLEB_ROLE_INVENTOR;
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL, 0, 0);
    if (pb_member_reward_xp(
            &game, PLEB_ROLE_KID, 40, PLEB_MAX_LEVEL) != 0)
        return pb_fail_test(
            error, error_size,
            "maximum-level member retained battle XP");
    result.reward_samples++;
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 10, 0, 0);
    game.event_serial = UINT32_C(1);
    if (pb_grant_encounter_rewards(
            &game, 0, 40, false, NULL, NULL) ||
        game.party[PLEB_ROLE_KID].xp != 40 ||
        game.party[PLEB_ROLE_PAL].xp != 20 ||
        game.party[PLEB_ROLE_ODDBALL].xp != 60 ||
        game.party[PLEB_ROLE_INVENTOR].xp != 30 ||
        game.party[PLEB_ROLE_PAL].hp != 1 ||
        game.party[PLEB_ROLE_INVENTOR].hp != 1)
        return pb_fail_test(
            error, error_size,
            "reward policy did not integrate atomically");
    result.reward_samples += PLEB_PARTY_COUNT;
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_REWARDS;

    game_init(&game);
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        int required = pleb_xp_for_level(1);
        pb_configure_progression_member(
            &game, member_index, 1, required - 1, 0);
        game.party[member_index].xp++;
        if (!pb_level_member(
                &game.party[member_index], member_index) ||
            game.party[member_index].level != 2 ||
            game.party[member_index].xp != 0 ||
            game.party[member_index].max_hp !=
                pb_member_max_hp(member_index, 2) ||
            game.party[member_index].max_pp !=
                pb_member_max_pp(member_index, 2))
            return pb_fail_test(
                error, error_size,
                "single-level boundary failed");
        pb_refresh_member_psi(&game, member_index);
        result.reward_samples++;
    }
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 1,
        pleb_xp_for_level(1) + pleb_xp_for_level(2) + 5,
        10);
    if (!pb_level_member(
            &game.party[PLEB_ROLE_KID], PLEB_ROLE_KID) ||
        game.party[PLEB_ROLE_KID].level != 3 ||
        game.party[PLEB_ROLE_KID].xp != 5)
        return pb_fail_test(
            error, error_size,
            "multi-level XP rollover failed");
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL - 1,
        pleb_xp_for_level(PLEB_MAX_LEVEL - 1) + 99, 10);
    if (!pb_level_member(
            &game.party[PLEB_ROLE_KID], PLEB_ROLE_KID) ||
        game.party[PLEB_ROLE_KID].level != PLEB_MAX_LEVEL ||
        game.party[PLEB_ROLE_KID].xp != 0)
        return pb_fail_test(
            error, error_size,
            "maximum-level XP canonicalization failed");
    result.reward_samples += 2;
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_LEVELS;

    game_init(&game);
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        int bond;
        for (level = 1; level <= PLEB_MAX_LEVEL; ++level)
            for (bond = 0; bond <= 10; ++bond) {
                uint32_t expected = UINT32_C(0);
                size_t power_index;
                pb_configure_progression_member(
                    &game, member_index, level, 0, bond);
                for (power_index = 0u;
                     power_index < PLEB_PSI_COUNT;
                     ++power_index)
                    if (PLEB_PSI[power_index].owner == member_index &&
                        level >= PLEB_PSI[power_index].unlock_level &&
                        bond >= PLEB_PSI[power_index].unlock_bond &&
                        game.story_stage >=
                            PLEB_PSI[power_index].unlock_stage)
                        expected |=
                            UINT32_C(1) <<
                            (unsigned int)power_index;
                if (game.party[member_index].learned_psi != expected)
                    return pb_fail_test(
                        error, error_size,
                        "level/bond ability unlock matrix failed");
                result.unlock_samples++;
                result.hash = pb_replay_hash_step(
                    result.hash, expected);
            }
    }
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_UNLOCKS;

    if (!pb_replay_prepare_four(&game, 3))
        return pb_fail_test(
            error, error_size,
            "Nerve boundary setup failed");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        static const int levels[] = {1, PLEB_MAX_LEVEL};
        size_t level_index;
        for (level_index = 0u;
             level_index < sizeof levels / sizeof levels[0];
             ++level_index) {
            int chance;
            int survivals = 0;
            int roll;
            pb_configure_progression_member(
                &game, member_index, levels[level_index], 0, 0);
            chance = game_member_survival_chance(
                &game, member_index);
            for (roll = 0; roll < 100; ++roll) {
                enemy_attack_result attack;
                game.party[member_index].hp =
                    game.party[member_index].max_hp;
                game.party[member_index].target_hp = 1;
                game.party[member_index].condition =
                    PLEB_CONDITION_NONE;
                pb_clear_member_defenses(
                    &game.party[member_index]);
                attack = pb_resolve_enemy_hit(
                    &game, 0, member_index,
                    UINT32_C(0), UINT32_C(0),
                    UINT32_C(99), (uint32_t)roll);
                if (attack.damage < 1 ||
                    attack.nerve_attempts != 1 ||
                    attack.nerve_chance != chance ||
                    attack.nerve_roll != roll ||
                    (attack.nerve_survivals == 1) !=
                        (roll < chance) ||
                    game.party[member_index].target_hp !=
                        (roll < chance ? 1 : 0))
                    return pb_fail_test(
                        error, error_size,
                        "Nerve probability or lethal boundary failed");
                survivals += attack.nerve_survivals;
                result.nerve_samples++;
            }
            if (survivals != chance)
                return pb_fail_test(
                    error, error_size,
                    "Nerve 0-99 probability fixture drifted");
            result.hash = pb_replay_hash_step(
                result.hash, (uint32_t)chance);
        }
    }
    pb_clear_battle_log(&game);
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    game.party[PLEB_ROLE_KID].target_hp = 1;
    {
        const pleb_enemy_def *enemy =
            pleb_enemy(game.enemies[0].kind);
        enemy_attack_result attack = pb_resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(99), UINT32_C(0));
        pb_push_enemy_attack_log(
            &game, enemy, PLEB_ROLE_KID, &attack);
        if (!enemy || attack.nerve_survivals != 1 ||
            !pb_battle_log_contains(&game, "NERVE:") ||
            !pb_battle_log_contains(&game, "chance"))
            return pb_fail_test(
                error, error_size,
                "Nerve cause was absent from the battle log");
    }
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_NERVE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "progression save setup could not join party");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        static const int levels[PLEB_PARTY_COUNT] = {
            3, 7, 11, 15
        };
        int saved_level = levels[member_index];
        pb_configure_progression_member(
            &game, member_index, saved_level,
            pleb_xp_for_level(saved_level) / 2,
            member_index + 1);
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(
            &restored, payload, sizeof payload) ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "progression save round trip was not canonical");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        for (stat = 0; stat < PLEB_STAT_COUNT; ++stat)
            if (game_member_stat(
                    &game, member_index, (pleb_stat)stat) !=
                game_member_stat(
                    &restored, member_index, (pleb_stat)stat))
                return pb_fail_test(
                    error, error_size,
                    "derived stat changed across save/load");
        if (game_member_xp_to_next(&game, member_index) !=
            game_member_xp_to_next(
                &restored, member_index))
            return pb_fail_test(
                error, error_size,
                "XP-to-next changed across save/load");
    }
    pb_configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, PLEB_MAX_LEVEL, 0, 10);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(
            error, error_size,
            "level-cap compatibility save could not encode");
    pb_put_u32(
        payload + GAME_MODERN_PARTY_OFFSET +
            (size_t)PLEB_ROLE_INVENTOR * GAME_MODERN_MEMBER_BYTES +
            GAME_MODERN_MEMBER_XP_OFFSET,
        UINT32_C(77));
    if (!game_save_decode(
            &restored, payload, sizeof payload) ||
        restored.party[PLEB_ROLE_INVENTOR].level != PLEB_MAX_LEVEL ||
        restored.party[PLEB_ROLE_INVENTOR].xp != 0 ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES)
        return pb_fail_test(
            error, error_size,
            "prior v17 level-cap XP did not canonicalize");
    result.roundtrips++;
    result.hash = pb_replay_hash_step(
        result.hash,
        kilixstate_crc32(payload, sizeof payload));
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_SAVE;

    for (stat = 0; stat < PLEB_STAT_COUNT; ++stat)
        if (strcmp(game_stat_name((pleb_stat)stat), "?") == 0)
            return pb_fail_test(
                error, error_size,
                "visible stat label is missing");

    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.level_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.stat_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.derived_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.reward_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.nerve_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_PROGRESSION_ALL ||
        result.level_samples != 100 ||
        result.stat_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * PLEB_STAT_COUNT ||
        result.derived_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * 2 +
            PLEB_STAT_COUNT ||
        result.reward_samples != 16 ||
        result.unlock_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * 11 ||
        result.nerve_samples !=
            PLEB_PARTY_COUNT * 2 * 100 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_PROGRESSION_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "progression replay mismatch mask=%08" PRIx32
                " levels=%d stats=%d derived=%d rewards=%d "
                "unlocks=%d nerve=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.level_samples,
                result.stat_samples, result.derived_samples,
                result.reward_samples, result.unlock_samples,
                result.nerve_samples, result.roundtrips,
                result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
