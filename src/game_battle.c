#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void select_auto_role_technique(
    game_state *game, int actor_index);

void pb_clear_member_defenses(pleb_party_member *member)
{
    if (!member) return;
    member->physical_shield = 0;
    member->physical_shield_hits = 0;
    member->ability_shield = 0;
    member->ability_shield_rounds = 0;
    member->counter_power = 0;
    member->counter_hits = 0;
    member->reflect_hits = 0;
}

void pb_clear_battle_defenses(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        pb_clear_member_defenses(&game->party[index]);
}

void pb_clear_standard_attack(game_state *game)
{
    if (!game) return;
    game->standard_attack_ticks = 0;
    game->standard_attack_actor = -1;
    game->standard_attack_target = -1;
}

void pb_clear_enemy_attack(game_state *game)
{
    if (!game) return;
    game->enemy_attack_ticks = 0;
    game->enemy_attack_actor = -1;
    game->enemy_attack_target = -1;
    game->enemy_attack_damage = 0;
}

void pb_start_enemy_attack(game_state *game, int actor, int target,
                               int damage)
{
    if (!game) return;
    game->enemy_attack_ticks = PLEB_ENEMY_ATTACK_TICKS;
    game->enemy_attack_actor = actor;
    game->enemy_attack_target = target;
    game->enemy_attack_damage = damage > 0 ? damage : 0;
}

void pb_reset_action_order(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index) {
        game->action_order[index] = -1;
        game->action_scores[index] = -1;
    }
    game->action_order_count = 0;
    game->action_order_cursor = 0;
}

void pb_clear_battle_order(game_state *game)
{
    if (!game) return;
    pb_reset_action_order(game);
    game->run_attempts = 0;
    game->encounter_advantage = PLEB_ADVANTAGE_NORMAL;
    game->auto_battle = false;
    pb_clear_enemy_attack(game);
}

bool pb_enemy_active(const pleb_enemy_state *enemy)
{
    return enemy && enemy->hp > 0 &&
           enemy->condition != PLEB_ENEMY_SURRENDERED &&
           enemy->condition != PLEB_ENEMY_DEFEATED;
}

int pb_first_active_enemy(const game_state *game)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (pb_enemy_active(&game->enemies[index])) return index;
    return -1;
}

int pb_resolved_enemy_count(const game_state *game)
{
    int count = 0;
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (!pb_enemy_active(&game->enemies[index])) count++;
    return count;
}

void pb_update_timing_pattern(game_state *game)
{
    const pleb_enemy_def *definition;
    if (!game || game->target_enemy < 0 ||
        game->target_enemy >= game->enemy_count)
        return;
    definition = pleb_enemy(game->enemies[game->target_enemy].kind);
    if (definition) game->timing_pattern = definition->timing;
}

int game_timing_phase(const game_state *game, int period)
{
    int phase;
    if (!game || period <= 0) return 0;
    phase =
        (int)(game->tick % (uint32_t)period) +
        game->timing_offset_ticks;
    phase %= period;
    if (phase < 0) phase += period;
    return phase;
}

int game_timing_grade(const game_state *game)
{
    int phase;
    int distance;
    int perfect;
    int good;
    if (!game) return 0;
    perfect = game->timing_assist ? 6 : 3;
    good = game->timing_assist ? 15 : 10;
    if (game->timing_pattern == PLEB_TIMING_BOUNCE) {
        phase = game_timing_phase(game, 48);
        if (phase > 24) phase = 48 - phase;
        distance = phase > 12 ? phase - 12 : 12 - phase;
    } else if (game->timing_pattern == PLEB_TIMING_DOUBLE) {
        int first;
        int second;
        phase = game_timing_phase(game, 72);
        first = phase > 18 ? phase - 18 : 18 - phase;
        second = phase > 54 ? phase - 54 : 54 - phase;
        distance = pb_minimum_int(first, second);
    } else {
        phase = game_timing_phase(game, 60);
        distance = phase > 30 ? phase - 30 : 30 - phase;
    }
    if (distance <= perfect) return 2;
    if (distance <= good) return 1;
    return 0;
}

int game_standard_bash_damage(const game_state *game, int party_index,
                              int enemy_index, int timing_grade)
{
    const pleb_party_member *member;
    const pleb_enemy_def *enemy;
    int damage;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        enemy_index < 0 || enemy_index >= game->enemy_count ||
        timing_grade < 0 || timing_grade > 2)
        return 0;
    member = &game->party[party_index];
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return 0;
    damage =
             game_member_stat(game, party_index, PLEB_STAT_OFFENSE) +
             pb_member_attack_bonus(member) + timing_grade * 4 -
             enemy->defense;
    damage += pb_maximum_int(
        0,
        pb_condition_magnitude_for(
            member->condition,
            PLEB_CONDITION_EFFECT_INSPIRE) - 1);
    damage = pb_maximum_int(1, damage);
    if (game->formation[party_index] == PLEB_FORMATION_BACK)
        damage = pb_maximum_int(
            1, damage * GAME_BACK_ROW_NUMERATOR /
                   GAME_BACK_ROW_DENOMINATOR);
    return damage;
}

bash_result pb_resolve_bash(const game_state *game, int party_index,
                                int enemy_index, int timing_grade,
                                uint32_t hit_random,
                                uint32_t variance_random,
                                uint32_t critical_random)
{
    bash_result result = {0};
    const pleb_enemy_def *enemy;
    int varied;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        enemy_index < 0 || enemy_index >= game->enemy_count ||
        timing_grade < 0 || timing_grade > 2)
        return result;
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return result;
    result.base_damage = game_standard_bash_damage(
        game, party_index, enemy_index, timing_grade);
    result.hit_chance = timing_grade == 2 ? 100 :
        pb_clamp_int(game_member_accuracy(game, party_index) +
                  timing_grade * 6 - enemy->evasion, 35, 100);
    result.hit_roll = (int)(hit_random % UINT32_C(100));
    result.hit = result.hit_roll < result.hit_chance;
    if (!result.hit) return result;
    result.variance =
        (int)(variance_random % UINT32_C(5)) - 2;
    varied = pb_maximum_int(1, result.base_damage + result.variance);
    result.critical_chance =
        game_member_critical_chance(game, party_index, timing_grade);
    result.critical_roll =
        (int)(critical_random % UINT32_C(100));
    result.critical =
        result.critical_roll < result.critical_chance;
    result.damage = result.critical ?
        pb_maximum_int(1, varied * 3 / 2) : varied;
    return result;
}

