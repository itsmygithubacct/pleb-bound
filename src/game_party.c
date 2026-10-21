#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const char *const ROLE_TUTORIAL_PROMPTS[PLEB_PARTY_COUNT] = {
    "R CURVEBALL: pierce half DEF; timing boosts HP damage.",
    "R COVER: heal weakest rolling HP; MO GUARDS.",
    "R FORECAST: lower Mood; test CONFUSED against RES.",
    "R DIAGNOSE: reveal HP, EVA, RES, immunity; lower Mood."
};

static bool party_name_character_valid(char value)
{
    return (value >= 'A' && value <= 'Z') ||
           (value >= 'a' && value <= 'z') ||
           value == '-' || value == '\'';
}

bool game_personal_value_is_valid(const char *value)
{
    size_t length;
    size_t index;
    if (!value) return false;
    length = strnlen(value, PLEB_PERSONAL_VALUE_BYTES);
    if (length == 0u || length > PLEB_PERSONAL_VALUE_MAX ||
        value[length] != '\0')
        return false;
    for (index = 0u; index < length; ++index)
        if (!party_name_character_valid(value[index]))
            return false;
    return true;
}

bool pb_stored_personal_value_is_valid(
    const char value[PLEB_PERSONAL_VALUE_BYTES])
{
    size_t length;
    size_t index;
    if (!game_personal_value_is_valid(value)) return false;
    length = strlen(value);
    for (index = length + 1u;
         index < PLEB_PERSONAL_VALUE_BYTES; ++index)
        if (value[index] != '\0') return false;
    return true;
}

const char *game_personal_prompt_name(int index)
{
    return index >= 0 && index < PLEB_PERSONAL_PROMPT_COUNT ?
           pb_personal_prompt_names[index] : "?";
}

bool game_set_personal_value(
    game_state *game, int index, const char *value)
{
    size_t length;
    if (!game || index < 0 || index >= PLEB_PERSONAL_PROMPT_COUNT ||
        !game_personal_value_is_valid(value))
        return false;
    length = strlen(value);
    (void)memset(
        game->personal_values[index], 0,
        sizeof game->personal_values[index]);
    (void)memcpy(game->personal_values[index], value, length);
    return true;
}

const char *game_personal_value(const game_state *game, int index)
{
    if (index < 0 || index >= PLEB_PERSONAL_PROMPT_COUNT)
        return "?";
    return game &&
           pb_stored_personal_value_is_valid(
               game->personal_values[index]) ?
           game->personal_values[index] : pb_personal_defaults[index];
}

bool game_party_name_is_valid(const char *name)
{
    size_t length;
    size_t index;
    if (!name) return false;
    length = strnlen(name, PLEB_PARTY_NAME_BYTES);
    if (length == 0u || length > PLEB_PARTY_NAME_MAX ||
        name[length] != '\0')
        return false;
    for (index = 0u; index < length; ++index)
        if (!party_name_character_valid(name[index]))
            return false;
    return true;
}

bool pb_stored_party_name_is_valid(
    const char name[PLEB_PARTY_NAME_BYTES])
{
    size_t length;
    size_t index;
    if (!game_party_name_is_valid(name)) return false;
    length = strlen(name);
    for (index = length + 1u; index < PLEB_PARTY_NAME_BYTES; ++index)
        if (name[index] != '\0') return false;
    return true;
}

bool game_set_party_name(game_state *game, int index, const char *name)
{
    size_t length;
    if (!game || index < 0 || index >= PLEB_PARTY_COUNT ||
        !game_party_name_is_valid(name))
        return false;
    length = strlen(name);
    (void)memset(
        game->party_names[index], 0,
        sizeof game->party_names[index]);
    (void)memcpy(game->party_names[index], name, length);
    return true;
}

const char *game_custom_party_name(const game_state *game, int index)
{
    const pleb_member_def *member = pleb_member(index);
    if (!member) return "?";
    return game &&
           pb_stored_party_name_is_valid(game->party_names[index]) ?
           game->party_names[index] : member->name;
}

const char *game_party_name(int index)
{
    return game_custom_party_name(NULL, index);
}

const char *game_role_name(int index)
{
    const pleb_member_def *member = pleb_member(index);
    return member ? member->role : "?";
}

const char *game_role_command_name(int index)
{
    const pleb_member_def *member = pleb_member(index);
    return member ? member->command : "?";
}

const char *game_role_tutorial_prompt(int index)
{
    return index >= 0 && index < PLEB_PARTY_COUNT ?
           ROLE_TUTORIAL_PROMPTS[index] : "?";
}

