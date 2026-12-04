#include "game_internal.h"
#include "game_save_layout.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void apply_v4_migration_defaults(game_state *restored)
{
    pleb_party_member *beryl;
    int total_level;
    int level;
    if (!restored ||
        (restored->story_stage < 1 &&
         (restored->object_flags & UINT64_C(1)) == 0u))
        return;
    total_level = restored->party[0].level +
                  restored->party[1].level +
                  restored->party[2].level;
    level = pb_clamp_int((total_level + 1) / GAME_V3_PARTY_COUNT,
                      1, PLEB_MAX_LEVEL);
    beryl = &restored->party[PLEB_ROLE_INVENTOR];
    beryl->level = level;
    beryl->xp = 0;
    beryl->max_hp = pb_member_max_hp(PLEB_ROLE_INVENTOR, level);
    beryl->max_pp = pb_member_max_pp(PLEB_ROLE_INVENTOR, level);
    beryl->hp = beryl->max_hp;
    beryl->target_hp = beryl->max_hp;
    beryl->pp = beryl->max_pp;
    beryl->bond = pb_minimum_int(3, restored->story_stage / 2);
    beryl->condition = PLEB_CONDITION_NONE;
    beryl->guarding = false;
    beryl->weapon = -1;
    beryl->body = -1;
    beryl->head = -1;
    beryl->charm = -1;
    restored->joined_mask |=
        UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR;
    pb_refresh_member_psi(restored, PLEB_ROLE_INVENTOR);
}

static void migrate_encounter_reward_defaults(game_state *restored)
{
    const pleb_group_def *group;
    if (!restored || restored->mode != GAME_MODE_ENCOUNTER) return;
    group = pleb_group(restored->encounter_group);
    if (!group) return;
    restored->encounter_cash_reward = group->cash;
    restored->encounter_xp_reward = group->xp;
}

static void migrate_movement_defaults(game_state *restored)
{
    const pleb_area_def *current;
    int destination = 0;
    size_t index;
    if (!restored) return;
    restored->movement_mode = PLEB_MOVEMENT_WALK;
    restored->known_destinations = UINT32_C(0);
    for (index = 0u; index < PLEB_AREA_COUNT && index < 32u; ++index)
        if (PLEB_AREAS[index].fast_travel &&
            PLEB_AREAS[index].destination_unlock_stage <=
            restored->story_stage)
            restored->known_destinations |=
                UINT32_C(1) << (unsigned int)index;
    current = pleb_area(restored->area);
    if (current) destination = current->region;
    if (destination >= 0 && destination < 32 &&
        (size_t)destination < PLEB_AREA_COUNT &&
        PLEB_AREAS[destination].fast_travel)
        restored->known_destinations |=
            UINT32_C(1) << (unsigned int)destination;
    restored->selected_destination = destination;
}

static void migrate_campaign_defaults(game_state *restored)
{
    if (!restored) return;
    restored->story_flags = UINT64_C(0);
    restored->milestone_flags = restored->campaign_complete ?
        pb_campaign_milestone_mask_all() : UINT32_C(0);
    (void)memset(
        restored->campaign_variables, 0,
        sizeof restored->campaign_variables);
    restored->campaign_seen = UINT64_C(0);
    restored->cinematic_flags = UINT32_C(0);
    restored->campaign_program = -1;
    restored->campaign_pc = 0;
    restored->campaign_wait_ticks = 0;
    restored->campaign_choice = 0;
    restored->campaign_camera_x = 0;
    restored->campaign_camera_y = 0;
    restored->campaign_camera_ticks = 0;
    restored->campaign_effect = PLEB_CAMPAIGN_EFFECT_NONE;
    restored->campaign_effect_ticks = 0;
}

bool pb_migrate_legacy_inventory(
    game_state *restored,
    const int legacy_inventory[PLEB_INVENTORY_COUNT])
{
    int item;
    if (!restored || !legacy_inventory) return false;
    (void)memset(
        restored->personal_inventory, 0,
        sizeof restored->personal_inventory);
    (void)memset(
        restored->group_inventory, 0,
        sizeof restored->group_inventory);
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
        int owner;
        int quantity = legacy_inventory[item];
        if (quantity < 0 || quantity > PLEB_ITEM_STACK_LIMIT)
            return false;
        if (quantity == 0) continue;
        if (pb_inventory_item_group_owned(item)) {
            restored->group_inventory[item] = quantity;
            continue;
        }
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
            if (pb_inventory_can_add(restored, owner, item, quantity))
                break;
        if (owner >= PLEB_PARTY_COUNT ||
            !pb_inventory_add(restored, owner, item, quantity))
            return false;
    }
    restored->inventory_owner =
        restored->selected_party >= 0 &&
        restored->selected_party < PLEB_PARTY_COUNT &&
        (restored->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)restored->selected_party)) != 0u ?
        restored->selected_party : pb_first_joined(restored);
    if (restored->inventory_owner < 0) return false;
    restored->inventory_target =
        pb_next_joined(restored, restored->inventory_owner, 1);
    restored->inventory_verb = PLEB_INVENTORY_USE;
    return true;
}

