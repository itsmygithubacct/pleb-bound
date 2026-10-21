#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void select_default_power_target(
    game_state *game, const pleb_psi_def *power);

bool pb_psi_effect_targets_allies(pleb_psi_effect effect)
{
    return effect == PLEB_PSI_HEAL || effect == PLEB_PSI_CURE ||
           effect == PLEB_PSI_INSPIRE ||
           effect == PLEB_PSI_PHYSICAL_SHIELD ||
           effect == PLEB_PSI_ABILITY_SHIELD ||
           effect == PLEB_PSI_COUNTER ||
           effect == PLEB_PSI_REFLECT ||
           effect == PLEB_PSI_RESTORE_PP ||
           effect == PLEB_PSI_REVIVE;
}

bool pb_psi_allows_context(const pleb_psi_def *power,
                               pleb_power_context context)
{
    return power && (power->contexts & (uint32_t)context) != UINT32_C(0);
}

bool pb_enemy_immune_to_psi(const game_state *game, int enemy_index,
                                const pleb_psi_def *power)
{
    const pleb_enemy_def *definition;
    if (!game || !power || enemy_index < 0 ||
        enemy_index >= game->enemy_count ||
        power->effect < PLEB_PSI_DAMAGE ||
        power->effect >= PLEB_PSI_EFFECT_COUNT)
        return true;
    definition = pleb_enemy(game->enemies[enemy_index].kind);
    return !definition ||
           (definition->psi_immunities &
            (UINT32_C(1) << (unsigned int)power->effect)) != 0u;
}

static uint32_t random_mask_bit(game_state *game, uint32_t mask, int count)
{
    uint32_t roll;
    int ordinal;
    int index;
    if (!game || mask == 0u || count <= 0) return 0u;
    roll = pb_next_random(game);
    ordinal = (int)(roll % (uint32_t)count);
    for (index = 0; index < 32; ++index) {
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        if ((mask & bit) == 0u) continue;
        if (ordinal-- == 0) return bit;
    }
    return 0u;
}

psi_target_masks pb_resolve_psi_targets(game_state *game,
                                            const pleb_psi_def *power,
                                            int party_target,
                                            int enemy_target)
{
    psi_target_masks result = {0u, 0u};
    uint32_t party_candidates = 0u;
    uint32_t enemy_candidates = 0u;
    int party_count = 0;
    int enemy_count = 0;
    int index;
    if (!game || !power) return result;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        bool eligible =
            power->effect == PLEB_PSI_REVIVE ?
            game->party[index].hp <= 0 :
            game->party[index].hp > 0;
        if ((game->joined_mask & bit) != 0u && eligible) {
            party_candidates |= bit;
            party_count++;
        }
    }
    for (index = 0; index < game->enemy_count; ++index) {
        if (pb_enemy_active(&game->enemies[index])) {
            enemy_candidates |= UINT32_C(1) << (unsigned int)index;
            enemy_count++;
        }
    }
    if (power->target == PLEB_TARGET_SELF) {
        if (game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT)
            result.party =
                party_candidates &
                (UINT32_C(1) << (unsigned int)game->active_member);
    } else if (power->target == PLEB_TARGET_ONE_ALLY) {
        if (party_target < 0 || party_target >= PLEB_PARTY_COUNT ||
            (party_candidates &
             (UINT32_C(1) << (unsigned int)party_target)) == 0u) {
            if (power->effect == PLEB_PSI_REVIVE) {
                party_target = -1;
                for (index = 0; index < PLEB_PARTY_COUNT; ++index)
                    if ((party_candidates &
                         (UINT32_C(1) <<
                          (unsigned int)index)) != UINT32_C(0)) {
                        party_target = index;
                        break;
                    }
            } else {
                party_target = pb_lowest_target_hp(game);
            }
        }
        if (party_target >= 0)
            result.party =
                UINT32_C(1) << (unsigned int)party_target;
    } else if (power->target == PLEB_TARGET_ALL_ALLIES) {
        result.party = party_candidates;
    } else if (power->target == PLEB_TARGET_ONE_ENEMY) {
        if (enemy_target < 0 || enemy_target >= game->enemy_count ||
            (enemy_candidates &
             (UINT32_C(1) << (unsigned int)enemy_target)) == 0u)
            enemy_target = pb_first_active_enemy(game);
        if (enemy_target >= 0)
            result.enemies =
                UINT32_C(1) << (unsigned int)enemy_target;
    } else if (power->target == PLEB_TARGET_ENEMY_GROUP) {
        if (enemy_target < 0 || enemy_target >= game->enemy_count ||
            !pb_enemy_active(&game->enemies[enemy_target]))
            enemy_target = pb_first_active_enemy(game);
        if (enemy_target >= 0) {
            int kind = game->enemies[enemy_target].kind;
            for (index = 0; index < game->enemy_count; ++index)
                if (pb_enemy_active(&game->enemies[index]) &&
                    game->enemies[index].kind == kind)
                    result.enemies |=
                        UINT32_C(1) << (unsigned int)index;
        }
    } else if (power->target == PLEB_TARGET_ALL_ENEMIES) {
        result.enemies = enemy_candidates;
    } else if (power->target == PLEB_TARGET_RANDOM) {
        if (pb_psi_effect_targets_allies(power->effect))
            result.party =
                random_mask_bit(game, party_candidates, party_count);
        else
            result.enemies =
                random_mask_bit(game, enemy_candidates, enemy_count);
    }
    return result;
}

