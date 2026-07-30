#include "content.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "cinematics.h"
#include "generated_campaign.h"

static bool close_to(int left_x, int left_y, int right_x, int right_y)
{
    int dx = left_x - right_x;
    int dy = left_y - right_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx + dy <= 1;
}

const pleb_member_def *pleb_member(int index)
{
    return index >= 0 && (size_t)index < PLEB_MEMBER_COUNT ?
           &PLEB_MEMBERS[index] : NULL;
}

const pleb_role_technique_def *pleb_role_technique(int index)
{
    return index >= 0 &&
           (size_t)index < PLEB_ROLE_TECHNIQUE_DATA_COUNT ?
           &PLEB_ROLE_TECHNIQUES[index] : NULL;
}

int pleb_role_technique_for_member(int member, int ordinal)
{
    size_t index;
    int found = 0;
    for (index = 0u; index < PLEB_ROLE_TECHNIQUE_DATA_COUNT; ++index) {
        if (PLEB_ROLE_TECHNIQUES[index].owner != member) continue;
        if (found == ordinal) return (int)index;
        found++;
    }
    return -1;
}

int pleb_role_technique_count_for_member(int member)
{
    size_t index;
    int count = 0;
    for (index = 0u; index < PLEB_ROLE_TECHNIQUE_DATA_COUNT; ++index)
        if (PLEB_ROLE_TECHNIQUES[index].owner == member) count++;
    return count;
}

const pleb_condition_def *pleb_condition_definition(
    pleb_condition condition)
{
    return condition >= PLEB_CONDITION_NONE &&
           (size_t)condition < PLEB_CONDITION_DATA_COUNT ?
           &PLEB_CONDITIONS[condition] : NULL;
}

int pleb_growth_value(const pleb_growth_curve *curve, int level)
{
    int64_t denominator;
    int64_t progress;
    int64_t numerator;
    int64_t result;
    int64_t span;
    int64_t step;
    if (!curve || PLEB_PROGRESSION.max_level < 2 ||
        level < 1 || level > PLEB_PROGRESSION.max_level)
        return 0;
    span = (int64_t)PLEB_PROGRESSION.max_level - INT64_C(1);
    step = (int64_t)level - INT64_C(1);
    denominator = span * span * INT64_C(100);
    progress =
        step * span * INT64_C(100) +
        (int64_t)curve->bend * step * (span - step);
    numerator = (int64_t)curve->gain * progress;
    result =
        (int64_t)curve->base +
        (numerator + denominator / INT64_C(2)) / denominator;
    return result >= 0 && result <= INT_MAX ? (int)result : 0;
}

int pleb_xp_for_level(int level)
{
    return pleb_growth_value(&PLEB_PROGRESSION.xp, level);
}

const pleb_area_def *pleb_area(int index)
{
    return index >= 0 && (size_t)index < PLEB_AREA_COUNT ?
           &PLEB_AREAS[index] : NULL;
}

const pleb_item_def *pleb_item(int index)
{
    return index >= 0 && (size_t)index < PLEB_ITEM_COUNT ?
           &PLEB_ITEMS[index] : NULL;
}

int pleb_item_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_ITEM_COUNT; ++index)
        if (strcmp(PLEB_ITEMS[index].id, id) == 0)
            return (int)index;
    return -1;
}

const pleb_psi_def *pleb_psi(int index)
{
    return index >= 0 && (size_t)index < PLEB_PSI_COUNT ?
           &PLEB_PSI[index] : NULL;
}

const pleb_enemy_ai_def *pleb_enemy_ai_profile(int index)
{
    return index >= 0 &&
           (size_t)index < PLEB_ENEMY_AI_PROFILE_COUNT ?
           &PLEB_ENEMY_AI_PROFILES[index] : NULL;
}

const pleb_enemy_def *pleb_enemy(int index)
{
    return index >= 0 && (size_t)index < PLEB_ENEMY_COUNT ?
           &PLEB_ENEMIES[index] : NULL;
}

const pleb_battle_visual_def *pleb_battle_visual(int index)
{
    return index >= 0 && (size_t)index < PLEB_BATTLE_VISUAL_COUNT ?
           &PLEB_BATTLE_VISUALS[index] : NULL;
}

const pleb_group_def *pleb_group(int index)
{
    return index >= 0 && (size_t)index < PLEB_GROUP_COUNT ?
           &PLEB_GROUPS[index] : NULL;
}

const pleb_field_enemy_def *pleb_field_enemy(int index)
{
    return index >= 0 && (size_t)index < PLEB_FIELD_ENEMY_COUNT ?
           &PLEB_FIELD_ENEMIES[index] : NULL;
}

int pleb_field_enemy_group(int index, int story_stage)
{
    const pleb_field_enemy_def *field = pleb_field_enemy(index);
    int slot;
    if (!field || field->group_count < 1 ||
        field->group_count > PLEB_FIELD_GROUP_POOL_LIMIT)
        return -1;
    if (story_stage < 0) story_stage = 0;
    slot = story_stage % field->group_count;
    return field->groups[slot];
}

bool pleb_field_enemy_offers_group(int index, int group_index)
{
    const pleb_field_enemy_def *field = pleb_field_enemy(index);
    int slot;
    if (!field) return false;
    for (slot = 0; slot < field->group_count; ++slot)
        if (field->groups[slot] == group_index) return true;
    return false;
}

const pleb_movement_mode_def *pleb_movement_mode_definition(int index)
{
    return index >= 0 &&
           (size_t)index < PLEB_MOVEMENT_MODE_DATA_COUNT ?
           &PLEB_MOVEMENT_MODES[index] : NULL;
}

const pleb_hazard_def *pleb_hazard_for_tile(char tile)
{
    size_t index;
    for (index = 0u; index < PLEB_HAZARD_COUNT; ++index)
        if (PLEB_HAZARDS[index].tile == tile)
            return &PLEB_HAZARDS[index];
    return NULL;
}

const pleb_object_def *pleb_object(int index)
{
    return index >= 0 && (size_t)index < PLEB_OBJECT_COUNT ?
           &PLEB_OBJECTS[index] : NULL;
}

int pleb_object_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if (strcmp(PLEB_OBJECTS[index].id, id) == 0)
            return (int)index;
    return -1;
}

bool pleb_object_position(
    const pleb_object_def *object, uint64_t object_flags,
    int *x, int *y)
{
    bool moved;
    if (!object || !x || !y) return false;
    moved = (object->roles & PLEB_OBJECT_ROLE_MOVEMENT) != UINT32_C(0) &&
            object->flag >= 0 && object->flag < 64 &&
            (object_flags &
             (UINT64_C(1) << (unsigned int)object->flag)) != UINT64_C(0);
    *x = moved ? object->move_x : object->x;
    *y = moved ? object->move_y : object->y;
    return true;
}

int pleb_object_near_state(
    int area, int x, int y, uint64_t object_flags)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        int object_x;
        int object_y;
        if (object->area == area &&
            pleb_object_position(
                object, object_flags, &object_x, &object_y) &&
            close_to(x, y, object_x, object_y))
            return (int)index;
    }
    return -1;
}

int pleb_object_near(int area, int x, int y)
{
    return pleb_object_near_state(area, x, y, UINT64_C(0));
}

const pleb_campaign_milestone_def *pleb_campaign_milestone(int index)
{
    return index >= 0 &&
           (size_t)index < PLEB_CAMPAIGN_MILESTONE_COUNT ?
           &PLEB_CAMPAIGN_MILESTONES[index] : NULL;
}

int pleb_campaign_milestone_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_CAMPAIGN_MILESTONE_COUNT; ++index)
        if (strcmp(PLEB_CAMPAIGN_MILESTONES[index].id, id) == 0)
            return (int)index;
    return -1;
}

const pleb_campaign_program_def *pleb_campaign_program(int index)
{
    return index >= 0 && (size_t)index < PLEB_CAMPAIGN_PROGRAM_COUNT ?
           &PLEB_CAMPAIGN_PROGRAMS[index] : NULL;
}

int pleb_campaign_program_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_CAMPAIGN_PROGRAM_COUNT; ++index)
        if (strcmp(PLEB_CAMPAIGN_PROGRAMS[index].id, id) == 0)
            return (int)index;
    return -1;
}

const pleb_campaign_overlay_def *pleb_campaign_overlay(int index)
{
    return index >= 0 && (size_t)index < PLEB_CAMPAIGN_OVERLAY_COUNT ?
           &PLEB_CAMPAIGN_OVERLAYS[index] : NULL;
}

int pleb_psi_for_member(int member, int ordinal)
{
    size_t index;
    int found = 0;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index) {
        if (PLEB_PSI[index].owner != member) continue;
        if (found == ordinal) return (int)index;
        found++;
    }
    return -1;
}

int pleb_psi_count_for_member(int member)
{
    size_t index;
    int count = 0;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index)
        if (PLEB_PSI[index].owner == member) count++;
    return count;
}

const char *pleb_attack_kind_name(pleb_attack_kind kind)
{
    switch (kind) {
    case PLEB_ATTACK_PHYSICAL: return "PHYSICAL";
    case PLEB_ATTACK_ABILITY: return "ABILITY";
    case PLEB_ATTACK_KIND_COUNT: break;
    }
    return "?";
}

const char *pleb_dispel_kind_name(pleb_dispel_kind kind)
{
    switch (kind) {
    case PLEB_DISPEL_NONE: return "NONE";
    case PLEB_DISPEL_PHYSICAL: return "PHYSICAL";
    case PLEB_DISPEL_ABILITY: return "ABILITY";
    case PLEB_DISPEL_ALL: return "ALL";
    case PLEB_DISPEL_KIND_COUNT: break;
    }
    return "?";
}