game_event game_standard_attack(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_BASH);
    if (game->mode != GAME_MODE_WORLD || game->transition_ticks > 0 ||
        game->standard_attack_ticks > 0 ||
        game->party[PLEB_ROLE_KID].hp <= 0)
        return GAME_EVENT_NONE;
    game->standard_attack_ticks = GAME_STANDARD_ATTACK_TICKS;
    game->standard_attack_actor = PLEB_ROLE_KID;
    game->standard_attack_target = -1;
    game->active_member = PLEB_ROLE_KID;
    pb_set_message(game, "Pip swings the Bent Bat through a full practice arc.");
    return GAME_EVENT_HIT;
}

int pb_member_reward_xp(const game_state *game, int party_index,
                            int base_xp, int leader_level)
{
    const pleb_party_member *member;
    int64_t percent = 100;
    int64_t reward;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        base_xp < 0 ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)party_index)) == UINT32_C(0))
        return 0;
    member = &game->party[party_index];
    if (member->level >= PLEB_PROGRESSION.max_level) return 0;
    if (member->hp <= 0)
        percent = PLEB_PROGRESSION.unconscious_xp_percent;
    if (member->level + PLEB_PROGRESSION.catch_up_level_gap <=
        leader_level)
        percent =
            percent * PLEB_PROGRESSION.catch_up_xp_percent / 100;
    reward = (int64_t)base_xp * percent / 100;
    return reward > PLEB_MAX_XP ? PLEB_MAX_XP : (int)reward;
}

bool pb_grant_encounter_rewards(
    game_state *game, int base_cash, int base_xp, bool peaceful,
    int *cash_awarded, int *xp_awarded)
{
    bool leveled = false;
    int cash;
    int xp;
    int leader_level;
    int index;
    if (!game || base_cash < 0 || base_xp < 0) return false;
    cash = pb_capped_add(base_cash, game->story_stage * 2, PLEB_MAX_CASH);
    xp = pb_capped_add(base_xp, game->story_stage, PLEB_MAX_XP);
    leader_level = pb_maximum_party_level(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        int member_xp;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member_xp = pb_member_reward_xp(
            game, index, xp, leader_level);
        member->xp = pb_capped_add(
            member->xp, member_xp, PLEB_MAX_XP);
        if (member->hp <= 0) member->hp = 1;
        if (member->target_hp <= 0) member->target_hp = 1;
        if (peaceful && member->bond < 10) member->bond++;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
        if (pb_level_member(member, index)) leveled = true;
        pb_refresh_member_psi(game, index);
    }
    if (game->auto_deposit) {
        int deposited = pb_minimum_int(
            cash, PLEB_MAX_CASH - game->bank_balance);
        game->bank_balance += deposited;
        game->cash = pb_capped_add(
            game->cash, cash - deposited, PLEB_MAX_CASH);
    } else {
        game->cash = pb_capped_add(game->cash, cash, PLEB_MAX_CASH);
    }
    if ((game->event_serial & UINT32_C(1)) == 0u) {
        int recipient = pb_inventory_recipient(
            game, game->active_member, 0, 1);
        if (recipient >= 0)
            (void)pb_inventory_add(game, recipient, 0, 1);
    }
    if (cash_awarded) *cash_awarded = cash;
    if (xp_awarded) *xp_awarded = xp;
    return leveled;
}

game_event pb_complete_instant_field_encounter(
    game_state *game, const field_encounter_plan *plan)
{
    bool leveled;
    int cash;
    int xp;
    if (!game || !plan || game->mode != GAME_MODE_WORLD ||
        !plan->instant_victory || plan->actor_mask == UINT32_C(0))
        return GAME_EVENT_NONE;
    leveled = pb_grant_encounter_rewards(
        game, plan->cash_reward, plan->xp_reward, false, &cash, &xp);
    pb_clear_field_encounter(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_VICTORY;
    game->flash_ticks = game->reduced_motion ? 0 : 7;
    /* The instant-win card is the only report of the reward, so reduced
     * motion keeps its dwell and drops the burst behind it instead. */
    game->transition_ticks = 5;
    game->event_serial++;
    /* Ordinary play reads a plain result line; the progression arithmetic
     * stays available for the debug overlay instead of being deleted. */
    if (leveled)
        (void)snprintf(
            game->message, sizeof game->message,
            "The way clears. LEVEL UP! %d XP and $%d.", xp, cash);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "The way clears. %d XP and $%d.", xp, cash);
    if (leveled)
        (void)snprintf(
            game->message_detail, sizeof game->message_detail,
            "INSTANT WIN! LEVEL UP; base %d XP, $%d. Down %d%%; %d-level catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_level_gap,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else
        (void)snprintf(
            game->message_detail, sizeof game->message_detail,
            "INSTANT WIN! Base %d XP, $%d. Down %d%%; %d-level catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_level_gap,
            PLEB_PROGRESSION.catch_up_xp_percent);
    return GAME_EVENT_INSTANT_VICTORY;
}

game_event pb_complete_battle(game_state *game)
{
    const pleb_group_def *group = pleb_group(game->encounter_group);
    bool peaceful = true;
    bool leveled;
    int bond_recipients = 0;
    int index;
    int cash;
    int xp;
    if (!group || game->encounter_cash_reward < 0 ||
        game->encounter_xp_reward < 0)
        return GAME_EVENT_NONE;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].condition != PLEB_ENEMY_SURRENDERED)
            peaceful = false;
    if (peaceful)
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].bond < 10)
                bond_recipients++;
    leveled = pb_grant_encounter_rewards(
        game, game->encounter_cash_reward, game->encounter_xp_reward,
        peaceful, &cash, &xp);
    pb_apply_script_completion(game);
    game->mode = game->campaign_complete ? GAME_MODE_COMPLETE : GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->target_enemy = 0;
    game->encounter_group = -1;
    pb_clear_field_encounter(game);
    game->transition_ticks = 0;
    pb_clear_battle_order(game);
    pb_clear_battle_defenses(game);
    pb_clear_battle_log(game);
    pb_clear_standard_attack(game);
    game->last_battle_outcome = peaceful ?
        PLEB_BATTLE_OUTCOME_SURRENDER : PLEB_BATTLE_OUTCOME_VICTORY;
    game->event_serial++;
    (void)pb_advance_item_transformations(game, false);
    if (peaceful)
        (void)snprintf(
            game->message, sizeof game->message,
            "BACK DOWN: base %d XP, $%d; +1 Bond for %d below cap 10. "
            "Down %d%%; catch-up %d%%.",
            xp, cash, bond_recipients,
            PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else if (leveled)
        (void)snprintf(
            game->message, sizeof game->message,
            "VICTORY! LEVEL UP; base %d XP, $%d. Down %d%%; catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "VICTORY: base %d XP, $%d. Down %d%%; catch-up %d%%.",
                       xp, cash,
                       PLEB_PROGRESSION.unconscious_xp_percent,
                       PLEB_PROGRESSION.catch_up_xp_percent);
    if (game->campaign_program >= 0) {
        game_event event = pb_continue_campaign(game);
        return event == GAME_EVENT_NONE ? GAME_EVENT_VICTORY : event;
    }
    return GAME_EVENT_VICTORY;
}