static bool decode_legacy(game_state *game, const uint8_t *payload,
                          size_t payload_size)
{
    game_state restored;
    int hp;
    int pp;
    if (payload_size != GAME_LEGACY_BYTES ||
        pb_get_u32(payload) != GAME_LEGACY_MAGIC ||
        pb_get_u32(payload + 4u) != UINT32_C(1) ||
        pb_get_u32(payload + 8u) > (uint32_t)INT_MAX ||
        pb_get_u32(payload + 12u) > (uint32_t)INT_MAX ||
        pb_get_u32(payload + 16u) > (uint32_t)INT_MAX ||
        pb_get_u32(payload + 20u) > (uint32_t)INT_MAX ||
        pb_get_u32(payload + 24u) > (uint32_t)INT_MAX ||
        pb_get_u32(payload + 28u) > (uint32_t)INT_MAX)
        return false;
    game_init(&restored);
    restored.player_x = (int)pb_get_u32(payload + 8u);
    restored.player_y = (int)pb_get_u32(payload + 12u);
    hp = (int)pb_get_u32(payload + 16u);
    pp = (int)pb_get_u32(payload + 20u);
    restored.party[0].hp = pb_minimum_int(hp, restored.party[0].max_hp);
    restored.party[0].target_hp = restored.party[0].hp;
    restored.party[0].pp = pb_minimum_int(pp, restored.party[0].max_pp);
    restored.cash = (int)pb_get_u32(payload + 24u);
    restored.story_stage = (int)pb_get_u32(payload + 28u);
    restored.steps = pb_get_u32(payload + 32u);
    restored.rng = pb_get_u32(payload + 36u);
    apply_v4_migration_defaults(&restored);
    pb_migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    pb_rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    restored.checkpoint_area = restored.area;
    restored.checkpoint_x = restored.player_x;
    restored.checkpoint_y = restored.player_y;
    pb_defer_legacy_field_spawn_conflicts(&restored);
    pb_set_message(&restored, "Version-1 save migrated into campaign version 22.");
    pb_settle_saved_positions(&restored);
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v2(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    game_state restored;
    size_t offset = 8u;
    int old_mode;
    int old_active;
    int old_snacks;
    int enemy_hp;
    int enemy_max_hp;
    int enemy_mood;
    int enemy_kind;
    int battle_round;
    int ignored_flash;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int index;
    if (payload_size != GAME_V2_BYTES || pb_get_u32(payload) != GAME_SAVE_MAGIC ||
        pb_get_u32(payload + 4u) != UINT32_C(2))
        return false;
    game_init(&restored);
    if (!pb_read_int(payload, payload_size, &offset, &restored.player_x) ||
        !pb_read_int(payload, payload_size, &offset, &restored.player_y) ||
        !pb_read_int(payload, payload_size, &offset, &restored.cash) ||
        !pb_read_int(payload, payload_size, &offset, &restored.story_stage))
        return false;
    restored.object_flags = pb_get_u32(payload + offset); offset += 4u;
    restored.steps = pb_get_u32(payload + offset); offset += 4u;
    restored.tick = pb_get_u32(payload + offset); offset += 4u;
    restored.rng = pb_get_u32(payload + offset); offset += 4u;
    if (!pb_read_int(payload, payload_size, &offset, &old_mode) ||
        !pb_read_int(payload, payload_size, &offset, &old_active) ||
        !pb_read_int(payload, payload_size, &offset, &old_snacks) ||
        !pb_read_int(payload, payload_size, &offset, &enemy_hp) ||
        !pb_read_int(payload, payload_size, &offset, &enemy_max_hp) ||
        !pb_read_int(payload, payload_size, &offset, &enemy_mood) ||
        !pb_read_int(payload, payload_size, &offset, &enemy_kind) ||
        !pb_read_int(payload, payload_size, &offset, &battle_round) ||
        !pb_read_int(payload, payload_size, &offset, &ignored_flash))
        return false;
    restored.active_member =
        pb_clamp_int(old_active, 0, GAME_V2_PARTY_COUNT - 1);
    restored.selected_party = restored.active_member;
    legacy_inventory[0] =
        pb_clamp_int(old_snacks, 0, PLEB_ITEM_STACK_LIMIT);
    for (index = 0; index < GAME_V2_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!pb_read_int(payload, payload_size, &offset, &member->hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->target_hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->pp) ||
            !pb_read_int(payload, payload_size, &offset, &member->level) ||
            !pb_read_int(payload, payload_size, &offset, &member->xp) ||
            !pb_read_int(payload, payload_size, &offset, &condition) ||
            !pb_read_int(payload, payload_size, &offset, &guarding))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            guarding < 0 || guarding > 1)
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = pb_member_max_hp(index, member->level);
        member->max_pp = pb_member_max_pp(index, member->level);
        member->condition = condition == 1 ? PLEB_CONDITION_BLUE :
                            condition == 2 ? PLEB_CONDITION_STRANGE :
                                             PLEB_CONDITION_NONE;
        member->guarding = guarding != 0;
        pb_refresh_member_psi(&restored, index);
    }
    if (old_mode == 1 && enemy_hp > 0 && enemy_max_hp >= enemy_hp) {
        restored.mode = GAME_MODE_ENCOUNTER;
        restored.encounter_group = 0;
        restored.enemy_count = 1;
        restored.target_enemy = 0;
        restored.enemies[0].kind = pb_clamp_int(enemy_kind, 0, 2);
        restored.enemies[0].hp = enemy_hp;
        restored.enemies[0].max_hp = enemy_max_hp;
        restored.enemies[0].mood = pb_clamp_int(enemy_mood, 1, PLEB_MAX_MOOD);
        restored.enemies[0].condition = PLEB_ENEMY_NORMAL;
        restored.battle_round = pb_maximum_int(1, battle_round);
        pb_update_timing_pattern(&restored);
    }
    restored.flash_ticks = 0;
    apply_v4_migration_defaults(&restored);
    pb_migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    pb_rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    restored.checkpoint_area = restored.area;
    restored.checkpoint_x = restored.player_x;
    restored.checkpoint_y = restored.player_y;
    if (!pb_migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    pb_defer_legacy_field_spawn_conflicts(&restored);
    pb_set_message(&restored, "Version-2 party save migrated to campaign version 22.");
    if (restored.mode == GAME_MODE_ENCOUNTER)
        pb_push_battle_log(&restored);
    pb_settle_saved_positions(&restored);
    if (offset != GAME_V2_BYTES || !game_validate(&restored, NULL, 0u))
        return false;
    *game = restored;
    return true;
}

