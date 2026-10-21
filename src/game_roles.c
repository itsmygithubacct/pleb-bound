#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const char *enemy_immunity_summary(
    const pleb_enemy_def *definition)
{
    bool damage;
    bool mood;
    bool sleep;
    if (!definition) return "?";
    damage = (definition->psi_immunities &
              (UINT32_C(1) << PLEB_PSI_DAMAGE)) != 0u;
    mood = (definition->psi_immunities &
            (UINT32_C(1) << PLEB_PSI_MOOD)) != 0u;
    sleep = (definition->psi_immunities &
             (UINT32_C(1) << PLEB_PSI_SLEEP)) != 0u;
    if (damage && mood && sleep) return "DAMAGE+MOOD+SLEEP";
    if (damage && mood) return "DAMAGE+MOOD";
    if (damage && sleep) return "DAMAGE+SLEEP";
    if (mood && sleep) return "MOOD+SLEEP";
    if (damage) return "DAMAGE";
    if (mood) return "MOOD";
    if (sleep) return "SLEEP";
    return "NONE";
}

bool pb_role_target_is_legal(
    const game_state *game,
    const pleb_role_technique_def *technique)
{
    int index;
    if (!game || !technique || game->enemy_count < 1)
        return false;
    if (technique->target == PLEB_TARGET_ONE_ENEMY ||
        technique->target == PLEB_TARGET_ENEMY_GROUP)
        return game->target_enemy >= 0 &&
               game->target_enemy < game->enemy_count &&
               pb_enemy_active(&game->enemies[game->target_enemy]);
    if (technique->target == PLEB_TARGET_ALL_ENEMIES) {
        for (index = 0; index < game->enemy_count; ++index)
            if (pb_enemy_active(&game->enemies[index]))
                return true;
        return false;
    }
    if (technique->target == PLEB_TARGET_ONE_ALLY) {
        if (game->selected_party < 0 ||
            game->selected_party >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->selected_party)) == UINT32_C(0))
            return false;
        return technique->effect == PLEB_ROLE_EFFECT_LAST_STAND ||
               game->party[game->selected_party].hp > 0;
    }
    if (technique->target == PLEB_TARGET_ALL_ALLIES) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0)
                return true;
    }
    return false;
}

void pb_select_default_role_target(
    game_state *game,
    const pleb_role_technique_def *technique)
{
    int target;
    if (!game || !technique) return;
    if (technique->target == PLEB_TARGET_ONE_ENEMY ||
        technique->target == PLEB_TARGET_ENEMY_GROUP) {
        if (game->target_enemy < 0 ||
            game->target_enemy >= game->enemy_count ||
            !pb_enemy_active(&game->enemies[game->target_enemy]))
            game->target_enemy = pb_first_active_enemy(game);
        return;
    }
    if (technique->target != PLEB_TARGET_ONE_ALLY)
        return;
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        target = pb_first_unconscious(game);
        if (target < 0) target = pb_lowest_target_hp(game);
    } else {
        target = pb_lowest_target_hp(game);
    }
    if (target >= 0) game->selected_party = target;
}

bool pb_role_enemy_in_scope(
    const game_state *game,
    const pleb_role_technique_def *technique, int enemy_index)
{
    if (!game || !technique || enemy_index < 0 ||
        enemy_index >= game->enemy_count ||
        !pb_enemy_active(&game->enemies[enemy_index]))
        return false;
    if (technique->target == PLEB_TARGET_ALL_ENEMIES)
        return true;
    if (technique->target == PLEB_TARGET_ONE_ENEMY)
        return enemy_index == game->target_enemy;
    return technique->target == PLEB_TARGET_ENEMY_GROUP &&
           game->target_enemy >= 0 &&
           game->target_enemy < game->enemy_count &&
           game->enemies[enemy_index].kind ==
               game->enemies[game->target_enemy].kind;
}