static void guest_phase(game_state *game)
{
    int target;
    pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    if (!game->guest.active || game->guest.hp <= 0) return;
    target = pb_first_active_enemy(game);
    if (target < 0) return;
    enemy = &game->enemies[target];
    definition = pleb_enemy(enemy->kind);
    if (!definition) return;
    if ((game->guest.assists & UINT32_C(1)) == 0u) {
        enemy->mood = pb_maximum_int(
            definition->surrender_threshold + 1, enemy->mood - 7);
    } else {
        enemy->hp = pb_maximum_int(1, enemy->hp - 5);
    }
    game->guest.assists++;
}

int pb_action_token_speed(const game_state *game, int token)
{
    if (token >= 0 && token < PLEB_PARTY_COUNT)
        return game_member_speed(game, token);
    if (token >= PLEB_PARTY_COUNT && token < PLEB_ACTION_SLOTS) {
        int enemy_index = token - PLEB_PARTY_COUNT;
        const pleb_enemy_def *definition =
            enemy_index < game->enemy_count ?
            pleb_enemy(game->enemies[enemy_index].kind) : NULL;
        return definition ? definition->speed + game->story_stage / 2 : 0;
    }
    return 0;
}

static int action_token_priority(const game_state *game, int token)
{
    int priority = 0;
    bool party_token;
    if (!game || token < 0 || token >= PLEB_ACTION_SLOTS) return 0;
    party_token = token < PLEB_PARTY_COUNT;
    if (game->battle_round == 1) {
        if (game->encounter_advantage == PLEB_ADVANTAGE_PARTY)
            priority += party_token ? 2 : 0;
        else if (game->encounter_advantage == PLEB_ADVANTAGE_ENEMY)
            priority += party_token ? 0 : 2;
    }
    if (party_token) {
        const pleb_party_member *member = &game->party[token];
        if (pb_condition_has_effect(
                member->condition, PLEB_CONDITION_EFFECT_INSPIRE))
            priority++;
        else if (pb_condition_has_effect(
                     member->condition,
                     PLEB_CONDITION_EFFECT_FIELD_CONTROL))
            priority--;
        else if (pb_condition_has_effect(
                     member->condition, PLEB_CONDITION_EFFECT_STUN))
            priority -= 2;
    } else {
        int enemy_index = token - PLEB_PARTY_COUNT;
        if (enemy_index < game->enemy_count &&
            game->enemies[enemy_index].condition == PLEB_ENEMY_ASLEEP)
            priority--;
    }
    return priority;
}

int pb_action_score_with_variance(const game_state *game, int token,
                                      int variance)
{
    int priority = action_token_priority(game, token);
    return (priority + GAME_ACTION_SCORE_BASE_PRIORITY) *
               GAME_ACTION_PRIORITY_SCALE +
           pb_action_token_speed(game, token) * GAME_ACTION_SPEED_SCALE +
           variance;
}

static int roll_action_score(game_state *game, int token)
{
    int variance =
        (int)(pb_next_random(game) %
              (uint32_t)(GAME_ACTION_VARIANCE * 2 + 1)) -
        GAME_ACTION_VARIANCE;
    return pb_action_score_with_variance(game, token, variance);
}

void pb_build_action_order(game_state *game)
{
    int token;
    int count = 0;
    pb_reset_action_order(game);
    for (token = 0; token < PLEB_PARTY_COUNT; ++token)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)token)) != 0u &&
            game->party[token].hp > 0) {
            game->action_order[count++] = token;
            game->action_scores[count - 1] =
                roll_action_score(game, token);
        }
    for (token = 0; token < game->enemy_count; ++token)
        if (pb_enemy_active(&game->enemies[token])) {
            game->action_order[count++] = PLEB_PARTY_COUNT + token;
            game->action_scores[count - 1] =
                roll_action_score(game, PLEB_PARTY_COUNT + token);
        }
    for (token = 1; token < count; ++token) {
        int candidate = game->action_order[token];
        int candidate_score = game->action_scores[token];
        int position = token;
        while (position > 0) {
            int previous = game->action_order[position - 1];
            int previous_score = game->action_scores[position - 1];
            if (previous_score > candidate_score ||
                (previous_score == candidate_score && previous < candidate))
                break;
            game->action_order[position] = previous;
            game->action_scores[position] = previous_score;
            position--;
        }
        game->action_order[position] = candidate;
        game->action_scores[position] = candidate_score;
    }
    game->action_order_count = count;
    game->action_order_cursor = 0;
}

void pb_migrate_action_scores(game_state *game)
{
    int index;
    if (!game) return;
    game->encounter_advantage = PLEB_ADVANTAGE_NORMAL;
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        game->action_scores[index] =
            index < game->action_order_count ? 10000 - index : -1;
}