const char *game_stat_name(pleb_stat stat)
{
    switch (stat) {
    case PLEB_STAT_OFFENSE: return "OFFENSE";
    case PLEB_STAT_DEFENSE: return "DEFENSE";
    case PLEB_STAT_SPEED: return "SPEED";
    case PLEB_STAT_NERVE: return "NERVE";
    case PLEB_STAT_VITALITY: return "VITALITY";
    case PLEB_STAT_INTELLECT: return "INTELLECT";
    case PLEB_STAT_LUCK: return "LUCK";
    case PLEB_STAT_RESISTANCE: return "RESISTANCE";
    case PLEB_STAT_COUNT: break;
    }
    return "?";
}

const char *game_power_category_name(int category)
{
    switch (category) {
    case PLEB_POWER_OFFENSE: return "OFFENSE";
    case PLEB_POWER_RECOVERY: return "RECOVERY";
    case PLEB_POWER_STATUS: return "STATUS";
    case PLEB_POWER_DEFENSE: return "DEFENSE";
    case PLEB_POWER_ASSIST: return "ASSIST";
    case PLEB_POWER_FIELD: return "FIELD";
    case PLEB_POWER_TELEPORT: return "TELEPORT";
    case PLEB_POWER_SPECIAL: return "SPECIAL";
    case PLEB_POWER_CATEGORY_COUNT: break;
    }
    return "?";
}

bool game_role_tutorial_seen(const game_state *game, int index)
{
    return game && index >= 0 && index < PLEB_PARTY_COUNT &&
           (game->role_tutorial_mask &
            (UINT32_C(1) << (unsigned int)index)) != 0u;
}

const char *game_guest_name(pleb_guest_kind kind)
{
    return kind == PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ?
           "NEIGHBORHOOD VOLUNTEER" : "NO GUEST";
}

const char *game_condition_name(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition ? definition->name : "?";
}

bool pb_condition_has_effect(
    pleb_condition condition, pleb_condition_effect effect)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition && definition->effect == effect;
}

int pb_condition_magnitude_for(
    pleb_condition condition, pleb_condition_effect effect)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition && definition->effect == effect ?
           definition->magnitude : 0;
}

bool pb_condition_is_curable(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition &&
           definition->cure != PLEB_CONDITION_CURE_NONE;
}

const char *game_enemy_condition_name(pleb_enemy_condition condition)
{
    switch (condition) {
    case PLEB_ENEMY_NORMAL: return "READY";
    case PLEB_ENEMY_CONFUSED: return "CONFUSED";
    case PLEB_ENEMY_ASLEEP: return "ASLEEP";
    case PLEB_ENEMY_SURRENDERED: return "SURRENDER";
    case PLEB_ENEMY_DEFEATED: return "DEFEATED";
    }
    return "?";
}

const char *game_target_mode_name(pleb_target_mode mode)
{
    switch (mode) {
    case PLEB_TARGET_SELF: return "SELF";
    case PLEB_TARGET_ONE_ALLY: return "ONE ALLY";
    case PLEB_TARGET_ALL_ALLIES: return "ALL ALLIES";
    case PLEB_TARGET_ONE_ENEMY: return "ONE ENEMY";
    case PLEB_TARGET_ENEMY_GROUP: return "ENEMY GROUP";
    case PLEB_TARGET_ALL_ENEMIES: return "ALL ENEMIES";
    case PLEB_TARGET_RANDOM: return "RANDOM";
    case PLEB_TARGET_NONE: return "NO TARGET";
    case PLEB_TARGET_MODE_COUNT: break;
    }
    return "?";
}

const char *game_vital_state_name(pleb_vital_state state)
{
    switch (state) {
    case PLEB_VITAL_READY: return "READY";
    case PLEB_VITAL_MORTAL: return "MORTAL";
    case PLEB_VITAL_UNCONSCIOUS: return "UNCONSCIOUS";
    }
    return "?";
}

const char *game_rolling_hp_phase_name(pleb_rolling_hp_phase phase)
{
    switch (phase) {
    case PLEB_ROLLING_HP_OUTSIDE_BATTLE: return "OUTSIDE";
    case PLEB_ROLLING_HP_COMMAND: return "COMMAND";
    case PLEB_ROLLING_HP_MESSAGE: return "MESSAGE";
    case PLEB_ROLLING_HP_ANIMATION: return "ANIMATION";
    case PLEB_ROLLING_HP_ENEMY: return "ENEMY";
    case PLEB_ROLLING_HP_TRANSITION: return "TRANSITION";
    case PLEB_ROLLING_HP_PHASE_COUNT: break;
    }
    return "?";
}

