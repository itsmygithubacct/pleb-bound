#include "game_internal.h"
#include "game_save_layout.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static bool equipment_entry_valid(int item_index, pleb_item_kind kind,
                                  int member_index)
{
    const pleb_item_def *item;
    if (item_index == -1) return true;
    item = pleb_item(item_index);
    return item &&
           item->kind == kind &&
            (item->eligible_members &
             (UINT32_C(1) << (unsigned int)member_index)) != 0u;
}

bool pb_equipment_valid(const pleb_party_member *member,
                            int member_index)
{
    return equipment_entry_valid(
               member->weapon, PLEB_ITEM_WEAPON, member_index) &&
           equipment_entry_valid(
               member->body, PLEB_ITEM_BODY, member_index) &&
           equipment_entry_valid(
               member->head, PLEB_ITEM_HEAD, member_index) &&
           equipment_entry_valid(
               member->charm, PLEB_ITEM_CHARM, member_index);
}

static bool member_defenses_valid(const pleb_party_member *member)
{
    if (!member ||
        member->physical_shield < 0 ||
        member->physical_shield > GAME_MAX_DEFENSE_POWER ||
        member->physical_shield_hits < 0 ||
        member->physical_shield_hits > 8 ||
        member->ability_shield < 0 ||
        member->ability_shield > GAME_MAX_DEFENSE_POWER ||
        member->ability_shield_rounds < 0 ||
        member->ability_shield_rounds > 8 ||
        member->counter_power < 0 ||
        member->counter_power > GAME_MAX_DEFENSE_POWER ||
        member->counter_hits < 0 ||
        member->counter_hits > 8 ||
        member->reflect_hits < 0 ||
        member->reflect_hits > 8)
        return false;
    return (member->physical_shield == 0) ==
               (member->physical_shield_hits == 0) &&
           (member->ability_shield == 0) ==
               (member->ability_shield_rounds == 0) &&
           (member->counter_power == 0) ==
               (member->counter_hits == 0);
}

bool pb_member_defenses_clear(const pleb_party_member *member)
{
    return member && member->physical_shield == 0 &&
           member->physical_shield_hits == 0 &&
           member->ability_shield == 0 &&
           member->ability_shield_rounds == 0 &&
           member->counter_power == 0 &&
           member->counter_hits == 0 &&
           member->reflect_hits == 0;
}

bool pb_unused_field_enemy_clear(
    const pleb_field_enemy_state *field)
{
    return field && field->x == 0 && field->y == 0 &&
           field->facing == GAME_PLAYER_DOWN &&
           field->mode == PLEB_FIELD_IDLE &&
           field->wait_steps == 0 && field->respawn_steps == 0;
}

