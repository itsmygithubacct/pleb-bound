#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int pb_conscious_target_by_roll(const game_state *game, uint32_t roll)
{
    int total_weight = 0;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            total_weight +=
                game->formation[index] == PLEB_FORMATION_FRONT ?
                GAME_FRONT_TARGET_WEIGHT : GAME_BACK_TARGET_WEIGHT;
    if (total_weight == 0) return -1;
    roll %= (uint32_t)total_weight;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int weight;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            game->party[index].hp <= 0)
            continue;
        weight = game->formation[index] == PLEB_FORMATION_FRONT ?
                 GAME_FRONT_TARGET_WEIGHT : GAME_BACK_TARGET_WEIGHT;
        if (roll < (uint32_t)weight) return index;
        roll -= (uint32_t)weight;
    }
    return -1;
}

const pleb_enemy_ai_def *pb_enemy_ai_profile_for_state(
    const game_state *game, int enemy_index)
{
    const pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    int profile;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return NULL;
    enemy = &game->enemies[enemy_index];
    definition = pleb_enemy(enemy->kind);
    if (!definition) return NULL;
    profile = definition->ai_profile;
    if (definition->phase_hp_percent > 0 &&
        enemy->hp * 100 <=
            enemy->max_hp * definition->phase_hp_percent)
        profile = definition->phase_profile;
    return pleb_enemy_ai_profile(profile);
}

enemy_ai_action pb_enemy_ai_action_for_roll(
    const pleb_enemy_ai_def *profile, uint32_t roll)
{
    int choice;
    if (!profile) return ENEMY_AI_STRIKE;
    choice = (int)(roll % UINT32_C(100));
    if (choice < profile->strike_weight)
        return ENEMY_AI_STRIKE;
    choice -= profile->strike_weight;
    if (choice < profile->mend_weight)
        return ENEMY_AI_MEND;
    return ENEMY_AI_RALLY;
}

static int enemy_row_target(
    const game_state *game, pleb_formation_row row, uint32_t roll)
{
    int candidates = 0;
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            game->formation[index] == row)
            candidates++;
    if (candidates == 0) return -1;
    candidates = (int)(roll % (uint32_t)candidates);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            game->formation[index] == row &&
            candidates-- == 0)
            return index;
    return -1;
}

static int highest_pp_target(const game_state *game)
{
    int result = -1;
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            (result < 0 ||
             game->party[index].pp > game->party[result].pp))
            result = index;
    return result;
}

int pb_enemy_target_for_profile(
    const game_state *game, const pleb_enemy_ai_def *profile,
    uint32_t roll)
{
    int target = -1;
    if (!profile) return pb_conscious_target_by_roll(game, roll);
    switch (profile->target) {
    case PLEB_ENEMY_TARGET_LOWEST_HP:
        target = pb_lowest_target_hp(game);
        break;
    case PLEB_ENEMY_TARGET_HIGHEST_PP:
        target = highest_pp_target(game);
        break;
    case PLEB_ENEMY_TARGET_FRONT:
        target = enemy_row_target(game, PLEB_FORMATION_FRONT, roll);
        break;
    case PLEB_ENEMY_TARGET_BACK:
        target = enemy_row_target(game, PLEB_FORMATION_BACK, roll);
        break;
    case PLEB_ENEMY_TARGET_RANDOM:
    case PLEB_ENEMY_TARGET_POLICY_COUNT:
        break;
    }
    return target >= 0 ? target :
        pb_conscious_target_by_roll(game, roll);
}

static int enemy_authored_max_mood(
    const game_state *game, const pleb_enemy_state *enemy)
{
    const pleb_enemy_def *definition =
        enemy ? pleb_enemy(enemy->kind) : NULL;
    return definition ?
        pb_minimum_int(
            PLEB_MAX_MOOD, definition->mood + game->story_stage) : 0;
}

static bool enemy_group_needs_rally(const game_state *game)
{
    int index;
    if (!game) return false;
    for (index = 0; index < game->enemy_count; ++index)
        if (pb_enemy_active(&game->enemies[index]) &&
            game->enemies[index].mood <
                enemy_authored_max_mood(game, &game->enemies[index]))
            return true;
    return false;
}