int pb_psi_technique_bonus(const game_state *game, int party_index,
                               int grade)
{
    const pleb_party_member *member;
    int bonus;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    bonus =
            game_member_stat(game, party_index, PLEB_STAT_INTELLECT) / 3 +
            game_member_stat(game, party_index, PLEB_STAT_LUCK) / 4 +
            member->bond / 2 +
            pb_member_accuracy_bonus(member) + grade * 4;
    bonus += pb_condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return bonus;
}

int pb_psi_accuracy_against(const game_state *game,
                                const pleb_psi_def *power,
                                int enemy_index, int grade)
{
    const pleb_enemy_def *enemy;
    int defense;
    if (!game || !power || enemy_index < 0 ||
        enemy_index >= game->enemy_count)
        return 0;
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return 0;
    defense = power->effect == PLEB_PSI_DAMAGE ?
              enemy->evasion : enemy->status_resistance;
    return pb_clamp_int(
        power->accuracy +
        pb_psi_technique_bonus(game, game->active_member, grade) -
        defense,
        power->effect == PLEB_PSI_DAMAGE ? 5 : 0,
        power->effect == PLEB_PSI_DAMAGE ? 100 : 95);
}

static int psi_hit_amount(int amount, int hits, int hit)
{
    int quotient;
    int remainder;
    if (amount <= 0 || hits <= 0 || hit < 0 || hit >= hits) return 0;
    quotient = amount / hits;
    remainder = amount % hits;
    return quotient + (hit < remainder ? 1 : 0);
}

