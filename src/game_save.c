#include "game_internal.h"
#include "game_save_layout.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void pb_put_u32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

uint32_t pb_get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

void pb_write_field(uint8_t *payload, size_t *offset, uint32_t value)
{
    pb_put_u32(payload + *offset, value);
    *offset += 4u;
}

void pb_write_int(uint8_t *payload, size_t *offset, int value)
{
    pb_write_field(payload, offset, (uint32_t)value);
}

static void write_byte(uint8_t *payload, size_t *offset, uint8_t value)
{
    payload[*offset] = value;
    *offset += 1u;
}

bool pb_read_int(const uint8_t *payload, size_t size, size_t *offset,
                     int *value)
{
    uint32_t raw;
    if (*offset > size || size - *offset < 4u) return false;
    raw = pb_get_u32(payload + *offset);
    *offset += 4u;
    if (raw <= (uint32_t)INT_MAX) {
        *value = (int)raw;
        return true;
    }
    if (raw >= UINT32_C(0x80000000)) {
        uint32_t magnitude = UINT32_MAX - raw;
        if (magnitude > (uint32_t)INT_MAX) return false;
        *value = -1 - (int)magnitude;
        return true;
    }
    return false;
}

bool pb_read_u32(const uint8_t *payload, size_t size, size_t *offset,
                     uint32_t *value)
{
    if (*offset > size || size - *offset < 4u) return false;
    *value = pb_get_u32(payload + *offset);
    *offset += 4u;
    return true;
}

bool pb_read_bool(const uint8_t *payload, size_t size, size_t *offset,
                      bool *value)
{
    int raw;
    if (!pb_read_int(payload, size, offset, &raw) || (raw != 0 && raw != 1))
        return false;
    *value = raw != 0;
    return true;
}

bool pb_read_byte(const uint8_t *payload, size_t size, size_t *offset,
                      uint8_t *value)
{
    if (*offset >= size) return false;
    *value = payload[*offset];
    *offset += 1u;
    return true;
}

static bool write_sparse_inventory(
    uint8_t *payload, size_t *offset,
    const int inventory[PLEB_INVENTORY_COUNT], size_t slot_count)
{
    size_t written = 0u;
    int item;
    if (!payload || !offset || !inventory) return false;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
        int quantity = inventory[item];
        if (quantity <= 0) continue;
        if (written >= slot_count ||
            quantity > PLEB_ITEM_STACK_LIMIT ||
            item + 1 > (int)UINT8_MAX)
            return false;
        write_byte(payload, offset, (uint8_t)(item + 1));
        write_byte(payload, offset, (uint8_t)quantity);
        written++;
    }
    while (written < slot_count) {
        write_byte(payload, offset, UINT8_C(0));
        write_byte(payload, offset, UINT8_C(0));
        written++;
    }
    return true;
}

bool pb_read_sparse_inventory(
    const uint8_t *payload, size_t size, size_t *offset,
    int inventory[PLEB_INVENTORY_COUNT], size_t slot_count,
    bool group_owned, int item_limit)
{
    bool empty_seen = false;
    int previous_item = -1;
    size_t slot;
    if (!payload || !offset || !inventory) return false;
    (void)memset(
        inventory, 0,
        sizeof(int) * (size_t)PLEB_INVENTORY_COUNT);
    for (slot = 0u; slot < slot_count; ++slot) {
        uint8_t encoded_item;
        uint8_t encoded_count;
        int item;
        if (!pb_read_byte(payload, size, offset, &encoded_item) ||
            !pb_read_byte(payload, size, offset, &encoded_count))
            return false;
        if (encoded_item == UINT8_C(0) ||
            encoded_count == UINT8_C(0)) {
            if (encoded_item != UINT8_C(0) ||
                encoded_count != UINT8_C(0))
                return false;
            empty_seen = true;
            continue;
        }
        item = (int)encoded_item - 1;
        if (empty_seen || item <= previous_item ||
            item < 0 || item >= item_limit ||
            item >= PLEB_INVENTORY_COUNT ||
            encoded_count > PLEB_ITEM_STACK_LIMIT ||
            pb_inventory_item_group_owned(item) != group_owned)
            return false;
        inventory[item] = (int)encoded_count;
        previous_item = item;
    }
    return true;
}

