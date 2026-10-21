#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static bool enemy_ai_seed_for_action(
    const pleb_enemy_ai_def *profile, enemy_ai_action action,
    uint32_t *seed)
{
    uint32_t candidate;
    for (candidate = UINT32_C(1);
         candidate < UINT32_C(10000); ++candidate) {
        game_state probe = {0};
        uint32_t roll;
        probe.rng = candidate;
        roll = pb_next_random(&probe);
        if (pb_enemy_ai_action_for_roll(profile, roll) == action) {
            if (seed) *seed = candidate;
            return true;
        }
    }
    return false;
}

static bool prepare_enemy_ai_pair(
    game_state *game, int source_kind, int target_kind)
{
    const pleb_enemy_def *source = pleb_enemy(source_kind);
    const pleb_enemy_def *target = pleb_enemy(target_kind);
    if (!game || !source || !target) return false;
    game_init(game);
    game->mode = GAME_MODE_ENCOUNTER;
    game->encounter_group = 0;
    game->enemy_count = 2;
    game->target_enemy = 0;
    game->enemies[0].kind = source_kind;
    game->enemies[0].max_hp = source->max_hp;
    game->enemies[0].hp = source->max_hp;
    game->enemies[0].mood = source->mood;
    game->enemies[0].condition = PLEB_ENEMY_NORMAL;
    game->enemies[1].kind = target_kind;
    game->enemies[1].max_hp = target->max_hp;
    game->enemies[1].hp = target->max_hp;
    game->enemies[1].mood = target->mood;
    game->enemies[1].condition = PLEB_ENEMY_NORMAL;
    return true;
}