static bool encounter_metadata_valid(const game_state *game)
{
    const pleb_group_def *base_group;
    int expected_kinds[PLEB_ENEMY_SLOTS] = {-1, -1, -1};
    int expected_count;
    int expected_cash;
    int expected_xp;
    int index;
    int actor_count = 0;
    uint32_t valid_field_mask =
        PLEB_FIELD_ENEMY_COUNT >= 32u ?
        UINT32_MAX :
        (UINT32_C(1) << (unsigned int)PLEB_FIELD_ENEMY_COUNT) -
            UINT32_C(1);
    if (!game) return false;
    if (!pb_mode_is_battle(game->mode))
        return game->field_encounter_enemy == -1 &&
               game->field_encounter_mask == UINT32_C(0) &&
               game->encounter_cash_reward == 0 &&
               game->encounter_xp_reward == 0;
    base_group = pleb_group(game->encounter_group);
    if (!base_group || game->encounter_cash_reward < 0 ||
        game->encounter_cash_reward > PLEB_MAX_CASH ||
        game->encounter_xp_reward < 0 ||
        game->encounter_xp_reward > PLEB_MAX_XP ||
        (game->field_encounter_mask & ~valid_field_mask) != UINT32_C(0))
        return false;
    expected_count = base_group->enemy_count;
    expected_cash = base_group->cash;
    expected_xp = base_group->xp;
    for (index = 0; index < expected_count; ++index)
        expected_kinds[index] = base_group->enemies[index];
    if (game->field_encounter_enemy < 0) {
        return game->field_encounter_mask == UINT32_C(0) &&
               game->encounter_cash_reward == expected_cash &&
               game->encounter_xp_reward == expected_xp;
    } else {
        const pleb_field_enemy_def *source =
            pleb_field_enemy(game->field_encounter_enemy);
        uint32_t source_bit =
            UINT32_C(1) <<
            (unsigned int)game->field_encounter_enemy;
        if (!source ||
            !pleb_field_enemy_offers_group(
                game->field_encounter_enemy,
                game->encounter_group) ||
            game->scripted_battle_object >= 0 ||
            (game->field_encounter_mask & source_bit) == UINT32_C(0))
            return false;
        for (index = 0;
             (size_t)index < PLEB_FIELD_ENEMY_COUNT; ++index) {
            const pleb_field_enemy_def *candidate;
            const pleb_group_def *candidate_group = NULL;
            int slot;
            if ((game->field_encounter_mask &
                 (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0))
                continue;
            actor_count++;
            if (game->field_enemies[index].mode !=
                PLEB_FIELD_DESPAWN)
                return false;
            if (index == game->field_encounter_enemy) continue;
            candidate = pleb_field_enemy(index);
            if (!candidate ||
                expected_count >= PLEB_ENEMY_SLOTS ||
                expected_count >= game->enemy_count ||
                !base_group->join_family ||
                !pb_field_join_geometry(
                    game, game->field_encounter_enemy, index))
                return false;
            for (slot = 0; slot < candidate->group_count; ++slot) {
                const pleb_group_def *offered =
                    pleb_group(candidate->groups[slot]);
                if (offered && offered->enemy_count > 0 &&
                    offered->join_family &&
                    strcmp(base_group->join_family,
                           offered->join_family) == 0 &&
                    game->enemies[expected_count].kind ==
                        offered->enemies[0] &&
                    game->encounter_cash_reward ==
                        pb_capped_add(
                            expected_cash,
                            pb_proportional_group_reward(
                                offered->cash,
                                offered->enemy_count),
                            PLEB_MAX_CASH) &&
                    game->encounter_xp_reward ==
                        pb_capped_add(
                            expected_xp,
                            pb_proportional_group_reward(
                                offered->xp,
                                offered->enemy_count),
                            PLEB_MAX_XP)) {
                    candidate_group = offered;
                    break;
                }
            }
            if (!candidate_group) return false;
            expected_kinds[expected_count++] =
                candidate_group->enemies[0];
            expected_cash = pb_capped_add(
                expected_cash,
                pb_proportional_group_reward(
                    candidate_group->cash,
                    candidate_group->enemy_count),
                PLEB_MAX_CASH);
            expected_xp = pb_capped_add(
                expected_xp,
                pb_proportional_group_reward(
                    candidate_group->xp,
                    candidate_group->enemy_count),
                PLEB_MAX_XP);
        }
        if (actor_count < 1 ||
            actor_count > PLEB_FIELD_ENCOUNTER_ACTOR_CAP)
            return false;
    }
    /* A lone field group can call its authored reinforcement during combat.
     * It does not add a field actor or change the encounter's rewards. Joined
     * groups already occupy that slot, so they cannot make this call. */
    if (actor_count == 1 && expected_count < PLEB_ENEMY_SLOTS &&
        game->enemy_count == expected_count + 1 &&
        base_group->reinforcement_enemy >= 0 &&
        game->battle_round >= base_group->reinforcement_round)
        expected_kinds[expected_count++] = base_group->reinforcement_enemy;
    if (game->enemy_count != expected_count ||
        game->encounter_cash_reward != expected_cash ||
        game->encounter_xp_reward != expected_xp)
        return false;
    for (index = 0; index < expected_count; ++index)
        if (game->enemies[index].kind != expected_kinds[index])
            return false;
    return true;
}

static bool compiled_content_valid(void)
{
    static bool checked;
    static bool valid;
    if (!checked) {
        valid = pleb_content_validate(NULL, 0u);
        checked = true;
    }
    return valid;
}

bool game_validate(const game_state *game, char *error, size_t error_size)
{
    const char *message = NULL;
    uint32_t order_mask = 0u;
    int group_stack_count = 0;
    int storage_stack_count = 0;
    int index;
    if (!game) message = "state pointer is null";
    if (!message && !compiled_content_valid())
        message = "compiled campaign data is invalid";
    if (!message && !pleb_area(game->area)) message = "area is invalid";
    if (!message && !pb_tile_walkable_for_game(
            game, game->area, game->player_x, game->player_y))
        message = "player occupies a blocked tile";
    if (!message && (game->cash < 0 || game->cash > PLEB_MAX_CASH ||
                     game->bank_balance < 0 ||
                     game->bank_balance > PLEB_MAX_CASH ||
                     game->story_stage < 0 ||
                     game->story_stage > 20 || game->joined_mask == 0u ||
                     (game->joined_mask & ~PLEB_PARTY_MASK) != 0u ||
                     (game->role_tutorial_mask &
                      ~PLEB_ROLE_TUTORIAL_ALL) != 0u ||
                     (game->joined_mask & UINT32_C(1)) == 0u))
        message = "campaign progression is invalid";
    if (!message &&
        (!pleb_area(game->checkpoint_area) ||
         !pb_tile_walkable_for_game(
             game, game->checkpoint_area,
             game->checkpoint_x, game->checkpoint_y) ||
         game->remote_service_uses >
             PLEB_REMOTE_SERVICE_LIMIT))
        message = "checkpoint or remote service state is invalid";
    if (!message &&
        (game->movement_mode < PLEB_MOVEMENT_WALK ||
         game->movement_mode > PLEB_MOVEMENT_PARCEL_SCOOTER ||
         (game->known_destinations & ~pb_destination_mask_all()) !=
             UINT32_C(0) ||
         game->known_destinations == UINT32_C(0) ||
         game->selected_destination < 0 ||
         (size_t)game->selected_destination >= PLEB_AREA_COUNT ||
         !game_destination_known(game, game->selected_destination)))
        message = "movement or destination state is invalid";
    if (!message &&
        game->movement_mode != PLEB_MOVEMENT_WALK &&
        !pb_movement_mode_eligible(game, game->movement_mode))
        message = "active movement mode is no longer eligible";
    if (!message && !pb_follower_train_valid(game))
        message = "party follower train is invalid";
    for (index = 0; !message && index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if ((size_t)index >= PLEB_FIELD_ENEMY_COUNT) {
            if (!pb_unused_field_enemy_clear(field))
                message = "unused field enemy state is not canonical";
            continue;
        }
        {
            const pleb_field_enemy_def *definition =
                &PLEB_FIELD_ENEMIES[index];
            int other;
            if (field->facing < GAME_PLAYER_DOWN ||
                field->facing > GAME_PLAYER_UP ||
                field->mode < PLEB_FIELD_IDLE ||
                field->mode >= PLEB_FIELD_MODE_COUNT ||
                field->wait_steps < 0 || field->wait_steps > 99 ||
                field->respawn_steps < 0 ||
                field->respawn_steps > definition->respawn_steps ||
                !pb_tile_walkable_for_game(
                    game, definition->area, field->x, field->y) ||
                pb_field_distance(
                    field->x, field->y, definition->x, definition->y) >
                    definition->leash_radius ||
                (field->mode == PLEB_FIELD_DESPAWN &&
                 (field->wait_steps != 0 ||
                  field->respawn_steps < 1)) ||
                (field->mode != PLEB_FIELD_DESPAWN &&
                 (field->respawn_steps != 0 ||
                  pb_field_hazard_at(
                      definition->area, field->x, field->y) ||
                  pb_field_cell_reserved(
                      definition->area, field->x, field->y))))
                message = "field enemy state is invalid";
            if (!message && pb_field_enemy_active(field) &&
                pb_follower_at(
                    game, definition->area, field->x, field->y))
                message = "party train overlaps a visible field enemy";
            for (other = 0; !message && other < index; ++other) {
                const pleb_field_enemy_def *other_definition =
                    pleb_field_enemy(other);
                const pleb_field_enemy_state *other_field =
                    &game->field_enemies[other];
                if (other_definition &&
                    pb_field_enemy_active(field) &&
                    pb_field_enemy_active(other_field) &&
                    definition->area == other_definition->area &&
                    field->x == other_field->x &&
                    field->y == other_field->y)
                    message = "visible field enemies overlap";
            }
        }
    }
    if (!message &&
        (game->field_encounter_enemy < -1 ||
         (game->field_encounter_enemy >= 0 &&
          (size_t)game->field_encounter_enemy >=
              PLEB_FIELD_ENEMY_COUNT)))
        message = "field encounter link is invalid";
    if (!message && game->field_encounter_enemy >= 0) {
        const pleb_field_enemy_def *definition =
            pleb_field_enemy(game->field_encounter_enemy);
        if (!pb_mode_is_battle(game->mode) || !definition ||
            game->field_enemies[game->field_encounter_enemy].mode !=
                PLEB_FIELD_DESPAWN ||
            !pleb_field_enemy_offers_group(
                game->field_encounter_enemy,
                game->encounter_group))
            message = "field encounter link is inconsistent";
    }
    if (!message && !pb_mode_is_battle(game->mode) &&
        game->field_encounter_enemy != -1)
        message = "inactive field encounter link was not cleared";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (!pb_stored_party_name_is_valid(game->party_names[index]))
            message = "party name is invalid or noncanonical";
    for (index = 0;
         !message && index < PLEB_PERSONAL_PROMPT_COUNT; ++index)
        if (!pb_stored_personal_value_is_valid(
                game->personal_values[index]))
            message = "personal prompt value is invalid or noncanonical";
    if (!message && (game->active_member < 0 ||
                     game->active_member >= PLEB_PARTY_COUNT ||
                     game->selected_party < 0 ||
                     game->selected_party >= PLEB_PARTY_COUNT ||
                     game->selected_item < 0 ||
                     game->selected_item >= PLEB_INVENTORY_COUNT ||
                     game->inventory_owner < 0 ||
                     game->inventory_owner >= PLEB_PARTY_COUNT ||
                     game->inventory_target < 0 ||
                     game->inventory_target >= PLEB_PARTY_COUNT ||
                     game->inventory_verb < PLEB_INVENTORY_USE ||
                     game->inventory_verb >=
                         PLEB_INVENTORY_VERB_COUNT ||
                     game->inventory_sort <
                         PLEB_INVENTORY_SORT_CATALOG ||
                     game->inventory_sort >=
                         PLEB_INVENTORY_SORT_COUNT ||
                     game->inventory_filter <
                         PLEB_INVENTORY_FILTER_OWNED ||
                     game->inventory_filter >=
                         PLEB_INVENTORY_FILTER_COUNT))
        message = "party or menu selection is invalid";
    if (!message &&
        ((game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->active_member)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->selected_party)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->inventory_owner)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->inventory_target)) == 0u))
        message = "selected party member has not joined";
    for (index = 0; !message && index < PLEB_INVENTORY_COUNT; ++index) {
        int owner;
        const pleb_item_def *definition = pleb_item(index);
        bool group_owned = pb_inventory_item_group_owned(index);
        if (game->group_inventory[index] < 0 ||
            game->group_inventory[index] > PLEB_ITEM_STACK_LIMIT ||
            (!group_owned && game->group_inventory[index] != 0))
            message = "group inventory quantity is invalid";
        if (group_owned && game->group_inventory[index] > 0)
            group_stack_count++;
        for (owner = 0; !message && owner < PLEB_PARTY_COUNT; ++owner)
            if (game->personal_inventory[owner][index] < 0 ||
                game->personal_inventory[owner][index] >
                    PLEB_ITEM_STACK_LIMIT ||
                (group_owned &&
                 game->personal_inventory[owner][index] != 0) ||
                (game->personal_inventory[owner][index] == 0 &&
                 (game->item_age[owner][index] != UINT8_C(0) ||
                  game->repair_progress[owner][index] !=
                      UINT8_C(0))) ||
                (pleb_item(index)->family ==
                     PLEB_ITEM_FAMILY_TRANSFORMING ?
                 game->item_age[owner][index] >
                     (uint8_t)pleb_item(index)->transform_steps :
                 game->item_age[owner][index] != UINT8_C(0)) ||
                (pleb_item(index)->repair_result >= 0 ?
                 game->repair_progress[owner][index] >
                     (uint8_t)pleb_item(index)->repair_threshold :
                 game->repair_progress[owner][index] != UINT8_C(0)))
                message = "personal inventory quantity is invalid";
        if (game->storage_inventory[index] < 0 ||
            game->storage_inventory[index] >
                PLEB_ITEM_STACK_LIMIT ||
            (game->storage_inventory[index] > 0 &&
             (group_owned ||
              pb_item_has_policy(
                  definition,
                  PLEB_ITEM_DELIVERY_RESTRICTED))) ||
            (game->storage_inventory[index] == 0 &&
             (game->storage_age[index] != UINT8_C(0) ||
              game->storage_repair_progress[index] !=
                  UINT8_C(0))) ||
            (definition->family ==
                 PLEB_ITEM_FAMILY_TRANSFORMING ?
             game->storage_age[index] >
                 (uint8_t)definition->transform_steps :
             game->storage_age[index] != UINT8_C(0)) ||
            (definition->repair_result >= 0 ?
             game->storage_repair_progress[index] >
                 (uint8_t)definition->repair_threshold :
             game->storage_repair_progress[index] !=
                 UINT8_C(0)))
            message = "storage inventory state is invalid";
        if (game->storage_inventory[index] > 0)
            storage_stack_count++;
    }
    if (!message &&
        group_stack_count > (int)GAME_V15_GROUP_STACK_SLOTS)
        message = "group inventory exceeds its save slot capacity";
    if (!message && storage_stack_count > PLEB_STORAGE_SLOTS)
        message = "storage inventory exceeds its stack capacity";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (game_inventory_used_slots(game, index) >
            PLEB_PERSONAL_INVENTORY_SLOTS)
            message = "personal inventory exceeds its slot capacity";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index) {
        const pleb_item_def *modifier =
            pleb_item(game->selected_modifier[index]);
        if (game->selected_modifier[index] < -1 ||
            (game->selected_modifier[index] >= 0 &&
             (!modifier ||
              modifier->family != PLEB_ITEM_FAMILY_MODIFIER ||
              game->personal_inventory[index][
                  game->selected_modifier[index]] < 1)))
            message = "armed item modifier is invalid";
    }
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        int required_xp = pleb_xp_for_level(member->level);
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            member->xp < 0 || member->xp > PLEB_MAX_XP ||
            member->bond < 0 || member->bond > 10 ||
            (member->level < PLEB_MAX_LEVEL &&
             (required_xp < 1 || member->xp >= required_xp)) ||
            (member->level == PLEB_MAX_LEVEL && member->xp != 0))
            message = "party progression is invalid";
        else if (member->max_hp != pb_member_max_hp(index, member->level) ||
                 member->max_pp != pb_member_max_pp(index, member->level) ||
                 member->hp < 0 || member->hp > member->max_hp ||
                 member->target_hp < 0 || member->target_hp > member->max_hp ||
                 member->pp < 0 || member->pp > member->max_pp)
            message = "rolling HP or PP is invalid";
        else if (member->condition < PLEB_CONDITION_NONE ||
                 member->condition >= PLEB_CONDITION_COUNT ||
                 game->formation[index] < PLEB_FORMATION_FRONT ||
                 game->formation[index] >= PLEB_FORMATION_COUNT ||
                 !pb_equipment_valid(member, index) ||
                 !member_defenses_valid(member))
            message =
                "party condition, formation, defense, or equipment is invalid";
        else if (game->selected_psi[index] < 0 ||
                 (size_t)game->selected_psi[index] >= PLEB_PSI_COUNT ||
                 PLEB_PSI[game->selected_psi[index]].owner != index ||
                 (member->learned_psi &
                  (UINT32_C(1) <<
                  (unsigned int)game->selected_psi[index])) == 0u)
            message = "selected PSI is invalid";
        else if (game->selected_role_technique[index] < 0 ||
                 (size_t)game->selected_role_technique[index] >=
                     PLEB_ROLE_TECHNIQUE_DATA_COUNT ||
                 PLEB_ROLE_TECHNIQUES[
                     game->selected_role_technique[index]].owner != index)
            message = "selected role technique is invalid";
    }
    if (!message && pb_joined_front_count(game) < 1)
        message = "formation has no joined front member";
    if (!message &&
        (game->battle_log_count < 0 ||
         game->battle_log_count > PLEB_BATTLE_LOG_LINES))
        message = "battle log count is invalid";
    for (index = 0; !message && index < PLEB_BATTLE_LOG_LINES; ++index) {
        bool active = index < game->battle_log_count;
        if ((active &&
             (game->battle_log[index][0] == '\0' ||
              !memchr(game->battle_log[index], '\0',
                      sizeof game->battle_log[index]))) ||
            (!active && game->battle_log[index][0] != '\0'))
            message = "battle log entry is invalid";
    }
    if (!message &&
        ((game->guest.kind == PLEB_GUEST_NONE &&
          (game->guest.active || game->guest.hp != 0 ||
           game->guest.max_hp != 0 || game->guest.assists != 0u)) ||
         (game->guest.kind != PLEB_GUEST_NONE &&
          (game->guest.kind < PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ||
           game->guest.kind >= PLEB_GUEST_KIND_COUNT ||
           game->guest.max_hp < 1 || game->guest.hp < 0 ||
           game->guest.hp > game->guest.max_hp))))
        message = "temporary guest state is invalid";
    if (!message && !pb_party_conscious(game)) message = "the party is unconscious";
    if (!message && (game->mode < GAME_MODE_WORLD ||
                     game->mode > GAME_MODE_CINEMATIC))
        message = "game mode is invalid";
    if (!message) {
        uint32_t valid_milestones = pb_campaign_milestone_mask_all();
        uint64_t valid_programs =
            (UINT64_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_PROGRAM_COUNT) -
            UINT64_C(1);
        uint64_t valid_flags =
            PLEB_CAMPAIGN_FLAG_COUNT == 64u ?
            UINT64_MAX :
            (UINT64_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_FLAG_COUNT) -
                UINT64_C(1);
        uint32_t valid_cinematics =
            (UINT32_C(1) <<
             (unsigned int)GAME_CINEMATIC_COUNT) -
            UINT32_C(1);
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if ((game->milestone_flags & ~valid_milestones) != UINT32_C(0) ||
            (game->story_flags & ~valid_flags) != UINT64_C(0) ||
            (game->campaign_seen & ~valid_programs) != UINT64_C(0) ||
            (game->cinematic_flags & ~valid_cinematics) != UINT32_C(0))
            message = "campaign masks contain unknown stable ids";
        for (index = 0;
             !message && index < GAME_CAMPAIGN_VARIABLE_SLOTS;
             ++index)
            if (game->campaign_variables[index] < -PLEB_MAX_CASH ||
                game->campaign_variables[index] > PLEB_MAX_CASH ||
                ((size_t)index >= PLEB_CAMPAIGN_VARIABLE_COUNT &&
                 game->campaign_variables[index] != 0))
                message = "campaign variable state is invalid";
        if (!message &&
            (game->campaign_choice < 0 ||
             game->campaign_choice > 1 ||
             game->campaign_wait_ticks < 0 ||
             game->campaign_wait_ticks > 600 ||
             game->campaign_camera_x < -8 ||
             game->campaign_camera_x > 8 ||
             game->campaign_camera_y < -8 ||
             game->campaign_camera_y > 8 ||
             game->campaign_camera_ticks < 0 ||
             game->campaign_camera_ticks > 600 ||
             game->campaign_effect < PLEB_CAMPAIGN_EFFECT_NONE ||
             game->campaign_effect >= PLEB_CAMPAIGN_EFFECT_COUNT ||
             game->campaign_effect_ticks < 0 ||
             game->campaign_effect_ticks > 600 ||
             (game->campaign_camera_ticks == 0 &&
              (game->campaign_camera_x != 0 ||
               game->campaign_camera_y != 0)) ||
             (game->campaign_effect_ticks == 0 &&
              game->campaign_effect != PLEB_CAMPAIGN_EFFECT_NONE)))
            message = "campaign presentation state is invalid";
        if (!message && game->campaign_program < 0) {
            if (game->campaign_program != -1 ||
                game->campaign_pc != 0 ||
                game->campaign_wait_ticks != 0 ||
                game->mode == GAME_MODE_CAMPAIGN ||
                game->mode == GAME_MODE_CINEMATIC)
                message = "inactive campaign program state is invalid";
        } else if (!message) {
            bool active_mode =
                game->mode == GAME_MODE_DIALOGUE ||
                game->mode == GAME_MODE_CAMPAIGN ||
                game->mode == GAME_MODE_CINEMATIC ||
                game->mode == GAME_MODE_INVENTORY ||
                pb_mode_is_battle(game->mode);
            if (!program || game->campaign_pc < 0 ||
                game->campaign_pc >= program->instruction_count ||
                !active_mode ||
                (game->mode == GAME_MODE_DIALOGUE &&
                 game->dialogue_object != -1) ||
                (game->mode == GAME_MODE_CINEMATIC &&
                 game->cinematic_index < 0) ||
                (game->campaign_wait_ticks > 0 &&
                 game->mode != GAME_MODE_CAMPAIGN))
                message = "active campaign program state is invalid";
            if (!message) {
                const pleb_campaign_instruction *previous =
                    game->campaign_pc > 0 ?
                    &program->instructions[game->campaign_pc - 1] :
                    NULL;
                const pleb_campaign_instruction *current =
                    &program->instructions[game->campaign_pc];
                if ((game->mode == GAME_MODE_DIALOGUE &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_DIALOGUE)) ||
                    (game->mode == GAME_MODE_CINEMATIC &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_CINEMATIC ||
                      previous->a != game->cinematic_index)) ||
                    (game->mode == GAME_MODE_CAMPAIGN &&
                     ((game->campaign_wait_ticks > 0 &&
                       (!previous ||
                        previous->opcode != PLEB_CAMPAIGN_WAIT)) ||
                      (game->campaign_wait_ticks == 0 &&
                       current->opcode != PLEB_CAMPAIGN_CHOICE))) ||
                    (game->mode == GAME_MODE_INVENTORY &&
                     (game->return_mode != GAME_MODE_CAMPAIGN ||
                      current->opcode != PLEB_CAMPAIGN_GIVE_ITEM)) ||
                    (pb_mode_is_battle(game->mode) &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_BATTLE ||
                      previous->a != game->encounter_group)))
                    message =
                        "campaign mode does not match its instruction boundary";
            }
        }
    }
    if (!message && game->mode == GAME_MODE_POWER) {
        const pleb_psi_def *power =
            game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_psi(game->selected_psi[game->active_member]) : NULL;
        if (game->return_mode != GAME_MODE_WORLD ||
            !power ||
            !pb_psi_allows_context(power, PLEB_POWER_FIELD_USE) ||
            game->party[game->active_member].hp <= 0)
            message = "field power selection state is invalid";
    }
    if (!message && game->mode == GAME_MODE_ROLE) {
        const pleb_role_technique_def *technique =
            game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_role_technique(
                game->selected_role_technique[
                    game->active_member]) : NULL;
        if (game->return_mode != GAME_MODE_WORLD ||
            game->transition_ticks != 0 ||
            game->auto_battle ||
            game->party[game->active_member].hp <= 0 ||
            !technique ||
            technique->owner != game->active_member)
            message = "role technique selection state is invalid";
    }
    if (!message && game->mode == GAME_MODE_TRAVEL &&
        (game->return_mode != GAME_MODE_WORLD ||
         game->movement_mode != PLEB_MOVEMENT_WALK ||
         !pb_movement_mode_eligible(
             game, PLEB_MOVEMENT_MOON_TOKEN_FOLD) ||
         pb_travel_is_interrupted(game)))
        message = "travel selection state is invalid";
    if (!message) {
        const pleb_object_def *service =
            pleb_object(game->service_object);
        bool active = game->mode == GAME_MODE_SERVICE;
        int cursor_limit = 1;
        if (active && service) {
            if (service->service == PLEB_SERVICE_STORE)
                cursor_limit = service->stock_count;
            else if (service->service == PLEB_SERVICE_BANK)
                cursor_limit = 4;
            else if (service->service == PLEB_SERVICE_STORAGE ||
                     service->service == PLEB_SERVICE_CHECKPOINT)
                cursor_limit = PLEB_INVENTORY_COUNT;
        }
        if ((active &&
             (!service ||
              service->service <= PLEB_SERVICE_NONE ||
              service->service >= PLEB_SERVICE_KIND_COUNT ||
              service->service == PLEB_SERVICE_LODGING ||
              service->area != game->area ||
              game->return_mode != GAME_MODE_WORLD ||
              game->service_cursor < 0 ||
              game->service_cursor >= cursor_limit)) ||
            (!active &&
             (game->service_object != -1 ||
              game->service_cursor != 0 ||
              game->service_action != PLEB_SERVICE_PRIMARY)) ||
            game->service_owner < 0 ||
            game->service_owner >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->service_owner)) == UINT32_C(0) ||
            game->service_action < PLEB_SERVICE_PRIMARY ||
            game->service_action >= PLEB_SERVICE_ACTION_COUNT)
            message = "service menu state is invalid";
    }
    if (!message &&
        (game->last_battle_outcome < PLEB_BATTLE_OUTCOME_NONE ||
         game->last_battle_outcome >= PLEB_BATTLE_OUTCOME_COUNT ||
         game->encounter_advantage < PLEB_ADVANTAGE_NORMAL ||
         game->encounter_advantage >= PLEB_ADVANTAGE_COUNT ||
         game->run_attempts < 0 || game->run_attempts > 99 ||
         game->action_order_count < 0 ||
         game->action_order_count > PLEB_ACTION_SLOTS ||
         game->action_order_cursor < 0 ||
         game->action_order_cursor > game->action_order_count))
        message = "battle sequence metadata is invalid";
    for (index = 0; !message && index < PLEB_ACTION_SLOTS; ++index) {
        int token = game->action_order[index];
        int score = game->action_scores[index];
        if (index < game->action_order_count) {
            uint32_t bit;
            if (token < 0 || token >= PLEB_ACTION_SLOTS || score < 1) {
                message = "battle action token is invalid";
                break;
            }
            bit = UINT32_C(1) << (unsigned int)token;
            if ((order_mask & bit) != 0u)
                message = "battle action order contains a duplicate";
            order_mask |= bit;
            if (index > 0 &&
                (game->action_scores[index - 1] < score ||
                 (game->action_scores[index - 1] == score &&
                  game->action_order[index - 1] > token)))
                message = "battle action order is not stable";
        } else if (token != -1 || score != -1) {
            message = "unused battle action token is not empty";
        }
    }
    if (!message && pb_mode_is_battle(game->mode) &&
        (game->action_order_count < 1 ||
         game->action_order_cursor < 1 ||
         game->action_order[game->action_order_cursor - 1] !=
             game->active_member))
        message = "encounter action cursor is inconsistent";
    if (!message && !pb_mode_is_battle(game->mode) &&
        (game->action_order_count != 0 || game->action_order_cursor != 0 ||
         game->run_attempts != 0 ||
         game->encounter_advantage != PLEB_ADVANTAGE_NORMAL ||
         game->auto_battle))
        message = "inactive battle sequence was not cleared";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (!pb_mode_is_battle(game->mode) &&
            !pb_member_defenses_clear(&game->party[index]))
            message = "inactive battle defense was not cleared";
    if (!message && !pb_mode_is_battle(game->mode) &&
        game->battle_log_count != 0)
        message = "inactive battle log was not cleared";
    if (!message &&
        (game->player_facing < GAME_PLAYER_DOWN ||
         game->player_facing > GAME_PLAYER_UP ||
         game->player_offset_x < -GAME_FIELD_SUBCELL_LIMIT ||
         game->player_offset_x > GAME_FIELD_SUBCELL_LIMIT ||
         game->player_offset_y < -GAME_FIELD_SUBCELL_LIMIT ||
         game->player_offset_y > GAME_FIELD_SUBCELL_LIMIT ||
         game->walk_ticks > 12u ||
         game->walk_dx_pixels < -GAME_FIELD_TILE_PIXELS ||
         game->walk_dx_pixels > GAME_FIELD_TILE_PIXELS ||
         game->walk_dy_pixels < -GAME_FIELD_TILE_PIXELS ||
         game->walk_dy_pixels > GAME_FIELD_TILE_PIXELS ||
         (game->walk_dx_pixels != 0 &&
          game->walk_dy_pixels != 0) ||
         (game->walk_ticks == 0u &&
          (game->walk_dx_pixels != 0 ||
           game->walk_dy_pixels != 0))))
        message = "player movement presentation is invalid";
    if (!message && (game->cinematic_index < -1 ||
                     game->cinematic_index >= GAME_CINEMATIC_COUNT))
        message = "cinematic selection is invalid";
    if (!message && game->cinematic_index >= 0 &&
        !((game->campaign_complete &&
           game->mode == GAME_MODE_COMPLETE) ||
          (game->campaign_program >= 0 &&
           game->mode == GAME_MODE_CINEMATIC)))
        message = "cinematic state is inconsistent";
    if (!message && (game->return_mode < GAME_MODE_WORLD ||
                     game->return_mode > GAME_MODE_CINEMATIC ||
                     game->battle_speed < PLEB_BATTLE_SPEED_NORMAL ||
                     game->battle_speed >= PLEB_BATTLE_SPEED_COUNT ||
                     game->rolling_hp_speed <
                         PLEB_ROLLING_HP_SPEED_NORMAL ||
                     game->rolling_hp_speed >=
                         PLEB_ROLLING_HP_SPEED_COUNT ||
                     game->timing_pattern < PLEB_TIMING_CENTER ||
                     game->timing_pattern > PLEB_TIMING_DOUBLE ||
                     game->timing_grade < 0 ||
                     game->timing_grade > 2 ||
                     game->timing_offset_ticks <
                         PLEB_TIMING_OFFSET_MIN ||
                     game->timing_offset_ticks >
                         PLEB_TIMING_OFFSET_MAX ||
                     game->flash_ticks < 0 ||
                     game->flash_ticks > 7 ||
                     game->transition_ticks < 0 ||
                     game->transition_ticks > 12))
        message = "return mode or timing state is invalid";
    if (!message &&
        (game->standard_attack_ticks < 0 ||
         game->standard_attack_ticks > GAME_STANDARD_ATTACK_TICKS ||
         (game->standard_attack_ticks == 0 &&
          (game->standard_attack_actor != -1 ||
           game->standard_attack_target != -1)) ||
         (game->standard_attack_ticks > 0 &&
          (game->standard_attack_actor < 0 ||
           game->standard_attack_actor >= PLEB_PARTY_COUNT ||
           (game->joined_mask &
            (UINT32_C(1) <<
             (unsigned int)game->standard_attack_actor)) == 0u ||
           !((game->mode == GAME_MODE_WORLD &&
              game->standard_attack_actor == PLEB_ROLE_KID &&
              game->standard_attack_target == -1) ||
             (pb_mode_is_battle(game->mode) &&
              game->standard_attack_target >= 0 &&
              game->standard_attack_target < game->enemy_count))))))
        message = "standard attack presentation is invalid";
    if (!message &&
        (game->enemy_attack_ticks < 0 ||
         game->enemy_attack_ticks > PLEB_ENEMY_ATTACK_TICKS ||
         (game->enemy_attack_ticks == 0 &&
          (game->enemy_attack_actor != -1 ||
           game->enemy_attack_target != -1 ||
           game->enemy_attack_damage != 0)) ||
         (game->enemy_attack_ticks > 0 &&
          (!pb_mode_is_battle(game->mode) ||
           game->enemy_attack_actor < 0 ||
           game->enemy_attack_actor >= game->enemy_count ||
           !((game->enemy_attack_target >= 0 &&
              game->enemy_attack_target < PLEB_PARTY_COUNT &&
              (game->joined_mask &
               (UINT32_C(1) <<
                (unsigned int)game->enemy_attack_target)) != 0u) ||
             (game->enemy_attack_target == -2 &&
              game->guest.active)) ||
           game->enemy_attack_damage < 0))))
        message = "enemy attack presentation is invalid";
    if (!message && game->mode == GAME_MODE_DIALOGUE) {
        const pleb_object_def *dialogue =
            pleb_object(game->dialogue_object);
        if (game->campaign_program >= 0) {
            if (game->dialogue_object != -1 ||
                game->return_mode != GAME_MODE_CAMPAIGN)
                message = "campaign dialogue state is invalid";
        } else if (!dialogue || game->dialogue_line < 0 ||
                   game->dialogue_line >= dialogue->dialogue_count) {
            message = "dialogue state is invalid";
        }
    }
    if (!message && pb_mode_is_battle(game->mode)) {
        if (!pleb_group(game->encounter_group) || game->enemy_count < 1 ||
            game->enemy_count > PLEB_ENEMY_SLOTS || game->target_enemy < 0 ||
            game->target_enemy >= game->enemy_count)
            message = "encounter group is invalid";
        for (index = 0; !message && index < game->enemy_count; ++index) {
            const pleb_enemy_state *enemy = &game->enemies[index];
            if (!pleb_enemy(enemy->kind) || enemy->max_hp < 1 ||
                enemy->hp < 0 || enemy->hp > enemy->max_hp ||
                enemy->mood < 0 || enemy->mood > PLEB_MAX_MOOD ||
                enemy->condition < PLEB_ENEMY_NORMAL ||
                enemy->condition > PLEB_ENEMY_DEFEATED ||
                (enemy->condition == PLEB_ENEMY_DEFEATED &&
                 enemy->hp != 0))
                message = "enemy state is invalid";
        }
    }
    if (!message && !encounter_metadata_valid(game))
        message = "encounter source or reward metadata is invalid";
    if (!message && game->campaign_complete &&
        (game->story_stage < 5 ||
         game->mode != GAME_MODE_COMPLETE ||
         game->milestone_flags != pb_campaign_milestone_mask_all()))
        message = "campaign ended before its final chapter";
    if (!message && !game->campaign_complete &&
        game->mode == GAME_MODE_COMPLETE)
        message = "campaign completion state is inconsistent";
    if (message && error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    else if (!message && error && error_size)
        error[0] = '\0';
    return message == NULL;
}