static int equipment_kind_ordinal(int item, pleb_item_kind kind)
{
    int ordinal = 0;
    int candidate;
    for (candidate = 0;
         candidate < PLEB_INVENTORY_COUNT; ++candidate) {
        const pleb_item_def *definition = pleb_item(candidate);
        if (!definition || definition->kind != kind) continue;
        ordinal++;
        if (candidate == item) return ordinal;
    }
    return item == -1 ? 0 : -1;
}

int pb_equipment_item_from_ordinal(int ordinal, pleb_item_kind kind)
{
    int candidate;
    if (ordinal == 0) return -1;
    for (candidate = 0;
         candidate < PLEB_INVENTORY_COUNT; ++candidate) {
        const pleb_item_def *definition = pleb_item(candidate);
        if (!definition || definition->kind != kind) continue;
        ordinal--;
        if (ordinal == 0) return candidate;
    }
    return -2;
}

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES])
{
    size_t offset = 0u;
    uint16_t encoded_heads = UINT16_C(0);
    uint8_t inventory_state;
    size_t lifecycle_written = 0u;
    size_t storage_written = 0u;
    int owner;
    int index;
    game_mode encoded_mode;
    game_mode encoded_return_mode;
    if (!game || !payload || !game_validate(game, NULL, 0u)) return 0u;
    encoded_mode =
        game->mode == GAME_MODE_POWER ?
        GAME_MODE_WORLD :
        game->mode == GAME_MODE_ROLE ?
        GAME_MODE_ENCOUNTER : game->mode;
    encoded_return_mode =
        game->mode == GAME_MODE_POWER ||
        game->mode == GAME_MODE_ROLE ?
        GAME_MODE_WORLD : game->return_mode;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    pb_write_field(payload, &offset, GAME_SAVE_MAGIC);
    pb_write_field(payload, &offset, GAME_SAVE_VERSION);
    pb_write_int(payload, &offset, game->area);
    pb_write_int(payload, &offset, game->player_x);
    pb_write_int(payload, &offset, game->player_y);
    pb_write_int(payload, &offset, game->cash);
    pb_write_int(payload, &offset, game->story_stage);
    pb_write_field(payload, &offset, (uint32_t)game->story_flags);
    pb_write_field(payload, &offset, (uint32_t)(game->story_flags >> 32));
    pb_write_field(payload, &offset, (uint32_t)game->object_flags);
    pb_write_field(payload, &offset, (uint32_t)(game->object_flags >> 32));
    pb_write_field(payload, &offset, game->steps);
    pb_write_field(payload, &offset, game->tick);
    pb_write_field(payload, &offset, game->rng);
    pb_write_int(payload, &offset, (int)game->player_facing);
    pb_write_field(payload, &offset, game->walk_ticks);
    pb_write_field(payload, &offset, game->walk_phase);
    pb_write_int(payload, &offset, (int)encoded_mode);
    pb_write_int(payload, &offset, (int)encoded_return_mode);
    pb_write_field(payload, &offset, game->joined_mask);
    pb_write_int(payload, &offset, game->active_member);
    pb_write_int(payload, &offset, game->selected_party);
    pb_write_int(payload, &offset, game->selected_item);
    pb_write_int(payload, &offset, game->enemy_count);
    pb_write_int(payload, &offset, game->target_enemy);
    pb_write_int(payload, &offset, game->encounter_group);
    pb_write_int(payload, &offset, game->battle_round);
    pb_write_int(payload, &offset, (int)game->timing_pattern);
    pb_write_int(payload, &offset, game->transition_ticks);
    pb_write_int(payload, &offset, game->dialogue_object);
    pb_write_int(payload, &offset, game->dialogue_line);
    pb_write_int(payload, &offset, game->cinematic_index);
    pb_write_int(payload, &offset, game->scripted_battle_object);
    pb_write_int(payload, &offset, game->timing_grade);
    pb_write_int(payload, &offset, game->flash_ticks);
    pb_write_int(payload, &offset, game->standard_attack_ticks);
    pb_write_int(payload, &offset, game->standard_attack_actor);
    pb_write_int(payload, &offset, game->standard_attack_target);
    pb_write_field(payload, &offset, game->event_serial);
    pb_write_int(payload, &offset, game->reduced_motion ? 1 : 0);
    pb_write_int(payload, &offset, game->high_contrast ? 1 : 0);
    pb_write_int(payload, &offset, game->timing_assist ? 1 : 0);
    pb_write_int(payload, &offset, game->campaign_complete ? 1 : 0);
    pb_write_int(payload, &offset, (int)game->guest.kind);
    pb_write_int(payload, &offset, game->guest.hp);
    pb_write_int(payload, &offset, game->guest.max_hp);
    pb_write_field(payload, &offset, game->guest.assists);
    pb_write_int(payload, &offset, game->guest.active ? 1 : 0);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        pb_write_int(payload, &offset, member->hp);
        pb_write_int(payload, &offset, member->target_hp);
        pb_write_int(payload, &offset, member->pp);
        pb_write_int(payload, &offset, member->level);
        pb_write_int(payload, &offset, member->xp);
        pb_write_int(payload, &offset, (int)member->condition);
        pb_write_int(payload, &offset, member->guarding ? 1 : 0);
        pb_write_field(payload, &offset, member->learned_psi);
        pb_write_int(payload, &offset, member->weapon);
        pb_write_int(payload, &offset, member->body);
        pb_write_int(payload, &offset, member->charm);
        pb_write_int(payload, &offset, member->bond);
        pb_write_int(payload, &offset, game->selected_psi[index]);
    }
    if (!write_sparse_inventory(
            payload, &offset, game->group_inventory,
            GAME_V15_GROUP_STACK_SLOTS))
        return 0u;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        const pleb_enemy_state *enemy = &game->enemies[index];
        pb_write_int(payload, &offset, enemy->kind);
        pb_write_int(payload, &offset, enemy->hp);
        pb_write_int(payload, &offset, enemy->max_hp);
        pb_write_int(payload, &offset, enemy->mood);
        pb_write_int(payload, &offset, (int)enemy->condition);
    }
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        pb_write_int(payload, &offset, game->action_order[index]);
    pb_write_int(payload, &offset, game->action_order_count);
    pb_write_int(payload, &offset, game->action_order_cursor);
    pb_write_int(payload, &offset, game->run_attempts);
    pb_write_int(payload, &offset, (int)game->last_battle_outcome);
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        pb_write_int(payload, &offset, game->action_scores[index]);
    pb_write_int(payload, &offset, (int)game->encounter_advantage);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        pb_write_int(payload, &offset, (int)game->formation[index]);
    pb_write_int(payload, &offset, game->auto_battle ? 1 : 0);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        pb_write_int(payload, &offset, member->physical_shield);
        pb_write_int(payload, &offset, member->physical_shield_hits);
        pb_write_int(payload, &offset, member->ability_shield);
        pb_write_int(payload, &offset, member->ability_shield_rounds);
        pb_write_int(payload, &offset, member->counter_power);
        pb_write_int(payload, &offset, member->counter_hits);
        pb_write_int(payload, &offset, member->reflect_hits);
    }
    pb_write_field(payload, &offset, game->role_tutorial_mask);
    for (index = 0;
         (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        pb_write_int(payload, &offset, field->x);
        pb_write_int(payload, &offset, field->y);
        pb_write_int(payload, &offset, (int)field->facing);
        pb_write_int(payload, &offset, (int)field->mode);
        pb_write_int(payload, &offset, field->wait_steps);
        pb_write_int(payload, &offset, field->respawn_steps);
    }
    pb_write_int(payload, &offset, game->field_encounter_enemy);
    pb_write_field(payload, &offset, game->field_encounter_mask);
    pb_write_int(payload, &offset, game->encounter_cash_reward);
    pb_write_int(payload, &offset, game->encounter_xp_reward);
    for (index = 0; index < PLEB_FOLLOWER_SLOTS; ++index) {
        const pleb_follower_state *follower = &game->followers[index];
        pb_write_int(payload, &offset, follower->x);
        pb_write_int(payload, &offset, follower->y);
        pb_write_int(payload, &offset, (int)follower->facing);
    }
    pb_write_int(payload, &offset, (int)game->movement_mode);
    pb_write_field(payload, &offset, game->known_destinations);
    pb_write_int(payload, &offset, game->selected_destination);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if (!write_sparse_inventory(
                payload, &offset, game->personal_inventory[owner],
                PLEB_PERSONAL_INVENTORY_SLOTS))
            return 0u;
    inventory_state =
        (uint8_t)game->inventory_owner |
        (uint8_t)((unsigned int)game->inventory_target << 2) |
        (uint8_t)((unsigned int)game->inventory_verb << 4);
    write_byte(payload, &offset, inventory_state);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        int ordinal = equipment_kind_ordinal(
            game->party[owner].head, PLEB_ITEM_HEAD);
        if (ordinal < 0 || ordinal > 15) return 0u;
        encoded_heads |=
            (uint16_t)((uint16_t)(unsigned int)ordinal <<
                       (unsigned int)(owner * 4));
    }
    write_byte(payload, &offset, (uint8_t)encoded_heads);
    write_byte(payload, &offset, (uint8_t)(encoded_heads >> 8));
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        int modifier = game->selected_modifier[owner];
        write_byte(
            payload, &offset,
            modifier < 0 ? UINT8_C(0) : (uint8_t)(modifier + 1));
    }
    pb_write_field(payload, &offset, game->rest_count);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
            uint8_t age = game->item_age[owner][index];
            uint8_t progress = game->repair_progress[owner][index];
            if (age == UINT8_C(0) && progress == UINT8_C(0))
                continue;
            if (lifecycle_written >= GAME_V16_LIFECYCLE_SLOTS)
                return 0u;
            write_byte(payload, &offset, (uint8_t)(owner + 1));
            write_byte(payload, &offset, (uint8_t)(index + 1));
            write_byte(payload, &offset, age);
            write_byte(payload, &offset, progress);
            lifecycle_written++;
        }
    }
    while (lifecycle_written < GAME_V16_LIFECYCLE_SLOTS) {
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        lifecycle_written++;
    }
    pb_write_int(payload, &offset, game->bank_balance);
    pb_write_int(payload, &offset, game->checkpoint_area);
    pb_write_int(payload, &offset, game->checkpoint_x);
    pb_write_int(payload, &offset, game->checkpoint_y);
    pb_write_field(payload, &offset, game->defeat_count);
    pb_write_field(payload, &offset, game->remote_service_uses);
    pb_write_int(payload, &offset, game->auto_deposit ? 1 : 0);
    pb_write_int(payload, &offset, game->service_object);
    pb_write_int(payload, &offset, game->service_cursor);
    pb_write_int(payload, &offset, game->service_owner);
    pb_write_int(payload, &offset, (int)game->service_action);
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        if (game->storage_inventory[index] < 1) continue;
        if (storage_written >= PLEB_STORAGE_SLOTS) return 0u;
        write_byte(payload, &offset, (uint8_t)(index + 1));
        write_byte(
            payload, &offset,
            (uint8_t)game->storage_inventory[index]);
        write_byte(payload, &offset, game->storage_age[index]);
        write_byte(
            payload, &offset,
            game->storage_repair_progress[index]);
        storage_written++;
    }
    while (storage_written < PLEB_STORAGE_SLOTS) {
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        storage_written++;
    }
    pb_write_field(payload, &offset, game->milestone_flags);
    for (index = 0; index < GAME_CAMPAIGN_VARIABLE_SLOTS; ++index)
        pb_write_int(
            payload, &offset, (int)game->campaign_variables[index]);
    pb_write_field(payload, &offset, (uint32_t)game->campaign_seen);
    pb_write_field(
        payload, &offset, (uint32_t)(game->campaign_seen >> 32));
    pb_write_field(payload, &offset, game->cinematic_flags);
    pb_write_int(payload, &offset, game->campaign_program);
    pb_write_int(payload, &offset, game->campaign_pc);
    pb_write_int(payload, &offset, game->campaign_wait_ticks);
    pb_write_int(payload, &offset, game->campaign_choice);
    pb_write_int(payload, &offset, game->campaign_camera_x);
    pb_write_int(payload, &offset, game->campaign_camera_y);
    pb_write_int(payload, &offset, game->campaign_camera_ticks);
    pb_write_int(payload, &offset, game->campaign_effect);
    pb_write_int(payload, &offset, game->campaign_effect_ticks);
    for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
         index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        pb_write_int(payload, &offset, field->x);
        pb_write_int(payload, &offset, field->y);
        pb_write_int(payload, &offset, (int)field->facing);
        pb_write_int(payload, &offset, (int)field->mode);
        pb_write_int(payload, &offset, field->wait_steps);
        pb_write_int(payload, &offset, field->respawn_steps);
    }
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        for (index = 0; index < PLEB_PARTY_NAME_BYTES; ++index)
            write_byte(
                payload, &offset,
                (uint8_t)(unsigned char)game->party_names[owner][index]);
    for (owner = 0;
         owner < PLEB_PERSONAL_PROMPT_COUNT; ++owner)
        for (index = 0; index < PLEB_PERSONAL_VALUE_BYTES; ++index)
            write_byte(
                payload, &offset,
                (uint8_t)(unsigned char)
                    game->personal_values[owner][index]);
    pb_write_int(payload, &offset, game->player_offset_x);
    pb_write_int(payload, &offset, game->player_offset_y);
    pb_write_int(payload, &offset, game->walk_dx_pixels);
    pb_write_int(payload, &offset, game->walk_dy_pixels);
    return offset == GAME_V22_USED_BYTES ? GAME_SAVE_BYTES : 0u;
}

bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    static const kilixstate_migration migrations[] = {
        {UINT32_C(1), GAME_LEGACY_BYTES - 4u, false, pb_migrate_v1},
        {UINT32_C(2), GAME_V2_BYTES - 4u, false, pb_migrate_v2},
        {GAME_V3_VERSION, GAME_V3_BYTES - 4u, false, pb_migrate_v3},
        {GAME_V4_VERSION, GAME_V4_BYTES - 4u, false, pb_migrate_v4},
        {GAME_V5_VERSION, GAME_V9_BYTES - 4u, false, pb_migrate_v5},
        {GAME_V6_VERSION, GAME_V9_BYTES - 4u, false, pb_migrate_v6},
        {GAME_V7_VERSION, GAME_V9_BYTES - 4u, false, pb_migrate_v7},
        {GAME_V8_VERSION, GAME_V9_BYTES - 4u, false, pb_migrate_v8},
        {GAME_V9_VERSION, GAME_V9_BYTES - 4u, false, pb_migrate_v9},
        {GAME_V10_VERSION, GAME_V10_BYTES - 4u, false, pb_migrate_v10},
        {GAME_V11_VERSION, GAME_V11_BYTES - 4u, false, pb_migrate_v11},
        {GAME_V12_VERSION, GAME_V12_BYTES - 4u, false, pb_migrate_v12},
        {GAME_V13_VERSION, GAME_V13_BYTES - 4u, false, pb_migrate_v13},
        {GAME_V14_VERSION, GAME_V14_BYTES - 4u, false, pb_migrate_v14},
        {GAME_V15_VERSION, GAME_V15_BYTES - 4u, false, pb_migrate_v15},
        {GAME_V16_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v16},
        {GAME_V17_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v17},
        {GAME_V18_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v18},
        {GAME_V19_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v19},
        {GAME_V20_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v20},
        {GAME_V21_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v21},
        {GAME_V22_VERSION, GAME_SAVE_BYTES - 4u, false, pb_migrate_v22}
    };
    save_decode_context context = {game, payload, payload_size};
    kilixstate_codec_result result;
    if (!game || !payload || payload_size < 8u) return false;
    result = kilixstate_migrate(
        payload + 4u, payload_size - 4u,
        migrations, sizeof migrations / sizeof migrations[0],
        &context, NULL);
    if (result != KILIXSTATE_CODEC_OK) return false;
    pb_refresh_party_psi(game);
    return game_validate(game, NULL, 0u);
}

kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = game_save_encode(game, payload);
    if (size != GAME_SAVE_BYTES) return KILIXSTATE_INVALID;
    return kilixstate_save(store, payload, size);
}

kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = 0u;
    kilixstate_result result = kilixstate_load(store, payload,
                                               sizeof payload, &size);
    if (result != KILIXSTATE_OK) return result;
    return game_save_decode(game, payload, size) ?
           KILIXSTATE_OK : KILIXSTATE_CORRUPT;
}