static bool decode_v3(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    game_state restored;
    size_t offset = 8u;
    uint32_t low;
    uint32_t high;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int value;
    int index;
    size_t padding;
    if (!game || !payload) return false;
    if (payload_size != GAME_V3_BYTES ||
        pb_get_u32(payload) != GAME_SAVE_MAGIC ||
        pb_get_u32(payload + 4u) != GAME_V3_VERSION)
        return false;
    game_init(&restored);
    if (!pb_read_int(payload, payload_size, &offset, &restored.area) ||
        !pb_read_int(payload, payload_size, &offset, &restored.player_x) ||
        !pb_read_int(payload, payload_size, &offset, &restored.player_y) ||
        !pb_read_int(payload, payload_size, &offset, &restored.cash) ||
        !pb_read_int(payload, payload_size, &offset, &restored.story_stage) ||
        !pb_read_u32(payload, payload_size, &offset, &low) ||
        !pb_read_u32(payload, payload_size, &offset, &high))
        return false;
    restored.story_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!pb_read_u32(payload, payload_size, &offset, &low) ||
        !pb_read_u32(payload, payload_size, &offset, &high) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.steps) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.tick) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.rng))
        return false;
    restored.object_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!pb_read_int(payload, payload_size, &offset, &value)) return false;
    restored.mode = (game_mode)value;
    if (!pb_read_int(payload, payload_size, &offset, &value)) return false;
    restored.return_mode = (game_mode)value;
    if (restored.mode < GAME_MODE_WORLD ||
        restored.mode > GAME_MODE_COMPLETE ||
        restored.return_mode < GAME_MODE_WORLD ||
        restored.return_mode > GAME_MODE_COMPLETE)
        return false;
    if (!pb_read_u32(payload, payload_size, &offset, &restored.joined_mask) ||
        !pb_read_int(payload, payload_size, &offset, &restored.active_member) ||
        !pb_read_int(payload, payload_size, &offset, &restored.selected_party) ||
        !pb_read_int(payload, payload_size, &offset, &restored.selected_item) ||
        !pb_read_int(payload, payload_size, &offset, &restored.enemy_count) ||
        !pb_read_int(payload, payload_size, &offset, &restored.target_enemy) ||
        !pb_read_int(payload, payload_size, &offset, &restored.encounter_group) ||
        !pb_read_int(payload, payload_size, &offset, &restored.battle_round) ||
        !pb_read_int(payload, payload_size, &offset, &value))
        return false;
    restored.timing_pattern = (pleb_timing_pattern)value;
    if (!pb_read_int(payload, payload_size, &offset, &restored.transition_ticks) ||
        !pb_read_int(payload, payload_size, &offset, &restored.dialogue_object) ||
        !pb_read_int(payload, payload_size, &offset, &restored.dialogue_line) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.scripted_battle_object) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.event_serial))
        return false;
    if (!pb_read_bool(payload, payload_size, &offset,
                   &restored.reduced_motion) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.high_contrast) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.timing_assist) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.campaign_complete))
        return false;
    for (index = 0; index < GAME_V3_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!pb_read_int(payload, payload_size, &offset, &member->hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->target_hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->pp) ||
            !pb_read_int(payload, payload_size, &offset, &member->level) ||
            !pb_read_int(payload, payload_size, &offset, &member->xp) ||
            !pb_read_int(payload, payload_size, &offset, &condition) ||
            !pb_read_int(payload, payload_size, &offset, &guarding) ||
            !pb_read_u32(payload, payload_size, &offset, &member->learned_psi) ||
            !pb_read_int(payload, payload_size, &offset, &member->weapon) ||
            !pb_read_int(payload, payload_size, &offset, &member->body) ||
            !pb_read_int(payload, payload_size, &offset, &member->charm) ||
            !pb_read_int(payload, payload_size, &offset, &member->bond) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.selected_psi[index]))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            (guarding != 0 && guarding != 1))
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = pb_member_max_hp(index, member->level);
        member->max_pp = pb_member_max_pp(index, member->level);
        member->condition = (pleb_condition)condition;
        member->guarding = guarding != 0;
    }
    for (index = 0;
         index < GAME_V14_INVENTORY_COUNT; ++index)
        if (!pb_read_int(payload, payload_size, &offset,
                      &legacy_inventory[index]))
            return false;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &restored.enemies[index];
        int condition;
        if (!pb_read_int(payload, payload_size, &offset, &enemy->kind) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->hp) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->max_hp) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->mood) ||
            !pb_read_int(payload, payload_size, &offset, &condition))
            return false;
        enemy->condition = (pleb_enemy_condition)condition;
    }
    restored.timing_grade = 0;
    restored.flash_ticks = 0;
    restored.quit = false;
    if ((restored.joined_mask & ~UINT32_C(7)) != 0u) return false;
    apply_v4_migration_defaults(&restored);
    pb_migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    pb_rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    restored.checkpoint_area = restored.area;
    restored.checkpoint_x = restored.player_x;
    restored.checkpoint_y = restored.player_y;
    if (!pb_migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    pb_defer_legacy_field_spawn_conflicts(&restored);
    if (offset > GAME_V3_BYTES) return false;
    for (padding = offset; padding < GAME_V3_BYTES; ++padding)
        if (payload[padding] != 0u) return false;
    pb_settle_saved_positions(&restored);
    if (!game_validate(&restored, NULL, 0u)) return false;
    if (restored.mode == GAME_MODE_DIALOGUE) {
        const pleb_object_def *object = pleb_object(restored.dialogue_object);
        pb_set_message(&restored, object->dialogue[restored.dialogue_line]);
    } else if (restored.mode == GAME_MODE_ENCOUNTER) {
        pb_set_message(&restored, "The unresolved encounter resumes.");
        pb_push_battle_log(&restored);
    } else if (restored.mode == GAME_MODE_COMPLETE) {
        pb_set_message(&restored, "THE END? The mailboxes have filed an appeal.");
    } else {
        pb_set_message(&restored,
                    "Campaign version 3 migrated exactly where it got odd.");
    }
    *game = restored;
    return true;
}