const char *game_encounter_advantage_name(pleb_encounter_advantage advantage)
{
    switch (advantage) {
    case PLEB_ADVANTAGE_NORMAL: return "EVEN OPENING";
    case PLEB_ADVANTAGE_PARTY: return "PARTY OPENING";
    case PLEB_ADVANTAGE_ENEMY: return "ENEMY AMBUSH";
    case PLEB_ADVANTAGE_COUNT: break;
    }
    return "?";
}

const char *game_field_enemy_mode_name(pleb_field_enemy_mode mode)
{
    switch (mode) {
    case PLEB_FIELD_IDLE: return "IDLE";
    case PLEB_FIELD_PATROL: return "PATROL";
    case PLEB_FIELD_NOTICE: return "NOTICE";
    case PLEB_FIELD_CHASE: return "CHASE";
    case PLEB_FIELD_FLEE: return "FLEE";
    case PLEB_FIELD_RETURN: return "RETURN";
    case PLEB_FIELD_DESPAWN: return "DESPAWN";
    case PLEB_FIELD_MODE_COUNT: break;
    }
    return "?";
}

const char *game_formation_name(pleb_formation_row row)
{
    switch (row) {
    case PLEB_FORMATION_FRONT: return "FRONT";
    case PLEB_FORMATION_BACK: return "BACK";
    case PLEB_FORMATION_COUNT: break;
    }
    return "?";
}

const char *game_movement_mode_name(pleb_movement_mode mode)
{
    const pleb_movement_mode_def *definition =
        pleb_movement_mode_definition((int)mode);
    return definition ? definition->name : "?";
}

const char *game_service_action_name(pleb_service_action action)
{
    switch (action) {
    case PLEB_SERVICE_PRIMARY: return "PRIMARY";
    case PLEB_SERVICE_SECONDARY: return "SECONDARY";
    case PLEB_SERVICE_TERTIARY: return "TERTIARY";
    case PLEB_SERVICE_HELP: return "HELP";
    case PLEB_SERVICE_ACTION_COUNT: break;
    }
    return "?";
}

pleb_vital_state game_member_vital_state(const game_state *game,
                                         int party_index)
{
    const pleb_party_member *member;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return PLEB_VITAL_UNCONSCIOUS;
    member = &game->party[party_index];
    if (member->hp <= 0) return PLEB_VITAL_UNCONSCIOUS;
    if (member->target_hp <= 0) return PLEB_VITAL_MORTAL;
    return PLEB_VITAL_READY;
}

pleb_rolling_hp_phase game_rolling_hp_phase(const game_state *game)
{
    if (!game || !pb_mode_is_battle(game->mode))
        return PLEB_ROLLING_HP_OUTSIDE_BATTLE;
    if (game->transition_ticks > 0)
        return PLEB_ROLLING_HP_TRANSITION;
    if (game->enemy_attack_ticks > 0)
        return PLEB_ROLLING_HP_ENEMY;
    if (game->standard_attack_ticks > 0)
        return PLEB_ROLLING_HP_ANIMATION;
    if (game->flash_ticks > 0)
        return PLEB_ROLLING_HP_MESSAGE;
    return PLEB_ROLLING_HP_COMMAND;
}

bool game_rolling_hp_phase_advances(pleb_rolling_hp_phase phase)
{
    switch (phase) {
    case PLEB_ROLLING_HP_OUTSIDE_BATTLE:
    case PLEB_ROLLING_HP_COMMAND:
    case PLEB_ROLLING_HP_MESSAGE:
    case PLEB_ROLLING_HP_ANIMATION:
    case PLEB_ROLLING_HP_ENEMY:
    case PLEB_ROLLING_HP_TRANSITION:
        return true;
    case PLEB_ROLLING_HP_PHASE_COUNT:
        break;
    }
    return false;
}

const char *game_area_name(const game_state *game)
{
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    return area ? area->name : "NOWHERE";
}

int game_member_stat_at_level(int party_index, pleb_stat stat, int level)
{
    const pleb_member_def *definition = pleb_member(party_index);
    if (!definition || stat < PLEB_STAT_OFFENSE ||
        stat >= PLEB_STAT_COUNT || level < 1 ||
        level > PLEB_PROGRESSION.max_level)
        return 0;
    return pleb_growth_value(&definition->stats[stat], level);
}

int game_member_stat(const game_state *game, int party_index,
                     pleb_stat stat)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return game_member_stat_at_level(
        party_index, stat, game->party[party_index].level);
}

int pb_member_max_hp(int index, int level)
{
    const pleb_member_def *definition = pleb_member(index);
    int vitality =
        game_member_stat_at_level(index, PLEB_STAT_VITALITY, level);
    if (!definition || vitality < 1) return 0;
    return definition->hp_base +
           definition->hp_per_vitality * vitality;
}

