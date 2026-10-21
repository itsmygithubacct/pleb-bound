#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void pb_replay_record_outcome(pleb_battle_replay_report *report,
                                  pleb_battle_outcome outcome)
{
    if (!report || outcome <= PLEB_BATTLE_OUTCOME_NONE ||
        outcome >= PLEB_BATTLE_OUTCOME_COUNT)
        return;
    report->outcome_mask |=
        UINT32_C(1) << (unsigned int)outcome;
    report->hash = pb_replay_hash_step(report->hash, (uint32_t)outcome);
}

static bool mortal_boundary_test(char *error, size_t error_size)
{
    game_state game;
    int guard;
    game_init(&game);
    if (!game_party_leave(&game, PLEB_ROLE_ODDBALL) ||
        !game_party_leave(&game, PLEB_ROLE_PAL) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size, "mortal-state setup failed");
    game.transition_ticks = 0;
    game.tick = UINT32_C(1);
    game.party[0].hp = 2;
    game.party[0].target_hp = 0;
    if (game_member_vital_state(&game, 0) != PLEB_VITAL_MORTAL)
        return pb_fail_test(error, error_size, "rolling HP did not enter MORTAL");
    game_update(&game);
    if (game.party[0].hp != 1 ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_MORTAL)
        return pb_fail_test(
            error, error_size,
            "rolling HP did not reach the heal-before-zero boundary");
    game.inventory_owner = PLEB_ROLE_KID;
    game.selected_party = 0;
    game.selected_item = 0;
    game.personal_inventory[PLEB_ROLE_KID][0] = 2;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_READY ||
        game.party[0].hp != 1 || game.party[0].target_hp <= 0)
        return pb_fail_test(error, error_size, "MORTAL rescue boundary failed");
    game_update(&game);
    game_update(&game);
    if (game.party[0].hp != 2 ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_READY)
        return pb_fail_test(
            error, error_size,
            "rescued rolling HP did not resume before unconsciousness");
    game.party[0].target_hp = game.party[0].max_hp - 1;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[0].target_hp != game.party[0].max_hp)
        return pb_fail_test(error, error_size, "rolling HP heal cap failed");
    game.party[0].hp = 5;
    game.party[0].target_hp = 3;
    pb_enemy_action(&game, 0);
    pb_enemy_action(&game, 1);
    if (game.party[0].target_hp != 0 ||
        game.party[0].hp != 5 ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_MORTAL)
        return pb_fail_test(error, error_size, "multi-hit MORTAL boundary failed");
    for (guard = 0; guard < 12 &&
                    game.mode == GAME_MODE_ENCOUNTER; ++guard)
        game_update(&game);
    if (game.mode != GAME_MODE_WORLD ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_DEFEAT ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_READY)
        return pb_fail_test(error, error_size, "MORTAL failure boundary failed");

    game_init(&game);
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size, "battle-end MORTAL setup failed");
    game.party[0].hp = 5;
    game.party[0].target_hp = 0;
    game.enemies[0].condition = PLEB_ENEMY_SURRENDERED;
    game.enemies[1].condition = PLEB_ENEMY_SURRENDERED;
    if (pb_complete_battle(&game) != GAME_EVENT_VICTORY ||
        game.party[0].target_hp != 1 ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_SURRENDER)
        return pb_fail_test(error, error_size,
                         "battle-end MORTAL stabilization failed");
    return true;
}

static bool prepare_rolling_phase_probe(
    game_state *game, pleb_rolling_hp_phase phase)
{
    if (!game || phase < PLEB_ROLLING_HP_OUTSIDE_BATTLE ||
        phase >= PLEB_ROLLING_HP_PHASE_COUNT)
        return false;
    if (phase == PLEB_ROLLING_HP_OUTSIDE_BATTLE) {
        game_init(game);
    } else if (!pb_replay_prepare_four(game, 0)) {
        return false;
    }
    game->tick = UINT32_C(0);
    game->transition_ticks = 0;
    game->flash_ticks = 0;
    pb_clear_standard_attack(game);
    pb_clear_enemy_attack(game);
    game->party[PLEB_ROLE_KID].hp = 8;
    game->party[PLEB_ROLE_KID].target_hp = 0;
    switch (phase) {
    case PLEB_ROLLING_HP_OUTSIDE_BATTLE:
    case PLEB_ROLLING_HP_COMMAND:
        break;
    case PLEB_ROLLING_HP_MESSAGE:
        game->flash_ticks = 2;
        break;
    case PLEB_ROLLING_HP_ANIMATION:
        game->standard_attack_ticks = 2;
        game->standard_attack_actor = game->active_member;
        game->standard_attack_target = game->target_enemy;
        break;
    case PLEB_ROLLING_HP_ENEMY:
        pb_start_enemy_attack(game, 0, PLEB_ROLE_KID, 3);
        break;
    case PLEB_ROLLING_HP_TRANSITION:
        game->transition_ticks = 2;
        break;
    case PLEB_ROLLING_HP_PHASE_COUNT:
        return false;
    }
    return game_rolling_hp_phase(game) == phase &&
           game_validate(game, NULL, 0u);
}