static bool decode_modern(game_state *game, const uint8_t *payload,
                          size_t payload_size, uint32_t expected_version,
                          size_t expected_size,
                          bool has_battle_sequence,
                          bool has_initiative_metadata,
                          bool has_tactics_metadata,
                          bool has_defense_metadata,
                          bool has_tutorial_metadata,
                          bool has_field_metadata,
                          bool has_join_metadata,
                          bool has_follower_metadata,
                          bool has_movement_metadata,
                          bool has_personal_inventory_metadata,
                          bool has_sparse_inventory_metadata)
{
    game_state restored;
    size_t offset = 8u;
    uint32_t low;
    uint32_t high;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int value;
    int owner;
    int index;
    size_t padding;
    bool has_lifecycle_metadata =
        expected_version >= GAME_V16_VERSION;
    bool has_service_metadata =
        expected_version >= GAME_V17_VERSION;
    bool has_campaign_metadata =
        expected_version >= GAME_V18_VERSION;
    bool has_extended_field_metadata =
        expected_version >= GAME_V19_VERSION;
    bool has_name_metadata =
        expected_version >= GAME_V20_VERSION;
    bool has_personal_prompt_metadata =
        expected_version >= GAME_V21_VERSION;
    bool has_boundary_metadata =
        expected_version >= GAME_V22_VERSION;
    if (!game || !payload ||
        payload_size != expected_size ||
        pb_get_u32(payload) != GAME_SAVE_MAGIC ||
        pb_get_u32(payload + 4u) != expected_version)
        return false;
    game_init(&restored);
    if (!pb_read_int(payload, payload_size, &offset, &restored.area) ||
        !pb_read_int(payload, payload_size, &offset, &restored.player_x) ||
        !pb_read_int(payload, payload_size, &offset, &restored.player_y) ||
        !pb_read_int(payload, payload_size, &offset, &restored.cash) ||
        !pb_read_int(payload, payload_size, &offset, &restored.story_stage) ||
        !pb_read_u32(payload, payload_size, &offset, &low) ||
        !pb_read_u32(payload, payload_size, &offset, &high))
        return false;
    restored.story_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!pb_read_u32(payload, payload_size, &offset, &low) ||
        !pb_read_u32(payload, payload_size, &offset, &high) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.steps) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.tick) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.rng) ||
        !pb_read_int(payload, payload_size, &offset, &value))
        return false;
    restored.object_flags = (uint64_t)low | (uint64_t)high << 32;
    restored.player_facing = (game_player_facing)value;
    if (!pb_read_u32(payload, payload_size, &offset, &restored.walk_ticks) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.walk_phase) ||
        !pb_read_int(payload, payload_size, &offset, &value))
        return false;
    restored.mode = (game_mode)value;
    if (!pb_read_int(payload, payload_size, &offset, &value)) return false;
    restored.return_mode = (game_mode)value;
    if (!has_tactics_metadata &&
        (restored.mode < GAME_MODE_WORLD ||
         restored.mode > GAME_MODE_COMPLETE ||
         restored.return_mode < GAME_MODE_WORLD ||
         restored.return_mode > GAME_MODE_COMPLETE))
        return false;
    if (!has_movement_metadata &&
        (restored.mode > GAME_MODE_FORMATION ||
         restored.return_mode > GAME_MODE_COMPLETE))
        return false;
    if (!pb_read_u32(payload, payload_size, &offset, &restored.joined_mask) ||
        !pb_read_int(payload, payload_size, &offset, &restored.active_member) ||
        !pb_read_int(payload, payload_size, &offset, &restored.selected_party) ||
        !pb_read_int(payload, payload_size, &offset, &restored.selected_item) ||
        !pb_read_int(payload, payload_size, &offset, &restored.enemy_count) ||
        !pb_read_int(payload, payload_size, &offset, &restored.target_enemy) ||
        !pb_read_int(payload, payload_size, &offset, &restored.encounter_group) ||
        !pb_read_int(payload, payload_size, &offset, &restored.battle_round) ||
        !pb_read_int(payload, payload_size, &offset, &value))
        return false;
    restored.timing_pattern = (pleb_timing_pattern)value;
    if (!pb_read_int(payload, payload_size, &offset,
                  &restored.transition_ticks) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.dialogue_object) ||
        !pb_read_int(payload, payload_size, &offset, &restored.dialogue_line) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.cinematic_index) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.scripted_battle_object) ||
        !pb_read_int(payload, payload_size, &offset, &restored.timing_grade) ||
        !pb_read_int(payload, payload_size, &offset, &restored.flash_ticks) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.standard_attack_ticks) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.standard_attack_actor) ||
        !pb_read_int(payload, payload_size, &offset,
                  &restored.standard_attack_target) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.event_serial))
        return false;
    if (!pb_read_bool(payload, payload_size, &offset,
                   &restored.reduced_motion) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.high_contrast) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.timing_assist) ||
        !pb_read_bool(payload, payload_size, &offset,
                   &restored.campaign_complete) ||
        !pb_read_int(payload, payload_size, &offset, &value))
        return false;
    restored.guest.kind = (pleb_guest_kind)value;
    if (!pb_read_int(payload, payload_size, &offset, &restored.guest.hp) ||
        !pb_read_int(payload, payload_size, &offset, &restored.guest.max_hp) ||
        !pb_read_u32(payload, payload_size, &offset, &restored.guest.assists) ||
        !pb_read_bool(payload, payload_size, &offset, &restored.guest.active))
        return false;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!pb_read_int(payload, payload_size, &offset, &member->hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->target_hp) ||
            !pb_read_int(payload, payload_size, &offset, &member->pp) ||
            !pb_read_int(payload, payload_size, &offset, &member->level) ||
            !pb_read_int(payload, payload_size, &offset, &member->xp) ||
            !pb_read_int(payload, payload_size, &offset, &condition) ||
            !pb_read_int(payload, payload_size, &offset, &guarding) ||
            !pb_read_u32(payload, payload_size, &offset, &member->learned_psi) ||
            !pb_read_int(payload, payload_size, &offset, &member->weapon) ||
            !pb_read_int(payload, payload_size, &offset, &member->body) ||
            !pb_read_int(payload, payload_size, &offset, &member->charm) ||
            !pb_read_int(payload, payload_size, &offset, &member->bond) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.selected_psi[index]))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            (guarding != 0 && guarding != 1))
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = pb_member_max_hp(index, member->level);
        member->max_pp = pb_member_max_pp(index, member->level);
        member->condition = (pleb_condition)condition;
        member->guarding = guarding != 0;
    }
    if (has_sparse_inventory_metadata) {
        if (!pb_read_sparse_inventory(
                payload, payload_size, &offset,
                restored.group_inventory,
                GAME_V15_GROUP_STACK_SLOTS, true,
                expected_version == GAME_V15_VERSION ?
                    GAME_V15_INVENTORY_COUNT :
                    PLEB_INVENTORY_COUNT))
            return false;
    } else
        for (index = 0;
             index < GAME_V14_INVENTORY_COUNT; ++index) {
            int *quantity = has_personal_inventory_metadata ?
                &restored.group_inventory[index] :
                &legacy_inventory[index];
            if (!pb_read_int(
                    payload, payload_size, &offset, quantity))
                return false;
        }
    if (!has_personal_inventory_metadata &&
        !pb_migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &restored.enemies[index];
        int condition;
        if (!pb_read_int(payload, payload_size, &offset, &enemy->kind) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->hp) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->max_hp) ||
            !pb_read_int(payload, payload_size, &offset, &enemy->mood) ||
            !pb_read_int(payload, payload_size, &offset, &condition))
            return false;
        enemy->condition = (pleb_enemy_condition)condition;
    }
    if (has_battle_sequence) {
        for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
            if (!pb_read_int(payload, payload_size, &offset,
                          &restored.action_order[index]))
                return false;
        if (!pb_read_int(payload, payload_size, &offset,
                      &restored.action_order_count) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.action_order_cursor) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.run_attempts) ||
            !pb_read_int(payload, payload_size, &offset, &value))
            return false;
        restored.last_battle_outcome = (pleb_battle_outcome)value;
        if (has_initiative_metadata) {
            for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
                if (!pb_read_int(payload, payload_size, &offset,
                              &restored.action_scores[index]))
                    return false;
            if (!pb_read_int(payload, payload_size, &offset, &value))
                return false;
            restored.encounter_advantage =
                (pleb_encounter_advantage)value;
        } else {
            pb_migrate_action_scores(&restored);
        }
    } else {
        pb_migrate_action_order(&restored);
    }
    if (has_tactics_metadata) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            if (!pb_read_int(payload, payload_size, &offset, &value))
                return false;
            restored.formation[index] = (pleb_formation_row)value;
        }
        if (!pb_read_bool(payload, payload_size, &offset,
                       &restored.auto_battle))
            return false;
    }
    if (has_defense_metadata) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member = &restored.party[index];
            if (!pb_read_int(payload, payload_size, &offset,
                          &member->physical_shield) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->physical_shield_hits) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->ability_shield) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->ability_shield_rounds) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->counter_power) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->counter_hits) ||
                !pb_read_int(payload, payload_size, &offset,
                          &member->reflect_hits))
                return false;
        }
    }
    if (has_tutorial_metadata &&
        !pb_read_u32(payload, payload_size, &offset,
                  &restored.role_tutorial_mask))
        return false;
    if (has_field_metadata) {
        for (index = 0;
             (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS; ++index) {
            pleb_field_enemy_state *field = &restored.field_enemies[index];
            if (!pb_read_int(payload, payload_size, &offset, &field->x) ||
                !pb_read_int(payload, payload_size, &offset, &field->y) ||
                !pb_read_int(payload, payload_size, &offset, &value))
                return false;
            field->facing = (game_player_facing)value;
            if (!pb_read_int(payload, payload_size, &offset, &value) ||
                !pb_read_int(payload, payload_size, &offset,
                          &field->wait_steps) ||
                !pb_read_int(payload, payload_size, &offset,
                          &field->respawn_steps))
                return false;
            field->mode = (pleb_field_enemy_mode)value;
        }
        if (!pb_read_int(payload, payload_size, &offset,
                      &restored.field_encounter_enemy))
            return false;
        if (!has_extended_field_metadata &&
            restored.field_encounter_enemy >=
                (int)GAME_LEGACY_FIELD_ENEMY_SLOTS)
            return false;
        if (expected_version == GAME_V10_VERSION) {
            for (index = GAME_V10_FIELD_ENEMY_COUNT;
                 (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS;
                 ++index) {
                if (!pb_unused_field_enemy_clear(
                        &restored.field_enemies[index]))
                    return false;
                pb_reset_field_enemy(&restored, index);
            }
        }
    }
    if (has_join_metadata) {
        if (!pb_read_u32(payload, payload_size, &offset,
                      &restored.field_encounter_mask) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.encounter_cash_reward) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.encounter_xp_reward))
            return false;
        if (!has_extended_field_metadata &&
            (restored.field_encounter_mask &
             ~((UINT32_C(1) <<
                (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS) -
               UINT32_C(1))) != UINT32_C(0))
            return false;
    } else {
        const pleb_group_def *group =
            restored.mode == GAME_MODE_ENCOUNTER ?
            pleb_group(restored.encounter_group) : NULL;
        restored.field_encounter_mask =
            restored.field_encounter_enemy >= 0 &&
            (size_t)restored.field_encounter_enemy <
                PLEB_FIELD_ENEMY_COUNT ?
            UINT32_C(1) <<
                (unsigned int)restored.field_encounter_enemy :
            UINT32_C(0);
        restored.encounter_cash_reward = group ? group->cash : 0;
        restored.encounter_xp_reward = group ? group->xp : 0;
    }
    if (has_follower_metadata) {
        for (index = 0; index < PLEB_FOLLOWER_SLOTS; ++index) {
            pleb_follower_state *follower = &restored.followers[index];
            if (!pb_read_int(payload, payload_size, &offset, &follower->x) ||
                !pb_read_int(payload, payload_size, &offset, &follower->y) ||
                !pb_read_int(payload, payload_size, &offset, &value))
                return false;
            follower->facing = (game_player_facing)value;
        }
    } else {
        pb_rejoin_followers(&restored);
    }
    if (has_movement_metadata) {
        if (!pb_read_int(payload, payload_size, &offset, &value) ||
            !pb_read_u32(payload, payload_size, &offset,
                      &restored.known_destinations) ||
            !pb_read_int(payload, payload_size, &offset,
                      &restored.selected_destination))
            return false;
        restored.movement_mode = (pleb_movement_mode)value;
    } else {
        migrate_movement_defaults(&restored);
    }
    if (has_personal_inventory_metadata) {
        uint8_t raw;
        if (has_sparse_inventory_metadata) {
            uint8_t heads_low;
            uint8_t heads_high;
            uint16_t encoded_heads;
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
                if (!pb_read_sparse_inventory(
                        payload, payload_size, &offset,
                        restored.personal_inventory[owner],
                        PLEB_PERSONAL_INVENTORY_SLOTS, false,
                        expected_version == GAME_V15_VERSION ?
                            GAME_V15_INVENTORY_COUNT :
                            PLEB_INVENTORY_COUNT))
                    return false;
            if (!pb_read_byte(payload, payload_size, &offset, &raw) ||
                (raw & UINT8_C(0xc0)) != UINT8_C(0))
                return false;
            restored.inventory_owner = (int)(raw & UINT8_C(0x03));
            restored.inventory_target =
                (int)((raw >> 2) & UINT8_C(0x03));
            restored.inventory_verb =
                (pleb_inventory_verb)(
                    (raw >> 4) & UINT8_C(0x03));
            if (!pb_read_byte(
                    payload, payload_size, &offset, &heads_low) ||
                !pb_read_byte(
                    payload, payload_size, &offset, &heads_high))
                return false;
            encoded_heads =
                (uint16_t)heads_low |
                (uint16_t)((uint16_t)heads_high << 8);
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
                int ordinal =
                    (int)((encoded_heads >>
                           (unsigned int)(owner * 4)) &
                          UINT16_C(0x000f));
                restored.party[owner].head =
                    pb_equipment_item_from_ordinal(
                        ordinal, PLEB_ITEM_HEAD);
                if (restored.party[owner].head < -1)
                    return false;
            }
        } else {
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
                for (index = 0;
                     index < GAME_V14_INVENTORY_COUNT; ++index) {
                    if (!pb_read_byte(
                            payload, payload_size, &offset, &raw))
                        return false;
                    restored.personal_inventory[owner][index] =
                        (int)raw;
                }
            if (!pb_read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_owner = (int)raw;
            if (!pb_read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_target = (int)raw;
            if (!pb_read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_verb = (pleb_inventory_verb)raw;
        }
    }
    if (has_lifecycle_metadata) {
        bool empty_seen = false;
        int previous_key = -1;
        size_t slot;
        uint8_t raw;
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
            if (!pb_read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.selected_modifier[owner] =
                raw == UINT8_C(0) ? -1 : (int)raw - 1;
        }
        if (!pb_read_u32(
                payload, payload_size, &offset,
                &restored.rest_count))
            return false;
        for (slot = 0u;
             slot < GAME_V16_LIFECYCLE_SLOTS; ++slot) {
            uint8_t encoded_owner;
            uint8_t encoded_item;
            uint8_t age;
            uint8_t progress;
            int key;
            if (!pb_read_byte(
                    payload, payload_size, &offset, &encoded_owner) ||
                !pb_read_byte(
                    payload, payload_size, &offset, &encoded_item) ||
                !pb_read_byte(payload, payload_size, &offset, &age) ||
                !pb_read_byte(payload, payload_size, &offset, &progress))
                return false;
            if (encoded_owner == UINT8_C(0) ||
                encoded_item == UINT8_C(0)) {
                if (encoded_owner != UINT8_C(0) ||
                    encoded_item != UINT8_C(0) ||
                    age != UINT8_C(0) ||
                    progress != UINT8_C(0))
                    return false;
                empty_seen = true;
                continue;
            }
            owner = (int)encoded_owner - 1;
            index = (int)encoded_item - 1;
            key = owner * (int)UINT8_MAX + index;
            if (empty_seen || owner < 0 ||
                owner >= PLEB_PARTY_COUNT ||
                index < 0 || index >= PLEB_INVENTORY_COUNT ||
                key <= previous_key ||
                (age == UINT8_C(0) &&
                 progress == UINT8_C(0)) ||
                restored.personal_inventory[owner][index] < 1 ||
                pb_inventory_item_group_owned(index))
                return false;
            restored.item_age[owner][index] = age;
            restored.repair_progress[owner][index] = progress;
            previous_key = key;
        }
    }
    if (has_service_metadata) {
        bool empty_seen = false;
        int previous_item = -1;
        size_t slot;
        if (!pb_read_int(
                payload, payload_size, &offset,
                &restored.bank_balance) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_area) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_x) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_y) ||
            !pb_read_u32(
                payload, payload_size, &offset,
                &restored.defeat_count) ||
            !pb_read_u32(
                payload, payload_size, &offset,
                &restored.remote_service_uses) ||
            !pb_read_bool(
                payload, payload_size, &offset,
                &restored.auto_deposit) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.service_object) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.service_cursor) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.service_owner) ||
            !pb_read_int(payload, payload_size, &offset, &value))
            return false;
        restored.service_action = (pleb_service_action)value;
        for (slot = 0u; slot < PLEB_STORAGE_SLOTS; ++slot) {
            uint8_t encoded_item;
            uint8_t quantity;
            uint8_t age;
            uint8_t progress;
            if (!pb_read_byte(
                    payload, payload_size, &offset,
                    &encoded_item) ||
                !pb_read_byte(
                    payload, payload_size, &offset,
                    &quantity) ||
                !pb_read_byte(payload, payload_size, &offset, &age) ||
                !pb_read_byte(
                    payload, payload_size, &offset, &progress))
                return false;
            if (encoded_item == UINT8_C(0)) {
                if (quantity != UINT8_C(0) ||
                    age != UINT8_C(0) ||
                    progress != UINT8_C(0))
                    return false;
                empty_seen = true;
                continue;
            }
            index = (int)encoded_item - 1;
            if (empty_seen ||
                index < 0 || index >= PLEB_INVENTORY_COUNT ||
                index <= previous_item ||
                quantity == UINT8_C(0))
                return false;
            restored.storage_inventory[index] = (int)quantity;
            restored.storage_age[index] = age;
            restored.storage_repair_progress[index] = progress;
            previous_item = index;
        }
    } else {
        restored.checkpoint_area = restored.area;
        restored.checkpoint_x = restored.player_x;
        restored.checkpoint_y = restored.player_y;
        restored.service_object = -1;
        restored.service_cursor = 0;
        restored.service_owner =
            restored.selected_party >= 0 &&
            restored.selected_party < PLEB_PARTY_COUNT ?
            restored.selected_party : pb_first_joined(&restored);
        restored.service_action = PLEB_SERVICE_PRIMARY;
    }
    if (has_campaign_metadata) {
        if (!pb_read_u32(
                payload, payload_size, &offset,
                &restored.milestone_flags))
            return false;
        for (index = 0;
             index < GAME_CAMPAIGN_VARIABLE_SLOTS; ++index) {
            if (!pb_read_int(payload, payload_size, &offset, &value))
                return false;
            restored.campaign_variables[index] = (int32_t)value;
        }
        if (!pb_read_u32(payload, payload_size, &offset, &low) ||
            !pb_read_u32(payload, payload_size, &offset, &high) ||
            !pb_read_u32(
                payload, payload_size, &offset,
                &restored.cinematic_flags) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_program) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_pc) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_wait_ticks) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_choice) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_x) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_y) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_ticks) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_effect) ||
            !pb_read_int(
                payload, payload_size, &offset,
                &restored.campaign_effect_ticks))
            return false;
        restored.campaign_seen =
            (uint64_t)low | (uint64_t)high << 32;
    } else {
        migrate_campaign_defaults(&restored);
    }
    if (has_extended_field_metadata) {
        for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
             index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
            pleb_field_enemy_state *field =
                &restored.field_enemies[index];
            if (!pb_read_int(payload, payload_size, &offset, &field->x) ||
                !pb_read_int(payload, payload_size, &offset, &field->y) ||
                !pb_read_int(payload, payload_size, &offset, &value))
                return false;
            field->facing = (game_player_facing)value;
            if (!pb_read_int(payload, payload_size, &offset, &value) ||
                !pb_read_int(
                    payload, payload_size, &offset,
                    &field->wait_steps) ||
                !pb_read_int(
                    payload, payload_size, &offset,
                    &field->respawn_steps))
                return false;
            field->mode = (pleb_field_enemy_mode)value;
        }
    }
    if (has_name_metadata) {
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
            for (index = 0; index < PLEB_PARTY_NAME_BYTES; ++index) {
                uint8_t raw;
                if (!pb_read_byte(
                        payload, payload_size, &offset, &raw))
                    return false;
                restored.party_names[owner][index] = (char)raw;
            }
            if (!pb_stored_party_name_is_valid(
                    restored.party_names[owner]))
                return false;
        }
    }
    if (has_personal_prompt_metadata) {
        for (owner = 0;
             owner < PLEB_PERSONAL_PROMPT_COUNT; ++owner) {
            for (index = 0;
                 index < PLEB_PERSONAL_VALUE_BYTES; ++index) {
                uint8_t raw;
                if (!pb_read_byte(
                        payload, payload_size, &offset, &raw))
                    return false;
                restored.personal_values[owner][index] = (char)raw;
            }
            if (!pb_stored_personal_value_is_valid(
                    restored.personal_values[owner]))
                return false;
        }
    }
    if (has_boundary_metadata &&
        (!pb_read_int(
             payload, payload_size, &offset,
             &restored.player_offset_x) ||
         !pb_read_int(
             payload, payload_size, &offset,
             &restored.player_offset_y) ||
         !pb_read_int(
             payload, payload_size, &offset,
             &restored.walk_dx_pixels) ||
         !pb_read_int(
             payload, payload_size, &offset,
             &restored.walk_dy_pixels)))
        return false;
    restored.quit = false;
    if (has_field_metadata &&
        expected_version <= GAME_V20_VERSION)
        pb_migrate_pre_expansion_maple_field_enemies(&restored);
    pb_migrate_maple_collision_revision(&restored);
    if (!has_field_metadata) {
        pb_defer_legacy_field_spawn_conflicts(&restored);
    } else if (!has_extended_field_metadata) {
        for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
             (size_t)index < PLEB_FIELD_ENEMY_COUNT; ++index) {
            const pleb_field_enemy_def *definition =
                &PLEB_FIELD_ENEMIES[index];
            pleb_field_enemy_state *field =
                &restored.field_enemies[index];
            if (definition->area != restored.area ||
                field->x != restored.player_x ||
                field->y != restored.player_y)
                continue;
            field->mode = PLEB_FIELD_DESPAWN;
            field->wait_steps = 0;
            field->respawn_steps = 1;
        }
    }
    if (offset != (has_boundary_metadata ?
                       GAME_V22_USED_BYTES :
                   has_personal_prompt_metadata ?
                       GAME_V21_USED_BYTES :
                   has_name_metadata ?
                       GAME_V20_USED_BYTES :
                   has_extended_field_metadata ?
                       GAME_V19_USED_BYTES :
                   has_campaign_metadata ?
                       GAME_V18_USED_BYTES :
                   has_service_metadata ?
                       GAME_V17_USED_BYTES :
                   has_lifecycle_metadata ?
                       GAME_V16_USED_BYTES :
                   has_sparse_inventory_metadata ?
                       GAME_V15_USED_BYTES :
                   has_personal_inventory_metadata ?
                       GAME_V14_USED_BYTES :
                   has_movement_metadata ? GAME_V13_USED_BYTES :
                   has_follower_metadata ? GAME_V12_USED_BYTES :
                   has_join_metadata ? GAME_V11_USED_BYTES :
                   has_field_metadata ? GAME_V10_USED_BYTES :
                   has_tutorial_metadata ? GAME_V9_USED_BYTES :
                   has_defense_metadata ? GAME_V8_USED_BYTES :
                   has_tactics_metadata ? GAME_V7_USED_BYTES :
                   has_initiative_metadata ? GAME_V6_USED_BYTES :
                   has_battle_sequence ? GAME_V5_USED_BYTES :
                                         GAME_V4_USED_BYTES))
        return false;
    for (padding = offset; padding < payload_size; ++padding)
        if (payload[padding] != 0u) return false;
    pb_settle_saved_positions(&restored);
    if (!game_validate(&restored, NULL, 0u)) return false;
    if (restored.mode == GAME_MODE_DIALOGUE) {
        if (restored.campaign_program >= 0) {
            const pleb_campaign_program_def *program =
                pleb_campaign_program(restored.campaign_program);
            const pleb_campaign_instruction *instruction =
                program && restored.campaign_pc > 0 ?
                &program->instructions[restored.campaign_pc - 1] : NULL;
            pb_set_message(
                &restored,
                instruction &&
                instruction->opcode == PLEB_CAMPAIGN_DIALOGUE ?
                    instruction->text :
                    "The campaign conversation resumes.");
        } else {
            const pleb_object_def *object =
                pleb_object(restored.dialogue_object);
            pb_set_message(
                &restored,
                object->dialogue[restored.dialogue_line]);
        }
    } else if (restored.mode == GAME_MODE_ENCOUNTER) {
        pb_set_message(&restored, "The unresolved encounter resumes.");
        pb_push_battle_log(&restored);
    } else if (restored.mode == GAME_MODE_CINEMATIC) {
        const game_cinematic_def *cinematic =
            game_cinematic(restored.cinematic_index);
        pb_set_message(
            &restored,
            cinematic ? cinematic->caption :
            "The campaign cinematic resumes.");
    } else if (restored.mode == GAME_MODE_CAMPAIGN) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(restored.campaign_program);
        const pleb_campaign_instruction *instruction =
            program && restored.campaign_pc >= 0 &&
            restored.campaign_pc < program->instruction_count ?
            &program->instructions[restored.campaign_pc] : NULL;
        if (restored.campaign_wait_ticks > 0)
            pb_set_message(&restored, "The campaign wait resumes.");
        else if (instruction &&
                 instruction->opcode == PLEB_CAMPAIGN_CHOICE)
            (void)snprintf(
                restored.message, sizeof restored.message,
                "%c %s     %c %s",
                restored.campaign_choice == 0 ? '>' : ' ',
                instruction->text,
                restored.campaign_choice == 1 ? '>' : ' ',
                instruction->alternate);
        else
            pb_set_message(&restored, "The campaign event resumes.");
    } else if (restored.mode == GAME_MODE_INVENTORY &&
               restored.campaign_program >= 0) {
        pb_set_message(
            &restored,
            "Campaign delivery still needs room. Use or drop one stack.");
    } else if (restored.mode == GAME_MODE_COMPLETE) {
        pb_set_message(&restored, "THE END? The mailboxes have filed an appeal.");
    } else if (restored.mode == GAME_MODE_TRAVEL) {
        pb_set_message(
            &restored,
            "Destination Fold restored with the selected route intact.");
    } else if (restored.mode == GAME_MODE_SERVICE) {
        pb_set_message(
            &restored,
            "Service desk restored with no transaction repeated.");
    } else {
        pb_set_message(&restored,
                    has_boundary_metadata ?
                    "Campaign version 22 restored with exact field boundaries." :
                    has_personal_prompt_metadata ?
                    "Campaign version 21 restored with personal callbacks." :
                    has_name_metadata ?
                    "Campaign version 20 restored with party names." :
                    has_extended_field_metadata ?
                    "Campaign version 19 restored with regional field actors." :
                    has_campaign_metadata ?
                    "Campaign version 18 restored at an exact event boundary." :
                    has_service_metadata ?
                    "Campaign version 17 restored with service economy state." :
                    has_lifecycle_metadata ?
                    "Campaign version 16 restored with item lifecycles." :
                    has_sparse_inventory_metadata ?
                    "Campaign version 15 restored with complete equipment." :
                    has_personal_inventory_metadata ?
                    "Campaign version 14 restored with personal inventory." :
                    has_movement_metadata ?
                    "Campaign version 13 restored with movement and travel." :
                    has_follower_metadata ?
                    "Campaign version 12 restored with a safe party train." :
                    has_join_metadata ?
                    "Campaign version 11 restored with linked field groups." :
                    has_field_metadata ?
                    "Campaign version 10 restored with visible field enemies." :
                    has_tutorial_metadata ?
                    "Campaign version 9 restored with role practice." :
                    has_defense_metadata ?
                    "Campaign version 8 restored with battle defenses." :
                    has_tactics_metadata ?
                    "Campaign version 7 restored with formation and AUTO." :
                    has_initiative_metadata ?
                    "Campaign version 6 migrated with role formation." :
                    has_battle_sequence ?
                    "Campaign version 5 migrated with stable readiness." :
                    "Campaign version 4 migrated with a fresh action order.");
    }
    *game = restored;
    return true;
}