void pb_migrate_action_order(game_state *game)
{
    int index;
    if (!game) return;
    pb_clear_battle_order(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_NONE;
    if (game->mode != GAME_MODE_ENCOUNTER) return;
    if (game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)game->active_member)) == 0u ||
        game->party[game->active_member].hp <= 0)
        game->active_member = pb_first_conscious(game);
    if (game->active_member >= 0)
        game->action_order[game->action_order_count++] =
            game->active_member;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (index != game->active_member &&
            (game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            game->action_order[game->action_order_count++] = index;
    for (index = 0; index < game->enemy_count; ++index)
        if (pb_enemy_active(&game->enemies[index]))
            game->action_order[game->action_order_count++] =
                PLEB_PARTY_COUNT + index;
    game->action_order_cursor =
        game->action_order_count > 0 ? 1 : 0;
    pb_migrate_action_scores(game);
}

void pb_finish_battle_round(game_state *game)
{
    bool shield_expired = false;
    int party_index;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return;
    guest_phase(game);
    for (party_index = 0; party_index < PLEB_PARTY_COUNT; ++party_index) {
        pleb_party_member *member = &game->party[party_index];
        const pleb_condition_def *condition =
            pleb_condition_definition(member->condition);
        member->guarding = false;
        if (member->ability_shield_rounds > 0) {
            member->ability_shield_rounds--;
            if (member->ability_shield_rounds == 0) {
                member->ability_shield = 0;
                shield_expired = true;
            }
        }
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)party_index)) != UINT32_C(0) &&
            condition &&
            (condition->ticks & PLEB_CONDITION_TICK_ROUND) !=
                UINT32_C(0) &&
            (condition->effect ==
                 PLEB_CONDITION_EFFECT_DAMAGE_OVER_TIME ||
             condition->effect == PLEB_CONDITION_EFFECT_CHILL))
            member->target_hp =
                pb_maximum_int(
                    0, member->target_hp - condition->magnitude);
    }
    if (!pb_party_conscious(game)) {
        pb_recover_party(game);
        return;
    }
    game->battle_round++;
    (void)pb_call_group_reinforcement(game);
    game->flash_ticks = game->reduced_motion ? 0 : 5;
    if (shield_expired) {
        pb_set_message(game, "ROUND END: an ABILITY SHIELD expires by duration.");
        pb_push_battle_log(game);
    }
    pb_build_action_order(game);
}

void pb_advance_action_order(game_state *game)
{
    int guard = 0;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return;
    while (game->mode == GAME_MODE_ENCOUNTER &&
           guard++ < PLEB_ACTION_SLOTS * 3) {
        int token;
        if (game->action_order_cursor >= game->action_order_count) {
            pb_finish_battle_round(game);
            if (game->mode != GAME_MODE_ENCOUNTER) return;
        }
        if (game->action_order_cursor >= game->action_order_count) {
            pb_recover_party(game);
            return;
        }
        token = game->action_order[game->action_order_cursor++];
        if (token >= 0 && token < PLEB_PARTY_COUNT) {
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)token)) != 0u &&
                game->party[token].hp > 0) {
                if (pb_condition_has_effect(
                        game->party[token].condition,
                        PLEB_CONDITION_EFFECT_STUN)) {
                    game->party[token].condition = PLEB_CONDITION_NONE;
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s is STUNNED, misses one turn, then recovers.",
                        game_custom_party_name(game, token));
                    pb_push_battle_log(game);
                    continue;
                }
                game->active_member = token;
                if ((game->joined_mask &
                     (UINT32_C(1) <<
                      (unsigned int)game->selected_party)) == 0u ||
                    game->party[game->selected_party].hp <= 0)
                    game->selected_party = token;
                return;
            }
        } else if (token >= PLEB_PARTY_COUNT &&
                   token < PLEB_ACTION_SLOTS) {
            pb_enemy_action(game, token - PLEB_PARTY_COUNT);
        }
    }
    if (game->mode == GAME_MODE_ENCOUNTER)
        pb_recover_party(game);
}

game_event pb_begin_composite_group(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage, const int *enemy_kinds,
    int enemy_count, int cash_reward, int xp_reward)
{
    const pleb_group_def *group = pleb_group(group_index);
    int index;
    if (!game || !group || !enemy_kinds ||
        enemy_count < 1 || enemy_count > PLEB_ENEMY_SLOTS ||
        cash_reward < 0 || cash_reward > PLEB_MAX_CASH ||
        xp_reward < 0 || xp_reward > PLEB_MAX_XP ||
        pb_mode_is_battle(game->mode) ||
        !pb_party_conscious(game) ||
        advantage < PLEB_ADVANTAGE_NORMAL ||
        advantage >= PLEB_ADVANTAGE_COUNT)
        return GAME_EVENT_NONE;
    pb_clear_field_encounter(game);
    game->enemy_count = enemy_count;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &game->enemies[index];
        (void)memset(enemy, 0, sizeof *enemy);
        if (index < enemy_count) {
            const pleb_enemy_def *definition = pleb_enemy(enemy_kinds[index]);
            int scale = game->story_stage * 2;
            if (!definition) return GAME_EVENT_NONE;
            enemy->kind = enemy_kinds[index];
            enemy->max_hp = pb_difficulty_enemy_hp(
                game, definition->max_hp + scale);
            enemy->hp = enemy->max_hp;
            enemy->mood = pb_minimum_int(PLEB_MAX_MOOD,
                                      definition->mood + game->story_stage);
            enemy->condition = PLEB_ENEMY_NORMAL;
        }
    }
    game->encounter_group = group_index;
    game->encounter_cash_reward = cash_reward;
    game->encounter_xp_reward = xp_reward;
    game->scripted_battle_object = scripted_object;
    game->target_enemy = pb_first_active_enemy(game);
    game->battle_round = 1;
    game->timing_grade = 0;
    game->active_member = pb_first_conscious(game);
    pb_dismount_party(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_psi_def *selected =
            pleb_psi(game->selected_psi[index]);
        if (!selected ||
            !pb_psi_allows_context(selected, PLEB_POWER_BATTLE))
            game->selected_psi[index] =
                pb_first_learned_power_for_context(
                    game, index, PLEB_POWER_BATTLE);
    }
    game->mode = GAME_MODE_ENCOUNTER;
    pb_clear_battle_order(game);
    pb_clear_battle_defenses(game);
    pb_clear_battle_log(game);
    game->encounter_advantage = advantage;
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_NONE;
    pb_clear_standard_attack(game);
    game->return_mode = GAME_MODE_WORLD;
    /* The advantage card is the only place the player learns why the
     * battle opened favoured or ambushed; reduced motion holds it for the
     * same readable dwell and drops the sweep instead. */
    game->transition_ticks = 12;
    game->flash_ticks = game->reduced_motion ? 0 : 6;
    pb_update_timing_pattern(game);
    if (advantage == PLEB_ADVANTAGE_PARTY)
        (void)snprintf(
            game->message, sizeof game->message,
            "PARTY OPENING! %s is caught reorganizing its complaint.",
            pleb_enemy(game->enemies[0].kind)->name);
    else if (advantage == PLEB_ADVANTAGE_ENEMY)
        (void)snprintf(
            game->message, sizeof game->message,
            "ENEMY AMBUSH! %s arrives ready to complain.",
            pleb_enemy(game->enemies[0].kind)->name);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "%s arrives with %d unresolved complaint%s.",
                       pleb_enemy(game->enemies[0].kind)->name,
                       game->enemy_count,
                       game->enemy_count == 1 ? "" : "s");
    pb_push_battle_log(game);
    pb_build_action_order(game);
    pb_advance_action_order(game);
    return GAME_EVENT_ENCOUNTER;
}