psi_application_result pb_apply_psi_detailed(
    game_state *game, const pleb_psi_def *power,
    int party_target, int enemy_target, int grade)
{
    const pleb_member_def *actor_definition =
        pleb_member(game->active_member);
    psi_target_masks targets =
        pb_resolve_psi_targets(game, power, party_target, enemy_target);
    psi_application_result result = {0};
    int amount =
        power->power +
        game_member_stat(
            game, game->active_member, PLEB_STAT_INTELLECT) / 2 +
        grade * 3;
    int defense_growth =
        actor_definition ?
        pb_maximum_int(
            0,
            game_member_stat(
                game, game->active_member, PLEB_STAT_INTELLECT) -
            actor_definition->stats[PLEB_STAT_INTELLECT].base) / 4 :
        0;
    int index;
    for (index = 0; index < game->enemy_count; ++index) {
        pleb_enemy_state *enemy = &game->enemies[index];
        const pleb_enemy_def *definition;
        if ((targets.enemies &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        result.targets++;
        definition = pleb_enemy(enemy->kind);
        if (!definition) continue;
        if (pb_enemy_immune_to_psi(game, index, power)) {
            result.immune++;
            continue;
        }
        if (power->effect == PLEB_PSI_DAMAGE) {
            bool target_hit = false;
            int hit;
            for (hit = 0; hit < power->hits; ++hit) {
                int hit_amount;
                uint32_t random = pb_next_random(game);
                result.chance =
                    pb_psi_accuracy_against(game, power, index, grade);
                result.roll =
                    (int)(random % UINT32_C(100));
                result.attempted_hits++;
                if (!pb_percent_roll_succeeds(result.chance, random)) {
                    result.missed_hits++;
                    continue;
                }
                result.landed_hits++;
                target_hit = true;
                hit_amount = psi_hit_amount(amount, power->hits, hit);
                hit_amount = pb_minimum_int(hit_amount, enemy->hp);
                enemy->hp = pb_maximum_int(0, enemy->hp - hit_amount);
                result.amount += hit_amount;
                if (!pb_enemy_active(enemy)) break;
            }
            if (target_hit) result.affected++;
        } else if (power->effect == PLEB_PSI_MOOD) {
            uint32_t random = pb_next_random(game);
            int old_mood = enemy->mood;
            result.chance =
                pb_psi_accuracy_against(game, power, index, grade);
            result.roll =
                (int)(random % UINT32_C(100));
            result.attempted_hits++;
            if (!pb_percent_roll_succeeds(result.chance, random)) {
                result.resisted++;
                continue;
            }
            result.landed_hits++;
            enemy->mood = pb_maximum_int(0, enemy->mood - amount);
            result.amount += old_mood - enemy->mood;
            if (power->target == PLEB_TARGET_ALL_ENEMIES)
                enemy->condition = PLEB_ENEMY_CONFUSED;
            pb_maybe_surrender(game, index);
            result.affected++;
        } else if (power->effect == PLEB_PSI_SLEEP) {
            uint32_t random = pb_next_random(game);
            result.chance =
                pb_psi_accuracy_against(game, power, index, grade);
            result.roll =
                (int)(random % UINT32_C(100));
            result.attempted_hits++;
            if (!pb_percent_roll_succeeds(result.chance, random)) {
                result.resisted++;
                continue;
            }
            result.landed_hits++;
            enemy->condition = PLEB_ENEMY_ASLEEP;
            result.affected++;
        }
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((targets.party &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        result.targets++;
        if (power->effect == PLEB_PSI_HEAL) {
            int old_target = member->target_hp;
            member->target_hp =
                pb_minimum_int(member->max_hp, member->target_hp + amount);
            result.amount += member->target_hp - old_target;
            if (member->target_hp != old_target) result.affected++;
        } else if (power->effect == PLEB_PSI_CURE) {
            pleb_condition old_condition = member->condition;
            if (pb_condition_is_curable(member->condition))
                member->condition = PLEB_CONDITION_NONE;
            if (member->condition != old_condition) result.affected++;
        } else if (power->effect == PLEB_PSI_INSPIRE) {
            pleb_condition old_condition = member->condition;
            member->condition = PLEB_CONDITION_INSPIRED;
            if (member->condition != old_condition) result.affected++;
        } else if (power->effect == PLEB_PSI_PHYSICAL_SHIELD) {
            member->physical_shield =
                power->power + defense_growth + grade;
            member->physical_shield_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_ABILITY_SHIELD) {
            member->ability_shield =
                power->power + defense_growth + grade;
            member->ability_shield_rounds = power->duration;
            result.affected++;
        } else if (power->effect == PLEB_PSI_COUNTER) {
            member->counter_power =
                power->power + defense_growth + grade;
            member->counter_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_REFLECT) {
            member->reflect_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_RESTORE_PP) {
            int old_pp = member->pp;
            member->pp = pb_minimum_int(member->max_pp,
                                     member->pp + power->power);
            result.amount += member->pp - old_pp;
            if (member->pp != old_pp) result.affected++;
        } else if (power->effect == PLEB_PSI_REVIVE) {
            int restored_hp = pb_minimum_int(member->max_hp, amount);
            if (member->hp <= 0 && restored_hp > 0) {
                member->hp = 1;
                member->target_hp = pb_maximum_int(1, restored_hp);
                member->condition = PLEB_CONDITION_NONE;
                result.amount += member->target_hp;
                result.affected++;
            }
        }
    }
    return result;
}

int pb_apply_psi(game_state *game, const pleb_psi_def *power,
                     int party_target, int enemy_target, int grade)
{
    return pb_apply_psi_detailed(
        game, power, party_target, enemy_target, grade).affected;
}

bool pb_member_can_pay_power(const pleb_party_member *member,
                                 const pleb_psi_def *power)
{
    return member && power &&
           power->resource == PLEB_POWER_RESOURCE_PP &&
           member->pp >= power->cost;
}

void pb_pay_power_cost(pleb_party_member *member,
                           const pleb_psi_def *power)
{
    if (pb_member_can_pay_power(member, power))
        member->pp -= power->cost;
}

void pb_set_psi_result_message(game_state *game,
                                   const pleb_psi_def *power,
                                   int actor_index,
                                   const psi_application_result *result)
{
    if (!game || !power || !result) return;
    if (!pb_psi_effect_targets_allies(power->effect) &&
        result->affected == 0 && result->immune > 0 &&
        result->resisted == 0 && result->missed_hits == 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: IMMUNE on %d target%s (authored immunity).",
            game_custom_party_name(game, actor_index), power->name,
            result->immune, result->immune == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_DAMAGE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d/%d HIT; %d HP; ACC %d%%; %d IMMUNE.",
            game_custom_party_name(game, actor_index), power->name,
            result->landed_hits, result->attempted_hits,
            result->amount, result->chance, result->immune);
    } else if (power->effect == PLEB_PSI_MOOD) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: Mood -%d on %d; %d RESIST; %d IMMUNE (%d%%).",
            game_custom_party_name(game, actor_index), power->name,
            result->amount, result->affected,
            result->resisted, result->immune, result->chance);
    } else if (power->effect == PLEB_PSI_SLEEP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: SLEEP %d; %d RESIST; %d IMMUNE (%d%%).",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->resisted,
            result->immune, result->chance);
    } else if (power->effect == PLEB_PSI_HEAL) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s gain %d rolling HP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else if (power->effect == PLEB_PSI_CURE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: cured %d target%s.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_INSPIRE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s INSPIRED (+ACC/EVA/RES).",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_RESTORE_PP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s recover %d PP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else if (power->effect == PLEB_PSI_REVIVE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d friend%s revived with %d rolling HP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s protected; power %d.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            power->power);
    }
}