bool pleb_content_validate(char *error, size_t error_size)
{
    const char *message = NULL;
    size_t index;
    uint32_t represented_families = UINT32_C(0);
    uint32_t represented_policies = UINT32_C(0);
    uint32_t condition_sources = UINT32_C(0);
    uint32_t represented_area_kinds = UINT32_C(0);
    uint32_t represented_environments = UINT32_C(0);
    uint32_t represented_enemy_targets = UINT32_C(0);
    uint32_t represented_enemy_actions = UINT32_C(0);
    uint32_t represented_defeat_effects = UINT32_C(0);
    uint32_t used_enemy_ai_profiles = UINT32_C(0);
    uint32_t used_battle_visuals = UINT32_C(0);
    uint32_t arc_region_mask = UINT32_C(0);
    uint32_t major_region_mask = UINT32_C(0);
    uint32_t represented_object_roles = UINT32_C(0);
    size_t major_region_count = 0u;
    size_t public_interior_count = 0u;
    int arc_count = 0;
    int power_categories[PLEB_POWER_CATEGORY_COUNT] = {0};
    int power_owners[PLEB_PARTY_COUNT] = {0};
    bool four_tier_power_family = false;
    int row;
    if (PLEB_MEMBER_COUNT != PLEB_PARTY_COUNT ||
        PLEB_PROGRESSION.max_level != PLEB_MAX_LEVEL ||
        PLEB_AREA_COUNT < 12u ||
        PLEB_AREA_COUNT > PLEB_MAX_AREAS ||
        PLEB_ITEM_COUNT != PLEB_INVENTORY_COUNT ||
        PLEB_ROLE_TECHNIQUE_DATA_COUNT !=
            (size_t)PLEB_ROLE_TECHNIQUE_COUNT ||
        PLEB_PSI_COUNT != 32u ||
        PLEB_ENEMY_AI_PROFILE_COUNT <
            (size_t)PLEB_ENEMY_TARGET_POLICY_COUNT ||
        PLEB_ENEMY_AI_PROFILE_COUNT > 32u ||
        PLEB_ENEMY_COUNT < 8u ||
        PLEB_BATTLE_VISUAL_COUNT == 0u ||
        PLEB_BATTLE_VISUAL_COUNT > 32u ||
        PLEB_GROUP_COUNT < 6u ||
        PLEB_FIELD_ENEMY_COUNT != PLEB_FIELD_ENEMY_SLOTS ||
        PLEB_MOVEMENT_MODE_DATA_COUNT != PLEB_MOVEMENT_MODE_COUNT ||
        PLEB_CONDITION_DATA_COUNT != (size_t)PLEB_CONDITION_COUNT ||
        PLEB_HAZARD_COUNT < 3u ||
        PLEB_OBJECT_COUNT < 12u ||
        PLEB_CAMPAIGN_FLAG_COUNT > PLEB_CAMPAIGN_FLAG_LIMIT ||
        PLEB_CAMPAIGN_VARIABLE_COUNT == 0u ||
        PLEB_CAMPAIGN_VARIABLE_COUNT > PLEB_CAMPAIGN_VARIABLE_LIMIT ||
        PLEB_CAMPAIGN_MILESTONE_COUNT !=
            PLEB_CAMPAIGN_MILESTONE_LIMIT ||
        PLEB_CAMPAIGN_PROGRAM_COUNT !=
            PLEB_CAMPAIGN_MILESTONE_LIMIT ||
        PLEB_CAMPAIGN_OVERLAY_COUNT == 0u)
        message = "compiled campaign is incomplete";
    for (index = 0u;
         !message && index < PLEB_CONDITION_DATA_COUNT;
         ++index) {
        const pleb_condition_def *condition = &PLEB_CONDITIONS[index];
        uint32_t valid_contexts =
            PLEB_CONDITION_BATTLE | PLEB_CONDITION_FIELD;
        uint32_t valid_ticks =
            PLEB_CONDITION_TICK_TURN |
            PLEB_CONDITION_TICK_ROUND |
            PLEB_CONDITION_TICK_STEP |
            PLEB_CONDITION_TICK_ACTION;
        bool neutral = index == (size_t)PLEB_CONDITION_NONE;
        bool beneficial = index == (size_t)PLEB_CONDITION_INSPIRED;
        if (!condition->id || !condition->name ||
            !condition->description ||
            (condition->contexts & ~valid_contexts) != UINT32_C(0) ||
            (condition->ticks & ~valid_ticks) != UINT32_C(0) ||
            condition->effect < PLEB_CONDITION_EFFECT_NONE ||
            condition->effect >= PLEB_CONDITION_EFFECT_COUNT ||
            condition->cure < PLEB_CONDITION_CURE_NONE ||
            condition->cure >= PLEB_CONDITION_CURE_COUNT ||
            condition->magnitude < 0 || condition->magnitude > 99 ||
            condition->period < 0 || condition->period > 99 ||
            (neutral &&
             (condition->contexts != UINT32_C(0) ||
              condition->ticks != UINT32_C(0) ||
              condition->effect != PLEB_CONDITION_EFFECT_NONE ||
              condition->cure != PLEB_CONDITION_CURE_NONE ||
              condition->resistible ||
              condition->magnitude != 0 ||
              condition->period != 0)) ||
            (beneficial &&
             (condition->effect != PLEB_CONDITION_EFFECT_INSPIRE ||
              condition->cure != PLEB_CONDITION_CURE_NONE ||
              condition->resistible)) ||
            (!neutral && !beneficial &&
             (condition->contexts == UINT32_C(0) ||
              condition->ticks == UINT32_C(0) ||
              condition->effect == PLEB_CONDITION_EFFECT_NONE ||
              condition->effect == PLEB_CONDITION_EFFECT_INSPIRE ||
              condition->cure == PLEB_CONDITION_CURE_NONE ||
              !condition->resistible ||
              condition->period < 1)))
            message = "compiled condition lifecycle metadata is invalid";
    }
    if (!message &&
        (PLEB_PROGRESSION.xp.base < 1 ||
         PLEB_PROGRESSION.xp.gain < 1 ||
         PLEB_PROGRESSION.xp.bend < -50 ||
         PLEB_PROGRESSION.xp.bend > 50 ||
         PLEB_PROGRESSION.unconscious_xp_percent < 0 ||
         PLEB_PROGRESSION.unconscious_xp_percent > 100 ||
         PLEB_PROGRESSION.catch_up_level_gap < 1 ||
         PLEB_PROGRESSION.catch_up_level_gap >= PLEB_MAX_LEVEL ||
         PLEB_PROGRESSION.catch_up_xp_percent <= 100 ||
         PLEB_PROGRESSION.catch_up_xp_percent > 200))
        message = "compiled progression policy is invalid";
    for (index = 0u; !message && index < PLEB_MEMBER_COUNT; ++index) {
        const pleb_member_def *member = &PLEB_MEMBERS[index];
        size_t other;
        int level;
        int stat;
        int previous_xp = 0;
        if (!member->id || !member->name || !member->role ||
            !member->command || !member->field_trait ||
            member->hp_base < 0 || member->hp_per_vitality < 1 ||
            member->pp_base < 0 || member->pp_per_intellect < 1 ||
            member->evasion_bias < -20 || member->evasion_bias > 20)
            message = "compiled party identity or resource metadata is invalid";
        for (other = 0u; !message && other < index; ++other)
            if (strcmp(PLEB_MEMBERS[other].id, member->id) == 0 ||
                strcmp(PLEB_MEMBERS[other].role, member->role) == 0 ||
                strcmp(PLEB_MEMBERS[other].command, member->command) == 0)
                message = "compiled party identity is not unique";
        for (stat = 0; !message && stat < PLEB_STAT_COUNT; ++stat) {
            const pleb_growth_curve *curve = &member->stats[stat];
            int previous = 0;
            if (curve->base < 1 || curve->gain < 1 ||
                curve->bend < -50 || curve->bend > 50) {
                message = "compiled party stat curve is invalid";
                break;
            }
            for (level = 1; level <= PLEB_MAX_LEVEL; ++level) {
                int value = pleb_growth_value(curve, level);
                if (value < previous) {
                    message = "compiled party stat curve is not monotonic";
                    break;
                }
                previous = value;
            }
        }
        for (level = 1; !message && level <= PLEB_MAX_LEVEL; ++level) {
            int vitality = pleb_growth_value(
                &member->stats[PLEB_STAT_VITALITY], level);
            int intellect = pleb_growth_value(
                &member->stats[PLEB_STAT_INTELLECT], level);
            int xp = pleb_xp_for_level(level);
            int64_t hp =
                (int64_t)member->hp_base +
                (int64_t)member->hp_per_vitality * vitality;
            int64_t pp =
                (int64_t)member->pp_base +
                (int64_t)member->pp_per_intellect * intellect;
            if (vitality < 1 || intellect < 1 ||
                hp < 1 || hp > INT_MAX || pp < 1 || pp > INT_MAX ||
                xp <= previous_xp) {
                message = "compiled party growth result is invalid";
                break;
            }
            previous_xp = xp;
        }
    }
    for (index = 0u; !message && index < PLEB_MEMBER_COUNT; ++index) {
        size_t other;
        int level;
        for (other = 0u; !message && other < index; ++other)
            for (level = 1; !message && level <= PLEB_MAX_LEVEL; ++level) {
                int stat;
                bool distinct = false;
                for (stat = 0; stat < PLEB_STAT_COUNT; ++stat)
                    if (pleb_growth_value(
                            &PLEB_MEMBERS[index].stats[stat], level) !=
                        pleb_growth_value(
                            &PLEB_MEMBERS[other].stats[stat], level)) {
                        distinct = true;
                        break;
                    }
                if (!distinct)
                    message =
                        "compiled same-level party stat vectors are clones";
            }
    }
    for (index = 0u; !message && index < PLEB_AREA_COUNT; ++index) {
        const pleb_area_def *area = &PLEB_AREAS[index];
        const pleb_area_def *region =
            area->region >= 0 &&
            (size_t)area->region < PLEB_AREA_COUNT ?
            &PLEB_AREAS[area->region] : NULL;
        if (area->width < 1 || area->width > GAME_WORLD_COLUMNS ||
            area->height < 1 || area->height > GAME_WORLD_ROWS)
            message = "compiled area dimensions are invalid";
        for (row = 0; !message && row < area->height; ++row)
            if (!area->tiles[row] ||
                strlen(area->tiles[row]) != (size_t)area->width)
                message = "compiled area dimensions are invalid";
        for (row = area->height;
             !message && row < GAME_WORLD_ROWS; ++row)
            if (area->tiles[row])
                message = "compiled area dimensions are invalid";
        if (!message &&
            (area->kind < PLEB_AREA_TOWN ||
             area->kind >= PLEB_AREA_KIND_COUNT ||
             area->environment < PLEB_ENVIRONMENT_NEIGHBORHOOD ||
             area->environment >= PLEB_ENVIRONMENT_PROFILE_COUNT ||
             !region))
            message = "compiled area profile is invalid";
        if (!message &&
            (area->major_region ?
             (area->region != (int)index ||
              !area->fast_travel || index >= 32u) :
             (area->region == (int)index ||
              area->fast_travel ||
              !area->public_interior ||
              area->kind != PLEB_AREA_INTERIOR ||
              !region->major_region)))
            message = "compiled area role metadata is invalid";
        if (!message && area->public_interior &&
            area->kind != PLEB_AREA_INTERIOR)
            message = "compiled public interior profile is invalid";
        if (!message) {
            represented_area_kinds |=
                UINT32_C(1) << (unsigned int)area->kind;
            represented_environments |=
                UINT32_C(1) << (unsigned int)area->environment;
            if (area->major_region) {
                major_region_count++;
                major_region_mask |=
                    UINT32_C(1) << (unsigned int)index;
            }
            if (area->public_interior) public_interior_count++;
        }
        if (!message && (area->encounter_group_count < 0 ||
                         area->encounter_group_count > PLEB_MAX_AREA_GROUPS))
            message = "compiled encounter table is invalid";
        if (!message &&
            (area->start_x < 0 || area->start_x >= area->width ||
             area->start_y < 0 || area->start_y >= area->height ||
             area->tiles[area->start_y][area->start_x] != '.' ||
             area->destination_x < 0 ||
             area->destination_x >= area->width ||
             area->destination_y < 0 ||
             area->destination_y >= area->height ||
             area->tiles[area->destination_y][area->destination_x] != '.' ||
             area->destination_unlock_stage < 0 ||
             area->destination_unlock_stage > 20))
            message = "compiled destination metadata is invalid";
    }
    if (!message &&
        (represented_area_kinds !=
             (UINT32_C(1) << PLEB_AREA_KIND_COUNT) - UINT32_C(1) ||
         represented_environments !=
             (UINT32_C(1) << PLEB_ENVIRONMENT_PROFILE_COUNT) -
                 UINT32_C(1)))
        message = "compiled area profile coverage is incomplete";
    if (!message &&
        (major_region_count != 12u ||
         major_region_mask != UINT32_C(0x00000fff) ||
         public_interior_count < 3u))
        message = "compiled area role coverage is incomplete";
    for (index = 0u; !message && index < PLEB_ITEM_COUNT; ++index) {
        const pleb_item_def *item = &PLEB_ITEMS[index];
        bool equipment =
            item->kind >= PLEB_ITEM_WEAPON &&
            item->kind <= PLEB_ITEM_CHARM;
        uint32_t valid_members =
            (UINT32_C(1) << PLEB_PARTY_COUNT) - UINT32_C(1);
        uint32_t valid_condition_immunities =
            ((UINT32_C(1) << PLEB_CONDITION_COUNT) - UINT32_C(1)) &
            ~(UINT32_C(1) << PLEB_CONDITION_NONE) &
            ~(UINT32_C(1) << PLEB_CONDITION_INSPIRED);
        uint32_t valid_policies =
            PLEB_ITEM_FIELD_USE |
            PLEB_ITEM_BATTLE_USE |
            PLEB_ITEM_CONSUMES |
            PLEB_ITEM_REUSABLE |
            PLEB_ITEM_SELLABLE |
            PLEB_ITEM_DROPPABLE |
            PLEB_ITEM_DELIVERY_RESTRICTED;
        bool usable =
            (item->policies &
             (PLEB_ITEM_FIELD_USE | PLEB_ITEM_BATTLE_USE)) !=
            UINT32_C(0);
        bool lifecycle =
            (item->policies &
             (PLEB_ITEM_CONSUMES | PLEB_ITEM_REUSABLE)) !=
            UINT32_C(0);
        if (item->kind < PLEB_ITEM_CONSUMABLE ||
            item->kind > PLEB_ITEM_KEY ||
            item->family < PLEB_ITEM_FAMILY_RECOVERY ||
            item->family >= PLEB_ITEM_FAMILY_COUNT ||
            (item->policies & ~valid_policies) != UINT32_C(0) ||
            usable != lifecycle ||
            ((item->policies & PLEB_ITEM_CONSUMES) != UINT32_C(0) &&
             (item->policies & PLEB_ITEM_REUSABLE) != UINT32_C(0)) ||
            ((item->policies & PLEB_ITEM_SELLABLE) != UINT32_C(0) &&
             item->price < 1) ||
            item->accuracy < 0 || item->accuracy > 100 ||
            item->evasion < 0 || item->evasion > 95 ||
            item->resistance < 0 || item->resistance > 95 ||
            item->icon_row < 0 || item->icon_row >= 4 ||
            item->icon_column < 0 || item->icon_column >= 8 ||
            (item->eligible_members & ~valid_members) != 0u ||
            (equipment ?
                 item->eligible_members == UINT32_C(0) :
                 item->eligible_members != UINT32_C(0)) ||
            (item->condition_immunities &
             ~valid_condition_immunities) != 0u)
            message = "compiled equipment combat metadata is invalid";
        if (message) continue;
        represented_families |=
            UINT32_C(1) << (unsigned int)item->family;
        represented_policies |= item->policies;
        if (item->accepted_modifier < PLEB_MODIFIER_NONE ||
            item->accepted_modifier >= PLEB_MODIFIER_KIND_COUNT ||
            item->modifier_kind < PLEB_MODIFIER_NONE ||
            item->modifier_kind >= PLEB_MODIFIER_KIND_COUNT ||
            item->transform_result < -1 ||
            item->transform_result >= (int)PLEB_ITEM_COUNT ||
            item->transform_steps < 0 || item->transform_steps > 255 ||
            item->repair_result < -1 ||
            item->repair_result >= (int)PLEB_ITEM_COUNT ||
            item->repair_threshold < 0 ||
            item->repair_threshold > 255)
            message = "compiled item lifecycle metadata is invalid";
        else if (item->family == PLEB_ITEM_FAMILY_RECOVERY &&
                 (item->kind != PLEB_ITEM_CONSUMABLE ||
                  (item->heal_hp < 1 && item->heal_pp < 1 &&
                   !item->cures_condition) ||
                  (item->policies &
                   (PLEB_ITEM_FIELD_USE | PLEB_ITEM_BATTLE_USE |
                    PLEB_ITEM_CONSUMES)) !=
                   (PLEB_ITEM_FIELD_USE | PLEB_ITEM_BATTLE_USE |
                    PLEB_ITEM_CONSUMES) ||
                  item->modifier_kind != PLEB_MODIFIER_NONE ||
                  item->transform_result != -1 ||
                  item->transform_steps != 0 ||
                  item->repair_result != -1 ||
                  item->repair_threshold != 0))
            message = "compiled recovery family is invalid";
        else if (item->family == PLEB_ITEM_FAMILY_EQUIPMENT &&
                 (!equipment ||
                  (item->policies &
                   (PLEB_ITEM_FIELD_USE | PLEB_ITEM_REUSABLE)) !=
                   (PLEB_ITEM_FIELD_USE | PLEB_ITEM_REUSABLE) ||
                  (item->policies & PLEB_ITEM_BATTLE_USE) !=
                      UINT32_C(0) ||
                  item->accepted_modifier != PLEB_MODIFIER_NONE ||
                  item->modifier_kind != PLEB_MODIFIER_NONE ||
                  item->transform_result != -1 ||
                  item->repair_result != -1))
            message = "compiled equipment family is invalid";
        else if (item->family == PLEB_ITEM_FAMILY_KEY &&
                 (item->kind != PLEB_ITEM_KEY ||
                  item->policies != PLEB_ITEM_DELIVERY_RESTRICTED ||
                  item->accepted_modifier != PLEB_MODIFIER_NONE ||
                  item->modifier_kind != PLEB_MODIFIER_NONE ||
                  item->transform_result != -1 ||
                  item->repair_result != -1))
            message = "compiled key family is invalid";
        else if (item->family == PLEB_ITEM_FAMILY_MODIFIER) {
            bool has_zero = false;
            bool has_neutral = false;
            bool has_preferred = false;
            int member;
            for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
                int percent = item->modifier_percent[member];
                if (percent < 0 || percent > 200) {
                    message = "compiled modifier preference is invalid";
                    break;
                }
                if (percent == 0) has_zero = true;
                if (percent == 100) has_neutral = true;
                if (percent > 100) has_preferred = true;
            }
            if (!message &&
                (item->kind != PLEB_ITEM_CONSUMABLE ||
                 item->modifier_kind == PLEB_MODIFIER_NONE ||
                 item->accepted_modifier != PLEB_MODIFIER_NONE ||
                 !has_zero || !has_neutral || !has_preferred ||
                 (item->policies &
                  (PLEB_ITEM_FIELD_USE | PLEB_ITEM_BATTLE_USE |
                   PLEB_ITEM_CONSUMES)) !=
                  (PLEB_ITEM_FIELD_USE | PLEB_ITEM_BATTLE_USE |
                   PLEB_ITEM_CONSUMES) ||
                 item->transform_result != -1 ||
                 item->repair_result != -1))
                message = "compiled modifier family is invalid";
        } else if (item->family == PLEB_ITEM_FAMILY_TRANSFORMING &&
                   (item->kind != PLEB_ITEM_CONSUMABLE ||
                    usable ||
                    item->accepted_modifier != PLEB_MODIFIER_NONE ||
                    item->modifier_kind != PLEB_MODIFIER_NONE ||
                    item->transform_result < 0 ||
                    item->transform_result == (int)index ||
                    PLEB_ITEMS[item->transform_result].family !=
                        PLEB_ITEM_FAMILY_RECOVERY ||
                    item->transform_steps < 1 ||
                    item->repair_result != -1))
            message = "compiled transforming family is invalid";
        else if (item->family == PLEB_ITEM_FAMILY_GADGET &&
                 (item->kind != PLEB_ITEM_CONSUMABLE ||
                  usable ||
                  item->accepted_modifier != PLEB_MODIFIER_NONE ||
                  item->modifier_kind != PLEB_MODIFIER_NONE ||
                  item->transform_result != -1 ||
                  ((item->repair_result < 0) !=
                   (item->repair_threshold == 0)) ||
                  (item->repair_result >= 0 &&
                   (item->repair_result == (int)index ||
                    PLEB_ITEMS[item->repair_result].family !=
                        PLEB_ITEM_FAMILY_GADGET))))
            message = "compiled gadget family is invalid";
    }
    if (!message &&
        represented_families !=
            ((UINT32_C(1) << PLEB_ITEM_FAMILY_COUNT) - UINT32_C(1)))
        message = "compiled item families are incomplete";
    if (!message &&
        represented_policies !=
            (PLEB_ITEM_FIELD_USE |
             PLEB_ITEM_BATTLE_USE |
             PLEB_ITEM_CONSUMES |
             PLEB_ITEM_REUSABLE |
             PLEB_ITEM_SELLABLE |
             PLEB_ITEM_DROPPABLE |
             PLEB_ITEM_DELIVERY_RESTRICTED))
        message = "compiled item policies are incomplete";
    for (index = 0u;
         !message && index < PLEB_ROLE_TECHNIQUE_DATA_COUNT;
         ++index) {
        const pleb_role_technique_def *technique =
            &PLEB_ROLE_TECHNIQUES[index];
        int expected_owner =
            (int)(index / (size_t)PLEB_ROLE_TECHNIQUES_PER_MEMBER);
        int expected_tier =
            (int)(index % (size_t)PLEB_ROLE_TECHNIQUES_PER_MEMBER) + 1;
        bool ally_target =
            technique->target == PLEB_TARGET_ONE_ALLY ||
            technique->target == PLEB_TARGET_ALL_ALLIES;
        bool target_matches = false;
        size_t other;
        switch (technique->effect) {
        case PLEB_ROLE_EFFECT_CURVE_DAMAGE:
        case PLEB_ROLE_EFFECT_CURVE_MERCY:
        case PLEB_ROLE_EFFECT_FORECAST_CONFUSE:
        case PLEB_ROLE_EFFECT_DIAGNOSE:
            target_matches =
                technique->target == PLEB_TARGET_ONE_ENEMY;
            break;
        case PLEB_ROLE_EFFECT_CURVE_GROUP:
            target_matches =
                technique->target == PLEB_TARGET_ALL_ENEMIES;
            break;
        case PLEB_ROLE_EFFECT_COVER:
        case PLEB_ROLE_EFFECT_LAST_STAND:
            target_matches =
                technique->target == PLEB_TARGET_ONE_ALLY;
            break;
        case PLEB_ROLE_EFFECT_COVER_LINE:
        case PLEB_ROLE_EFFECT_FORECAST_INSPIRE:
        case PLEB_ROLE_EFFECT_COURTESY_BEEPER:
            target_matches =
                technique->target == PLEB_TARGET_ALL_ALLIES;
            break;
        case PLEB_ROLE_EFFECT_FORECAST_SLEEP:
        case PLEB_ROLE_EFFECT_DEBUG_PING:
            target_matches =
                technique->target == PLEB_TARGET_ENEMY_GROUP;
            break;
        case PLEB_ROLE_EFFECT_COUNT:
            break;
        }
        if (!technique->id || !technique->name ||
            !technique->description || !technique->family ||
            technique->owner != expected_owner ||
            technique->tier != expected_tier ||
            technique->effect != (pleb_role_effect)index ||
            !target_matches ||
            technique->unlock_level < 1 ||
            technique->unlock_level > PLEB_MAX_LEVEL ||
            technique->unlock_bond < 0 ||
            technique->unlock_bond > 10 ||
            technique->unlock_stage < 0 ||
            technique->unlock_stage > 20 ||
            technique->power < technique->tier ||
            technique->power > 99 ||
            technique->accuracy < 0 ||
            technique->accuracy > 100 ||
            (ally_target ?
                 technique->accuracy != 0 :
                 technique->accuracy < 1) ||
            technique->required_item < -1 ||
            technique->required_item >= (int)PLEB_ITEM_COUNT ||
            pleb_role_technique_for_member(
                technique->owner, technique->tier - 1) != (int)index)
            message = "compiled role technique metadata is invalid";
        if (!message && expected_tier > 1) {
            const pleb_role_technique_def *previous =
                &PLEB_ROLE_TECHNIQUES[index - 1u];
            if (technique->unlock_level < previous->unlock_level ||
                technique->unlock_bond < previous->unlock_bond ||
                technique->unlock_stage < previous->unlock_stage ||
                (technique->unlock_level == previous->unlock_level &&
                 technique->unlock_bond == previous->unlock_bond &&
                 technique->unlock_stage == previous->unlock_stage))
                message = "compiled role unlock progression is invalid";
        }
        if (!message &&
            (technique->effect ==
                 PLEB_ROLE_EFFECT_COURTESY_BEEPER ?
             (technique->required_item < 0 ||
              PLEB_ITEMS[technique->required_item].family !=
                  PLEB_ITEM_FAMILY_GADGET) :
             technique->required_item != -1))
            message = "compiled role item gate is invalid";
        for (other = 0u; !message && other < index; ++other)
            if (strcmp(
                    PLEB_ROLE_TECHNIQUES[other].id,
                    technique->id) == 0 ||
                (PLEB_ROLE_TECHNIQUES[other].owner !=
                     technique->owner &&
                 strcmp(
                     PLEB_ROLE_TECHNIQUES[other].family,
                     technique->family) == 0))
                message = "compiled role identity is not unique";
    }
    for (index = 0u;
         !message && index < PLEB_MOVEMENT_MODE_DATA_COUNT;
         ++index) {
        const pleb_movement_mode_def *mode = &PLEB_MOVEMENT_MODES[index];
        const pleb_item_def *required = pleb_item(mode->required_item);
        uint64_t valid_area_mask = UINT64_C(0);
        size_t area_index;
        for (area_index = 0u; area_index < PLEB_AREA_COUNT; ++area_index)
            valid_area_mask |=
                UINT64_C(1) << (unsigned int)area_index;
        if (!mode->id || !mode->name ||
            mode->kind != (pleb_movement_kind)index ||
            mode->kind < PLEB_MOVEMENT_KIND_WALK ||
            mode->kind >= PLEB_MOVEMENT_KIND_COUNT ||
            mode->steps_per_input < 0 ||
            mode->steps_per_input > 3 ||
            mode->required_stage < 0 ||
            mode->required_stage > 20 ||
            mode->required_item < -1 ||
            (mode->area_mask & ~valid_area_mask) != UINT64_C(0) ||
            mode->area_mask == UINT64_C(0))
            message = "compiled movement mode is invalid";
        else if (mode->kind == PLEB_MOVEMENT_KIND_WALK &&
                 (mode->steps_per_input != 1 ||
                  mode->required_stage != 0 ||
                  mode->required_item != -1 ||
                  mode->area_mask != valid_area_mask))
            message = "compiled walking mode is invalid";
        else if (mode->kind == PLEB_MOVEMENT_KIND_MOUNT &&
                 (mode->steps_per_input < 2 ||
                  mode->required_stage < 1 ||
                  !required || required->kind != PLEB_ITEM_KEY))
            message = "compiled mount mode is invalid";
        else if (mode->kind == PLEB_MOVEMENT_KIND_TRAVEL &&
                 (mode->steps_per_input != 0 ||
                  mode->required_stage < 1 ||
                  !required || required->kind != PLEB_ITEM_KEY ||
                  mode->area_mask != valid_area_mask))
            message = "compiled travel mode is invalid";
    }
    for (index = 0u; !message && index < PLEB_HAZARD_COUNT; ++index) {
        const pleb_hazard_def *hazard = &PLEB_HAZARDS[index];
        const pleb_condition_def *condition =
            pleb_condition_definition(hazard->condition);
        const pleb_item_def *protection =
            pleb_item(hazard->protection_item);
        size_t other;
        bool used = false;
        size_t area_index;
        if (!hazard->id || !hazard->name ||
            (hazard->tile != '!' && hazard->tile != '?' &&
             hazard->tile != '+') ||
            hazard->effect < PLEB_HAZARD_DAMAGE ||
            hazard->effect >= PLEB_HAZARD_EFFECT_COUNT ||
            hazard->power < 0 || hazard->power > 99 ||
            hazard->condition < PLEB_CONDITION_NONE ||
            hazard->condition >= PLEB_CONDITION_COUNT ||
            hazard->protection_item < -1 ||
            (hazard->protection_item >= 0 &&
             (!protection ||
              protection->kind == PLEB_ITEM_CONSUMABLE)) ||
            (hazard->effect == PLEB_HAZARD_DAMAGE &&
             (hazard->power < 1 ||
              hazard->condition != PLEB_CONDITION_NONE)) ||
            (hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION &&
             (hazard->power < 1 ||
              hazard->condition == PLEB_CONDITION_NONE ||
              hazard->condition == PLEB_CONDITION_INSPIRED ||
              !condition || !condition->resistible ||
              (condition->contexts & PLEB_CONDITION_FIELD) ==
                  UINT32_C(0))) ||
            (hazard->effect == PLEB_HAZARD_CONDITION &&
             (hazard->power != 0 ||
              hazard->condition == PLEB_CONDITION_NONE ||
              hazard->condition == PLEB_CONDITION_INSPIRED ||
              !condition || !condition->resistible ||
              (condition->contexts & PLEB_CONDITION_FIELD) ==
                  UINT32_C(0))) ||
            (hazard->effect == PLEB_HAZARD_CURE &&
             (hazard->power != 0 ||
              hazard->condition != PLEB_CONDITION_NONE)))
            message = "compiled field hazard is invalid";
        for (other = 0u; !message && other < index; ++other)
            if (PLEB_HAZARDS[other].tile == hazard->tile)
                message = "compiled field hazard tiles are not unique";
        for (area_index = 0u;
             !message && !used && area_index < PLEB_AREA_COUNT;
             ++area_index) {
            int hazard_row;
            for (hazard_row = 0;
                 !used &&
                 hazard_row < PLEB_AREAS[area_index].height;
                 ++hazard_row)
                if (strchr(PLEB_AREAS[area_index].tiles[hazard_row],
                           hazard->tile))
                    used = true;
        }
        if (!message && !used)
            message = "compiled field hazard is not placed";
        if (!message &&
            (hazard->effect == PLEB_HAZARD_CONDITION ||
             hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION)) {
            uint32_t bit =
                UINT32_C(1) <<
                (unsigned int)hazard->condition;
            condition_sources |= bit;
        }
    }
    for (index = 0u; !message && index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        bool ally_effect = power->effect == PLEB_PSI_HEAL ||
                           power->effect == PLEB_PSI_CURE ||
                           power->effect == PLEB_PSI_INSPIRE ||
                           power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
                           power->effect == PLEB_PSI_ABILITY_SHIELD ||
                           power->effect == PLEB_PSI_COUNTER ||
                           power->effect == PLEB_PSI_REFLECT ||
                           power->effect == PLEB_PSI_RESTORE_PP ||
                           power->effect == PLEB_PSI_REVIVE;
        bool neutral_effect = power->effect == PLEB_PSI_RECALL ||
                              power->effect == PLEB_PSI_TRAVEL;
        bool ally_target = power->target == PLEB_TARGET_SELF ||
                           power->target == PLEB_TARGET_ONE_ALLY ||
                           power->target == PLEB_TARGET_ALL_ALLIES;
        bool enemy_target = power->target == PLEB_TARGET_ONE_ENEMY ||
                            power->target == PLEB_TARGET_ENEMY_GROUP ||
                            power->target == PLEB_TARGET_ALL_ENEMIES;
        uint32_t valid_contexts =
            PLEB_POWER_BATTLE | PLEB_POWER_FIELD_USE;
        bool powered_effect = power->effect == PLEB_PSI_DAMAGE ||
                              power->effect == PLEB_PSI_HEAL ||
                              power->effect == PLEB_PSI_MOOD ||
                              power->effect == PLEB_PSI_RESTORE_PP ||
                              power->effect == PLEB_PSI_REVIVE;
        size_t other;
        if (!power->id || !power->name || !power->description ||
            !power->family || power->family[0] == '\0' ||
            power->owner < 0 || power->owner >= PLEB_PARTY_COUNT ||
            power->unlock_level < 1 ||
            power->unlock_level > PLEB_MAX_LEVEL ||
            power->unlock_bond < 0 || power->unlock_bond > 10 ||
            power->unlock_stage < 0 || power->unlock_stage > 20 ||
            power->resource != PLEB_POWER_RESOURCE_PP ||
            power->cost < 1 ||
            power->consume < PLEB_POWER_CONSUME_ON_CAST ||
            power->consume >= PLEB_POWER_CONSUME_COUNT ||
            power->category < PLEB_POWER_OFFENSE ||
            power->category >= PLEB_POWER_CATEGORY_COUNT ||
            power->tier < 1 || power->tier > 4 ||
            power->contexts == UINT32_C(0) ||
            (power->contexts & ~valid_contexts) != UINT32_C(0) ||
            power->effect < PLEB_PSI_DAMAGE ||
            power->effect >= PLEB_PSI_EFFECT_COUNT ||
            power->target < PLEB_TARGET_SELF ||
            power->target >= PLEB_TARGET_MODE_COUNT ||
            power->accuracy < 0 || power->accuracy > 100 ||
            power->hits < 1 || power->hits > 3 ||
            (ally_effect && enemy_target) ||
            (!ally_effect && !neutral_effect && ally_target) ||
            (neutral_effect &&
             (power->target != PLEB_TARGET_NONE ||
              power->contexts != PLEB_POWER_FIELD_USE)) ||
            (power->effect == PLEB_PSI_REVIVE &&
             power->target != PLEB_TARGET_ONE_ALLY &&
             power->target != PLEB_TARGET_ALL_ALLIES) ||
            (ally_effect && power->accuracy != 0) ||
            (!ally_effect && !neutral_effect && power->accuracy < 1) ||
            (neutral_effect && power->accuracy != 0) ||
            (powered_effect && power->power < 1) ||
            (power->hits > 1 && power->effect != PLEB_PSI_DAMAGE))
            message = "compiled PSI target mode is invalid";
        else if ((power->category == PLEB_POWER_FIELD ||
                  power->category == PLEB_POWER_TELEPORT) &&
                 power->contexts != PLEB_POWER_FIELD_USE)
            message = "compiled field PSI context is invalid";
        else if (power->category != PLEB_POWER_FIELD &&
                 power->category != PLEB_POWER_TELEPORT &&
                 power->category != PLEB_POWER_RECOVERY &&
                 power->contexts != PLEB_POWER_BATTLE)
            message = "compiled battle PSI context is invalid";
        else if ((power->contexts & PLEB_POWER_FIELD_USE) != 0u &&
                 (power->consume != PLEB_POWER_CONSUME_ON_EFFECT ||
                  (power->effect != PLEB_PSI_HEAL &&
                   power->effect != PLEB_PSI_CURE &&
                   power->effect != PLEB_PSI_REVIVE &&
                   power->effect != PLEB_PSI_RECALL &&
                   power->effect != PLEB_PSI_TRAVEL)))
            message = "compiled field PSI policy is invalid";
        else if (((power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
                   power->effect == PLEB_PSI_COUNTER) &&
                  (power->power < 1 || power->charges < 1 ||
                   power->duration != 0)) ||
                 (power->effect == PLEB_PSI_ABILITY_SHIELD &&
                  (power->power < 1 || power->charges != 0 ||
                   power->duration < 1)) ||
                 (power->effect == PLEB_PSI_REFLECT &&
                  (power->power != 0 || power->charges < 1 ||
                   power->duration != 0)))
            message = "compiled PSI defense metadata is invalid";
        else if (power->effect != PLEB_PSI_PHYSICAL_SHIELD &&
                 power->effect != PLEB_PSI_ABILITY_SHIELD &&
                 power->effect != PLEB_PSI_COUNTER &&
                 power->effect != PLEB_PSI_REFLECT &&
                 (power->charges != 0 || power->duration != 0))
            message = "compiled non-defense PSI has defense metadata";
        if (message) continue;
        power_owners[power->owner]++;
        power_categories[power->category]++;
        for (other = 0u; !message && other < index; ++other)
            if (strcmp(PLEB_PSI[other].family, power->family) == 0 &&
                (PLEB_PSI[other].owner != power->owner ||
                 PLEB_PSI[other].category != power->category ||
                 PLEB_PSI[other].tier == power->tier))
                message = "compiled PSI family metadata is inconsistent";
    }
    for (index = 0u; !message && index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *first = &PLEB_PSI[index];
        const pleb_psi_def *tiers[4] = {NULL, NULL, NULL, NULL};
        size_t family_count = 0u;
        size_t other;
        bool first_record = true;
        for (other = 0u; other < index; ++other)
            if (strcmp(PLEB_PSI[other].family, first->family) == 0) {
                first_record = false;
                break;
            }
        if (!first_record) continue;
        for (other = index; other < PLEB_PSI_COUNT; ++other)
            if (strcmp(PLEB_PSI[other].family, first->family) == 0) {
                int tier = PLEB_PSI[other].tier;
                family_count++;
                if (tier >= 1 && tier <= 4)
                    tiers[tier - 1] = &PLEB_PSI[other];
            }
        if (family_count < 1u || family_count > 4u)
            message = "compiled PSI family size is invalid";
        for (other = 0u; !message && other < family_count; ++other)
            if (!tiers[other])
                message = "compiled PSI family tiers are not contiguous";
        if (!message && family_count == 4u) {
            int tier;
            int breadth[4];
            for (tier = 0; tier < 4; ++tier) {
                switch (tiers[tier]->target) {
                case PLEB_TARGET_ONE_ENEMY: breadth[tier] = 1; break;
                case PLEB_TARGET_ENEMY_GROUP: breadth[tier] = 2; break;
                case PLEB_TARGET_ALL_ENEMIES: breadth[tier] = 3; break;
                default: breadth[tier] = 0; break;
                }
            }
            for (tier = 1; !message && tier < 4; ++tier)
                if (tiers[tier - 1]->power >= tiers[tier]->power ||
                    tiers[tier - 1]->accuracy >= tiers[tier]->accuracy ||
                    tiers[tier - 1]->cost >= tiers[tier]->cost ||
                    breadth[tier - 1] > breadth[tier])
                    message = "compiled four-tier PSI family does not grow";
            if (!message &&
                (breadth[0] != 1 || breadth[1] != 2 ||
                 breadth[2] != 3 || breadth[3] != 3))
                message = "compiled four-tier PSI target breadth is invalid";
            four_tier_power_family = true;
        }
    }
    for (index = 0u; !message && index < PLEB_PARTY_COUNT; ++index)
        if (power_owners[index] != 8)
            message = "compiled party PSI ownership is incomplete";
    for (index = 0u;
         !message && index < PLEB_POWER_CATEGORY_COUNT;
         ++index)
        if (power_categories[index] < 2)
            message = "compiled PSI categories are incomplete";
    if (!message && !four_tier_power_family)
        message = "compiled four-tier PSI family is missing";
    for (index = 0u;
         !message && index < PLEB_ENEMY_AI_PROFILE_COUNT;
         ++index) {
        const pleb_enemy_ai_def *profile =
            &PLEB_ENEMY_AI_PROFILES[index];
        if (!profile->id ||
            profile->target < PLEB_ENEMY_TARGET_RANDOM ||
            profile->target >= PLEB_ENEMY_TARGET_POLICY_COUNT ||
            profile->strike_weight < 1 ||
            profile->strike_weight > 100 ||
            profile->mend_weight < 0 ||
            profile->mend_weight > 100 ||
            profile->rally_weight < 0 ||
            profile->rally_weight > 100 ||
            profile->strike_weight +
                profile->mend_weight +
                profile->rally_weight != 100)
            message = "compiled enemy AI profile is invalid";
        if (!message) {
            represented_enemy_targets |=
                UINT32_C(1) << (unsigned int)profile->target;
            if (profile->strike_weight > 0)
                represented_enemy_actions |= UINT32_C(1);
            if (profile->mend_weight > 0)
                represented_enemy_actions |= UINT32_C(2);
            if (profile->rally_weight > 0)
                represented_enemy_actions |= UINT32_C(4);
        }
    }
    if (!message &&
        (represented_enemy_targets !=
             (UINT32_C(1) <<
              (unsigned int)PLEB_ENEMY_TARGET_POLICY_COUNT) -
                 UINT32_C(1) ||
         represented_enemy_actions != UINT32_C(7)))
        message = "compiled enemy AI coverage is incomplete";
    for (index = 0u; !message && index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *enemy = &PLEB_ENEMIES[index];
        const pleb_condition_def *condition =
            pleb_condition_definition(enemy->inflicts);
        bool has_condition =
            enemy->inflicts != PLEB_CONDITION_NONE;
        uint32_t valid_immunities =
            (UINT32_C(1) << PLEB_PSI_DAMAGE) |
            (UINT32_C(1) << PLEB_PSI_MOOD) |
            (UINT32_C(1) << PLEB_PSI_SLEEP);
        if (enemy->speed < 1 ||
            enemy->accuracy < 1 ||
            enemy->accuracy > 100 ||
            enemy->evasion < 0 ||
            enemy->evasion > 95 ||
            enemy->damage_variance < 0 ||
            enemy->damage_variance > 6 ||
            enemy->hits < 1 ||
            enemy->hits > 3 ||
            enemy->status_chance < 0 ||
            enemy->status_chance > 95 ||
            enemy->status_resistance < 0 ||
            enemy->status_resistance > 95 ||
            enemy->attack_kind < PLEB_ATTACK_PHYSICAL ||
            enemy->attack_kind >= PLEB_ATTACK_KIND_COUNT ||
            enemy->dispel < PLEB_DISPEL_NONE ||
            enemy->dispel >= PLEB_DISPEL_KIND_COUNT ||
            enemy->inflicts < PLEB_CONDITION_NONE ||
            enemy->inflicts >= PLEB_CONDITION_COUNT ||
            !pleb_enemy_ai_profile(enemy->ai_profile) ||
            !pleb_enemy_ai_profile(enemy->phase_profile) ||
            enemy->phase_hp_percent < 0 ||
            enemy->phase_hp_percent > 99 ||
            ((enemy->phase_profile == enemy->ai_profile) !=
             (enemy->phase_hp_percent == 0)) ||
            enemy->support_power < 0 ||
            enemy->support_power > 99 ||
            enemy->defeat_effect < PLEB_ENEMY_DEFEAT_NONE ||
            enemy->defeat_effect >= PLEB_ENEMY_DEFEAT_EFFECT_COUNT ||
            enemy->defeat_power < 0 ||
            enemy->defeat_power > 99 ||
            ((enemy->defeat_effect == PLEB_ENEMY_DEFEAT_NONE) !=
             (enemy->defeat_power == 0)) ||
            (has_condition &&
             (!condition || !condition->resistible ||
              (condition->contexts & PLEB_CONDITION_BATTLE) ==
                  UINT32_C(0) ||
              enemy->status_chance < 1)) ||
            (!has_condition && enemy->status_chance != 0) ||
            (enemy->psi_immunities &
             ~valid_immunities) != 0u)
            message = "compiled enemy attack or immunity is invalid";
        if (!message) {
            const pleb_enemy_ai_def *primary =
                pleb_enemy_ai_profile(enemy->ai_profile);
            const pleb_enemy_ai_def *phase =
                pleb_enemy_ai_profile(enemy->phase_profile);
            used_enemy_ai_profiles |=
                UINT32_C(1) << (unsigned int)enemy->ai_profile;
            used_enemy_ai_profiles |=
                UINT32_C(1) << (unsigned int)enemy->phase_profile;
            represented_defeat_effects |=
                UINT32_C(1) << (unsigned int)enemy->defeat_effect;
            if ((primary->mend_weight > 0 ||
                 primary->rally_weight > 0 ||
                 phase->mend_weight > 0 ||
                 phase->rally_weight > 0) &&
                enemy->support_power < 1)
                message =
                    "compiled support enemy has no support power";
        }
        if (!message && has_condition) {
            uint32_t bit =
                UINT32_C(1) <<
                (unsigned int)enemy->inflicts;
            condition_sources |= bit;
        }
    }
    if (!message &&
        (used_enemy_ai_profiles !=
             (UINT32_C(1) <<
              (unsigned int)PLEB_ENEMY_AI_PROFILE_COUNT) -
                 UINT32_C(1) ||
         represented_defeat_effects !=
             (UINT32_C(1) <<
              (unsigned int)PLEB_ENEMY_DEFEAT_EFFECT_COUNT) -
                 UINT32_C(1)))
        message = "compiled enemy behavior coverage is incomplete";
    if (!message) {
        uint32_t expected_condition_sources =
            ((UINT32_C(1) <<
              (unsigned int)PLEB_CONDITION_COUNT) -
             UINT32_C(1)) &
            ~(UINT32_C(1) <<
              (unsigned int)PLEB_CONDITION_NONE) &
            ~(UINT32_C(1) <<
              (unsigned int)PLEB_CONDITION_INSPIRED);
        if (condition_sources != expected_condition_sources)
            message =
                "compiled condition application sources are incomplete";
    }
    {
        uint32_t environment_mask = UINT32_C(0);
        uint32_t motif_mask = UINT32_C(0);
        for (index = 0u;
             !message && index < PLEB_BATTLE_VISUAL_COUNT; ++index) {
            const pleb_battle_visual_def *visual =
                &PLEB_BATTLE_VISUALS[index];
            if (!visual->id || !visual->name ||
                visual->environment < PLEB_ENVIRONMENT_NEIGHBORHOOD ||
                visual->environment >= PLEB_ENVIRONMENT_PROFILE_COUNT ||
                visual->motif < PLEB_BATTLE_MOTIF_RINGS ||
                visual->motif >= PLEB_BATTLE_MOTIF_COUNT)
                message = "compiled battle visual profile is invalid";
            else {
                environment_mask |=
                    UINT32_C(1) << (unsigned int)visual->environment;
                motif_mask |=
                    UINT32_C(1) << (unsigned int)visual->motif;
            }
        }
        if (!message &&
            (environment_mask !=
                 (UINT32_C(1) <<
                  (unsigned int)PLEB_ENVIRONMENT_PROFILE_COUNT) -
                     UINT32_C(1) ||
             motif_mask !=
                 (UINT32_C(1) <<
                  (unsigned int)PLEB_BATTLE_MOTIF_COUNT) -
                     UINT32_C(1)))
            message = "compiled battle visual coverage is incomplete";
    }
    for (index = 0u; !message && index < PLEB_GROUP_COUNT; ++index) {
        const pleb_group_def *group = &PLEB_GROUPS[index];
        if (!group->id || !group->join_family ||
            group->join_family[0] == '\0' ||
            group->enemy_count < 1 ||
            group->enemy_count > PLEB_ENEMY_SLOTS ||
            group->cash < 0 || group->cash > PLEB_MAX_CASH ||
            group->xp < 0 || group->xp > PLEB_MAX_XP ||
            !pleb_battle_visual(group->visual_profile) ||
            ((group->reinforcement_enemy < 0) !=
             (group->reinforcement_round == 0)) ||
            (group->reinforcement_enemy >= 0 &&
             (!pleb_enemy(group->reinforcement_enemy) ||
              group->enemy_count >= PLEB_ENEMY_SLOTS ||
              group->reinforcement_round < 2 ||
              group->reinforcement_round > 20)))
            message = "compiled encounter group is invalid";
        else
            used_battle_visuals |=
                UINT32_C(1) <<
                (unsigned int)group->visual_profile;
    }
    if (!message &&
        used_battle_visuals !=
            (PLEB_BATTLE_VISUAL_COUNT == 32u ?
             UINT32_MAX :
             (UINT32_C(1) <<
              (unsigned int)PLEB_BATTLE_VISUAL_COUNT) -
                 UINT32_C(1)))
        message = "compiled battle visual profile is unused";
    for (index = 0u; !message && index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *field = &PLEB_FIELD_ENEMIES[index];
        const pleb_area_def *area = pleb_area(field->area);
        int group_index;
        int slot;
        if (!area || field->group_count < 1 ||
            field->group_count > PLEB_FIELD_GROUP_POOL_LIMIT ||
            field->x < 0 ||
            field->x >= area->width || field->y < 0 ||
            field->y >= area->height ||
            area->tiles[field->y][field->x] != '.' ||
            field->patrol_radius < 1 ||
            field->notice_radius < field->patrol_radius ||
            field->leash_radius < field->notice_radius ||
            field->leash_radius > area->width + area->height ||
            field->pace < 1 || field->pace > 8 ||
            field->flee_level < 1 || field->flee_level > PLEB_MAX_LEVEL ||
            field->respawn_steps < 1 || field->respawn_steps > 99)
            message = "compiled field enemy is invalid";
        for (slot = 0; !message && slot < field->group_count; ++slot) {
            const pleb_group_def *group;
            int other;
            group_index = field->groups[slot];
            group = pleb_group(group_index);
            if (!group || group->boss)
                message = "compiled field enemy group pool is invalid";
            for (other = 0; !message && other < slot; ++other)
                if (field->groups[other] == group_index)
                    message =
                        "compiled field enemy group pool has a duplicate";
        }
    }
    for (index = 0u; !message && index < PLEB_GROUP_COUNT; ++index) {
        bool represented = false;
        size_t field_index;
        if (PLEB_GROUPS[index].boss) continue;
        for (field_index = 0u;
             field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
            int slot;
            const pleb_field_enemy_def *field =
                &PLEB_FIELD_ENEMIES[field_index];
            for (slot = 0; slot < field->group_count; ++slot)
                if (field->groups[slot] == (int)index) {
                    represented = true;
                    break;
                }
            if (represented) break;
        }
        if (!represented)
            message =
                "compiled ordinary encounter lacks a visible field actor";
    }
    for (index = 0u; !message && index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        const pleb_area_def *object_area = pleb_area(object->area);
        int stock_index;
        int hint_index;
        int callback_index;
        bool has_talk =
            (object->roles & PLEB_OBJECT_ROLE_TALK) != UINT32_C(0);
        bool has_check =
            (object->roles & PLEB_OBJECT_ROLE_CHECK) != UINT32_C(0);
        bool has_item =
            (object->roles & PLEB_OBJECT_ROLE_ITEM_USE) != UINT32_C(0);
        bool has_condition =
            (object->roles & PLEB_OBJECT_ROLE_CONDITIONAL) != UINT32_C(0);
        bool has_movement =
            (object->roles & PLEB_OBJECT_ROLE_MOVEMENT) != UINT32_C(0);
        bool has_container =
            (object->roles & PLEB_OBJECT_ROLE_CONTAINER) != UINT32_C(0);
        bool has_door =
            (object->roles & PLEB_OBJECT_ROLE_DOOR) != UINT32_C(0);
        bool has_switch =
            (object->roles & PLEB_OBJECT_ROLE_SWITCH) != UINT32_C(0);
        bool has_sequence =
            (object->roles & PLEB_OBJECT_ROLE_SEQUENCE) != UINT32_C(0);
        if (!object_area || object->x < 0 ||
            object->x >= object_area->width || object->y < 0 ||
            object->y >= object_area->height ||
            object->dialogue_count < 0 ||
            object->dialogue_count > PLEB_MAX_DIALOGUE_LINES ||
            object->kind < PLEB_OBJECT_NPC ||
            object->kind > PLEB_OBJECT_ENDING ||
            object->script < PLEB_SCRIPT_DIALOGUE ||
            object->script > PLEB_SCRIPT_SERVICE ||
            object->service < PLEB_SERVICE_NONE ||
            object->service >= PLEB_SERVICE_KIND_COUNT ||
            object->stock_count < 0 ||
            object->stock_count > PLEB_MAX_STORE_STOCK ||
            object->hint_count < 0 ||
            object->hint_count > PLEB_MAX_SERVICE_HINTS ||
            object->callback_count < 0 ||
            object->callback_count > PLEB_ARC_CALLBACK_COUNT ||
            object->join_actor < -1 ||
            object->join_actor >= PLEB_PARTY_COUNT ||
            object->leave_actor < -1 ||
            object->leave_actor >= PLEB_PARTY_COUNT ||
            (object->roles &
             ~(uint32_t)PLEB_OBJECT_ROLE_ALL) != UINT32_C(0) ||
            (object->join_actor >= 0 && object->leave_actor >= 0))
            message = "compiled object is invalid";
        if (!message &&
            ((has_talk && object->kind != PLEB_OBJECT_NPC) ||
             (has_check ?
                  (!object->check_text ||
                   object->check_text[0] == '\0') :
                  object->check_text != NULL) ||
             (has_item ?
                  !pleb_item(object->use_item) :
                  (object->use_item != -1 ||
                   object->consume_item)) ||
             (has_condition ?
                  (object->condition_flag < 0 ||
                   object->condition_flag >= 64 ||
                   !object->blocked_text ||
                   object->blocked_text[0] == '\0') :
                  (object->condition_flag != -1 ||
                   object->blocked_text != NULL ||
                   !object->condition_set)) ||
             (has_movement ?
                  (object->flag < 0 || object->flag >= 64 ||
                   object->once || object->move_x < 0 ||
                   object->move_x >= object_area->width ||
                   object->move_y < 0 ||
                   object->move_y >= object_area->height ||
                   object_area->tiles[object->move_y][object->move_x] !=
                       '.') :
                  (object->move_x != -1 ||
                   object->move_y != -1)) ||
             (has_container &&
                  (object->flag < 0 || !object->once ||
                   (object->reward_item < 0 &&
                    object->reward_cash <= 0))) ||
             (has_door &&
                  (object->kind != PLEB_OBJECT_DOOR ||
                   object->script != PLEB_SCRIPT_DOOR)) ||
             (has_switch &&
                  (object->flag < 0 || !object->once ||
                   object->reward_item >= 0 ||
                   object->reward_cash != 0)) ||
             (has_sequence &&
                  object->script != PLEB_SCRIPT_ENDING)))
            message = "compiled object role metadata is invalid";
        if (!message && has_condition) {
            bool found = false;
            size_t other;
            for (other = 0u; other < PLEB_OBJECT_COUNT; ++other)
                if (PLEB_OBJECTS[other].flag ==
                    object->condition_flag) {
                    found = true;
                    break;
                }
            if (!found)
                message =
                    "compiled object condition references no state";
        }
        if (!message && has_movement) {
            size_t other;
            for (other = 0u; other < PLEB_OBJECT_COUNT; ++other) {
                const pleb_object_def *candidate =
                    &PLEB_OBJECTS[other];
                if (other != index &&
                    candidate->area == object->area &&
                    ((candidate->x == object->move_x &&
                      candidate->y == object->move_y) ||
                     ((candidate->roles &
                       PLEB_OBJECT_ROLE_MOVEMENT) != UINT32_C(0) &&
                      candidate->move_x == object->move_x &&
                      candidate->move_y == object->move_y))) {
                    message =
                        "compiled object movement destination is occupied";
                    break;
                }
            }
        }
        represented_object_roles |= object->roles;
        for (stock_index = 0;
             !message && stock_index < PLEB_MAX_STORE_STOCK;
             ++stock_index) {
            const pleb_store_entry *entry =
                &object->stock[stock_index];
            if (stock_index < object->stock_count) {
                const pleb_item_def *item = pleb_item(entry->item);
                int previous;
                if (!item || entry->buy_price < 1 ||
                    entry->buy_price > PLEB_MAX_CASH ||
                    entry->sell_price < 1 ||
                    entry->sell_price > entry->buy_price ||
                    (item->policies &
                     (uint32_t)PLEB_ITEM_SELLABLE) == UINT32_C(0))
                    message = "compiled store stock is invalid";
                for (previous = 0;
                     !message && previous < stock_index; ++previous)
                    if (object->stock[previous].item == entry->item)
                        message = "compiled store stock is duplicated";
            } else if (entry->item != -1 ||
                       entry->buy_price != 0 ||
                       entry->sell_price != 0) {
                message = "unused store stock is not canonical";
            }
        }
        for (hint_index = 0;
             !message && hint_index < PLEB_MAX_SERVICE_HINTS;
             ++hint_index)
            if ((hint_index < object->hint_count &&
                 (!object->hints[hint_index] ||
                  object->hints[hint_index][0] == '\0')) ||
                (hint_index >= object->hint_count &&
                 object->hints[hint_index] != NULL))
                message = "compiled service hints are invalid";
        for (callback_index = 0;
             !message &&
             callback_index < PLEB_ARC_CALLBACK_COUNT;
             ++callback_index)
            if ((callback_index < object->callback_count &&
                 (!object->callbacks[callback_index] ||
                  object->callbacks[callback_index][0] == '\0')) ||
                (callback_index >= object->callback_count &&
                 object->callbacks[callback_index] != NULL))
                message = "compiled arc callbacks are invalid";
        if (!message && object->script == PLEB_SCRIPT_ARC) {
            if (object->actor < 0 ||
                object->actor >= PLEB_PARTY_COUNT ||
                object->flag < 0 || object->flag >= 64 ||
                !object->once || object->set_stage != 0 ||
                object->callback_count != PLEB_ARC_CALLBACK_COUNT) {
                message = "compiled arc metadata is invalid";
            } else {
                arc_count++;
                arc_region_mask |=
                    UINT32_C(1) <<
                    (unsigned int)PLEB_AREAS[object->area].region;
            }
        } else if (!message && object->callback_count != 0) {
            message = "non-arc object has callback metadata";
        }
        if (!message && object->script == PLEB_SCRIPT_SHOP) {
            if (object->kind != PLEB_OBJECT_SHOP ||
                object->service != PLEB_SERVICE_STORE ||
                !object->service_id ||
                strcmp(object->service_id,
                       "corner_mart_shop") != 0 ||
                object->service_price != 0 ||
                object->stock_count < 1 ||
                object->hint_count != 0 ||
                object->reward_item != -1 ||
                object->encounter_group != -1)
                message = "compiled shop service is invalid";
        } else if (!message &&
                   object->script == PLEB_SCRIPT_PHONE) {
            if (object->kind != PLEB_OBJECT_PHONE ||
                object->service != PLEB_SERVICE_CHECKPOINT ||
                !object->service_id ||
                strcmp(object->service_id,
                       "checkpoint_phone") != 0 ||
                object->service_price < 1 ||
                object->stock_count != 0 ||
                object->hint_count != 0 ||
                object->reward_item != -1 ||
                object->encounter_group != -1)
                message = "compiled checkpoint service is invalid";
        } else if (!message &&
                   object->script == PLEB_SCRIPT_REST) {
            if (object->kind != PLEB_OBJECT_SERVICE ||
                object->service != PLEB_SERVICE_LODGING ||
                !object->service_id ||
                strcmp(object->service_id,
                       "overnight_lodging") != 0 ||
                object->service_price < 1 ||
                object->stock_count != 0 ||
                object->hint_count != 0 ||
                object->reward_item != -1 ||
                object->encounter_group != -1)
                message = "compiled lodging service is invalid";
        } else if (!message &&
                   object->script == PLEB_SCRIPT_SERVICE) {
            bool priced_care =
                object->service == PLEB_SERVICE_CLINIC ||
                object->service == PLEB_SERVICE_SPECIALIST;
            if (object->kind != PLEB_OBJECT_SERVICE ||
                object->service < PLEB_SERVICE_BANK ||
                object->service > PLEB_SERVICE_HINT ||
                object->service == PLEB_SERVICE_LODGING ||
                !object->service_id ||
                (priced_care ?
                 object->service_price < 1 :
                 object->service_price != 0) ||
                object->stock_count != 0 ||
                (object->service == PLEB_SERVICE_HINT ?
                 object->hint_count < 3 :
                 object->hint_count != 0) ||
                object->reward_item != -1 ||
                object->encounter_group != -1)
                message = "compiled field service is invalid";
        } else if (!message &&
                   (object->service_id != NULL ||
                    object->service != PLEB_SERVICE_NONE ||
                    object->service_price != 0 ||
                    object->stock_count != 0 ||
                    object->hint_count != 0)) {
            message = "non-service object has service metadata";
        }
    }
    if (!message &&
        represented_object_roles !=
            (uint32_t)PLEB_OBJECT_ROLE_ALL)
        message = "compiled object role coverage is incomplete";
    if (!message &&
        (arc_count != 20 ||
         arc_region_mask != major_region_mask))
        message = "compiled regional arc coverage is incomplete";
    for (index = 0u; !message && index < PLEB_GROUP_COUNT; ++index) {
        bool represented = false;
        size_t object_index;
        if (!PLEB_GROUPS[index].boss) continue;
        for (object_index = 0u;
             object_index < PLEB_OBJECT_COUNT; ++object_index)
            if (PLEB_OBJECTS[object_index].script == PLEB_SCRIPT_BOSS &&
                PLEB_OBJECTS[object_index].encounter_group ==
                    (int)index) {
                represented = true;
                break;
            }
        if (!represented)
            message = "compiled boss group lacks a world encounter";
    }
    {
        uint32_t valid_milestones =
            (UINT32_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_MILESTONE_COUNT) -
            UINT32_C(1);
        uint32_t resolved = UINT32_C(0);
        bool progress = true;
        for (index = 0u;
             !message && index < PLEB_CAMPAIGN_MILESTONE_COUNT;
             ++index) {
            const pleb_campaign_milestone_def *milestone =
                &PLEB_CAMPAIGN_MILESTONES[index];
            if (!milestone->id || !milestone->name ||
                !milestone->objective ||
                milestone->program < 0 ||
                (size_t)milestone->program >=
                    PLEB_CAMPAIGN_PROGRAM_COUNT ||
                (milestone->prerequisites & ~valid_milestones) !=
                    UINT32_C(0) ||
                (milestone->prerequisites &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0))
                message = "compiled campaign milestone is invalid";
        }
        while (!message && progress && resolved != valid_milestones) {
            progress = false;
            for (index = 0u;
                 index < PLEB_CAMPAIGN_MILESTONE_COUNT;
                 ++index) {
                uint32_t bit =
                    UINT32_C(1) << (unsigned int)index;
                if ((resolved & bit) == UINT32_C(0) &&
                    (PLEB_CAMPAIGN_MILESTONES[index].prerequisites &
                     ~resolved) == UINT32_C(0)) {
                    resolved |= bit;
                    progress = true;
                }
            }
        }
        if (!message && resolved != valid_milestones)
            message = "compiled campaign milestone graph is cyclic";
    }
    for (index = 0u;
         !message && index < PLEB_CAMPAIGN_PROGRAM_COUNT;
         ++index) {
        const pleb_campaign_program_def *program =
            &PLEB_CAMPAIGN_PROGRAMS[index];
        int instruction_index;
        int milestone_count = 0;
        bool has_battle = false;
        if (!program->id || program->instruction_count < 1 ||
            program->instruction_count >
                PLEB_CAMPAIGN_INSTRUCTION_LIMIT ||
            program->instructions[
                program->instruction_count - 1].opcode !=
                PLEB_CAMPAIGN_END)
            message = "compiled campaign program is invalid";
        for (instruction_index = 0;
             !message &&
             instruction_index < program->instruction_count;
             ++instruction_index) {
            const pleb_campaign_instruction *instruction =
                &program->instructions[instruction_index];
            if (instruction->opcode < PLEB_CAMPAIGN_END ||
                instruction->opcode >= PLEB_CAMPAIGN_OPCODE_COUNT)
                message = "compiled campaign opcode is invalid";
            switch (instruction->opcode) {
            case PLEB_CAMPAIGN_DIALOGUE:
                if (!instruction->text || instruction->text[0] == '\0')
                    message = "compiled campaign dialogue is invalid";
                break;
            case PLEB_CAMPAIGN_CAMERA:
                if (instruction->a < -8 || instruction->a > 8 ||
                    instruction->b < -8 || instruction->b > 8 ||
                    instruction->c < 1 || instruction->c > 600)
                    message = "compiled campaign camera is invalid";
                break;
            case PLEB_CAMPAIGN_WAIT:
                if (instruction->a < 1 || instruction->a > 600)
                    message = "compiled campaign wait is invalid";
                break;
            case PLEB_CAMPAIGN_AUDIO:
                if (instruction->a < GAME_EVENT_NONE ||
                    instruction->a > GAME_EVENT_INSTANT_VICTORY)
                    message = "compiled campaign audio cue is invalid";
                break;
            case PLEB_CAMPAIGN_EFFECT:
                if (instruction->a <= PLEB_CAMPAIGN_EFFECT_NONE ||
                    instruction->a >= PLEB_CAMPAIGN_EFFECT_COUNT ||
                    instruction->b < 1 || instruction->b > 600)
                    message = "compiled campaign effect is invalid";
                break;
            case PLEB_CAMPAIGN_CINEMATIC:
                if (instruction->a < 0 ||
                    instruction->a >= GAME_CINEMATIC_COUNT)
                    message = "compiled campaign cinematic is invalid";
                break;
            case PLEB_CAMPAIGN_JOIN_PARTY:
            case PLEB_CAMPAIGN_LEAVE_PARTY:
                if (instruction->a < 1 ||
                    instruction->a >= PLEB_PARTY_COUNT)
                    message = "compiled campaign party change is invalid";
                break;
            case PLEB_CAMPAIGN_SET_FLAG:
            case PLEB_CAMPAIGN_CLEAR_FLAG:
                if (instruction->a < 0 ||
                    (size_t)instruction->a >=
                        PLEB_CAMPAIGN_FLAG_COUNT)
                    message = "compiled campaign flag is invalid";
                break;
            case PLEB_CAMPAIGN_SET_VARIABLE:
            case PLEB_CAMPAIGN_ADD_VARIABLE:
                if (instruction->a < 0 ||
                    (size_t)instruction->a >=
                        PLEB_CAMPAIGN_VARIABLE_COUNT ||
                    instruction->b < -PLEB_MAX_CASH ||
                    instruction->b > PLEB_MAX_CASH)
                    message = "compiled campaign variable is invalid";
                break;
            case PLEB_CAMPAIGN_SET_STAGE:
                if (instruction->a < 0 || instruction->a > 20)
                    message = "compiled campaign stage is invalid";
                break;
            case PLEB_CAMPAIGN_MILESTONE:
                milestone_count++;
                if (instruction->a < 0 ||
                    (size_t)instruction->a >=
                        PLEB_CAMPAIGN_MILESTONE_COUNT)
                    message = "compiled milestone opcode is invalid";
                break;
            case PLEB_CAMPAIGN_DISCOVER_DESTINATION:
                if (!pleb_area(instruction->a))
                    message = "compiled destination opcode is invalid";
                break;
            case PLEB_CAMPAIGN_CHOICE:
                if (instruction->a < 0 ||
                    (size_t)instruction->a >=
                        PLEB_CAMPAIGN_VARIABLE_COUNT ||
                    !instruction->text || !instruction->alternate)
                    message = "compiled campaign choice is invalid";
                break;
            case PLEB_CAMPAIGN_GIVE_ITEM:
                if (!pleb_item(instruction->a) ||
                    instruction->b < 0 ||
                    instruction->b >= PLEB_PARTY_COUNT)
                    message = "compiled campaign item grant is invalid";
                break;
            case PLEB_CAMPAIGN_SET_CONDITION:
                if (instruction->a < 0 ||
                    instruction->a >= PLEB_PARTY_COUNT ||
                    !pleb_condition_definition(
                        (pleb_condition)instruction->b))
                    message = "compiled condition opcode is invalid";
                break;
            case PLEB_CAMPAIGN_MOVE:
                if (instruction->a < 0 ||
                    instruction->a >= GAME_WORLD_COLUMNS ||
                    instruction->b < 0 ||
                    instruction->b >= GAME_WORLD_ROWS)
                    message = "compiled campaign move is invalid";
                break;
            case PLEB_CAMPAIGN_TRANSITION:
                if (!pleb_area(instruction->a) ||
                    instruction->b < 0 ||
                    instruction->b >=
                        PLEB_AREAS[instruction->a].width ||
                    instruction->c < 0 ||
                    instruction->c >=
                        PLEB_AREAS[instruction->a].height ||
                    PLEB_AREAS[instruction->a]
                        .tiles[instruction->c][instruction->b] != '.')
                    message = "compiled campaign transition is invalid";
                break;
            case PLEB_CAMPAIGN_BATTLE:
                has_battle = true;
                if (!pleb_group(instruction->a) ||
                    PLEB_GROUPS[instruction->a].boss)
                    message = "compiled campaign battle is invalid";
                break;
            case PLEB_CAMPAIGN_GIVE_CASH:
                if (instruction->a < 1 ||
                    instruction->a > PLEB_MAX_CASH)
                    message = "compiled campaign cash grant is invalid";
                break;
            case PLEB_CAMPAIGN_COMPLETE:
            case PLEB_CAMPAIGN_END:
            case PLEB_CAMPAIGN_OPCODE_COUNT:
                break;
            }
        }
        if (!message &&
            (milestone_count != 1 || (has_battle && program->skippable)))
            message = "compiled campaign program contract is invalid";
    }
    for (index = 0u;
         !message && index < PLEB_CAMPAIGN_OVERLAY_COUNT;
         ++index) {
        const pleb_campaign_overlay_def *overlay =
            &PLEB_CAMPAIGN_OVERLAYS[index];
        const pleb_area_def *area = pleb_area(overlay->area);
        uint32_t valid =
            (UINT32_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_MILESTONE_COUNT) -
            UINT32_C(1);
        if (!overlay->id || !area ||
            overlay->x < 0 || overlay->x >= area->width ||
            overlay->y < 0 || overlay->y >= area->height ||
            area->tiles[overlay->y][overlay->x] !=
                overlay->base_tile ||
            (overlay->tile != 'X' && overlay->tile != '=') ||
            overlay->requires == UINT32_C(0) ||
            (overlay->requires & ~valid) != UINT32_C(0) ||
            (overlay->forbids & ~valid) != UINT32_C(0) ||
            (overlay->requires & overlay->forbids) != UINT32_C(0))
            message = "compiled campaign overlay is invalid";
    }
    if (message && error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    else if (!message && error && error_size)
        error[0] = '\0';
    return message == NULL;
}