game_event game_begin_group_with_advantage(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage)
{
    const pleb_group_def *group = pleb_group(group_index);
    if (!group) return GAME_EVENT_NONE;
    return pb_begin_composite_group(
        game, group_index, scripted_object, advantage,
        group->enemies, group->enemy_count, group->cash, group->xp);
}

game_event game_begin_group(game_state *game, int group_index,
                            int scripted_object)
{
    return game_begin_group_with_advantage(
        game, group_index, scripted_object, PLEB_ADVANTAGE_NORMAL);
}

game_event game_begin_encounter(game_state *game)
{
    const pleb_area_def *area;
    int slot;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    area = pleb_area(game->area);
    if (!area || area->encounter_group_count <= 0) {
        pb_set_message(game, "Nothing here is currently picking a fight.");
        return GAME_EVENT_ERROR;
    }
    slot = (int)(pb_next_random(game) % (uint32_t)area->encounter_group_count);
    return game_begin_group(game, area->encounter_groups[slot], -1);
}

bool pb_begin_actor_turn(game_state *game, int actor_index)
{
    pleb_party_member *actor = &game->party[actor_index];
    const pleb_condition_def *condition =
        pleb_condition_definition(actor->condition);
    uint32_t roll;
    if (!condition ||
        condition->effect == PLEB_CONDITION_EFFECT_NONE ||
        condition->effect == PLEB_CONDITION_EFFECT_INSPIRE)
        return true;
    roll = pb_next_random(game);
    if (condition->effect == PLEB_CONDITION_EFFECT_HESITATE &&
        roll % (uint32_t)condition->period == UINT32_C(0)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is %s and loses the thread.",
            game_custom_party_name(game, actor_index), condition->name);
        pb_push_battle_log(game);
        pb_advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_STRANGE &&
        roll % (uint32_t)condition->period == UINT32_C(0)) {
        actor->target_hp =
            pb_maximum_int(
                0, actor->target_hp - condition->magnitude);
        actor->condition = PLEB_CONDITION_NONE;
        (void)snprintf(game->message, sizeof game->message,
                       "%s argues with an imaginary mailbox.",
                       game_custom_party_name(game, actor_index));
        pb_push_battle_log(game);
        pb_advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_SLEEP) {
        if (roll % (uint32_t)condition->period == UINT32_C(0)) {
            actor->condition = PLEB_CONDITION_NONE;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s wakes from DROWSY and can act.",
                game_custom_party_name(game, actor_index));
            pb_push_battle_log(game);
            return true;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is DROWSY and sleeps through the turn.",
            game_custom_party_name(game, actor_index));
        pb_push_battle_log(game);
        pb_advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_CONTROL) {
        int target_index = pb_conscious_target_by_roll(game, roll);
        int index;
        int damage;
        if (target_index == actor_index)
            for (index = 0; index < PLEB_PARTY_COUNT; ++index)
                if (index != actor_index &&
                    (game->joined_mask &
                     (UINT32_C(1) << (unsigned int)index)) != 0u &&
                    game->party[index].hp > 0) {
                    target_index = index;
                    break;
                }
        if (target_index < 0) target_index = actor_index;
        damage =
            condition->magnitude +
            game_member_stat(
                game, actor_index, PLEB_STAT_OFFENSE) / 4 -
            game_member_defense(game, target_index) / 8;
        damage = pb_maximum_int(1, damage);
        game->party[target_index].target_hp =
            pb_maximum_int(
                0,
                game->party[target_index].target_hp - damage);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is REROUTED into %s for %d rolling HP.",
            game_custom_party_name(game, actor_index),
            game_custom_party_name(game, target_index), damage);
        pb_push_battle_log(game);
        pb_advance_action_order(game);
        return false;
    }
    return true;
}

int pb_next_battle_recovery(
    const game_state *game, int owner, int start)
{
    int offset;
    for (offset = 0; offset < PLEB_INVENTORY_COUNT; ++offset) {
        int candidate = (start + offset) % PLEB_INVENTORY_COUNT;
        const pleb_item_def *definition = pleb_item(candidate);
        if (definition &&
            definition->family == PLEB_ITEM_FAMILY_RECOVERY &&
            pb_item_has_policy(definition, PLEB_ITEM_BATTLE_USE) &&
            game_inventory_quantity(game, owner, candidate) > 0)
            return candidate;
    }
    return -1;
}

void pb_maybe_surrender(game_state *game, int target)
{
    pleb_enemy_state *enemy = &game->enemies[target];
    const pleb_enemy_def *definition = pleb_enemy(enemy->kind);
    if (definition && enemy->mood <= definition->surrender_threshold) {
        enemy->mood = pb_maximum_int(0, enemy->mood);
        enemy->condition = PLEB_ENEMY_SURRENDERED;
    }
}

int game_escape_chance(const game_state *game)
{
    const pleb_group_def *group;
    int party_speed_total = 0;
    int enemy_speed_total = 0;
    int party_count = 0;
    int enemy_count = 0;
    int index;
    int chance;
    if (!game || !pb_mode_is_battle(game->mode)) return 0;
    group = pleb_group(game->encounter_group);
    if (!group || group->boss || game->scripted_battle_object >= 0) return 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0) {
            party_speed_total += game_member_speed(game, index);
            party_count++;
        }
    for (index = 0; index < game->enemy_count; ++index)
        if (pb_enemy_active(&game->enemies[index])) {
            const pleb_enemy_def *definition =
                pleb_enemy(game->enemies[index].kind);
            if (definition) {
                enemy_speed_total +=
                    definition->speed + game->story_stage / 2;
                enemy_count++;
            }
        }
    if (party_count == 0 || enemy_count == 0) return 0;
    chance = 30 +
             (party_speed_total / party_count -
              enemy_speed_total / enemy_count) * 4 +
             game->run_attempts * 15;
    if (game->encounter_advantage == PLEB_ADVANTAGE_PARTY)
        chance += 20;
    else if (game->encounter_advantage == PLEB_ADVANTAGE_ENEMY)
        chance -= 20;
    return pb_clamp_int(chance, 5, 100);
}