const char *pb_enemy_defeat_effect_name(
    pleb_enemy_defeat_effect effect)
{
    switch (effect) {
    case PLEB_ENEMY_DEFEAT_NONE: return "QUIET";
    case PLEB_ENEMY_DEFEAT_SOFTEN: return "SOFTEN";
    case PLEB_ENEMY_DEFEAT_FORTIFY: return "FORTIFY";
    case PLEB_ENEMY_DEFEAT_HARDEN: return "HARDEN";
    case PLEB_ENEMY_DEFEAT_EFFECT_COUNT: break;
    }
    return "?";
}

int pb_process_enemy_defeat_effects(game_state *game)
{
    int processed = 0;
    int source;
    if (!game) return 0;
    for (source = 0; source < game->enemy_count; ++source) {
        pleb_enemy_state *defeated = &game->enemies[source];
        const pleb_enemy_def *definition;
        int affected = 0;
        int target;
        if (defeated->hp > 0 ||
            defeated->condition == PLEB_ENEMY_SURRENDERED ||
            defeated->condition == PLEB_ENEMY_DEFEATED)
            continue;
        definition = pleb_enemy(defeated->kind);
        if (!definition) continue;
        defeated->condition = PLEB_ENEMY_DEFEATED;
        for (target = 0; target < game->enemy_count; ++target) {
            pleb_enemy_state *other = &game->enemies[target];
            const pleb_enemy_def *other_definition;
            int previous;
            if (target == source || !pb_enemy_active(other))
                continue;
            other_definition = pleb_enemy(other->kind);
            if (!other_definition) continue;
            previous = definition->defeat_effect ==
                PLEB_ENEMY_DEFEAT_FORTIFY ?
                other->hp : other->mood;
            if (definition->defeat_effect ==
                PLEB_ENEMY_DEFEAT_SOFTEN) {
                other->mood = pb_maximum_int(
                    0, other->mood - definition->defeat_power);
                if (other->mood <=
                    other_definition->surrender_threshold)
                    other->condition = PLEB_ENEMY_SURRENDERED;
            } else if (definition->defeat_effect ==
                       PLEB_ENEMY_DEFEAT_FORTIFY) {
                other->hp = pb_minimum_int(
                    other->max_hp,
                    other->hp + definition->defeat_power);
            } else if (definition->defeat_effect ==
                       PLEB_ENEMY_DEFEAT_HARDEN) {
                other->mood = pb_minimum_int(
                    enemy_authored_max_mood(game, other),
                    other->mood + definition->defeat_power);
            }
            if (previous !=
                (definition->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_FORTIFY ?
                 other->hp : other->mood))
                affected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s defeat: %s %d remaining complaint%s.",
            definition->name,
            pb_enemy_defeat_effect_name(definition->defeat_effect),
            affected, affected == 1 ? "" : "s");
        pb_push_battle_log(game);
        processed++;
    }
    return processed;
}