bool game_enemy_ai_replay_test(
    pleb_enemy_ai_replay_report *report,
    char *error, size_t error_size)
{
    pleb_enemy_ai_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    uint32_t expected_profiles;
    uint32_t seed;
    int index;

    result.hash = UINT32_C(2166136261);
    if (!pleb_content_validate(NULL, 0u) ||
        PLEB_ENEMY_AI_PROFILE_COUNT == 0u ||
        PLEB_ENEMY_AI_PROFILE_COUNT > 32u)
        return pb_fail_test(
            error, error_size,
            "enemy AI catalog setup failed");
    expected_profiles =
        (UINT32_C(1) <<
         (unsigned int)PLEB_ENEMY_AI_PROFILE_COUNT) -
        UINT32_C(1);
    for (index = 0;
         (size_t)index < PLEB_ENEMY_AI_PROFILE_COUNT;
         ++index) {
        const pleb_enemy_ai_def *profile =
            pleb_enemy_ai_profile(index);
        if (!profile || !profile->id ||
            profile->target < PLEB_ENEMY_TARGET_RANDOM ||
            profile->target >= PLEB_ENEMY_TARGET_POLICY_COUNT)
            return pb_fail_test(
                error, error_size,
                "enemy AI profile lookup or UI id failed");
        result.profile_mask |=
            UINT32_C(1) << (unsigned int)index;
        result.target_mask |=
            UINT32_C(1) << (unsigned int)profile->target;
        if (profile->strike_weight > 0)
            result.action_mask |= UINT32_C(1);
        if (profile->mend_weight > 0)
            result.action_mask |= UINT32_C(2);
        if (profile->rally_weight > 0)
            result.action_mask |= UINT32_C(4);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)profile->target |
            (uint32_t)profile->strike_weight << 4 |
            (uint32_t)profile->mend_weight << 12 |
            (uint32_t)profile->rally_weight << 20);
        result.profiles++;
    }
    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *enemy = pleb_enemy(index);
        if (!enemy || !pleb_enemy_ai_profile(enemy->ai_profile) ||
            !pleb_enemy_ai_profile(enemy->phase_profile))
            return pb_fail_test(
                error, error_size,
                "enemy behavior references an unknown profile");
        result.defeat_mask |=
            UINT32_C(1) << (unsigned int)enemy->defeat_effect;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)enemy->ai_profile |
            (uint32_t)enemy->phase_profile << 4 |
            (uint32_t)enemy->phase_hp_percent << 8 |
            (uint32_t)enemy->defeat_effect << 16 |
            (uint32_t)enemy->defeat_power << 20);
        result.enemies++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_CATALOG;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "enemy target policy party setup failed");
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp;
    game.party[PLEB_ROLE_PAL].target_hp = 1;
    game.party[PLEB_ROLE_ODDBALL].target_hp =
        game.party[PLEB_ROLE_ODDBALL].max_hp / 2;
    game.party[PLEB_ROLE_INVENTOR].target_hp =
        game.party[PLEB_ROLE_INVENTOR].max_hp / 2;
    game.party[PLEB_ROLE_KID].pp = 1;
    game.party[PLEB_ROLE_PAL].pp = 2;
    game.party[PLEB_ROLE_ODDBALL].pp = 99;
    game.party[PLEB_ROLE_INVENTOR].pp = 3;
    for (index = 0;
         (size_t)index < PLEB_ENEMY_AI_PROFILE_COUNT;
         ++index) {
        const pleb_enemy_ai_def *profile =
            pleb_enemy_ai_profile(index);
        int target = pb_enemy_target_for_profile(
            &game, profile, (uint32_t)index);
        if (target < 0 || target >= PLEB_PARTY_COUNT ||
            (profile->target == PLEB_ENEMY_TARGET_LOWEST_HP &&
             target != PLEB_ROLE_PAL) ||
            (profile->target == PLEB_ENEMY_TARGET_HIGHEST_PP &&
             target != PLEB_ROLE_ODDBALL) ||
            (profile->target == PLEB_ENEMY_TARGET_FRONT &&
             game.formation[target] != PLEB_FORMATION_FRONT) ||
            (profile->target == PLEB_ENEMY_TARGET_BACK &&
             game.formation[target] != PLEB_FORMATION_BACK))
            return pb_fail_test(
                error, error_size,
                "enemy target policy selected an invalid party member");
        result.target_samples++;
        result.hash = pb_replay_hash_step(
            result.hash, (uint32_t)target);
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_TARGETS;

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER ||
        game.enemy_count != 2)
        return pb_fail_test(
            error, error_size,
            "weighted enemy action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *caretaker =
            pleb_enemy_ai_profile(
                pleb_enemy(game.enemies[1].kind)->ai_profile);
        int previous;
        if (!caretaker ||
            !enemy_ai_seed_for_action(
                caretaker, ENEMY_AI_MEND, &seed))
            return pb_fail_test(
                error, error_size,
                "weighted MEND action has no deterministic roll");
        game.enemies[1].hp -= 12;
        previous = game.enemies[1].hp;
        game.rng = seed;
        pb_enemy_action(&game, 1);
        if (game.enemies[1].hp <= previous)
            return pb_fail_test(
                error, error_size,
                "weighted MEND action did not execute");
        result.action_samples++;
    }

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(
            error, error_size,
            "weighted RALLY action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *caretaker =
            pleb_enemy_ai_profile(
                pleb_enemy(game.enemies[1].kind)->ai_profile);
        int previous;
        if (!caretaker ||
            !enemy_ai_seed_for_action(
                caretaker, ENEMY_AI_RALLY, &seed))
            return pb_fail_test(
                error, error_size,
                "weighted RALLY action has no deterministic roll");
        game.enemies[0].mood -= 12;
        previous = game.enemies[0].mood;
        game.rng = seed;
        pb_enemy_action(&game, 1);
        if (game.enemies[0].mood <= previous)
            return pb_fail_test(
                error, error_size,
                "weighted RALLY action did not execute");
        result.action_samples++;
    }

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(
            error, error_size,
            "weighted STRIKE action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *profile =
            pb_enemy_ai_profile_for_state(&game, 0);
        if (!profile ||
            !enemy_ai_seed_for_action(
                profile, ENEMY_AI_STRIKE, &seed))
            return pb_fail_test(
                error, error_size,
                "weighted STRIKE action has no deterministic roll");
        game.rng = seed;
        pb_enemy_action(&game, 0);
        if (game.enemy_attack_ticks != PLEB_ENEMY_ATTACK_TICKS ||
            game.enemy_attack_actor != 0)
            return pb_fail_test(
                error, error_size,
                "weighted STRIKE action did not execute");
        result.action_samples++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_ACTIONS;

    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *enemy = pleb_enemy(index);
        int target_kind =
            (index + 1) % (int)PLEB_ENEMY_COUNT;
        if (!enemy ||
            !prepare_enemy_ai_pair(&game, index, target_kind) ||
            pb_enemy_ai_profile_for_state(&game, 0) !=
                pleb_enemy_ai_profile(enemy->ai_profile))
            return pb_fail_test(
                error, error_size,
                "enemy primary profile did not execute");
        if (enemy->phase_profile == enemy->ai_profile)
            continue;
        game.enemies[0].hp =
            game.enemies[0].max_hp *
            enemy->phase_hp_percent / 100;
        if (pb_enemy_ai_profile_for_state(&game, 0) !=
            pleb_enemy_ai_profile(enemy->phase_profile))
            return pb_fail_test(
                error, error_size,
                "enemy low-HP phase profile did not execute");
        result.phases++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_PHASES;

    {
        static const int source_kinds[] = {1, 0, 4, 2};
        static const pleb_enemy_defeat_effect expected_effects[] = {
            PLEB_ENEMY_DEFEAT_NONE,
            PLEB_ENEMY_DEFEAT_SOFTEN,
            PLEB_ENEMY_DEFEAT_FORTIFY,
            PLEB_ENEMY_DEFEAT_HARDEN,
        };
        int sample;
        for (sample = 0; sample < 4; ++sample) {
            const pleb_enemy_def *source =
                pleb_enemy(source_kinds[sample]);
            int previous_hp;
            int previous_mood;
            if (!prepare_enemy_ai_pair(
                    &game, source_kinds[sample], 1) ||
                !source ||
                source->defeat_effect != expected_effects[sample])
                return pb_fail_test(
                    error, error_size,
                    "enemy defeat-effect fixture is invalid");
            game.enemies[1].hp -= 10;
            game.enemies[1].mood -= 12;
            previous_hp = game.enemies[1].hp;
            previous_mood = game.enemies[1].mood;
            game.enemies[0].hp = 0;
            if (pb_process_enemy_defeat_effects(&game) != 1 ||
                game.enemies[0].condition !=
                    PLEB_ENEMY_DEFEATED ||
                pb_process_enemy_defeat_effects(&game) != 0 ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_NONE &&
                 (game.enemies[1].hp != previous_hp ||
                  game.enemies[1].mood != previous_mood)) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_SOFTEN &&
                 game.enemies[1].mood >= previous_mood) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_FORTIFY &&
                 game.enemies[1].hp <= previous_hp) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_HARDEN &&
                 game.enemies[1].mood <= previous_mood))
                return pb_fail_test(
                    error, error_size,
                    "enemy defeat effect was incorrect or repeated");
            result.defeat_samples++;
        }
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_DEFEATS;

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(
            error, error_size,
            "enemy reinforcement setup failed");
    game.transition_ticks = 0;
    game.battle_round = 2;
    pb_finish_battle_round(&game);
    if (game.enemy_count != 3 ||
        game.enemies[2].kind !=
            pleb_group(3)->reinforcement_enemy ||
        pb_call_group_reinforcement(&game))
        return pb_fail_test(
            error, error_size,
            "bounded enemy reinforcement did not execute once");
    pb_advance_action_order(&game);
    if (game.mode != GAME_MODE_ENCOUNTER)
        return pb_fail_test(
            error, error_size,
            "reinforced battle did not return to a party command");
    result.reinforcements++;
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_CALLS;
    {
        size_t encoded = game_save_encode(&game, payload);
        bool decoded =
            encoded == GAME_SAVE_BYTES &&
            game_save_decode(&restored, payload, sizeof payload);
        bool repeated =
            decoded && pb_call_group_reinforcement(&restored);
        if (encoded != GAME_SAVE_BYTES &&
            !game_validate(&game, error, error_size))
            return false;
        if (encoded != GAME_SAVE_BYTES || !decoded ||
            restored.enemy_count != 3 ||
            restored.enemies[2].kind != game.enemies[2].kind ||
            repeated) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "reinforced battle save mismatch encoded=%zu "
                    "decoded=%d enemies=%d kind=%d expected=%d "
                    "repeated=%d",
                    encoded, decoded ? 1 : 0,
                    decoded ? restored.enemy_count : -1,
                    decoded ? restored.enemies[2].kind : -1,
                    game.enemies[2].kind, repeated ? 1 : 0);
            return false;
        }
    }
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_SAVE;

    if (strcmp(
            game_enemy_condition_name(PLEB_ENEMY_DEFEATED),
            "DEFEATED") != 0 ||
        strcmp(
            pb_enemy_defeat_effect_name(PLEB_ENEMY_DEFEAT_SOFTEN),
            "SOFTEN") != 0)
        return pb_fail_test(
            error, error_size,
            "enemy behavior UI metadata is incomplete");
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_UI;

    result.hash = pb_replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = pb_replay_hash_step(result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(result.hash, result.profile_mask);
    result.hash = pb_replay_hash_step(result.hash, result.target_mask);
    result.hash = pb_replay_hash_step(result.hash, result.action_mask);
    result.hash = pb_replay_hash_step(result.hash, result.defeat_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.profiles);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.enemies);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.phases);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.target_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.action_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.defeat_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.reinforcements);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, kilixstate_crc32(payload, sizeof payload));

    if (result.coverage_mask != GAME_REPLAY_ENEMY_AI_ALL ||
        result.profile_mask != expected_profiles ||
        result.target_mask !=
            (UINT32_C(1) <<
             (unsigned int)PLEB_ENEMY_TARGET_POLICY_COUNT) -
                UINT32_C(1) ||
        result.action_mask != UINT32_C(7) ||
        result.defeat_mask !=
            (UINT32_C(1) <<
             (unsigned int)PLEB_ENEMY_DEFEAT_EFFECT_COUNT) -
                UINT32_C(1) ||
        result.profiles != (int)PLEB_ENEMY_AI_PROFILE_COUNT ||
        result.enemies != (int)PLEB_ENEMY_COUNT ||
        result.phases < 1 ||
        result.target_samples !=
            (int)PLEB_ENEMY_AI_PROFILE_COUNT ||
        result.action_samples != 3 ||
        result.defeat_samples != 4 ||
        result.reinforcements != 1 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_ENEMY_AI_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "enemy AI replay mismatch coverage=%08" PRIx32
                " profiles=%08" PRIx32
                " targets=%08" PRIx32
                " actions=%08" PRIx32
                " defeats=%08" PRIx32
                " catalog=%d/%d phases=%d target-samples=%d "
                "action-samples=%d defeat-samples=%d calls=%d "
                "saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.profile_mask,
                result.target_mask, result.action_mask,
                result.defeat_mask, result.profiles,
                result.enemies, result.phases,
                result.target_samples, result.action_samples,
                result.defeat_samples, result.reinforcements,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