int pb_member_max_pp(int index, int level)
{
    const pleb_member_def *definition = pleb_member(index);
    int intellect =
        game_member_stat_at_level(index, PLEB_STAT_INTELLECT, level);
    if (!definition || intellect < 1) return 0;
    return definition->pp_base +
           definition->pp_per_intellect * intellect;
}

static int item_attack(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->power : 0;
}

static int item_defense(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->defense : 0;
}

static int item_accuracy(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->accuracy : 0;
}

static int item_evasion(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->evasion : 0;
}

static int item_resistance(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->resistance : 0;
}

static uint32_t item_condition_immunities(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->condition_immunities : UINT32_C(0);
}

int pb_member_attack_bonus(const pleb_party_member *member)
{
    return item_attack(member->weapon) + item_attack(member->body) +
           item_attack(member->head) + item_attack(member->charm);
}

static int member_defense_bonus(const pleb_party_member *member)
{
    return item_defense(member->weapon) + item_defense(member->body) +
           item_defense(member->head) + item_defense(member->charm);
}

int pb_member_accuracy_bonus(const pleb_party_member *member)
{
    return item_accuracy(member->weapon) +
           item_accuracy(member->body) +
           item_accuracy(member->head) +
           item_accuracy(member->charm);
}

static int member_evasion_bonus(const pleb_party_member *member)
{
    return item_evasion(member->weapon) +
           item_evasion(member->body) +
           item_evasion(member->head) +
           item_evasion(member->charm);
}

static int member_resistance_bonus(const pleb_party_member *member)
{
    return item_resistance(member->weapon) +
           item_resistance(member->body) +
           item_resistance(member->head) +
           item_resistance(member->charm);
}

static uint32_t member_condition_immunities(
    const pleb_party_member *member)
{
    if (!member) return UINT32_C(0);
    return item_condition_immunities(member->weapon) |
           item_condition_immunities(member->body) |
           item_condition_immunities(member->head) |
           item_condition_immunities(member->charm);
}

int game_member_accuracy(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    result = 75 +
             game_member_stat(game, party_index, PLEB_STAT_LUCK) +
             member->bond / 2 +
             pb_member_accuracy_bonus(member);
    result += pb_condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return pb_clamp_int(result, 25, 100);
}

int game_member_evasion(const game_state *game, int party_index)
{
    const pleb_member_def *definition;
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    definition = pleb_member(party_index);
    if (!definition) return 0;
    member = &game->party[party_index];
    result =
             game_member_stat(game, party_index, PLEB_STAT_LUCK) / 2 +
             game_member_stat(game, party_index, PLEB_STAT_SPEED) / 8 +
             definition->evasion_bias + member->bond / 2 +
             member_evasion_bonus(member);
    result += pb_condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return pb_clamp_int(result, 0, 75);
}

int game_member_offense(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return pb_maximum_int(
        0,
        game_member_stat(game, party_index, PLEB_STAT_OFFENSE) +
        pb_member_attack_bonus(&game->party[party_index]));
}

int game_member_defense(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return pb_maximum_int(
        0,
        game_member_stat(game, party_index, PLEB_STAT_DEFENSE) +
        member_defense_bonus(&game->party[party_index]));
}

int game_member_speed(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    const pleb_condition_def *condition;
    int speed;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    speed =
        game_member_stat(game, party_index, PLEB_STAT_SPEED) +
        member->bond / 2;
    condition = pleb_condition_definition(member->condition);
    if (condition &&
        (condition->effect == PLEB_CONDITION_EFFECT_FIELD_CONTROL ||
         condition->effect == PLEB_CONDITION_EFFECT_CHILL))
        speed -= condition->magnitude;
    return pb_maximum_int(1, speed);
}

int game_member_resistance(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    result =
             game_member_stat(game, party_index, PLEB_STAT_RESISTANCE) +
             member->bond +
             member_resistance_bonus(member);
    result += pb_condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE) * 2;
    return pb_clamp_int(result, 0, 90);
}

int game_member_critical_chance(const game_state *game, int party_index,
                                int timing_grade)
{
    const pleb_party_member *member;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        timing_grade < 0 || timing_grade > 2)
        return 0;
    if (timing_grade == 2) return 100;
    member = &game->party[party_index];
    return pb_clamp_int(
        5 +
        game_member_stat(game, party_index, PLEB_STAT_NERVE) / 2 +
        member->bond + pb_member_accuracy_bonus(member) / 2 +
        timing_grade * 8,
        5, 35);
}

int game_member_survival_chance(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return pb_clamp_int(
        game_member_stat(game, party_index, PLEB_STAT_NERVE) / 2,
        0, 30);
}