bool game_rolling_hp_replay_test(
    pleb_rolling_hp_replay_report *report,
    char *error, size_t error_size)
{
    const uint32_t expected_phases =
        (UINT32_C(1) << PLEB_ROLLING_HP_PHASE_COUNT) - UINT32_C(1);
    pleb_rolling_hp_replay_report result = {0};
    game_state game;
    int phase;
    result.hash = UINT32_C(2166136261);

    for (phase = PLEB_ROLLING_HP_OUTSIDE_BATTLE;
         phase < PLEB_ROLLING_HP_PHASE_COUNT; ++phase) {
        pleb_rolling_hp_phase expected =
            (pleb_rolling_hp_phase)phase;
        if (!prepare_rolling_phase_probe(&game, expected) ||
            strcmp(game_rolling_hp_phase_name(expected), "?") == 0 ||
            !game_rolling_hp_phase_advances(expected))
            return pb_fail_test(
                error, error_size,
                "rolling-HP phase fixture or policy is invalid");
        game_update(&game);
        if (game.tick != UINT32_C(1) ||
            game.party[PLEB_ROLE_KID].hp != 8)
            return pb_fail_test(
                error, error_size,
                "rolling HP changed before its fixed-update boundary");
        game_update(&game);
        if (game.tick != PLEB_ROLLING_HP_TICKS_PER_POINT ||
            game.party[PLEB_ROLE_KID].hp != 7)
            return pb_fail_test(
                error, error_size,
                "rolling HP did not advance in an enabled phase");
        result.phase_mask |=
            UINT32_C(1) << (unsigned int)expected;
        result.phase_samples++;
        result.roll_steps++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)expected |
            (uint32_t)game.party[PLEB_ROLE_KID].hp << 8 |
            game.tick << 16);
    }
    result.boundary_mask |= GAME_REPLAY_ROLLING_CADENCE;

    if (!prepare_rolling_phase_probe(
            &game, PLEB_ROLLING_HP_COMMAND))
        return pb_fail_test(
            error, error_size,
            "rolling-HP precedence setup failed");
    game.flash_ticks = 2;
    game.standard_attack_ticks = 2;
    game.standard_attack_actor = game.active_member;
    game.standard_attack_target = game.target_enemy;
    pb_start_enemy_attack(&game, 0, PLEB_ROLE_KID, 3);
    game.transition_ticks = 2;
    if (game_rolling_hp_phase(&game) !=
            PLEB_ROLLING_HP_TRANSITION)
        return pb_fail_test(
            error, error_size,
            "transition did not win rolling-HP phase precedence");
    game.transition_ticks = 0;
    if (game_rolling_hp_phase(&game) != PLEB_ROLLING_HP_ENEMY)
        return pb_fail_test(
            error, error_size,
            "enemy presentation did not win rolling-HP phase precedence");
    pb_clear_enemy_attack(&game);
    if (game_rolling_hp_phase(&game) !=
            PLEB_ROLLING_HP_ANIMATION)
        return pb_fail_test(
            error, error_size,
            "attack animation did not win rolling-HP phase precedence");
    pb_clear_standard_attack(&game);
    if (game_rolling_hp_phase(&game) != PLEB_ROLLING_HP_MESSAGE)
        return pb_fail_test(
            error, error_size,
            "message hold did not win rolling-HP phase precedence");
    game.flash_ticks = 0;
    if (game_rolling_hp_phase(&game) != PLEB_ROLLING_HP_COMMAND)
        return pb_fail_test(
            error, error_size,
            "command phase did not resume after presentation");
    result.boundary_mask |= GAME_REPLAY_ROLLING_PRECEDENCE;

    if (!prepare_rolling_phase_probe(
            &game, PLEB_ROLLING_HP_COMMAND))
        return pb_fail_test(
            error, error_size,
            "role-menu rolling-HP setup failed");
    game.mode = GAME_MODE_ROLE;
    game.return_mode = GAME_MODE_WORLD;
    if (!game_validate(&game, NULL, 0u) ||
        game_rolling_hp_phase(&game) != PLEB_ROLLING_HP_COMMAND)
        return pb_fail_test(
            error, error_size,
            "role menu did not use the command-phase policy");
    game_update(&game);
    game_update(&game);
    if (game.party[PLEB_ROLE_KID].hp != 7)
        return pb_fail_test(
            error, error_size,
            "rolling HP paused in the role command menu");
    result.boundary_mask |= GAME_REPLAY_ROLLING_ROLE_MENU;
    result.phase_samples++;
    result.roll_steps++;

    if (!mortal_boundary_test(error, error_size))
        return false;
    result.boundary_mask |=
        GAME_REPLAY_ROLLING_RESCUE |
        GAME_REPLAY_ROLLING_MULTI_HIT |
        GAME_REPLAY_ROLLING_FAILURE |
        GAME_REPLAY_ROLLING_HEAL_CAP |
        GAME_REPLAY_ROLLING_BATTLE_END;
    result.mortal_samples = 5;

    result.hash = pb_replay_hash_step(result.hash, result.phase_mask);
    result.hash = pb_replay_hash_step(result.hash, result.boundary_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.phase_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roll_steps);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.mortal_samples);
    if (result.phase_mask != expected_phases ||
        result.boundary_mask != GAME_REPLAY_ROLLING_ALL ||
        result.phase_samples != PLEB_ROLLING_HP_PHASE_COUNT + 1 ||
        result.roll_steps != PLEB_ROLLING_HP_PHASE_COUNT + 1 ||
        result.mortal_samples != 5 ||
        result.hash != GAME_EXPECTED_ROLLING_HP_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "rolling-HP replay mismatch phases=%08" PRIx32
                " boundaries=%08" PRIx32
                " samples=%d rolls=%d mortal=%d hash=%08" PRIx32,
                result.phase_mask, result.boundary_mask,
                result.phase_samples, result.roll_steps,
                result.mortal_samples, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