game_event game_target_next(game_state *game, int direction)
{
    const pleb_psi_def *power;
    int offset;
    int start;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->enemy_count <= 0)
        return GAME_EVENT_NONE;
    game->auto_battle = false;
    power = game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_psi(game->selected_psi[game->active_member]) : NULL;
    if (power && (power->target == PLEB_TARGET_ONE_ALLY ||
                  power->target == PLEB_TARGET_SELF)) {
        if (power->target == PLEB_TARGET_SELF) {
            game->selected_party = game->active_member;
        } else {
            start = game->selected_party;
            for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
                int index =
                    (start + direction * offset) % PLEB_PARTY_COUNT;
                if (index < 0) index += PLEB_PARTY_COUNT;
                if ((game->joined_mask &
                     (UINT32_C(1) << (unsigned int)index)) != 0u &&
                    ((power->effect == PLEB_PSI_REVIVE &&
                      game->party[index].hp <= 0) ||
                     (power->effect != PLEB_PSI_REVIVE &&
                      game->party[index].hp > 0))) {
                    game->selected_party = index;
                    break;
                }
            }
        }
        (void)snprintf(game->message, sizeof game->message,
                       "PSI target: %s (%s).",
                       game_custom_party_name(
                           game, game->selected_party),
                       game_target_mode_name(power->target));
        return GAME_EVENT_CONFIRM;
    }
    start = game->target_enemy;
    for (offset = 1; offset <= game->enemy_count; ++offset) {
        int index = (start + direction * offset) % game->enemy_count;
        if (index < 0) index += game->enemy_count;
        if (pb_enemy_active(&game->enemies[index])) {
            game->target_enemy = index;
            pb_update_timing_pattern(game);
            (void)snprintf(game->message, sizeof game->message,
                           "Target: %s.", pleb_enemy(game->enemies[index].kind)->name);
            return GAME_EVENT_CONFIRM;
        }
    }
    return GAME_EVENT_NONE;
}