int game_member_xp_to_next(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int required;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    if (member->level >= PLEB_PROGRESSION.max_level) return 0;
    required = pleb_xp_for_level(member->level);
    return pb_maximum_int(0, required - member->xp);
}

bool game_member_condition_immune(const game_state *game, int party_index,
                                  pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    uint32_t bit;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        !definition || !definition->resistible)
        return false;
    bit = UINT32_C(1) << (unsigned int)condition;
    return (member_condition_immunities(&game->party[party_index]) & bit) != 0u;
}

static pleb_equipment_slot equipment_slot_for_kind(pleb_item_kind kind)
{
    switch (kind) {
    case PLEB_ITEM_WEAPON: return PLEB_EQUIPMENT_WEAPON;
    case PLEB_ITEM_BODY: return PLEB_EQUIPMENT_BODY;
    case PLEB_ITEM_HEAD: return PLEB_EQUIPMENT_HEAD;
    case PLEB_ITEM_CHARM: return PLEB_EQUIPMENT_CHARM;
    case PLEB_ITEM_CONSUMABLE:
    case PLEB_ITEM_KEY:
        break;
    }
    return PLEB_EQUIPMENT_NONE;
}

int *pb_member_equipment_slot(pleb_party_member *member,
                                  pleb_equipment_slot slot)
{
    if (!member) return NULL;
    switch (slot) {
    case PLEB_EQUIPMENT_WEAPON: return &member->weapon;
    case PLEB_EQUIPMENT_BODY: return &member->body;
    case PLEB_EQUIPMENT_HEAD: return &member->head;
    case PLEB_EQUIPMENT_CHARM: return &member->charm;
    case PLEB_EQUIPMENT_NONE:
    case PLEB_EQUIPMENT_SLOT_COUNT:
        break;
    }
    return NULL;
}

const char *game_equipment_slot_name(pleb_equipment_slot slot)
{
    switch (slot) {
    case PLEB_EQUIPMENT_WEAPON: return "WEAPON";
    case PLEB_EQUIPMENT_BODY: return "BODY";
    case PLEB_EQUIPMENT_HEAD: return "HEAD";
    case PLEB_EQUIPMENT_CHARM: return "CHARM";
    case PLEB_EQUIPMENT_NONE: return "NONE";
    case PLEB_EQUIPMENT_SLOT_COUNT: break;
    }
    return "?";
}

bool game_equipment_preview(const game_state *game, int owner, int item,
                            pleb_equipment_preview *preview)
{
    const pleb_item_def *definition = pleb_item(item);
    pleb_equipment_slot slot;
    game_state simulated;
    int *simulated_slot;
    if (!game || !preview || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT)
        return false;
    slot = equipment_slot_for_kind(definition->kind);
    if (slot == PLEB_EQUIPMENT_NONE) return false;
    (void)memset(preview, 0, sizeof *preview);
    preview->slot = slot;
    simulated = *game;
    simulated_slot = pb_member_equipment_slot(
        &simulated.party[owner], slot);
    if (!simulated_slot) return false;
    preview->equipped_item = *simulated_slot;
    preview->owned =
        game_inventory_quantity(game, owner, item) > 0;
    preview->eligible =
        (definition->eligible_members &
         (UINT32_C(1) << (unsigned int)owner)) != 0u;
    preview->attack_before =
        game_member_stat(game, owner, PLEB_STAT_OFFENSE) +
        pb_member_attack_bonus(&game->party[owner]);
    preview->defense_before =
        game_member_defense(game, owner);
    preview->accuracy_before =
        game_member_accuracy(game, owner);
    preview->evasion_before =
        game_member_evasion(game, owner);
    preview->resistance_before =
        game_member_resistance(game, owner);
    preview->immunities_before =
        member_condition_immunities(&game->party[owner]);
    *simulated_slot = item;
    preview->attack_after =
        game_member_stat(&simulated, owner, PLEB_STAT_OFFENSE) +
        pb_member_attack_bonus(&simulated.party[owner]);
    preview->defense_after =
        game_member_defense(&simulated, owner);
    preview->accuracy_after =
        game_member_accuracy(&simulated, owner);
    preview->evasion_after =
        game_member_evasion(&simulated, owner);
    preview->resistance_after =
        game_member_resistance(&simulated, owner);
    preview->immunities_after =
        member_condition_immunities(&simulated.party[owner]);
    if (preview->owned &&
        pb_inventory_remove(&simulated, owner, item, 1) &&
        (preview->equipped_item < 0 ||
         pb_inventory_add(
             &simulated, owner, preview->equipped_item, 1)))
        preview->return_fits = true;
    return true;
}