game_event pb_apply_role_command(game_state *game, int actor_index,
                                     int grade)
{
    int technique_index =
        game->selected_role_technique[actor_index];
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    pleb_party_member *actor = &game->party[actor_index];
    pleb_enemy_state *target =
        game->target_enemy >= 0 &&
        game->target_enemy < game->enemy_count ?
        &game->enemies[game->target_enemy] : NULL;
    const pleb_enemy_def *definition =
        target ? pleb_enemy(target->kind) : NULL;
    int amount;
    if (!technique || technique->owner != actor_index ||
        !game_role_technique_usable(game, technique_index) ||
        !pb_role_target_is_legal(game, technique))
        return GAME_EVENT_ERROR;
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_DAMAGE) {
        if (!definition || !target) return GAME_EVENT_ERROR;
        amount = pb_maximum_int(
            1, technique->power +
            game_member_stat(game, actor_index, PLEB_STAT_OFFENSE) / 2 +
            grade * 5 - definition->defense / 2);
        target->hp = pb_maximum_int(0, target->hp - amount);
        (void)snprintf(game->message, sizeof game->message,
                       "CURVEBALL: %d HP through half DEF; timing +%d%s.",
                       amount, grade * 5,
                       grade == 2 ? " PERFECT" : "");
        return grade == 2 ? GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_GROUP) {
        int hits = 0;
        int total = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            if (!pb_role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            amount = pb_maximum_int(
                1, technique->power +
                game_member_stat(
                    game, actor_index, PLEB_STAT_OFFENSE) / 3 +
                grade * 3 - enemy_definition->defense / 3);
            enemy->hp = pb_maximum_int(0, enemy->hp - amount);
            total += amount;
            hits++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "SPLIT CURVE: %d complaint%s take %d HP total.",
            hits, hits == 1 ? "" : "s", total);
        return grade == 2 ? GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_MERCY) {
        int mood;
        if (!definition || !target) return GAME_EVENT_ERROR;
        amount = pb_maximum_int(
            1, technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_OFFENSE) / 2 +
            grade * 3 - definition->defense / 2);
        amount = pb_minimum_int(amount, pb_maximum_int(0, target->hp - 1));
        target->hp -= amount;
        mood = technique->power +
               game_member_stat(
                   game, actor_index, PLEB_STAT_LUCK) / 2 +
               grade * 3;
        target->mood = pb_maximum_int(0, target->mood - mood);
        pb_maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "MERCY CURVE: %d HP, Mood -%d; never takes the final HP.",
            amount, mood);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        int ally = game->selected_party;
        amount =
            technique->power +
            game_member_stat(game, actor_index, PLEB_STAT_VITALITY) / 2;
        actor->guarding = true;
        if (ally >= 0 && ally < PLEB_PARTY_COUNT) {
            int previous_target = game->party[ally].target_hp;
            game->party[ally].target_hp = pb_minimum_int(
                game->party[ally].max_hp,
                game->party[ally].target_hp + amount);
            amount = game->party[ally].target_hp - previous_target;
        } else {
            amount = 0;
        }
        (void)snprintf(game->message, sizeof game->message,
                       "COVER: %s +%d rolling HP; MO GUARDS.",
                       ally >= 0 ?
                       game_custom_party_name(game, ally) : "nobody",
                       amount);
        return GAME_EVENT_HEAL;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER_LINE) {
        int protected = 0;
        int ally;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_VITALITY) / 4;
        actor->guarding = true;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0)
                continue;
            member->physical_shield =
                pb_maximum_int(member->physical_shield, amount);
            member->physical_shield_hits =
                pb_maximum_int(
                    member->physical_shield_hits,
                    grade == 2 ? 2 : 1);
            protected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "BRACE LINE: %d friend%s gain P-SHIELD %d; MO GUARDS.",
            protected, protected == 1 ? "" : "s", amount);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        int ally = game->selected_party;
        pleb_party_member *member = &game->party[ally];
        bool revived = member->hp <= 0;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_NERVE) / 2;
        actor->guarding = true;
        if (revived) {
            pb_clear_member_defenses(member);
            member->condition = PLEB_CONDITION_NONE;
            member->hp = 1;
            member->target_hp =
                pb_minimum_int(member->max_hp, amount);
        } else {
            member->target_hp = pb_minimum_int(
                member->max_hp, member->target_hp + amount);
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "LAST STAND: %s %s at %d rolling HP; MO GUARDS.",
            game_custom_party_name(game, ally),
            revived ? "REVIVED" : "STABILIZED",
            member->target_hp);
        return revived ? GAME_EVENT_HEAL : GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_CONFUSE) {
        uint32_t random = pb_next_random(game);
        bool confused;
        int chance = pb_clamp_int(
            technique->accuracy +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 2 +
            game_member_stat(
                game, actor_index, PLEB_STAT_LUCK) / 2 +
            actor->bond + grade * 5 -
            definition->status_resistance, 0, 95);
        int roll = (int)(random % UINT32_C(100));
        amount =
            technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 4 +
            grade * 2;
        target->mood = pb_maximum_int(0, target->mood - amount);
        confused = pb_percent_roll_succeeds(chance, random);
        if (confused)
            target->condition = PLEB_ENEMY_CONFUSED;
        pb_maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "FORECAST: Mood -%d; CONFUSED %s (roll %d %s %d%% RES check).",
            amount,
            confused ? "APPLIED" : "RESISTED",
            roll,
            confused ? "<" : ">=",
            chance);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_SLEEP) {
        int affected = 0;
        int resisted = 0;
        int total_mood = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            uint32_t random;
            int chance;
            if (!pb_role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            amount = technique->power +
                     game_member_stat(
                         game, actor_index, PLEB_STAT_INTELLECT) / 4 +
                     grade * 2;
            enemy->mood = pb_maximum_int(0, enemy->mood - amount);
            total_mood += amount;
            random = pb_next_random(game);
            chance = pb_clamp_int(
                technique->accuracy +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 2 +
                game_member_stat(
                    game, actor_index, PLEB_STAT_LUCK) / 3 +
                actor->bond + grade * 5 -
                enemy_definition->status_resistance, 0, 95);
            if (pb_percent_roll_succeeds(chance, random)) {
                enemy->condition = PLEB_ENEMY_ASLEEP;
                affected++;
            } else {
                resisted++;
            }
            pb_maybe_surrender(game, enemy_index);
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "SLEEPING FRONT: Mood -%d; ASLEEP %d, RESIST %d.",
            total_mood, affected, resisted);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_INSPIRE) {
        int inspired = 0;
        int ally;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0 ||
                (member->condition != PLEB_CONDITION_NONE &&
                 member->condition != PLEB_CONDITION_INSPIRED))
                continue;
            member->condition = PLEB_CONDITION_INSPIRED;
            inspired++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "BRIGHT SPELL: %d friend%s INSPIRED for the next action.",
            inspired, inspired == 1 ? "" : "s");
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_DIAGNOSE) {
        int old_mood = target->mood;
        amount =
            technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 2 +
            grade * 2;
        target->mood = pb_maximum_int(0, target->mood - amount);
        pb_maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "DIAGNOSE %.8s: HP %d/%d Mood %d>%d; IMM %s; "
            "%.4s x%d EVA%d RES%d.",
            definition->name,
            target->hp, target->max_hp, old_mood, target->mood,
            enemy_immunity_summary(definition),
            pleb_attack_kind_name(definition->attack_kind),
            definition->hits, definition->evasion,
            definition->status_resistance);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_DEBUG_PING) {
        int hits = 0;
        int misses = 0;
        int total = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            int chance;
            if (!pb_role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            chance = pb_clamp_int(
                technique->accuracy +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 3 +
                grade * 4 - enemy_definition->evasion, 35, 100);
            if (!pb_percent_roll_succeeds(chance, pb_next_random(game))) {
                misses++;
                continue;
            }
            amount = pb_maximum_int(
                1, technique->power +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 2 +
                grade * 3 - enemy_definition->defense / 3);
            enemy->hp = pb_maximum_int(0, enemy->hp - amount);
            total += amount;
            hits++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "DEBUG PING: %d hit%s, %d miss; %d technical HP.",
            hits, hits == 1 ? "" : "s", misses, total);
        return GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COURTESY_BEEPER) {
        int protected = 0;
        int ally;
        int rounds = grade == 2 ? 3 : 2;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_INTELLECT) / 4;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0)
                continue;
            member->ability_shield =
                pb_maximum_int(member->ability_shield, amount);
            member->ability_shield_rounds =
                pb_maximum_int(member->ability_shield_rounds, rounds);
            protected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "COURTESY BEEPER: %d friend%s gain A-SHIELD %d/%dR; reusable.",
            protected, protected == 1 ? "" : "s", amount, rounds);
        return GAME_EVENT_STATUS;
    }
    return GAME_EVENT_ERROR;
}