game_event pb_escape_battle(game_state *game)
{
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->target_enemy = 0;
    game->encounter_group = -1;
    game->scripted_battle_object = -1;
    pb_clear_field_encounter(game);
    game->transition_ticks = 0;
    pb_clear_battle_order(game);
    pb_clear_battle_defenses(game);
    pb_clear_battle_log(game);
    pb_clear_standard_attack(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_ESCAPE;
    pb_set_message(game, "The party escapes with its dignity and dollars intact.");
    return GAME_EVENT_CANCEL;
}

static bool member_needs_defense(const pleb_party_member *member,
                                 pleb_psi_effect effect)
{
    if (!member || member->hp <= 0) return false;
    if (effect == PLEB_PSI_PHYSICAL_SHIELD)
        return member->physical_shield_hits == 0;
    if (effect == PLEB_PSI_ABILITY_SHIELD)
        return member->ability_shield_rounds == 0;
    if (effect == PLEB_PSI_COUNTER)
        return member->counter_hits == 0;
    if (effect == PLEB_PSI_REFLECT)
        return member->reflect_hits == 0;
    return false;
}

static bool active_enemy_uses(const game_state *game,
                              pleb_attack_kind kind)
{
    int index;
    if (!game) return false;
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_def *definition =
            pleb_enemy(game->enemies[index].kind);
        if (definition && pb_enemy_active(&game->enemies[index]) &&
            definition->attack_kind == kind)
            return true;
    }
    return false;
}

static int auto_defense_target(const game_state *game,
                               pleb_psi_effect effect)
{
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->formation[index] == PLEB_FORMATION_FRONT &&
            member_needs_defense(&game->party[index], effect))
            return index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            member_needs_defense(&game->party[index], effect))
            return index;
    return -1;
}

static bool auto_psi_is_useful(const game_state *game,
                               const pleb_psi_def *power, int ally)
{
    int index;
    if (!game || !power) return false;
    if (power->effect == PLEB_PSI_HEAL)
        return ally >= 0 &&
               game->party[ally].target_hp < game->party[ally].max_hp;
    if (power->effect == PLEB_PSI_CURE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                pb_condition_is_curable(
                    game->party[index].condition))
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_INSPIRE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                game->party[index].condition != PLEB_CONDITION_INSPIRED)
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_RESTORE_PP) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                game->party[index].pp < game->party[index].max_pp)
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_REVIVE)
        return pb_first_unconscious(game) >= 0;
    if (power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
        power->effect == PLEB_PSI_ABILITY_SHIELD ||
        power->effect == PLEB_PSI_COUNTER ||
        power->effect == PLEB_PSI_REFLECT) {
        pleb_attack_kind needed_kind =
            power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
            power->effect == PLEB_PSI_COUNTER ?
            PLEB_ATTACK_PHYSICAL : PLEB_ATTACK_ABILITY;
        if (!active_enemy_uses(game, needed_kind)) return false;
        if (power->target == PLEB_TARGET_SELF ||
            power->target == PLEB_TARGET_ONE_ALLY)
            return ally >= 0 &&
                   member_needs_defense(&game->party[ally],
                                        power->effect);
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                member_needs_defense(&game->party[index],
                                     power->effect))
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_DAMAGE ||
        power->effect == PLEB_PSI_MOOD ||
        power->effect == PLEB_PSI_SLEEP) {
        int selected_kind =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            game->enemies[game->target_enemy].kind : -1;
        for (index = 0; index < game->enemy_count; ++index) {
            if (!pb_enemy_active(&game->enemies[index]) ||
                (power->target == PLEB_TARGET_ONE_ENEMY &&
                 index != game->target_enemy) ||
                (power->target == PLEB_TARGET_ENEMY_GROUP &&
                 game->enemies[index].kind != selected_kind) ||
                pb_enemy_immune_to_psi(game, index, power) ||
                ((power->effect == PLEB_PSI_MOOD ||
                  power->effect == PLEB_PSI_SLEEP) &&
                 pb_psi_accuracy_against(game, power, index, 0) == 0) ||
                (power->effect == PLEB_PSI_SLEEP &&
                 game->enemies[index].condition == PLEB_ENEMY_ASLEEP))
                continue;
            return power->target != PLEB_TARGET_NONE;
        }
    }
    return false;
}

int pb_auto_surrender_target(const game_state *game, int actor_index)
{
    int calm;
    int index;
    if (!game || actor_index < 0 || actor_index >= PLEB_PARTY_COUNT)
        return -1;
    calm = 12 + game->party[actor_index].bond;
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_def *definition =
            pleb_enemy(game->enemies[index].kind);
        if (definition && pb_enemy_active(&game->enemies[index]) &&
            game->enemies[index].mood <=
                definition->surrender_threshold + calm)
            return index;
    }
    return -1;
}

static bool auto_role_technique_useful(
    const game_state *game,
    const pleb_role_technique_def *technique)
{
    int index;
    if (!game || !technique) return false;
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_MERCY) {
        const pleb_enemy_state *enemy =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            &game->enemies[game->target_enemy] : NULL;
        return enemy && pb_enemy_active(enemy) &&
               enemy->hp * 3 <= enemy->max_hp &&
               enemy->mood > 0;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                (game->party[index].hp <= 0 ||
                 game->party[index].target_hp * 2 <
                     game->party[index].max_hp))
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].target_hp <
                    game->party[index].max_hp)
                return true;
        return true;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER_LINE) {
        if (!active_enemy_uses(game, PLEB_ATTACK_PHYSICAL))
            return false;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].physical_shield_hits == 0)
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_INSPIRE) {
        int candidates = 0;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].condition == PLEB_CONDITION_NONE)
                candidates++;
        return candidates >= 2;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_SLEEP) {
        for (index = 0; index < game->enemy_count; ++index)
            if (pb_role_enemy_in_scope(game, technique, index) &&
                game->enemies[index].condition != PLEB_ENEMY_ASLEEP)
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COURTESY_BEEPER) {
        if (!active_enemy_uses(game, PLEB_ATTACK_ABILITY))
            return false;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].ability_shield_rounds == 0)
                return true;
        return false;
    }
    return true;
}