static bool psi_unlocked(const game_state *game,
                         const pleb_party_member *member,
                         const pleb_psi_def *power)
{
    return game && member && power &&
           member->level >= power->unlock_level &&
           member->bond >= power->unlock_bond &&
           game->story_stage >= power->unlock_stage;
}

bool game_role_technique_unlocked(
    const game_state *game, int technique_index)
{
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    const pleb_party_member *member;
    if (!game || !technique ||
        technique->owner < 0 ||
        technique->owner >= PLEB_PARTY_COUNT)
        return false;
    member = &game->party[technique->owner];
    return member->level >= technique->unlock_level &&
           member->bond >= technique->unlock_bond &&
           game->story_stage >= technique->unlock_stage;
}

bool game_role_technique_usable(
    const game_state *game, int technique_index)
{
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    return technique &&
           game_role_technique_unlocked(game, technique_index) &&
           (technique->required_item < 0 ||
            game_inventory_quantity(
                game, technique->owner,
                technique->required_item) > 0);
}

const char *game_selected_role_technique_name(const game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return "?";
    index = game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    return technique && technique->owner == game->active_member ?
           technique->name : "?";
}

void pb_refresh_member_psi(game_state *game, int member_index)
{
    pleb_party_member *member;
    size_t index;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT) return;
    member = &game->party[member_index];
    for (index = 0u; index < PLEB_PSI_COUNT && index < 32u; ++index)
        if (PLEB_PSI[index].owner == member_index &&
            psi_unlocked(game, member, &PLEB_PSI[index]))
            member->learned_psi |= UINT32_C(1) << (unsigned int)index;
    if (game->selected_psi[member_index] < 0 ||
        (size_t)game->selected_psi[member_index] >= PLEB_PSI_COUNT ||
        (member->learned_psi &
         (UINT32_C(1) << (unsigned int)game->selected_psi[member_index])) == 0u)
        game->selected_psi[member_index] = pleb_psi_for_member(member_index, 0);
}

void pb_refresh_party_psi(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        pb_refresh_member_psi(game, index);
}

int pb_first_learned_power_for_context(
    const game_state *game, int member_index, pleb_power_context context)
{
    size_t index;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT)
        return -1;
    for (index = 0u; index < PLEB_PSI_COUNT && index < 32u; ++index)
        if (PLEB_PSI[index].owner == member_index &&
            pb_psi_allows_context(&PLEB_PSI[index], context) &&
            (game->party[member_index].learned_psi &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0))
            return (int)index;
    return -1;
}

const char *game_selected_psi_name(const game_state *game)
{
    const pleb_psi_def *power;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return "NO PSI";
    power = pleb_psi(game->selected_psi[game->active_member]);
    return power ? power->name : "NO PSI";
}

bool pb_party_conscious(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            return true;
    return false;
}

int pb_first_conscious(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            return index;
    return -1;
}

int pb_first_joined(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            return index;
    return -1;
}

int pb_next_joined(const game_state *game, int after, int direction)
{
    int offset;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int index =
            (after + direction * offset) % PLEB_PARTY_COUNT;
        if (index < 0) index += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            return index;
    }
    return after;
}

int pb_joined_front_count(const game_state *game)
{
    int count = 0;
    int index;
    if (!game) return 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->formation[index] == PLEB_FORMATION_FRONT)
            count++;
    return count;
}

static void ensure_joined_front(game_state *game)
{
    int member;
    if (!game || pb_joined_front_count(game) > 0) return;
    member = pb_first_joined(game);
    if (member >= 0) game->formation[member] = PLEB_FORMATION_FRONT;
}