static void set_role_selection_message(game_state *game)
{
    const pleb_role_technique_def *technique;
    const char *state = "READY";
    const char *target = "";
    int index;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return;
    if (!game_role_technique_unlocked(game, index))
        state = "LOCKED";
    else if (!game_role_technique_usable(game, index))
        state = "ITEM NEEDED";
    if (technique->target == PLEB_TARGET_ONE_ALLY)
        target =
            game_custom_party_name(game, game->selected_party);
    else if (technique->target == PLEB_TARGET_ONE_ENEMY ||
             technique->target == PLEB_TARGET_ENEMY_GROUP) {
        const pleb_enemy_def *enemy =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            pleb_enemy(game->enemies[game->target_enemy].kind) : NULL;
        target = enemy ? enemy->name : "NO TARGET";
    } else {
        target = game_target_mode_name(technique->target);
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "%s T%d // %s // %s -> %.24s.",
        technique->name, technique->tier, state,
        game_target_mode_name(technique->target), target);
}

game_event game_toggle_role(game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ROLE) {
        game->mode = GAME_MODE_ENCOUNTER;
        game->return_mode = GAME_MODE_WORLD;
        pb_set_message(
            game,
            "Role techniques closed; no turn or item was spent.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_ENCOUNTER ||
        game->transition_ticks > 0 ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT ||
        game->party[game->active_member].hp <= 0)
        return GAME_EVENT_NONE;
    game->auto_battle = false;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member) {
        index = pleb_role_technique_for_member(
            game->active_member, 0);
        game->selected_role_technique[game->active_member] =
            index;
        technique = pleb_role_technique(index);
    }
    if (!technique) return GAME_EVENT_ERROR;
    pb_select_default_role_target(game, technique);
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_ROLE;
    set_role_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

