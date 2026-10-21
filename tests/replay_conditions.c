#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static uint32_t condition_replay_seed(int period, uint32_t remainder)
{
    uint32_t seed;
    if (period < 1 || remainder >= (uint32_t)period) return UINT32_C(0);
    for (seed = UINT32_C(1); seed < UINT32_C(100000); ++seed) {
        game_state probe = {0};
        probe.rng = seed;
        if (pb_next_random(&probe) % (uint32_t)period == remainder)
            return seed;
    }
    return UINT32_C(0);
}

static int condition_tick_count(uint32_t ticks)
{
    int count = 0;
    while (ticks != UINT32_C(0)) {
        count += (int)(ticks & UINT32_C(1));
        ticks >>= 1;
    }
    return count;
}

bool game_condition_replay_test(
    pleb_condition_replay_report *report,
    char *error, size_t error_size)
{
    pleb_condition_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    uint32_t adverse_mask =
        ((UINT32_C(1) << (unsigned int)PLEB_CONDITION_COUNT) -
         UINT32_C(1)) &
        ~(UINT32_C(1) << PLEB_CONDITION_NONE) &
        ~(UINT32_C(1) << PLEB_CONDITION_INSPIRED);
    uint32_t applied_mask = UINT32_C(0);
    game_state game;
    game_state restored;
    int battle_contexts = 0;
    int enemy_apply_samples = 0;
    int enemy_resist_samples = 0;
    int field_contexts = 0;
    int index;

    result.hash = UINT32_C(2166136261);
    if (PLEB_CONDITION_DATA_COUNT !=
            (size_t)PLEB_CONDITION_COUNT ||
        PLEB_CONDITION_COUNT >= 32 ||
        !pleb_content_validate(NULL, 0u))
        return pb_fail_test(
            error, error_size,
            "condition catalog does not match the runtime ABI");

    for (index = PLEB_CONDITION_NONE;
         index < PLEB_CONDITION_COUNT;
         ++index) {
        pleb_condition condition = (pleb_condition)index;
        const pleb_condition_def *definition =
            pleb_condition_definition(condition);
        pleb_party_member *member;
        if (!definition ||
            definition != &PLEB_CONDITIONS[index] ||
            !definition->id || !definition->name ||
            !definition->description ||
            strcmp(game_condition_name(condition), definition->name) != 0)
            return pb_fail_test(
                error, error_size,
                "condition UI or stable catalog lookup failed");
        result.conditions++;
        result.ui_samples++;
        result.tick_samples +=
            condition_tick_count(definition->ticks);
        if ((definition->contexts & PLEB_CONDITION_BATTLE) !=
            UINT32_C(0))
            battle_contexts++;
        if ((definition->contexts & PLEB_CONDITION_FIELD) !=
            UINT32_C(0))
            field_contexts++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)index |
            definition->contexts << 8 |
            definition->ticks << 12 |
            (uint32_t)definition->effect << 20 |
            (uint32_t)definition->cure << 28);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)definition->magnitude |
            (uint32_t)definition->period << 8 |
            (definition->resistible ? UINT32_C(1) : UINT32_C(0))
                << 16);

        game_init(&game);
        game.party[PLEB_ROLE_KID].condition = condition;
        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.party[PLEB_ROLE_KID].condition != condition ||
            game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0)
            return pb_fail_test(
                error, error_size,
                "condition ordinal failed exact save/load");
        result.roundtrips++;
        result.hash = pb_replay_hash_step(
            result.hash,
            kilixstate_crc32(payload, sizeof payload));

        member = &game.party[PLEB_ROLE_KID];
        if (definition->cure == PLEB_CONDITION_CURE_ORDINARY) {
            pb_apply_member_care(member, true);
            if (member->condition != condition)
                return pb_fail_test(
                    error, error_size,
                    "specialist care consumed an ordinary condition");
            pb_apply_member_care(member, false);
            if (member->condition != PLEB_CONDITION_NONE)
                return pb_fail_test(
                    error, error_size,
                    "ordinary care missed its condition");
            result.cure_samples++;
        } else if (
            definition->cure == PLEB_CONDITION_CURE_SPECIALIST) {
            pb_apply_member_care(member, false);
            if (member->condition != condition)
                return pb_fail_test(
                    error, error_size,
                    "ordinary care consumed a specialist condition");
            pb_apply_member_care(member, true);
            if (member->condition != PLEB_CONDITION_NONE)
                return pb_fail_test(
                    error, error_size,
                    "specialist care missed its condition");
            result.cure_samples++;
        } else {
            pb_apply_member_care(member, false);
            pb_apply_member_care(member, true);
            if (member->condition != condition)
                return pb_fail_test(
                    error, error_size,
                    "care removed a neutral or beneficial state");
        }
    }
    if (result.conditions != PLEB_CONDITION_COUNT ||
        result.ui_samples != PLEB_CONDITION_COUNT ||
        result.tick_samples != 12 ||
        battle_contexts != 10 ||
        field_contexts != 2 ||
        result.cure_samples != 9 ||
        result.roundtrips != PLEB_CONDITION_COUNT)
        return pb_fail_test(
            error, error_size,
            "condition catalog lifecycle columns are incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_CATALOG |
        GAME_REPLAY_CONDITION_UI |
        GAME_REPLAY_CONDITION_CURE |
        GAME_REPLAY_CONDITION_SAVE;

    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *definition = pleb_enemy(index);
        enemy_attack_result attack;
        uint32_t bit;
        pleb_party_member *member;
        if (!definition)
            return pb_fail_test(
                error, error_size,
                "enemy condition application source is invalid");
        if (definition->inflicts == PLEB_CONDITION_NONE)
            continue;
        if (definition->inflicts < PLEB_CONDITION_NONE ||
            definition->inflicts >= PLEB_CONDITION_COUNT ||
            definition->inflicts == PLEB_CONDITION_INSPIRED)
            return pb_fail_test(
                error, error_size,
                "enemy condition application source is invalid");
        bit =
            UINT32_C(1) << (unsigned int)definition->inflicts;
        if ((applied_mask & bit) != UINT32_C(0))
            continue;
        applied_mask |= bit;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.enemy_count = 1;
        game.enemies[0].kind = index;
        game.enemies[0].max_hp = definition->max_hp;
        game.enemies[0].hp = definition->max_hp;
        game.enemies[0].mood = definition->mood;
        game.enemies[0].condition = PLEB_ENEMY_NORMAL;
        member = &game.party[PLEB_ROLE_KID];
        member->weapon = -1;
        member->body = -1;
        member->head = -1;
        member->charm = -1;
        member->condition = PLEB_CONDITION_NONE;
        attack = pb_resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(0), UINT32_C(99));
        if (!attack.status_attempted ||
            !attack.status_applied ||
            member->condition != definition->inflicts)
            return pb_fail_test(
                error, error_size,
                "enemy failed its authored condition application");
        result.apply_samples++;
        member->target_hp = member->max_hp;
        member->condition = PLEB_CONDITION_NONE;
        attack = pb_resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(99), UINT32_C(99));
        if (!attack.status_attempted ||
            !attack.status_resisted ||
            attack.status_applied ||
            member->condition != PLEB_CONDITION_NONE)
            return pb_fail_test(
                error, error_size,
                "condition probability resistance boundary failed");
        result.resist_samples++;
        result.hash = pb_replay_hash_step(
            result.hash,
            bit | (uint32_t)attack.status_chance << 16);
    }
    enemy_apply_samples = result.apply_samples;
    enemy_resist_samples = result.resist_samples;
    {
        const pleb_hazard_def *hazard = pleb_hazard_for_tile('!');
        if (!hazard ||
            hazard->effect != PLEB_HAZARD_DAMAGE_CONDITION ||
            hazard->condition != PLEB_CONDITION_CHILLED)
            return pb_fail_test(
                error, error_size,
                "CHILLED has no combined field-hazard source");
        game_init(&game);
        if (pb_apply_field_hazard(&game, hazard) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_CHILLED)
            return pb_fail_test(
                error, error_size,
                "freezer runoff failed to apply CHILLED");
        result.apply_samples++;
        applied_mask |=
            UINT32_C(1) << PLEB_CONDITION_CHILLED;
        game_init(&game);
        game.party[PLEB_ROLE_KID].body = hazard->protection_item;
        if (pb_apply_field_hazard(&game, hazard) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.party[PLEB_ROLE_KID].target_hp !=
                game.party[PLEB_ROLE_KID].max_hp)
            return pb_fail_test(
                error, error_size,
                "Raincoat failed the CHILLED immunity boundary");
        result.resist_samples++;
    }
    {
        int inspire =
            pb_replay_psi_with_effect(
                PLEB_ROLE_KID, PLEB_PSI_INSPIRE);
        psi_application_result application;
        if (inspire < 0 || !pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "INSPIRED application fixture is unavailable");
        game.active_member = PLEB_ROLE_KID;
        application = pb_apply_psi_detailed(
            &game, pleb_psi(inspire),
            PLEB_ROLE_KID, game.target_enemy, 0);
        if (application.affected != PLEB_PARTY_COUNT)
            return pb_fail_test(
                error, error_size,
                "INSPIRED did not apply to every authored target");
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].condition !=
                PLEB_CONDITION_INSPIRED)
                return pb_fail_test(
                    error, error_size,
                    "INSPIRED application missed a party member");
        result.apply_samples++;
        applied_mask |=
            UINT32_C(1) << PLEB_CONDITION_INSPIRED;
    }
    if ((applied_mask & adverse_mask) != adverse_mask ||
        enemy_apply_samples != enemy_resist_samples ||
        result.apply_samples != enemy_apply_samples + 2 ||
        result.resist_samples != enemy_resist_samples + 1)
        return pb_fail_test(
            error, error_size,
            "condition apply/resist source matrix is incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_APPLY |
        GAME_REPLAY_CONDITION_RESIST;

    {
        static const pleb_condition hesitation_conditions[2] = {
            PLEB_CONDITION_BLUE,
            PLEB_CONDITION_HOMESICK
        };
        for (index = 0; index < 2; ++index) {
            const pleb_condition_def *definition =
                pleb_condition_definition(
                    hesitation_conditions[index]);
            uint32_t seed =
                definition ?
                condition_replay_seed(
                    definition->period, UINT32_C(0)) :
                UINT32_C(0);
            game_init(&game);
            game.party[PLEB_ROLE_KID].condition =
                hesitation_conditions[index];
            game.rng = seed;
            if (seed == UINT32_C(0) ||
                pb_begin_actor_turn(&game, PLEB_ROLE_KID) ||
                game.party[PLEB_ROLE_KID].condition !=
                    hesitation_conditions[index])
                return pb_fail_test(
                    error, error_size,
                    "hesitation condition failed its turn tick");
            result.battle_samples++;
        }
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_STRANGE);
        int before;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_STRANGE;
        before = game.party[PLEB_ROLE_KID].target_hp;
        game.rng = definition ?
            condition_replay_seed(
                definition->period, UINT32_C(0)) :
            UINT32_C(0);
        if (game.rng == UINT32_C(0) ||
            pb_begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return pb_fail_test(
                error, error_size,
                "STRANGE failed its damage-and-clear turn");
        result.battle_samples++;
    }
    {
        int dx = 1;
        int dy = 0;
        game_event event;
        if (!pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "DIZZY battle fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.enemies[0].max_hp = 500;
        game.enemies[0].hp = 500;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DIZZY;
        for (game.tick = UINT32_C(0);
             game.tick < UINT32_C(72) &&
             game_timing_grade(&game) != 2;
             ++game.tick)
            ;
        event = pb_battle_command(
            &game, PLEB_COMMAND_BASH, false);
        if (event == GAME_EVENT_NONE ||
            event == GAME_EVENT_ERROR ||
            game.timing_grade != 1 ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_DIZZY)
            return pb_fail_test(
                error, error_size,
                "DIZZY failed its battle timing effect");
        result.battle_samples++;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DIZZY;
        if (!pb_adjust_field_movement(&game, &dx, &dy) ||
            dx != 0 || dy != 1)
            return pb_fail_test(
                error, error_size,
                "DIZZY failed its field-control tick");
        result.field_samples++;
    }
    {
        game_event event;
        if (!pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "INSPIRED action fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.enemies[0].max_hp = 500;
        game.enemies[0].hp = 500;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_INSPIRED;
        event = pb_battle_command(
            &game, PLEB_COMMAND_BASH, false);
        if (event == GAME_EVENT_NONE ||
            event == GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE)
            return pb_fail_test(
                error, error_size,
                "INSPIRED did not expire after one action");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_NAUSEOUS);
        int before;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_NAUSEOUS;
        game.party[PLEB_ROLE_PAL].condition =
            PLEB_CONDITION_NAUSEOUS;
        game.joined_mask &=
            ~(UINT32_C(1) << PLEB_ROLE_PAL);
        before = game.party[PLEB_ROLE_KID].target_hp;
        pb_finish_battle_round(&game);
        if (!definition ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude ||
            game.party[PLEB_ROLE_PAL].target_hp !=
                game.party[PLEB_ROLE_PAL].max_hp)
            return pb_fail_test(
                error, error_size,
                "NAUSEOUS failed its joined-only round tick");
        result.battle_samples++;
    }
    {
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_STUNNED;
        pb_reset_action_order(&game);
        game.action_order[0] = PLEB_ROLE_KID;
        game.action_order[1] = PLEB_ROLE_PAL;
        game.action_order_count = 2;
        game.action_order_cursor = 0;
        pb_advance_action_order(&game);
        if (game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.active_member != PLEB_ROLE_PAL)
            return pb_fail_test(
                error, error_size,
                "STUNNED did not skip and clear exactly once");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_DROWSY);
        uint32_t sleep_seed =
            definition ?
            condition_replay_seed(
                definition->period, UINT32_C(1)) :
            UINT32_C(0);
        uint32_t wake_seed =
            definition ?
            condition_replay_seed(
                definition->period, UINT32_C(0)) :
            UINT32_C(0);
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DROWSY;
        game.rng = sleep_seed;
        if (sleep_seed == UINT32_C(0) ||
            pb_begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_DROWSY)
            return pb_fail_test(
                error, error_size,
                "DROWSY did not retain sleep on its blocked turn");
        game.rng = wake_seed;
        if (wake_seed == UINT32_C(0) ||
            !pb_begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE)
            return pb_fail_test(
                error, error_size,
                "DROWSY did not wake on its exact boundary");
        result.battle_samples++;
    }
    {
        int before = 0;
        int after = 0;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_REROUTED;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            before += game.party[index].target_hp;
        game.rng = UINT32_C(1);
        if (pb_begin_actor_turn(&game, PLEB_ROLE_KID))
            return pb_fail_test(
                error, error_size,
                "REROUTED returned manual control");
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            after += game.party[index].target_hp;
        if (after >= before ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_REROUTED)
            return pb_fail_test(
                error, error_size,
                "REROUTED failed its hostile-control effect");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_CHILLED);
        int before;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_CHILLED;
        before = game.party[PLEB_ROLE_KID].target_hp;
        pb_finish_battle_round(&game);
        if (!definition ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return pb_fail_test(
                error, error_size,
                "CHILLED failed its battle-round tick");
        result.battle_samples++;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_CHILLED;
        game.steps = (uint32_t)definition->period;
        before = game.party[PLEB_ROLE_KID].target_hp;
        if (pb_apply_field_condition_ticks(&game) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return pb_fail_test(
                error, error_size,
                "CHILLED failed its field-step tick");
        result.field_samples++;
    }
    if (result.tick_samples != 12 ||
        result.battle_samples != 10 ||
        result.field_samples != 2)
        return pb_fail_test(
            error, error_size,
            "condition tick/context behavior matrix is incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_TICK |
        GAME_REPLAY_CONDITION_BATTLE |
        GAME_REPLAY_CONDITION_FIELD;

    {
        int revive;
        int before_enemy;
        game_init(&game);
        game.party[PLEB_ROLE_KID].hp = 1;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (game_member_vital_state(
                &game, PLEB_ROLE_KID) != PLEB_VITAL_MORTAL)
            return pb_fail_test(
                error, error_size,
                "rolling HP did not expose the MORTAL boundary");
        game_update(&game);
        game_update(&game);
        if (game_member_vital_state(
                &game, PLEB_ROLE_KID) !=
            PLEB_VITAL_UNCONSCIOUS)
            return pb_fail_test(
                error, error_size,
                "rolling HP did not tick into unconsciousness");
        result.apply_samples++;
        result.tick_samples++;
        result.vital_samples += 2;

        if (strcmp(
                game_vital_state_name(PLEB_VITAL_UNCONSCIOUS),
                "UNCONSCIOUS") != 0)
            return pb_fail_test(
                error, error_size,
                "unconscious UI label is unavailable");
        result.ui_samples++;
        result.vital_samples++;

        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            game_member_vital_state(
                &restored, PLEB_ROLE_KID) !=
                PLEB_VITAL_UNCONSCIOUS)
            return pb_fail_test(
                error, error_size,
                "unconscious state failed save/load");
        result.roundtrips++;
        result.vital_samples++;

        if (!pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "unconscious battle fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        before_enemy = game.enemies[0].hp;
        if (pb_battle_command(
                &game, PLEB_COMMAND_BASH, false) !=
                GAME_EVENT_NONE ||
            game.enemies[0].hp != before_enemy)
            return pb_fail_test(
                error, error_size,
                "unconscious actor retained a battle action");
        result.battle_samples++;
        result.vital_samples++;

        game_init(&game);
        game.story_stage = 2;
        game.group_inventory[6] = 1;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (pb_movement_mode_eligible(
                &game, PLEB_MOVEMENT_PARCEL_SCOOTER))
            return pb_fail_test(
                error, error_size,
                "unconscious leader retained field movement");
        result.field_samples++;
        result.vital_samples++;

        revive =
            pb_replay_psi_with_effect(
                PLEB_ROLE_PAL, PLEB_PSI_REVIVE);
        if (revive < 0 || !pb_replay_prepare_four(&game, 0))
            return pb_fail_test(
                error, error_size,
                "unconscious cure fixture is unavailable");
        game.active_member = PLEB_ROLE_PAL;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (pb_apply_psi(
                &game, pleb_psi(revive),
                PLEB_ROLE_KID, game.target_enemy, 0) != 1 ||
            game_member_vital_state(
                &game, PLEB_ROLE_KID) != PLEB_VITAL_READY)
            return pb_fail_test(
                error, error_size,
                "revival failed to cure unconsciousness");
        result.cure_samples++;
        result.vital_samples++;
    }
    result.coverage_mask |= GAME_REPLAY_CONDITION_VITAL;

    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.conditions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.apply_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.resist_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.tick_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.ui_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.battle_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.field_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.cure_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.vital_samples);
    if (result.coverage_mask != GAME_REPLAY_CONDITION_ALL ||
        result.conditions != PLEB_CONDITION_COUNT ||
        result.apply_samples != 12 ||
        result.resist_samples != 10 ||
        result.tick_samples != 13 ||
        result.ui_samples != 12 ||
        result.battle_samples != 11 ||
        result.field_samples != 3 ||
        result.cure_samples != 10 ||
        result.roundtrips != 12 ||
        result.vital_samples != 7 ||
        result.hash != GAME_EXPECTED_CONDITION_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "condition replay mismatch mask=%08" PRIx32
                " conditions=%d apply=%d resist=%d ticks=%d ui=%d "
                "battle=%d field=%d cures=%d saves=%d vital=%d "
                "hash=%08" PRIx32,
                result.coverage_mask, result.conditions,
                result.apply_samples, result.resist_samples,
                result.tick_samples, result.ui_samples,
                result.battle_samples, result.field_samples,
                result.cure_samples, result.roundtrips,
                result.vital_samples, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