int pb_enemy_damage_against(const game_state *game,
                                const pleb_enemy_def *definition,
                                int party_index)
{
    const pleb_party_member *member;
    int defense;
    int damage;
    if (!game || !definition || party_index < 0 ||
        party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    defense = game_member_defense(game, party_index);
    if (definition->attack_kind == PLEB_ATTACK_ABILITY)
        defense /= 2;
    damage = definition->attack + game->story_stage / 3 -
             defense;
    damage -=
        pb_condition_magnitude_for(
            member->condition,
            PLEB_CONDITION_EFFECT_INSPIRE) / 2;
    damage = pb_maximum_int(1, damage);
    if (member->guarding)
        damage = pb_maximum_int(1, (damage + 1) / 2);
    if (game->formation[party_index] == PLEB_FORMATION_BACK)
        damage = pb_maximum_int(
            1, (damage * GAME_BACK_ROW_NUMERATOR +
                GAME_BACK_ROW_DENOMINATOR - 1) /
               GAME_BACK_ROW_DENOMINATOR);
    return pb_difficulty_incoming_damage(game, damage);
}

static int enemy_hit_chance_against(const game_state *game,
                                    const pleb_enemy_def *definition,
                                    int party_index)
{
    if (!game || !definition) return 0;
    return pb_clamp_int(definition->accuracy -
                     game_member_evasion(game, party_index), 25, 100);
}

int pb_enemy_status_chance_against(const game_state *game,
                                       const pleb_enemy_def *definition,
                                       int party_index)
{
    if (!game || !definition || definition->status_chance <= 0 ||
        definition->inflicts == PLEB_CONDITION_NONE)
        return 0;
    return pb_clamp_int(definition->status_chance -
                     game_member_resistance(game, party_index), 0, 95);
}

static uint32_t dispel_member_defenses(pleb_party_member *member,
                                       pleb_dispel_kind dispel)
{
    uint32_t mask = UINT32_C(0);
    bool physical = dispel == PLEB_DISPEL_PHYSICAL ||
                    dispel == PLEB_DISPEL_ALL;
    bool ability = dispel == PLEB_DISPEL_ABILITY ||
                   dispel == PLEB_DISPEL_ALL;
    if (!member) return mask;
    if (physical && member->physical_shield_hits > 0) {
        mask |= PB_DISPEL_PHYSICAL_SHIELD;
        member->physical_shield = 0;
        member->physical_shield_hits = 0;
    }
    if (physical && member->counter_hits > 0) {
        mask |= PB_DISPEL_COUNTER;
        member->counter_power = 0;
        member->counter_hits = 0;
    }
    if (ability && member->ability_shield_rounds > 0) {
        mask |= PB_DISPEL_ABILITY_SHIELD;
        member->ability_shield = 0;
        member->ability_shield_rounds = 0;
    }
    if (ability && member->reflect_hits > 0) {
        mask |= PB_DISPEL_REFLECT;
        member->reflect_hits = 0;
    }
    return mask;
}

enemy_attack_result pb_resolve_enemy_hit(
    game_state *game, int enemy_index, int party_index,
    uint32_t hit_random, uint32_t variance_random,
    uint32_t status_random, uint32_t nerve_random)
{
    enemy_attack_result result = {0};
    pleb_enemy_state *enemy;
    pleb_party_member *member;
    const pleb_enemy_def *definition;
    int shield;
    int previous_target;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count ||
        party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return result;
    enemy = &game->enemies[enemy_index];
    member = &game->party[party_index];
    definition = pleb_enemy(enemy->kind);
    if (!definition || !pb_enemy_active(enemy) || member->hp <= 0)
        return result;
    result.hits_planned = 1;
    result.hits_attempted = 1;
    result.hit_chance =
        enemy_hit_chance_against(game, definition, party_index);
    result.target_evasion = game_member_evasion(game, party_index);
    result.hit_roll = (int)(hit_random % UINT32_C(100));
    if (!pb_percent_roll_succeeds(result.hit_chance, hit_random)) {
        result.misses = 1;
        return result;
    }
    result.hits_landed = 1;
    result.incoming = pb_enemy_damage_against(game, definition, party_index);
    if (definition->damage_variance > 0) {
        uint32_t width =
            (uint32_t)(definition->damage_variance * 2 + 1);
        int variance =
            (int)(variance_random % width) - definition->damage_variance;
        result.incoming = pb_maximum_int(1, result.incoming + variance);
    }
    if (definition->attack_kind == PLEB_ATTACK_ABILITY &&
        member->reflect_hits > 0) {
        member->reflect_hits--;
        result.reflected = result.incoming;
        enemy->hp = pb_maximum_int(0, enemy->hp - result.reflected);
        return result;
    }
    shield = 0;
    if (definition->attack_kind == PLEB_ATTACK_PHYSICAL &&
        member->physical_shield_hits > 0) {
        shield = member->physical_shield;
        member->physical_shield_hits--;
        if (member->physical_shield_hits == 0)
            member->physical_shield = 0;
    } else if (definition->attack_kind == PLEB_ATTACK_ABILITY &&
               member->ability_shield_rounds > 0) {
        shield = member->ability_shield;
    }
    result.absorbed = pb_minimum_int(result.incoming, shield);
    result.damage = result.incoming - result.absorbed;
    previous_target = member->target_hp;
    member->target_hp =
        pb_maximum_int(0, member->target_hp - result.damage);
    if (result.damage > 0 && previous_target > 0 &&
        member->target_hp == 0) {
        result.nerve_attempts = 1;
        result.nerve_chance =
            game_member_survival_chance(game, party_index);
        result.nerve_roll =
            (int)(nerve_random % UINT32_C(100));
        if (pb_percent_roll_succeeds(
                result.nerve_chance, nerve_random)) {
            member->target_hp = 1;
            result.nerve_survivals = 1;
        }
    }
    if (result.damage > 0 && definition->status_chance > 0 &&
        definition->inflicts != PLEB_CONDITION_NONE) {
        result.status_attempted = true;
        result.target_resistance =
            game_member_resistance(game, party_index);
        result.status_chance =
            pb_enemy_status_chance_against(game, definition, party_index);
        result.status_roll =
            (int)(status_random % UINT32_C(100));
        if (game_member_condition_immune(
                game, party_index, definition->inflicts)) {
            result.status_immune = true;
        } else if (pb_percent_roll_succeeds(
                       result.status_chance, status_random)) {
            member->condition = definition->inflicts;
            result.status_applied = true;
        } else {
            result.status_resisted = true;
        }
    }
    if (result.damage > 0 &&
        definition->attack_kind == PLEB_ATTACK_PHYSICAL &&
        member->counter_hits > 0) {
        member->counter_hits--;
        result.countered =
            member->counter_power + result.damage / 2;
        enemy->hp = pb_maximum_int(0, enemy->hp - result.countered);
        if (member->counter_hits == 0)
            member->counter_power = 0;
    }
    if (result.damage > 0 && definition->dispel != PLEB_DISPEL_NONE)
        result.dispelled_mask =
            dispel_member_defenses(member, definition->dispel);
    return result;
}

void pb_merge_enemy_attack_result(enemy_attack_result *total,
                                      const enemy_attack_result *hit)
{
    bool adopt_status;
    if (!total || !hit) return;
    adopt_status =
        hit->status_attempted &&
        (!total->status_attempted ||
         (hit->status_immune && !total->status_immune) ||
         (hit->status_applied && !total->status_immune &&
          !total->status_applied));
    total->hit_chance = hit->hit_chance;
    total->target_evasion = hit->target_evasion;
    total->hit_roll = hit->hit_roll;
    if (adopt_status) {
        total->status_chance = hit->status_chance;
        total->target_resistance = hit->target_resistance;
        total->status_roll = hit->status_roll;
    }
    total->hits_attempted += hit->hits_attempted;
    total->hits_landed += hit->hits_landed;
    total->misses += hit->misses;
    total->incoming += hit->incoming;
    total->absorbed += hit->absorbed;
    total->damage += hit->damage;
    total->reflected += hit->reflected;
    total->countered += hit->countered;
    total->nerve_attempts += hit->nerve_attempts;
    total->nerve_survivals += hit->nerve_survivals;
    total->dispelled_mask |= hit->dispelled_mask;
    if (hit->nerve_attempts > 0) {
        total->nerve_chance = hit->nerve_chance;
        total->nerve_roll = hit->nerve_roll;
    }
    total->status_attempted =
        total->status_attempted || hit->status_attempted;
    total->status_applied =
        total->status_applied || hit->status_applied;
    total->status_resisted =
        total->status_resisted || hit->status_resisted;
    total->status_immune =
        total->status_immune || hit->status_immune;
}

static enemy_attack_result resolve_enemy_attack(
    game_state *game, int enemy_index, int party_index)
{
    enemy_attack_result total = {0};
    const pleb_enemy_def *definition;
    int hit;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return total;
    definition = pleb_enemy(game->enemies[enemy_index].kind);
    if (!definition) return total;
    total.hits_planned = definition->hits;
    for (hit = 0; hit < definition->hits; ++hit) {
        enemy_attack_result one;
        uint32_t hit_random;
        uint32_t variance_random;
        uint32_t status_random;
        uint32_t nerve_random;
        if (!pb_enemy_active(&game->enemies[enemy_index])) break;
        hit_random = pb_next_random(game);
        variance_random = pb_next_random(game);
        status_random = pb_next_random(game);
        nerve_random = pb_next_random(game);
        one = pb_resolve_enemy_hit(
            game, enemy_index, party_index,
            hit_random, variance_random, status_random, nerve_random);
        pb_merge_enemy_attack_result(&total, &one);
    }
    return total;
}

void pb_push_enemy_attack_log(game_state *game,
                                  const pleb_enemy_def *definition,
                                  int party_index,
                                  const enemy_attack_result *result)
{
    const char *attack_label;
    if (!game || !definition || !result) return;
    attack_label = definition->attack_kind == PLEB_ATTACK_PHYSICAL ?
                   "PHYS" : "ABIL";
    (void)snprintf(
        game->message, sizeof game->message,
        "%.10s %s x%d>%.8s: %d/%d HIT; A%d-E%d=%d%%; "
        "%d rolling HP; V%d.",
        definition->name, attack_label, result->hits_planned,
        game_custom_party_name(game, party_index), result->hits_landed,
        result->hits_attempted, definition->accuracy,
        result->target_evasion, result->hit_chance, result->damage,
        definition->damage_variance);
    if (result->hits_landed == 0)
        (void)snprintf(
            game->message, sizeof game->message,
            "%.12s %s x%d>%.8s: MISS %d/%d; ACC %d-EVA %d=%d%%.",
            definition->name, attack_label, result->hits_planned,
            game_custom_party_name(game, party_index), result->misses,
            result->hits_attempted, definition->accuracy,
            result->target_evasion, result->hit_chance);
    pb_push_battle_log(game);
    if (result->absorbed > 0 || result->reflected > 0 ||
        result->countered > 0 || result->dispelled_mask != 0u) {
        (void)snprintf(
            game->message, sizeof game->message,
            "DEFENSE: SHIELD %d; REFLECT %d; COUNTER %d; DISPEL %s.",
            result->absorbed, result->reflected, result->countered,
            result->dispelled_mask != 0u ?
            pleb_dispel_kind_name(definition->dispel) : "NONE");
        pb_push_battle_log(game);
    }
    if (result->nerve_attempts > 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "NERVE: %d/%d HELD at 1 rolling HP; last roll %d, chance %d%%.",
            result->nerve_survivals, result->nerve_attempts,
            result->nerve_roll,
            result->nerve_chance);
        pb_push_battle_log(game);
    }
    if (result->status_attempted) {
        if (result->status_immune)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: IMMUNE (equipment); %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                definition->status_chance, result->target_resistance,
                result->status_chance);
        else if (result->status_applied)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: APPLIED; roll %d < %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                result->status_roll, definition->status_chance,
                result->target_resistance, result->status_chance);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: RESIST; roll %d >= %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                result->status_roll, definition->status_chance,
                result->target_resistance, result->status_chance);
        pb_push_battle_log(game);
    }
}

