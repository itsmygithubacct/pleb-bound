#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool pb_prepare_role_replay(
    game_state *game, int owner, int technique_index,
    bool include_gadget)
{
    int index;
    int beeper = pleb_item_index("courtesy_beeper");
    if (!game || owner < 0 || owner >= PLEB_PARTY_COUNT ||
        !pb_replay_prepare_four(game, 3))
        return false;
    game->story_stage = 20;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        pb_configure_progression_member(
            game, index, PLEB_MAX_LEVEL, 0, 10);
    for (index = 0; index < game->enemy_count; ++index) {
        game->enemies[index].max_hp = 1000;
        game->enemies[index].hp = 1000;
        game->enemies[index].mood = PLEB_MAX_MOOD;
        game->enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    pb_reset_action_order(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int token = (owner + index) % PLEB_PARTY_COUNT;
        game->action_order[index] = token;
        game->action_scores[index] = 10000 - index;
    }
    game->action_order_count = PLEB_PARTY_COUNT;
    game->action_order_cursor = 1;
    game->active_member = owner;
    game->selected_party = (owner + 1) % PLEB_PARTY_COUNT;
    game->target_enemy = 0;
    game->selected_role_technique[owner] = technique_index;
    game->transition_ticks = 0;
    game->flash_ticks = 0;
    game->auto_battle = false;
    game->rng = UINT32_C(3);
    if (include_gadget && beeper >= 0 &&
        game_inventory_quantity(
            game, PLEB_ROLE_INVENTOR, beeper) == 0 &&
        !pb_inventory_add(
            game, PLEB_ROLE_INVENTOR, beeper, 1))
        return false;
    return true;
}

static bool role_effect_replay(
    const pleb_role_technique_def *technique,
    uint32_t *signature,
    char *error, size_t error_size)
{
    game_state game;
    int enemy_hp[PLEB_ENEMY_SLOTS] = {0};
    int enemy_mood[PLEB_ENEMY_SLOTS] = {0};
    int target_ally;
    int index;
    game_event event;
    if (!technique || !signature ||
        !pb_prepare_role_replay(
            &game, technique->owner,
            (int)(technique - PLEB_ROLE_TECHNIQUES),
            technique->effect ==
                PLEB_ROLE_EFFECT_COURTESY_BEEPER))
        return pb_fail_test(
            error, error_size,
            "role effect fixture setup failed");
    target_ally = game.selected_party;
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        game.party[target_ally].target_hp =
            pb_maximum_int(
                1, game.party[target_ally].max_hp - 60);
    } else if (technique->effect ==
               PLEB_ROLE_EFFECT_LAST_STAND) {
        game.party[target_ally].hp = 0;
        game.party[target_ally].target_hp = 0;
    } else if (technique->effect ==
               PLEB_ROLE_EFFECT_CURVE_MERCY) {
        game.enemies[0].hp = 8;
    }
    for (index = 0; index < game.enemy_count; ++index) {
        enemy_hp[index] = game.enemies[index].hp;
        enemy_mood[index] = game.enemies[index].mood;
    }
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_ROLE ||
        strcmp(
            game_selected_role_technique_name(&game),
            technique->name) != 0)
        return pb_fail_test(
            error, error_size,
            "role menu did not expose the selected authored technique");
    event = game_apply_control(&game, PLEB_CONTROL_CONFIRM);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER ||
        (game.role_tutorial_mask &
         (UINT32_C(1) <<
          (unsigned int)technique->owner)) == UINT32_C(0))
        return pb_fail_test(
            error, error_size,
            "role technique did not resolve through the controller");
    switch (technique->effect) {
    case PLEB_ROLE_EFFECT_CURVE_DAMAGE:
        if (game.enemies[0].hp >= enemy_hp[0])
            return pb_fail_test(
                error, error_size,
                "Curveball did not damage its selected target");
        break;
    case PLEB_ROLE_EFFECT_CURVE_GROUP:
        for (index = 0; index < game.enemy_count; ++index)
            if (game.enemies[index].hp >= enemy_hp[index])
                return pb_fail_test(
                    error, error_size,
                    "Split Curve did not cover every active enemy");
        break;
    case PLEB_ROLE_EFFECT_CURVE_MERCY:
        if (game.enemies[0].hp < 1 ||
            game.enemies[0].hp >= enemy_hp[0] ||
            game.enemies[0].mood >= enemy_mood[0])
            return pb_fail_test(
                error, error_size,
                "Mercy Curve lost its nonlethal surrender vector");
        break;
    case PLEB_ROLE_EFFECT_COVER:
        if (game.party[target_ally].target_hp <=
                game.party[target_ally].max_hp - 60 ||
            !game.party[PLEB_ROLE_PAL].guarding)
            return pb_fail_test(
                error, error_size,
                "Cover did not heal its selected ally and guard Mo");
        break;
    case PLEB_ROLE_EFFECT_COVER_LINE:
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].physical_shield < 1 ||
                game.party[index].physical_shield_hits < 1)
                return pb_fail_test(
                    error, error_size,
                    "Brace Line did not shield the joined party");
        break;
    case PLEB_ROLE_EFFECT_LAST_STAND:
        if (game.party[target_ally].hp != 1 ||
            game.party[target_ally].target_hp < 2 ||
            !game.party[PLEB_ROLE_PAL].guarding)
            return pb_fail_test(
                error, error_size,
                "Last Stand did not revive its selected ally");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_CONFUSE:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            game.enemies[0].condition != PLEB_ENEMY_CONFUSED)
            return pb_fail_test(
                error, error_size,
                "Forecast did not apply its resisted confusion vector");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_SLEEP:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            game.enemies[0].condition != PLEB_ENEMY_ASLEEP)
            return pb_fail_test(
                error, error_size,
                "Sleeping Front did not affect its selected group");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_INSPIRE:
        if (game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_INSPIRED ||
            game.party[PLEB_ROLE_PAL].condition !=
                PLEB_CONDITION_INSPIRED ||
            game.party[PLEB_ROLE_INVENTOR].condition !=
                PLEB_CONDITION_INSPIRED)
            return pb_fail_test(
                error, error_size,
                "Bright Spell did not inspire the other friends");
        break;
    case PLEB_ROLE_EFFECT_DIAGNOSE:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            !pb_battle_log_contains(&game, "DIAGNOSE") ||
            !pb_battle_log_contains(&game, "IMM"))
            return pb_fail_test(
                error, error_size,
                "Diagnose did not expose the enemy profile");
        break;
    case PLEB_ROLE_EFFECT_DEBUG_PING:
        if (game.enemies[0].hp >= enemy_hp[0])
            return pb_fail_test(
                error, error_size,
                "Debug Ping did not deal technical damage");
        break;
    case PLEB_ROLE_EFFECT_COURTESY_BEEPER:
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].ability_shield < 1 ||
                game.party[index].ability_shield_rounds < 1)
                return pb_fail_test(
                    error, error_size,
                    "Courtesy Beeper did not shield the joined party");
        if (game_inventory_quantity(
                &game, PLEB_ROLE_INVENTOR,
                technique->required_item) != 1)
            return pb_fail_test(
                error, error_size,
                "Courtesy Beeper was consumed despite reusable policy");
        break;
    case PLEB_ROLE_EFFECT_COUNT:
        return pb_fail_test(
            error, error_size,
            "invalid role effect reached its replay fixture");
    }
    *signature = pb_replay_hash_step(
        *signature, (uint32_t)event);
    *signature = pb_replay_hash_step(
        *signature, (uint32_t)technique->effect);
    for (index = 0; index < game.enemy_count; ++index) {
        *signature = pb_replay_hash_step(
            *signature, (uint32_t)game.enemies[index].hp);
        *signature = pb_replay_hash_step(
            *signature, (uint32_t)game.enemies[index].mood);
        *signature = pb_replay_hash_step(
            *signature,
            (uint32_t)game.enemies[index].condition);
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        *signature = pb_replay_hash_step(
            *signature,
            (uint32_t)game.party[index].target_hp);
        *signature = pb_replay_hash_step(
            *signature,
            (uint32_t)game.party[index].physical_shield_hits |
            (uint32_t)game.party[index].ability_shield_rounds << 8 |
            (uint32_t)game.party[index].condition << 16);
    }
    return true;
}