static int next_role_ally(
    const game_state *game, int after, int direction,
    bool allow_unconscious)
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
            (allow_unconscious || game->party[member].hp > 0))
            return member;
    }
    return -1;
}

game_event game_role_move(game_state *game, int dx, int dy)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game || game->mode != GAME_MODE_ROLE ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return GAME_EVENT_ERROR;
    if (dy != 0) {
        int ordinal =
            (technique->tier - 1 +
             (dy > 0 ? 1 : PLEB_ROLE_TECHNIQUES_PER_MEMBER - 1)) %
            PLEB_ROLE_TECHNIQUES_PER_MEMBER;
        index = pleb_role_technique_for_member(
            game->active_member, ordinal);
        technique = pleb_role_technique(index);
        if (!technique) return GAME_EVENT_ERROR;
        game->selected_role_technique[game->active_member] =
            index;
        pb_select_default_role_target(game, technique);
        set_role_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    if (dx == 0) return GAME_EVENT_NONE;
    if (technique->target == PLEB_TARGET_ONE_ALLY) {
        int ally = next_role_ally(
            game, game->selected_party, dx,
            technique->effect == PLEB_ROLE_EFFECT_LAST_STAND);
        if (ally < 0) return GAME_EVENT_ERROR;
        game->selected_party = ally;
    } else if (technique->target == PLEB_TARGET_ONE_ENEMY ||
               technique->target == PLEB_TARGET_ENEMY_GROUP) {
        int start = game->target_enemy;
        int offset;
        for (offset = 1; offset <= game->enemy_count; ++offset) {
            int enemy =
                (start + (dx > 0 ? offset : -offset)) %
                game->enemy_count;
            if (enemy < 0) enemy += game->enemy_count;
            if (pb_enemy_active(&game->enemies[enemy])) {
                game->target_enemy = enemy;
                pb_update_timing_pattern(game);
                break;
            }
        }
    } else {
        return GAME_EVENT_NONE;
    }
    set_role_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

game_event pb_confirm_role_technique(game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    game_event event;
    if (!game || game->mode != GAME_MODE_ROLE ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return GAME_EVENT_ERROR;
    if (!game_role_technique_unlocked(game, index)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s unlocks at L%d B%d CH%d; no turn spent.",
            technique->name, technique->unlock_level,
            technique->unlock_bond, technique->unlock_stage);
        return GAME_EVENT_ERROR;
    }
    if (!game_role_technique_usable(game, index)) {
        const pleb_item_def *item =
            pleb_item(technique->required_item);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s needs %s in %s's inventory; no turn spent.",
            technique->name, item ? item->name : "its gadget",
            game_custom_party_name(game, game->active_member));
        return GAME_EVENT_ERROR;
    }
    if (!pb_role_target_is_legal(game, technique)) {
        pb_set_message(
            game,
            "That role target changed and is no longer legal; no turn spent.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_ENCOUNTER;
    game->return_mode = GAME_MODE_WORLD;
    event = pb_battle_command(game, PLEB_COMMAND_ROLE, false);
    if (event == GAME_EVENT_ERROR &&
        game->mode == GAME_MODE_ENCOUNTER) {
        game->mode = GAME_MODE_ROLE;
        game->return_mode = GAME_MODE_WORLD;
    }
    return event;
}