void pb_enemy_action(game_state *game, int enemy_index)
{
    pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    const pleb_enemy_ai_def *profile;
    enemy_ai_action action;
    enemy_attack_result result;
    uint32_t roll;
    int party_index;
    int damage;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return;
    enemy = &game->enemies[enemy_index];
    if (!pb_enemy_active(enemy)) return;
    definition = pleb_enemy(enemy->kind);
    if (!definition) return;
    profile = pb_enemy_ai_profile_for_state(game, enemy_index);
    roll = pb_next_random(game);
    if (enemy->condition == PLEB_ENEMY_ASLEEP) {
        if (roll % UINT32_C(3) == 0u)
            enemy->condition = PLEB_ENEMY_NORMAL;
        (void)snprintf(game->message, sizeof game->message,
                       "%s sleeps through its token%s.",
                       definition->name,
                       enemy->condition == PLEB_ENEMY_NORMAL ?
                       ", then wakes" : "");
        pb_push_battle_log(game);
        return;
    }
    if (enemy->condition == PLEB_ENEMY_CONFUSED &&
        roll % UINT32_C(2) == 0u) {
        enemy->hp = pb_maximum_int(0, enemy->hp - definition->attack);
        (void)snprintf(game->message, sizeof game->message,
                       "%s is CONFUSED and takes %d self-damage.",
                       definition->name, definition->attack);
        pb_push_battle_log(game);
        (void)pb_process_enemy_defeat_effects(game);
        if (pb_resolved_enemy_count(game) == game->enemy_count)
            (void)pb_complete_battle(game);
        return;
    }
    if (game->guest.active && game->guest.hp > 0 &&
        roll % UINT32_C(5) == 0u) {
        int hit;
        damage = 0;
        for (hit = 0; hit < definition->hits; ++hit) {
            int variance = 0;
            uint32_t hit_random = pb_next_random(game);
            uint32_t variance_random = pb_next_random(game);
            if (!pb_percent_roll_succeeds(
                    pb_clamp_int(definition->accuracy - 5, 25, 100),
                    hit_random))
                continue;
            if (definition->damage_variance > 0) {
                uint32_t width =
                    (uint32_t)(definition->damage_variance * 2 + 1);
                variance =
                    (int)(variance_random % width) -
                    definition->damage_variance;
            }
            damage += pb_maximum_int(
                1, definition->attack / 2 + variance);
        }
        game->guest.hp = pb_maximum_int(0, game->guest.hp - damage);
        pb_start_enemy_attack(game, enemy_index, -2, damage);
        (void)snprintf(
            game->message, sizeof game->message,
            "%.15s x%d > GUEST: %d HP.",
            definition->name, definition->hits, damage);
        pb_push_battle_log(game);
        return;
    }
    action = pb_enemy_ai_action_for_roll(profile, roll);
    if (action == ENEMY_AI_MEND && enemy->hp < enemy->max_hp) {
        int previous = enemy->hp;
        enemy->hp = pb_minimum_int(
            enemy->max_hp, enemy->hp + definition->support_power);
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s uses %s MEND: +%d HP.",
            definition->name, profile ? profile->id : "fallback",
            enemy->hp - previous);
        pb_push_battle_log(game);
        return;
    }
    if (action == ENEMY_AI_RALLY && enemy_group_needs_rally(game)) {
        int restored = 0;
        int target;
        for (target = 0; target < game->enemy_count; ++target) {
            pleb_enemy_state *other = &game->enemies[target];
            int previous;
            if (!pb_enemy_active(other)) continue;
            previous = other->mood;
            other->mood = pb_minimum_int(
                enemy_authored_max_mood(game, other),
                other->mood + definition->support_power);
            restored += other->mood - previous;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s uses %s RALLY: +%d group Mood.",
            definition->name, profile ? profile->id : "fallback",
            restored);
        pb_push_battle_log(game);
        return;
    }
    party_index = pb_enemy_target_for_profile(game, profile, roll);
    if (party_index < 0) {
        pb_recover_party(game);
        return;
    }
    result = resolve_enemy_attack(game, enemy_index, party_index);
    pb_start_enemy_attack(game, enemy_index, party_index, result.damage);
    pb_push_enemy_attack_log(game, definition, party_index, &result);
    (void)pb_process_enemy_defeat_effects(game);
    if (pb_resolved_enemy_count(game) == game->enemy_count)
        (void)pb_complete_battle(game);
}