static void select_auto_role_technique(
    game_state *game, int actor_index)
{
    int ordinal;
    int fallback;
    if (!game || actor_index < 0 ||
        actor_index >= PLEB_PARTY_COUNT)
        return;
    fallback = pleb_role_technique_for_member(actor_index, 0);
    for (ordinal = PLEB_ROLE_TECHNIQUES_PER_MEMBER - 1;
         ordinal >= 0; --ordinal) {
        int index =
            pleb_role_technique_for_member(actor_index, ordinal);
        const pleb_role_technique_def *technique =
            pleb_role_technique(index);
        if (!technique ||
            !game_role_technique_usable(game, index))
            continue;
        if (fallback < 0) fallback = index;
        game->selected_role_technique[actor_index] = index;
        pb_select_default_role_target(game, technique);
        if (pb_role_target_is_legal(game, technique) &&
            auto_role_technique_useful(game, technique))
            return;
    }
    if (fallback >= 0) {
        game->selected_role_technique[actor_index] = fallback;
        pb_select_default_role_target(
            game, pleb_role_technique(fallback));
    }
}

pleb_command pb_choose_auto_command(game_state *game, int actor_index)
{
    pleb_party_member *actor = &game->party[actor_index];
    int ally = pb_lowest_target_hp(game);
    int surrender_target;
    int index;
    bool urgent_heal =
        ally >= 0 &&
        (game_member_vital_state(game, ally) == PLEB_VITAL_MORTAL ||
         game->party[ally].target_hp * 4 <
             game->party[ally].max_hp);
    if (urgent_heal) {
        for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
            const pleb_item_def *item = pleb_item(index);
            if (item && item->kind == PLEB_ITEM_CONSUMABLE &&
                item->heal_hp > 0 &&
                game_inventory_quantity(game, actor_index, index) > 0) {
                game->selected_party = ally;
                game->selected_item = index;
                return PLEB_COMMAND_ITEM;
            }
        }
    }
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = pleb_psi(index);
        if (!power || power->owner != actor_index ||
            !pb_psi_allows_context(power, PLEB_POWER_BATTLE) ||
            power->effect != PLEB_PSI_HEAL ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            !pb_member_can_pay_power(actor, power) ||
            (!urgent_heal &&
             actor->pp - power->cost < GAME_AUTO_PP_RESERVE) ||
            !auto_psi_is_useful(game, power, ally))
            continue;
        game->selected_party = ally;
        game->selected_psi[actor_index] = index;
        return PLEB_COMMAND_PSI;
    }
    surrender_target = pb_auto_surrender_target(game, actor_index);
    if (surrender_target >= 0) {
        game->target_enemy = surrender_target;
        return PLEB_COMMAND_TALK;
    }
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = pleb_psi(index);
        int power_ally;
        if (!power || power->owner != actor_index ||
            !pb_psi_allows_context(power, PLEB_POWER_BATTLE) ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            !pb_member_can_pay_power(actor, power) ||
            actor->pp - power->cost < GAME_AUTO_PP_RESERVE)
            continue;
        power_ally =
            power->effect == PLEB_PSI_REVIVE ?
            pb_first_unconscious(game) :
            power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
            power->effect == PLEB_PSI_ABILITY_SHIELD ||
            power->effect == PLEB_PSI_COUNTER ||
            power->effect == PLEB_PSI_REFLECT ?
            auto_defense_target(game, power->effect) : ally;
        if (!auto_psi_is_useful(game, power, power_ally))
            continue;
        if (pb_psi_effect_targets_allies(power->effect) &&
            power_ally >= 0)
            game->selected_party = power_ally;
        game->selected_psi[actor_index] = index;
        return PLEB_COMMAND_PSI;
    }
    select_auto_role_technique(game, actor_index);
    return PLEB_COMMAND_ROLE;
}