game_event game_cycle_psi(game_state *game, int direction)
{
    pleb_party_member *member;
    int current;
    int offset;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        game->auto_battle = false;
    member = &game->party[game->active_member];
    current = game->selected_psi[game->active_member];
    for (offset = 1; offset <= (int)PLEB_PSI_COUNT; ++offset) {
        int index = (current + direction * offset) % (int)PLEB_PSI_COUNT;
        const pleb_psi_def *power;
        if (index < 0) index += (int)PLEB_PSI_COUNT;
        power = pleb_psi(index);
        if (power && power->owner == game->active_member &&
            pb_psi_allows_context(power, PLEB_POWER_BATTLE) &&
            (member->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) != 0u) {
            game->selected_psi[game->active_member] = index;
            select_default_power_target(game, power);
            (void)snprintf(game->message, sizeof game->message,
                           "PSI selected: %s (%s).", power->name,
                           game_target_mode_name(power->target));
            return GAME_EVENT_CONFIRM;
        }
    }
    return GAME_EVENT_NONE;
}

static bool member_knows_power(const game_state *game, int member_index,
                               int power_index)
{
    const pleb_psi_def *power = pleb_psi(power_index);
    return game && power &&
           member_index >= 0 && member_index < PLEB_PARTY_COUNT &&
           power_index >= 0 && power_index < 32 &&
           power->owner == member_index &&
           (game->party[member_index].learned_psi &
            (UINT32_C(1) <<
             (unsigned int)power_index)) != UINT32_C(0);
}

static void select_default_power_target(game_state *game,
                                        const pleb_psi_def *power)
{
    int target;
    if (!game || !power) return;
    if (power->effect == PLEB_PSI_REVIVE) {
        target = pb_first_unconscious(game);
        if (target >= 0) game->selected_party = target;
    } else if (power->target == PLEB_TARGET_SELF) {
        game->selected_party = game->active_member;
    } else if (power->target == PLEB_TARGET_ONE_ALLY &&
               (game->selected_party < 0 ||
                game->selected_party >= PLEB_PARTY_COUNT ||
                (game->joined_mask &
                 (UINT32_C(1) <<
                  (unsigned int)game->selected_party)) == UINT32_C(0) ||
                game->party[game->selected_party].hp <= 0)) {
        game->selected_party = game->active_member;
    }
}

static void set_power_selection_message(game_state *game)
{
    const pleb_psi_def *power;
    const char *target = "";
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return;
    power = pleb_psi(game->selected_psi[game->active_member]);
    if (!power) return;
    if (power->target == PLEB_TARGET_ONE_ALLY)
        target =
            game_custom_party_name(game, game->selected_party);
    else if (power->effect == PLEB_PSI_TRAVEL &&
             game_destination_known(game, game->selected_destination))
        target = PLEB_AREAS[game->selected_destination].name;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s: %s T%d // %d PP // %s%s%s.",
        game_custom_party_name(game, game->active_member),
        game_power_category_name((int)power->category),
        power->tier, power->cost, power->name,
        target[0] != '\0' ? " -> " : "", target);
}