bool game_party_join(game_state *game, int member_index)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    uint32_t member_bit;
    int trail_count;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT ||
        pb_mode_is_battle(game->mode))
        return false;
    pb_ensure_follower_leader_synced(game);
    member_bit = UINT32_C(1) << (unsigned int)member_index;
    if ((game->joined_mask & member_bit) != 0u) return true;
    trail_count = pb_capture_follower_trail(game, trail);
    game->joined_mask |= member_bit;
    ensure_joined_front(game);
    pb_realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_party_leave(game_state *game, int member_index)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    uint32_t member_bit;
    int replacement;
    int trail_count;
    if (!game || member_index <= PLEB_ROLE_KID ||
        member_index >= PLEB_PARTY_COUNT ||
        pb_mode_is_battle(game->mode))
        return false;
    pb_ensure_follower_leader_synced(game);
    member_bit = UINT32_C(1) << (unsigned int)member_index;
    if ((game->joined_mask & member_bit) == 0u) return false;
    trail_count = pb_capture_follower_trail(game, trail);
    game->joined_mask &= ~member_bit;
    replacement = pb_first_joined(game);
    if (replacement < 0 || pb_first_conscious(game) < 0) {
        game->joined_mask |= member_bit;
        return false;
    }
    if (game->active_member == member_index)
        game->active_member = pb_first_conscious(game);
    if (game->active_member < 0) game->active_member = replacement;
    if (game->selected_party == member_index)
        game->selected_party = replacement;
    if (game->inventory_owner == member_index)
        game->inventory_owner = replacement;
    if (game->inventory_target == member_index)
        game->inventory_target = replacement;
    if (game->service_owner == member_index)
        game->service_owner = replacement;
    if (game->inventory_verb == PLEB_INVENTORY_GIVE &&
        game->inventory_target == game->inventory_owner)
        game->inventory_target =
            pb_next_joined(game, game->inventory_owner, 1);
    ensure_joined_front(game);
    pb_realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_guest_join(game_state *game, pleb_guest_kind kind)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    int trail_count;
    if (!game || kind < PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ||
        kind >= PLEB_GUEST_KIND_COUNT ||
        pb_mode_is_battle(game->mode))
        return false;
    pb_ensure_follower_leader_synced(game);
    trail_count = pb_capture_follower_trail(game, trail);
    if (game->guest.kind != kind) {
        game->guest.kind = kind;
        game->guest.max_hp = 48 + (int)kind * 8;
        game->guest.hp = game->guest.max_hp;
        game->guest.assists = 0u;
    }
    game->guest.active = true;
    pb_realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_guest_leave(game_state *game)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    int trail_count;
    if (!game || !game->guest.active ||
        pb_mode_is_battle(game->mode))
        return false;
    pb_ensure_follower_leader_synced(game);
    trail_count = pb_capture_follower_trail(game, trail);
    game->guest.active = false;
    pb_realign_follower_membership(game, trail, trail_count);
    return true;
}

int pb_lowest_target_hp(const game_state *game)
{
    int result = -1;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) == 0u ||
            member->hp <= 0)
            continue;
        if (result < 0 || member->target_hp * game->party[result].max_hp <
                          game->party[result].target_hp * member->max_hp)
            result = index;
    }
    return result;
}

int pb_first_unconscious(const game_state *game)
{
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp <= 0)
            return index;
    return -1;
}

bool pb_level_member(pleb_party_member *member, int index)
{
    bool leveled = false;
    while (member->level < PLEB_PROGRESSION.max_level) {
        int required = pleb_xp_for_level(member->level);
        int old_hp = member->max_hp;
        int old_pp = member->max_pp;
        if (required < 1 || member->xp < required) break;
        member->xp -= required;
        member->level++;
        member->max_hp = pb_member_max_hp(index, member->level);
        member->max_pp = pb_member_max_pp(index, member->level);
        member->target_hp = pb_minimum_int(member->max_hp,
                                        member->target_hp +
                                        member->max_hp - old_hp + 7);
        member->hp = pb_minimum_int(member->max_hp,
                                 member->hp + member->max_hp - old_hp + 7);
        member->pp = pb_minimum_int(member->max_pp,
                                 member->pp + member->max_pp - old_pp + 3);
        leveled = true;
    }
    if (member->level >= PLEB_PROGRESSION.max_level)
        member->xp = 0;
    return leveled;
}

void pb_recover_party(game_state *game)
{
    const pleb_area_def *area;
    bool defeated =
        game->mode == GAME_MODE_ENCOUNTER || !pb_party_conscious(game);
    int lost_cash = defeated ? game->cash / 2 : 0;
    int index;
    if (defeated && game->campaign_program >= 0 &&
        game->campaign_pc > 0) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if (program && game->campaign_pc <= program->instruction_count &&
            program->instructions[
                game->campaign_pc - 1].opcode == PLEB_CAMPAIGN_BATTLE)
            game->campaign_pc--;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member->hp = pb_maximum_int(1, member->max_hp / 2);
        member->target_hp = member->hp;
        member->pp = member->max_pp / 2;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
    }
    if (game->guest.active)
        game->guest.hp = pb_maximum_int(1, game->guest.max_hp / 2);
    game->active_member = pb_first_conscious(game);
    game->selected_party = game->active_member;
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->encounter_group = -1;
    game->scripted_battle_object = -1;
    pb_clear_field_encounter(game);
    pb_clear_battle_order(game);
    pb_clear_battle_defenses(game);
    pb_clear_battle_log(game);
    pb_clear_standard_attack(game);
    if (defeated) {
        game->last_battle_outcome = PLEB_BATTLE_OUTCOME_DEFEAT;
        game->cash -= lost_cash;
        game->defeat_count++;
    }
    area = pleb_area(game->checkpoint_area);
    if (area &&
        pb_tile_walkable_for_game(
            game, game->checkpoint_area,
            game->checkpoint_x, game->checkpoint_y))
        (void)pb_transition_party(
            game, game->checkpoint_area,
            game->checkpoint_x, game->checkpoint_y);
    else {
        area = pleb_area(game->area);
        if (area)
            (void)pb_transition_party(
                game, game->area, area->start_x, area->start_y);
        else
            pb_rejoin_followers(game);
    }
    if (!area)
        pb_rejoin_followers(game);
    if (defeated)
        (void)snprintf(
            game->message, sizeof game->message,
            "Mom restores the party at its checkpoint; $%d cash is lost. Bank and stored goods stay safe.",
            lost_cash);
    else
        pb_set_message(game, "The party regroups at its last safe checkpoint.");
    if (defeated && game->campaign_program >= 0) {
        game->mode = GAME_MODE_CAMPAIGN;
        pb_set_message(
            game,
            "The party regroups. Enter retries the unfinished event battle.");
    }
}