game_event pb_battle_command(game_state *game, pleb_command command,
                                 bool automatic)
{
    pleb_party_member *actor;
    pleb_enemy_state *target;
    const pleb_enemy_def *enemy_definition;
    int actor_index;
    int grade;
    bool manual_role;
    game_event event = GAME_EVENT_CONFIRM;
    if (!game || command < PLEB_COMMAND_BASH ||
        command >= PLEB_COMMAND_COUNT ||
        game->mode != GAME_MODE_ENCOUNTER)
        return GAME_EVENT_NONE;
    manual_role = !automatic && command == PLEB_COMMAND_ROLE;
    if (command == PLEB_COMMAND_AUTO && game->auto_battle) {
        game->auto_battle = false;
        pb_set_message(game, "AUTO interrupted. Manual commands restored.");
        return GAME_EVENT_CANCEL;
    }
    if (!automatic && command != PLEB_COMMAND_AUTO &&
        game->auto_battle)
        game->auto_battle = false;
    if (game->transition_ticks > 0 || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    if (game->target_enemy < 0 || game->target_enemy >= game->enemy_count ||
        !pb_enemy_active(&game->enemies[game->target_enemy]))
        game->target_enemy = pb_first_active_enemy(game);
    if (game->target_enemy < 0) return pb_complete_battle(game);
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    target = &game->enemies[game->target_enemy];
    enemy_definition = pleb_enemy(target->kind);
    if (!enemy_definition || actor->hp <= 0) {
        pb_advance_action_order(game);
        return GAME_EVENT_NONE;
    }
    if (command == PLEB_COMMAND_AUTO) {
        game->auto_battle = true;
        command = pb_choose_auto_command(game, game->active_member);
    }
    if (command == PLEB_COMMAND_RUN && game_escape_chance(game) <= 0) {
        pb_set_message(game, "This encounter blocks the escape route.");
        return GAME_EVENT_ERROR;
    }
    if (command == PLEB_COMMAND_ROLE) {
        int technique_index =
            game->selected_role_technique[actor_index];
        const pleb_role_technique_def *technique =
            pleb_role_technique(technique_index);
        if (!technique || technique->owner != actor_index) {
            technique_index =
                pleb_role_technique_for_member(actor_index, 0);
            game->selected_role_technique[actor_index] =
                technique_index;
            technique = pleb_role_technique(technique_index);
        }
        if (!technique ||
            !game_role_technique_unlocked(game, technique_index)) {
            pb_set_message(
                game,
                "That role technique is still locked; no turn spent.");
            return GAME_EVENT_ERROR;
        }
        if (!game_role_technique_usable(game, technique_index)) {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s needs %s in %s's inventory; no turn spent.",
                technique->name,
                pleb_item(technique->required_item)->name,
                game_custom_party_name(game, actor_index));
            return GAME_EVENT_ERROR;
        }
        if (!pb_role_target_is_legal(game, technique))
            pb_select_default_role_target(game, technique);
        if (!pb_role_target_is_legal(game, technique)) {
            pb_set_message(
                game,
                "That role target is no longer legal; no turn spent.");
            return GAME_EVENT_ERROR;
        }
    }
    if (!pb_begin_actor_turn(game, actor_index)) return GAME_EVENT_STATUS;
    grade = game_timing_grade(game);
    if (pb_condition_has_effect(
            actor->condition, PLEB_CONDITION_EFFECT_FIELD_CONTROL) &&
        grade > 0)
        grade--;
    game->timing_grade = grade;
    if (command == PLEB_COMMAND_PSI) {
        const pleb_psi_def *power = pleb_psi(game->selected_psi[actor_index]);
        psi_application_result result;
        if (!power || power->owner != actor_index ||
            !pb_psi_allows_context(power, PLEB_POWER_BATTLE) ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)game->selected_psi[actor_index])) == 0u ||
            !pb_member_can_pay_power(actor, power)) {
            pb_set_message(game, "That PSI is unavailable or needs more PP.");
            return GAME_EVENT_ERROR;
        }
        if (power->consume == PLEB_POWER_CONSUME_ON_CAST)
            pb_pay_power_cost(actor, power);
        result = pb_apply_psi_detailed(
            game, power, game->selected_party,
            game->target_enemy, grade);
        if (power->consume == PLEB_POWER_CONSUME_ON_EFFECT &&
            result.affected > 0)
            pb_pay_power_cost(actor, power);
        pb_set_psi_result_message(
            game, power, actor_index, &result);
        event = GAME_EVENT_PSI;
    } else if (command == PLEB_COMMAND_ITEM) {
        int start = game->selected_item;
        int offset;
        for (offset = 0; offset < PLEB_INVENTORY_COUNT; ++offset) {
            int candidate = (start + offset) % PLEB_INVENTORY_COUNT;
            const pleb_item_def *item = pleb_item(candidate);
            if (item &&
                pb_item_has_policy(item, PLEB_ITEM_BATTLE_USE) &&
                game_inventory_quantity(
                    game, actor_index, candidate) > 0) {
                game->selected_item = candidate;
                return pb_use_inventory_item(game, true);
            }
        }
        pb_set_message(game, "No policy-approved battle item is available.");
        return GAME_EVENT_ERROR;
    } else if (command == PLEB_COMMAND_TALK) {
        int calm = 12 + actor->bond + grade * 5;
        int mood_before = target->mood;
        target->mood = pb_maximum_int(0, target->mood - calm);
        pb_maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s TALK>%.12s: Mood %d>%d; %s at %d.",
            game_custom_party_name(game, actor_index),
            enemy_definition->name, mood_before, target->mood,
            target->condition == PLEB_ENEMY_SURRENDERED ?
                "SURRENDER" : "threshold",
            enemy_definition->surrender_threshold);
        event = GAME_EVENT_DIALOGUE;
    } else if (command == PLEB_COMMAND_GUARD) {
        actor->guarding = true;
        (void)snprintf(game->message, sizeof game->message,
                       "%s assumes a surprisingly sturdy pose.",
                       game_custom_party_name(game, actor_index));
    } else if (command == PLEB_COMMAND_ROLE) {
        event = pb_apply_role_command(game, actor_index, grade);
        if (manual_role && event != GAME_EVENT_ERROR)
            game->role_tutorial_mask |=
                UINT32_C(1) << (unsigned int)actor_index;
    } else if (command == PLEB_COMMAND_RUN) {
        int chance = game_escape_chance(game);
        uint32_t roll;
        roll = pb_next_random(game) % UINT32_C(100);
        if ((int)roll < chance) return pb_escape_battle(game);
        game->run_attempts++;
        (void)snprintf(game->message, sizeof game->message,
                       "Escape misses: rolled %u against %d%%. Next try improves.",
                       (unsigned int)roll, chance);
        event = GAME_EVENT_STATUS;
    } else if (command == PLEB_COMMAND_BASH) {
        uint32_t hit_random = pb_next_random(game);
        uint32_t variance_random = pb_next_random(game);
        uint32_t critical_random = pb_next_random(game);
        bash_result result = pb_resolve_bash(
            game, actor_index, game->target_enemy, grade,
            hit_random, variance_random, critical_random);
        game->standard_attack_ticks = GAME_STANDARD_ATTACK_TICKS;
        game->standard_attack_actor = actor_index;
        game->standard_attack_target = game->target_enemy;
        if (!result.hit) {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s BASH > %.18s: MISS; roll %d >= ACC %d%%.",
                game_custom_party_name(game, actor_index),
                enemy_definition->name,
                result.hit_roll, result.hit_chance);
            event = GAME_EVENT_MISS;
        } else {
            target->hp = pb_maximum_int(0, target->hp - result.damage);
            (void)snprintf(
                game->message, sizeof game->message,
                "%s BASH > %.18s: (%d%+d VAR)%s=%d HP; ACC %d%%.",
                game_custom_party_name(game, actor_index),
                enemy_definition->name,
                result.base_damage, result.variance,
                result.critical ? "x1.5 CRIT" : "",
                result.damage, result.hit_chance);
            event = result.critical ?
                    GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
        }
    } else {
        pb_set_message(game, "That battle command is not part of the plan.");
        return GAME_EVENT_ERROR;
    }
    pb_push_battle_log(game);
    (void)pb_process_enemy_defeat_effects(game);
    if (pb_resolved_enemy_count(game) == game->enemy_count)
        return pb_complete_battle(game);
    if (!pb_enemy_active(&game->enemies[game->target_enemy]))
        game->target_enemy = pb_first_active_enemy(game);
    pb_update_timing_pattern(game);
    game->flash_ticks = game->reduced_motion ? 0 : (grade == 2 ? 7 : 4);
    if (pb_condition_has_effect(
            actor->condition, PLEB_CONDITION_EFFECT_INSPIRE))
        actor->condition = PLEB_CONDITION_NONE;
    pb_advance_action_order(game);
    return event;
}

game_event game_battle_command(game_state *game, pleb_command command)
{
    return pb_battle_command(game, command, false);
}