bool game_role_replay_test(
    pleb_role_replay_report *report,
    char *error, size_t error_size)
{
    pleb_role_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    int family_count = 0;
    int index;
    result.hash = UINT32_C(2166136261);
    if (PLEB_ROLE_TECHNIQUE_DATA_COUNT !=
            (size_t)PLEB_ROLE_TECHNIQUE_COUNT ||
        PLEB_ROLE_EFFECT_COUNT != PLEB_ROLE_TECHNIQUE_COUNT ||
        !pleb_content_validate(NULL, 0u))
        return pb_fail_test(
            error, error_size,
            "the 12-record role catalog is invalid");
    for (index = 0;
         index < PLEB_ROLE_TECHNIQUE_COUNT; ++index) {
        const pleb_role_technique_def *technique =
            pleb_role_technique(index);
        game_state unlock;
        int other;
        bool first_family = true;
        if (!technique ||
            technique->owner !=
                index / PLEB_ROLE_TECHNIQUES_PER_MEMBER ||
            technique->tier !=
                index % PLEB_ROLE_TECHNIQUES_PER_MEMBER + 1 ||
            pleb_role_technique_for_member(
                technique->owner,
                technique->tier - 1) != index ||
            pleb_role_technique_count_for_member(
                technique->owner) !=
                PLEB_ROLE_TECHNIQUES_PER_MEMBER ||
            !technique->id || !technique->name ||
            !technique->description ||
            strcmp(
                game_target_mode_name(technique->target),
                "?") == 0)
            return pb_fail_test(
                error, error_size,
                "role catalog lookup or public UI metadata failed");
        for (other = 0; other < index; ++other)
            if (strcmp(
                    PLEB_ROLE_TECHNIQUES[other].family,
                    technique->family) == 0) {
                first_family = false;
                break;
            }
        if (first_family) family_count++;
        result.owner_mask |=
            UINT32_C(1) << (unsigned int)technique->owner;
        result.target_mask |=
            UINT32_C(1) << (unsigned int)technique->target;
        result.effect_mask |=
            UINT32_C(1) << (unsigned int)technique->effect;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)technique->owner |
            (uint32_t)technique->tier << 4 |
            (uint32_t)technique->target << 8 |
            (uint32_t)technique->effect << 12);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)technique->power |
            (uint32_t)technique->accuracy << 8 |
            (uint32_t)(technique->required_item + 1) << 16);
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)technique->unlock_level |
            (uint32_t)technique->unlock_bond << 8 |
            (uint32_t)technique->unlock_stage << 16);
        result.techniques++;

        game_init(&unlock);
        unlock.story_stage = technique->unlock_stage;
        pb_configure_progression_member(
            &unlock, technique->owner,
            technique->unlock_level, 0,
            technique->unlock_bond);
        if (!game_role_technique_unlocked(&unlock, index))
            return pb_fail_test(
                error, error_size,
                "role technique did not unlock at its authored boundary");
        result.unlock_samples++;
        if (technique->unlock_level > 1) {
            pb_configure_progression_member(
                &unlock, technique->owner,
                technique->unlock_level - 1, 0,
                technique->unlock_bond);
            if (game_role_technique_unlocked(&unlock, index))
                return pb_fail_test(
                    error, error_size,
                    "role technique ignored its level gate");
            result.unlock_samples++;
        }
        pb_configure_progression_member(
            &unlock, technique->owner,
            technique->unlock_level, 0,
            technique->unlock_bond);
        if (technique->unlock_bond > 0) {
            unlock.party[technique->owner].bond =
                technique->unlock_bond - 1;
            if (game_role_technique_unlocked(&unlock, index))
                return pb_fail_test(
                    error, error_size,
                    "role technique ignored its bond gate");
            result.unlock_samples++;
            unlock.party[technique->owner].bond =
                technique->unlock_bond;
        }
        if (technique->unlock_stage > 0) {
            unlock.story_stage = technique->unlock_stage - 1;
            if (game_role_technique_unlocked(&unlock, index))
                return pb_fail_test(
                    error, error_size,
                    "role technique ignored its chapter gate");
            result.unlock_samples++;
        }
        if (!role_effect_replay(
                technique, &result.hash,
                error, error_size))
            return false;
        result.effect_samples++;
        result.target_samples++;
        result.controller_steps += 2;
    }
    result.families = family_count;
    result.coverage_mask |=
        GAME_REPLAY_ROLE_CATALOG |
        GAME_REPLAY_ROLE_UNLOCKS |
        GAME_REPLAY_ROLE_TARGETS |
        GAME_REPLAY_ROLE_EFFECTS |
        GAME_REPLAY_ROLE_UI;

    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_KID,
            pleb_role_technique_for_member(
                PLEB_ROLE_KID, 0), false))
        return pb_fail_test(
            error, error_size,
            "role controller fixture setup failed");
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    game.story_stage = 0;
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "unlocks at") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.action_order_cursor != 1)
        return pb_fail_test(
            error, error_size,
            "locked role choice or cancel consumed a turn");
    result.controller_steps += 4;
    result.invalidation_samples++;
    result.coverage_mask |=
        GAME_REPLAY_ROLE_CANCEL |
        GAME_REPLAY_ROLE_INVALIDATION;

    if (!pb_replay_prepare_four(&game, 4))
        return pb_fail_test(
            error, error_size,
            "role target controller fixture setup failed");
    game.transition_ticks = 0;
    game.selected_role_technique[game.active_member] =
        pleb_role_technique_for_member(game.active_member, 0);
    {
        int old_target = game.target_enemy;
        if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
                GAME_EVENT_CONFIRM ||
            game_apply_control(&game, PLEB_CONTROL_RIGHT) !=
                GAME_EVENT_CONFIRM ||
            game.target_enemy == old_target ||
            game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
                GAME_EVENT_CANCEL)
            return pb_fail_test(
                error, error_size,
                "role enemy target navigation failed");
    }
    result.controller_steps += 3;
    result.target_samples++;

    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_PAL,
            pleb_role_technique_for_member(
                PLEB_ROLE_PAL, 0), false))
        return pb_fail_test(
            error, error_size,
            "role stale-target fixture setup failed");
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM)
        return pb_fail_test(
            error, error_size,
            "role stale-target menu did not open");
    game.party[game.selected_party].hp = 0;
    game.party[game.selected_party].target_hp = 0;
    if (game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "no longer legal") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL)
        return pb_fail_test(
            error, error_size,
            "stale role target consumed a turn");
    result.controller_steps += 3;
    result.invalidation_samples++;

    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_INVENTOR,
            pleb_role_technique_for_member(
                PLEB_ROLE_INVENTOR, 2), false))
        return pb_fail_test(
            error, error_size,
            "role item-gate fixture setup failed");
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "needs") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL)
        return pb_fail_test(
            error, error_size,
            "missing role gadget consumed a turn");
    result.controller_steps += 3;
    result.invalidation_samples++;
    result.coverage_mask |= GAME_REPLAY_ROLE_ITEM;

    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_ODDBALL,
            pleb_role_technique_for_member(
                PLEB_ROLE_ODDBALL, 1), false) ||
        game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        !game_validate(&game, NULL, 0u) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.return_mode != GAME_MODE_WORLD ||
        restored.active_member != game.active_member ||
        restored.action_order_cursor != game.action_order_cursor ||
        restored.selected_role_technique[
            PLEB_ROLE_ODDBALL] !=
            pleb_role_technique_for_member(
                PLEB_ROLE_ODDBALL, 0) ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, GAME_SAVE_BYTES) != 0)
        return pb_fail_test(
            error, error_size,
            "transient role menu did not normalize across save");
    result.controller_steps++;
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_ROLE_SAVE;

    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_KID,
            pleb_role_technique_for_member(
                PLEB_ROLE_KID, 0), false))
        return pb_fail_test(
            error, error_size,
            "role Auto fixture setup failed");
    game.party[PLEB_ROLE_KID].pp = 0;
    if (pb_choose_auto_command(&game, PLEB_ROLE_KID) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_KID])->effect !=
            PLEB_ROLE_EFFECT_CURVE_GROUP)
        return pb_fail_test(
            error, error_size,
            "Auto did not choose Pip's useful unlocked family tier");
    result.auto_samples++;
    if (!pb_prepare_role_replay(
            &game, PLEB_ROLE_INVENTOR,
            pleb_role_technique_for_member(
                PLEB_ROLE_INVENTOR, 0), false))
        return pb_fail_test(
            error, error_size,
            "role Auto gadget fixture setup failed");
    game.party[PLEB_ROLE_INVENTOR].pp = 0;
    if (pb_choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_INVENTOR])->effect !=
            PLEB_ROLE_EFFECT_DEBUG_PING)
        return pb_fail_test(
            error, error_size,
            "Auto chose an unavailable role gadget");
    result.auto_samples++;
    if (!pb_inventory_add(
            &game, PLEB_ROLE_INVENTOR,
            pleb_item_index("courtesy_beeper"), 1) ||
        pb_choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_INVENTOR])->effect !=
            PLEB_ROLE_EFFECT_COURTESY_BEEPER)
        return pb_fail_test(
            error, error_size,
            "Auto ignored the repaired role gadget");
    result.auto_samples++;
    result.coverage_mask |= GAME_REPLAY_ROLE_AUTO;

    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (!strstr(
                game_role_tutorial_prompt(index),
                game_role_command_name(index)))
            return pb_fail_test(
                error, error_size,
                "role family tutorial lost its public command label");

    result.hash = pb_replay_hash_step(
        result.hash, PLEB_CONTENT_CRC);
    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.owner_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.target_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.effect_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.techniques);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.families);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.target_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.effect_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.controller_steps);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.invalidation_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.auto_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_ROLE_ALL ||
        result.owner_mask != PLEB_PARTY_MASK ||
        result.target_mask !=
            ((UINT32_C(1) << PLEB_TARGET_ONE_ALLY) |
             (UINT32_C(1) << PLEB_TARGET_ALL_ALLIES) |
             (UINT32_C(1) << PLEB_TARGET_ONE_ENEMY) |
             (UINT32_C(1) << PLEB_TARGET_ENEMY_GROUP) |
             (UINT32_C(1) << PLEB_TARGET_ALL_ENEMIES)) ||
        result.effect_mask !=
            (UINT32_C(1) << PLEB_ROLE_EFFECT_COUNT) -
                UINT32_C(1) ||
        result.techniques != PLEB_ROLE_TECHNIQUE_COUNT ||
        result.families != PLEB_PARTY_COUNT ||
        result.unlock_samples != 36 ||
        result.target_samples != 13 ||
        result.effect_samples != PLEB_ROLE_TECHNIQUE_COUNT ||
        result.controller_steps != 38 ||
        result.invalidation_samples != 3 ||
        result.auto_samples != 3 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_ROLE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "role replay mismatch mask=%08" PRIx32
                " owners=%08" PRIx32 " targets=%08" PRIx32
                " effects=%08" PRIx32
                " techniques=%d families=%d unlocks=%d "
                "target-samples=%d effect-samples=%d controller=%d "
                "invalid=%d auto=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.owner_mask,
                result.target_mask, result.effect_mask,
                result.techniques, result.families,
                result.unlock_samples, result.target_samples,
                result.effect_samples, result.controller_steps,
                result.invalidation_samples, result.auto_samples,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