static bool decode_v4(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V4_VERSION, GAME_V4_BYTES,
                         false, false, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v5(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V5_VERSION, GAME_V9_BYTES,
                         true, false, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v6(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V6_VERSION, GAME_V9_BYTES,
                         true, true, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v7(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V7_VERSION, GAME_V9_BYTES,
                         true, true, true, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v8(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V8_VERSION, GAME_V9_BYTES,
                         true, true, true, true, false, false, false,
                         false, false, false, false);
}

static bool decode_v9(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V9_VERSION, GAME_V9_BYTES,
                         true, true, true, true, true, false, false,
                         false, false, false, false);
}

static bool decode_v10(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V10_VERSION, GAME_V10_BYTES,
                         true, true, true, true, true, true, false,
                         false, false, false, false);
}

static bool decode_v11(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V11_VERSION, GAME_V11_BYTES,
                         true, true, true, true, true, true, true,
                         false, false, false, false);
}

static bool decode_v12(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V12_VERSION, GAME_V12_BYTES,
                         true, true, true, true, true, true, true,
                         true, false, false, false);
}

static bool decode_v13(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V13_VERSION, GAME_V13_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, false, false);
}

static bool decode_v14(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V14_VERSION, GAME_V14_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, false);
}

static bool decode_v15(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V15_VERSION, GAME_V15_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v16(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V16_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v17(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V17_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v18(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V18_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v19(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V19_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v20(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V20_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v21(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V21_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v22(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V22_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool finish_migration(kilixstate_reader *reader, bool decoded)
{
    return decoded &&
           kilixstate_skip(reader, kilixstate_reader_remaining(reader));
}

bool pb_migrate_v1(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_legacy(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v2(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v2(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v3(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v3(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v4(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v4(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v5(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v5(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v6(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v6(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v7(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v7(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v8(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v8(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v9(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v9(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v10(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v10(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v11(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v11(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v12(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v12(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v13(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v13(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v14(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v14(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v15(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v15(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v16(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v16(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v17(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v17(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v18(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v18(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v19(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v19(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v20(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v20(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v21(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v21(decode->game, decode->payload, decode->payload_size));
}

bool pb_migrate_v22(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v22(decode->game, decode->payload, decode->payload_size));
}