bool pb_call_group_reinforcement(game_state *game)
{
    const pleb_group_def *group;
    const pleb_enemy_def *definition;
    pleb_enemy_state *enemy;
    int scale;
    if (!game || game->mode != GAME_MODE_ENCOUNTER)
        return false;
    group = pleb_group(game->encounter_group);
    if (!group || group->reinforcement_enemy < 0 ||
        game->battle_round < group->reinforcement_round ||
        game->enemy_count != group->enemy_count ||
        game->enemy_count >= PLEB_ENEMY_SLOTS)
        return false;
    definition = pleb_enemy(group->reinforcement_enemy);
    if (!definition) return false;
    enemy = &game->enemies[game->enemy_count];
    (void)memset(enemy, 0, sizeof *enemy);
    scale = game->story_stage * 2;
    enemy->kind = group->reinforcement_enemy;
    enemy->max_hp = pb_difficulty_enemy_hp(
        game, definition->max_hp + scale);
    enemy->hp = enemy->max_hp;
    enemy->mood = pb_minimum_int(
        PLEB_MAX_MOOD, definition->mood + game->story_stage);
    enemy->condition = PLEB_ENEMY_NORMAL;
    game->enemy_count++;
    (void)snprintf(
        game->message, sizeof game->message,
        "CALL: %.18s joins on round %d.",
        definition->name, game->battle_round);
    pb_push_battle_log(game);
    return true;
}