game_event game_toggle_power(game_state *game)
{
    int start;
    int offset;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_POWER) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        pb_set_message(game, "Field powers closed without spending PP.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0)
        return GAME_EVENT_NONE;
    pb_refresh_party_psi(game);
    start =
        game->active_member >= 0 &&
        game->active_member < PLEB_PARTY_COUNT ?
        game->active_member : pb_first_conscious(game);
    for (offset = 0; offset < PLEB_PARTY_COUNT; ++offset) {
        int member = (start + offset) % PLEB_PARTY_COUNT;
        int selected;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) == UINT32_C(0) ||
            game->party[member].hp <= 0)
            continue;
        selected = pb_first_learned_power_for_context(
            game, member, PLEB_POWER_FIELD_USE);
        if (selected < 0) continue;
        game->active_member = member;
        if (!member_knows_power(
                game, member, game->selected_psi[member]) ||
            !pb_psi_allows_context(
                pleb_psi(game->selected_psi[member]),
                PLEB_POWER_FIELD_USE))
            game->selected_psi[member] = selected;
        pb_dismount_party(game);
        pb_discover_current_destination(game);
        game->return_mode = GAME_MODE_WORLD;
        game->mode = GAME_MODE_POWER;
        select_default_power_target(
            game, pleb_psi(game->selected_psi[member]));
        set_power_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    pb_set_message(
        game,
        "Nobody conscious has learned a field or teleport power yet.");
    return GAME_EVENT_ERROR;
}

game_event game_power_cycle_owner(game_state *game, int direction)
{
    int offset;
    int start;
    if (!game || game->mode != GAME_MODE_POWER || direction == 0)
        return GAME_EVENT_NONE;
    start = game->active_member;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int member =
            (start + (direction > 0 ? offset : -offset)) %
            PLEB_PARTY_COUNT;
        int power;
        if (member < 0) member += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) == UINT32_C(0) ||
            game->party[member].hp <= 0)
            continue;
        power = pb_first_learned_power_for_context(
            game, member, PLEB_POWER_FIELD_USE);
        if (power < 0) continue;
        game->active_member = member;
        if (!member_knows_power(
                game, member, game->selected_psi[member]) ||
            !pb_psi_allows_context(
                pleb_psi(game->selected_psi[member]),
                PLEB_POWER_FIELD_USE))
            game->selected_psi[member] = power;
        select_default_power_target(
            game, pleb_psi(game->selected_psi[member]));
        set_power_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    pb_set_message(game, "No other conscious field-power user is available.");
    return GAME_EVENT_ERROR;
}

static int next_power_target(const game_state *game, int after,
                             int direction, bool unconscious)
{
    int offset;
    if (!game || direction == 0) return -1;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int member =
            (after + (direction > 0 ? offset : -offset)) %
            PLEB_PARTY_COUNT;
        if (member < 0) member += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            (game->party[member].hp <= 0) == unconscious)
            return member;
    }
    return -1;
}