game_event pb_set_selected_formation(game_state *game,
                                         pleb_formation_row row)
{
    int member;
    if (!game || game->mode != GAME_MODE_FORMATION ||
        row < PLEB_FORMATION_FRONT || row >= PLEB_FORMATION_COUNT)
        return GAME_EVENT_NONE;
    member = game->selected_party;
    if (member < 0 || member >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)member)) == 0u)
        return GAME_EVENT_NONE;
    if (game->formation[member] == row) {
        (void)snprintf(game->message, sizeof game->message,
                       "%s remains in %s.",
                       game_custom_party_name(game, member),
                       game_formation_name(row));
        return GAME_EVENT_CONFIRM;
    }
    if (row == PLEB_FORMATION_BACK &&
        game->formation[member] == PLEB_FORMATION_FRONT &&
        pb_joined_front_count(game) <= 1) {
        pb_set_message(game, "At least one joined friend must hold the FRONT.");
        return GAME_EVENT_ERROR;
    }
    game->formation[member] = row;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s moves to %s: %s.",
        game_custom_party_name(game, member), game_formation_name(row),
        row == PLEB_FORMATION_FRONT ?
        "full Bash, three shares of enemy attention" :
        "three-quarter Bash, three-quarter incoming damage");
    return GAME_EVENT_PARTY;
}

game_event game_toggle_formation(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_FORMATION) {
        game->mode = game->return_mode;
        pb_set_message(game, "Formation locked in for the next complaint.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0)
        return GAME_EVENT_NONE;
    if (game->selected_party < 0 ||
        game->selected_party >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)game->selected_party)) == 0u)
        game->selected_party = pb_first_joined(game);
    if (game->selected_party < 0) return GAME_EVENT_ERROR;
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_FORMATION;
    pb_set_message(game, "UP/DOWN friend, LEFT FRONT, RIGHT BACK, ENTER swaps.");
    return GAME_EVENT_CONFIRM;
}

game_event game_formation_move(game_state *game, int dx, int dy)
{
    if (!game || game->mode != GAME_MODE_FORMATION)
        return GAME_EVENT_NONE;
    if (dy != 0) {
        const pleb_member_def *definition;
        game->selected_party = pb_next_joined(
            game, game->selected_party, dy > 0 ? 1 : -1);
        definition = pleb_member(game->selected_party);
        (void)snprintf(game->message, sizeof game->message,
                       "%s in %s // %s",
                       game_custom_party_name(
                           game, game->selected_party),
                       game_formation_name(
                           game->formation[game->selected_party]),
                       definition ? definition->field_trait :
                       "No field trait.");
        return GAME_EVENT_CONFIRM;
    }
    if (dx != 0)
        return pb_set_selected_formation(
            game, dx < 0 ? PLEB_FORMATION_FRONT : PLEB_FORMATION_BACK);
    return GAME_EVENT_NONE;
}

game_event game_toggle_accessibility(game_state *game, int option)
{
    if (!game) return GAME_EVENT_NONE;
    if (option == 0) {
        game->reduced_motion = !game->reduced_motion;
        pb_set_message(game, game->reduced_motion ?
                    "Reduced motion enabled." : "Reduced motion disabled.");
    } else if (option == 1) {
        game->high_contrast = !game->high_contrast;
        pb_set_message(game, game->high_contrast ?
                    "High contrast enabled." : "High contrast disabled.");
    } else if (option == 2) {
        game->timing_assist = !game->timing_assist;
        pb_set_message(game, game->timing_assist ?
                    "Timing assist enabled." : "Timing assist disabled.");
    } else {
        return GAME_EVENT_NONE;
    }
    return GAME_EVENT_CONFIRM;
}