game_event game_power_move(game_state *game, int dx, int dy)
{
    pleb_party_member *member;
    const pleb_psi_def *power;
    if (!game || game->mode != GAME_MODE_POWER)
        return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    if (dy != 0) {
        int current = game->selected_psi[game->active_member];
        int offset;
        for (offset = 1; offset <= (int)PLEB_PSI_COUNT; ++offset) {
            int index =
                (current + (dy > 0 ? offset : -offset)) %
                (int)PLEB_PSI_COUNT;
            if (index < 0) index += (int)PLEB_PSI_COUNT;
            power = pleb_psi(index);
            if (power && power->owner == game->active_member &&
                pb_psi_allows_context(power, PLEB_POWER_FIELD_USE) &&
                (member->learned_psi &
                 (UINT32_C(1) <<
                  (unsigned int)index)) != UINT32_C(0)) {
                game->selected_psi[game->active_member] = index;
                select_default_power_target(game, power);
                set_power_selection_message(game);
                return GAME_EVENT_CONFIRM;
            }
        }
        return GAME_EVENT_ERROR;
    }
    power = pleb_psi(game->selected_psi[game->active_member]);
    if (!power || dx == 0) return GAME_EVENT_NONE;
    if (power->effect == PLEB_PSI_TRAVEL) {
        int destination = pb_next_known_destination(
            game, game->selected_destination, dx);
        if (destination < 0) return GAME_EVENT_ERROR;
        game->selected_destination = destination;
    } else if (power->target == PLEB_TARGET_ONE_ALLY) {
        int target = next_power_target(
            game, game->selected_party, dx,
            power->effect == PLEB_PSI_REVIVE);
        if (target < 0) return GAME_EVENT_ERROR;
        game->selected_party = target;
    } else {
        return GAME_EVENT_NONE;
    }
    set_power_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

game_event pb_use_field_power(game_state *game)
{
    pleb_party_member *actor;
    const pleb_psi_def *power;
    psi_application_result result = {0};
    int actor_index;
    if (!game || game->mode != GAME_MODE_POWER ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    power = pleb_psi(game->selected_psi[actor_index]);
    if (!power || !member_knows_power(
            game, actor_index, game->selected_psi[actor_index]) ||
        !pb_psi_allows_context(power, PLEB_POWER_FIELD_USE)) {
        pb_set_message(
            game, "That power is not legal in the field; no PP spent.");
        return GAME_EVENT_ERROR;
    }
    if (!pb_member_can_pay_power(actor, power)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s needs %d PP; no PP spent.", power->name, power->cost);
        return GAME_EVENT_ERROR;
    }
    if (power->target == PLEB_TARGET_ONE_ALLY &&
        (game->selected_party < 0 ||
         game->selected_party >= PLEB_PARTY_COUNT ||
         (game->joined_mask &
          (UINT32_C(1) <<
           (unsigned int)game->selected_party)) == UINT32_C(0) ||
         (game->party[game->selected_party].hp <= 0) !=
             (power->effect == PLEB_PSI_REVIVE))) {
        pb_set_message(
            game, "The selected target is not legal; no PP spent.");
        return GAME_EVENT_ERROR;
    }
    if (power->effect == PLEB_PSI_RECALL ||
        power->effect == PLEB_PSI_TRAVEL) {
        const pleb_area_def *destination;
        int destination_area =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_area : game->selected_destination;
        int destination_x;
        int destination_y;
        if (power->effect == PLEB_PSI_TRAVEL &&
            !game_destination_known(game, destination_area)) {
            pb_set_message(
                game,
                "The selected landing is not known; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        if (pb_travel_is_interrupted(game)) {
            pb_set_message(
                game,
                "An alerted field enemy interrupts the power; no PP spent.");
            return GAME_EVENT_NOTICE;
        }
        destination = pleb_area(destination_area);
        if (!destination) {
            pb_set_message(
                game,
                "The selected landing is unknown; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        destination_x =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_x : destination->destination_x;
        destination_y =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_y : destination->destination_y;
        if (game->area == destination_area &&
            game->player_x == destination_x &&
            game->player_y == destination_y) {
            pb_set_message(
                game,
                "The party is already at that safe landing; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        if (!pb_transition_party(
                game, destination_area, destination_x, destination_y)) {
            pb_set_message(
                game,
                "The selected landing is not safe; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        pb_pay_power_cost(actor, power);
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        (void)snprintf(
            game->message, sizeof game->message,
            "%s spends %d PP and lands the whole party at %s.",
            power->name, power->cost, destination->name);
        return GAME_EVENT_DOOR;
    }
    result = pb_apply_psi_detailed(
        game, power, game->selected_party, -1, 0);
    if (result.affected <= 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s has no legal effect here; no PP spent.", power->name);
        return GAME_EVENT_ERROR;
    }
    pb_pay_power_cost(actor, power);
    pb_set_psi_result_message(game, power, actor_index, &result);
    return power->effect == PLEB_PSI_HEAL ||
           power->effect == PLEB_PSI_REVIVE ?
           GAME_EVENT_HEAL : GAME_EVENT_STATUS;
}
