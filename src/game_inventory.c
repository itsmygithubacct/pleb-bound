#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool pb_inventory_item_group_owned(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition && definition->kind == PLEB_ITEM_KEY;
}

bool pb_item_has_policy(const pleb_item_def *item,
                            pleb_item_policy policy)
{
    return item &&
           (item->policies & (uint32_t)policy) != UINT32_C(0);
}

int game_inventory_quantity(const game_state *game, int owner, int item)
{
    if (!game || !pleb_item(item)) return 0;
    if (pb_inventory_item_group_owned(item))
        return game->group_inventory[item];
    if (owner < 0 || owner >= PLEB_PARTY_COUNT) return 0;
    return game->personal_inventory[owner][item];
}

int game_inventory_used_slots(const game_state *game, int owner)
{
    int item;
    int used = 0;
    if (!game || owner < 0 || owner >= PLEB_PARTY_COUNT) return 0;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item)
        if (!pb_inventory_item_group_owned(item) &&
            game->personal_inventory[owner][item] > 0)
            used++;
    return used;
}

const char *game_inventory_sort_name(pleb_inventory_sort sort)
{
    switch (sort) {
    case PLEB_INVENTORY_SORT_CATALOG: return "CATALOG";
    case PLEB_INVENTORY_SORT_NAME: return "NAME";
    case PLEB_INVENTORY_SORT_TYPE: return "TYPE";
    case PLEB_INVENTORY_SORT_QUANTITY: return "QUANTITY";
    case PLEB_INVENTORY_SORT_COUNT: break;
    }
    return "?";
}

const char *game_inventory_filter_name(pleb_inventory_filter filter)
{
    switch (filter) {
    case PLEB_INVENTORY_FILTER_OWNED: return "OWNED";
    case PLEB_INVENTORY_FILTER_USABLE: return "USABLE";
    case PLEB_INVENTORY_FILTER_EQUIPMENT: return "EQUIPMENT";
    case PLEB_INVENTORY_FILTER_KEY_GOODS: return "KEY GOODS";
    case PLEB_INVENTORY_FILTER_ALL: return "ALL";
    case PLEB_INVENTORY_FILTER_COUNT: break;
    }
    return "?";
}

static bool inventory_filter_matches(
    const game_state *game, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    int quantity;
    if (!game || !definition) return false;
    quantity = game_inventory_quantity(
        game, game->inventory_owner, item);
    switch (game->inventory_filter) {
    case PLEB_INVENTORY_FILTER_OWNED:
        return quantity > 0;
    case PLEB_INVENTORY_FILTER_USABLE:
        return quantity > 0 &&
               (pb_item_has_policy(definition, PLEB_ITEM_FIELD_USE) ||
                definition->family == PLEB_ITEM_FAMILY_EQUIPMENT ||
                definition->family == PLEB_ITEM_FAMILY_MODIFIER);
    case PLEB_INVENTORY_FILTER_EQUIPMENT:
        return quantity > 0 &&
               definition->family == PLEB_ITEM_FAMILY_EQUIPMENT;
    case PLEB_INVENTORY_FILTER_KEY_GOODS:
        return quantity > 0 && definition->kind == PLEB_ITEM_KEY;
    case PLEB_INVENTORY_FILTER_ALL:
        return true;
    case PLEB_INVENTORY_FILTER_COUNT:
        break;
    }
    return false;
}

static int inventory_sort_compare(
    const game_state *game, int left, int right)
{
    const pleb_item_def *left_item = pleb_item(left);
    const pleb_item_def *right_item = pleb_item(right);
    int comparison = 0;
    if (!game || !left_item || !right_item)
        return left - right;
    switch (game->inventory_sort) {
    case PLEB_INVENTORY_SORT_CATALOG:
        break;
    case PLEB_INVENTORY_SORT_NAME:
        comparison = strcmp(left_item->name, right_item->name);
        break;
    case PLEB_INVENTORY_SORT_TYPE:
        comparison = (int)left_item->family - (int)right_item->family;
        if (comparison == 0)
            comparison = (int)left_item->kind - (int)right_item->kind;
        if (comparison == 0)
            comparison = strcmp(left_item->name, right_item->name);
        break;
    case PLEB_INVENTORY_SORT_QUANTITY:
        comparison =
            game_inventory_quantity(
                game, game->inventory_owner, right) -
            game_inventory_quantity(
                game, game->inventory_owner, left);
        if (comparison == 0)
            comparison = strcmp(left_item->name, right_item->name);
        break;
    case PLEB_INVENTORY_SORT_COUNT:
        break;
    }
    return comparison != 0 ? comparison : left - right;
}

int game_inventory_visible_items(
    const game_state *game, int items[PLEB_INVENTORY_COUNT])
{
    int local[PLEB_INVENTORY_COUNT];
    int *visible = items ? items : local;
    int count = 0;
    int item;
    if (!game ||
        game->inventory_owner < 0 ||
        game->inventory_owner >= PLEB_PARTY_COUNT ||
        game->inventory_sort < PLEB_INVENTORY_SORT_CATALOG ||
        game->inventory_sort >= PLEB_INVENTORY_SORT_COUNT ||
        game->inventory_filter < PLEB_INVENTORY_FILTER_OWNED ||
        game->inventory_filter >= PLEB_INVENTORY_FILTER_COUNT)
        return 0;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
        int position;
        if (!inventory_filter_matches(game, item)) continue;
        position = count;
        while (position > 0 &&
               inventory_sort_compare(
                   game, item, visible[position - 1]) < 0) {
            visible[position] = visible[position - 1];
            position--;
        }
        visible[position] = item;
        count++;
    }
    return count;
}

void pb_inventory_repair_selection(game_state *game)
{
    int visible[PLEB_INVENTORY_COUNT];
    int count;
    int index;
    if (!game) return;
    count = game_inventory_visible_items(game, visible);
    for (index = 0; index < count; ++index)
        if (visible[index] == game->selected_item) return;
    if (count > 0) game->selected_item = visible[0];
}

int game_storage_used_slots(const game_state *game)
{
    int item;
    int used = 0;
    if (!game) return 0;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item)
        if (game->storage_inventory[item] > 0) used++;
    return used;
}

bool pb_inventory_can_add(
    const game_state *game, int owner, int item, int quantity)
{
    int current;
    if (!game || !pleb_item(item) || quantity < 1) return false;
    current = game_inventory_quantity(game, owner, item);
    if (current < 0 || current > PLEB_ITEM_STACK_LIMIT - quantity)
        return false;
    if (pb_inventory_item_group_owned(item)) return true;
    return owner >= 0 && owner < PLEB_PARTY_COUNT &&
           (current > 0 ||
            game_inventory_used_slots(game, owner) <
                PLEB_PERSONAL_INVENTORY_SLOTS);
}

bool pb_inventory_add(
    game_state *game, int owner, int item, int quantity)
{
    const pleb_item_def *definition = pleb_item(item);
    int previous;
    if (!pb_inventory_can_add(game, owner, item, quantity)) return false;
    if (pb_inventory_item_group_owned(item))
        game->group_inventory[item] += quantity;
    else {
        previous = game->personal_inventory[owner][item];
        game->personal_inventory[owner][item] += quantity;
        if (previous == 0) {
            game->item_age[owner][item] =
                definition && definition->transform_steps > 0 ?
                (uint8_t)definition->transform_steps : UINT8_C(0);
            game->repair_progress[owner][item] = UINT8_C(0);
        }
    }
    return true;
}

bool pb_inventory_remove(
    game_state *game, int owner, int item, int quantity)
{
    int *count;
    if (!game || !pleb_item(item) || quantity < 1) return false;
    if (pb_inventory_item_group_owned(item))
        count = &game->group_inventory[item];
    else if (owner >= 0 && owner < PLEB_PARTY_COUNT)
        count = &game->personal_inventory[owner][item];
    else
        return false;
    if (*count < quantity) return false;
    *count -= quantity;
    if (!pb_inventory_item_group_owned(item) && *count == 0) {
        game->item_age[owner][item] = UINT8_C(0);
        game->repair_progress[owner][item] = UINT8_C(0);
        if (game->selected_modifier[owner] == item)
            game->selected_modifier[owner] = -1;
    }
    return true;
}

int pb_object_item_owner(
    const game_state *game, const pleb_object_def *object)
{
    int member;
    if (!game || !object || object->use_item < 0)
        return -1;
    if (pb_inventory_item_group_owned(object->use_item))
        return game->group_inventory[object->use_item] > 0 ?
               PLEB_ROLE_KID : -1;
    if (game->selected_party >= 0 &&
        game->selected_party < PLEB_PARTY_COUNT &&
        game_inventory_quantity(
            game, game->selected_party, object->use_item) > 0)
        return game->selected_party;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            game_inventory_quantity(
                game, member, object->use_item) > 0)
            return member;
    return -1;
}

static bool transform_inventory_item(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    game_state staged;
    if (!game || !definition ||
        definition->family != PLEB_ITEM_FAMILY_TRANSFORMING ||
        definition->transform_result < 0 ||
        game_inventory_quantity(game, owner, item) < 1)
        return false;
    staged = *game;
    if (!pb_inventory_remove(&staged, owner, item, 1) ||
        !pb_inventory_add(
            &staged, owner, definition->transform_result, 1))
        return false;
    if (game_inventory_quantity(&staged, owner, item) > 0)
        staged.item_age[owner][item] =
            (uint8_t)definition->transform_steps;
    *game = staged;
    return true;
}

int pb_advance_item_transformations(
    game_state *game, bool announce)
{
    int transformed = 0;
    int owner;
    int item;
    if (!game) return 0;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            const pleb_item_def *definition = pleb_item(item);
            const pleb_item_def *result;
            if (!definition ||
                definition->family != PLEB_ITEM_FAMILY_TRANSFORMING ||
                game->personal_inventory[owner][item] < 1)
                continue;
            if (game->item_age[owner][item] > UINT8_C(0))
                game->item_age[owner][item]--;
            if (game->item_age[owner][item] != UINT8_C(0) ||
                !transform_inventory_item(game, owner, item))
                continue;
            result = pleb_item(definition->transform_result);
            transformed++;
            if (announce)
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s's %s became %s exactly once.",
                    game_custom_party_name(game, owner), definition->name,
                    result ? result->name : "something fresher");
        }
    }
    return transformed;
}

int pb_repair_intellect(const game_state *game)
{
    const pleb_member_def *definition;
    const pleb_party_member *beryl;
    if (!game ||
        (game->joined_mask &
         (UINT32_C(1) << PLEB_ROLE_INVENTOR)) == UINT32_C(0))
        return 0;
    beryl = &game->party[PLEB_ROLE_INVENTOR];
    if (beryl->hp <= 0) return 0;
    definition = pleb_member(PLEB_ROLE_INVENTOR);
    if (!definition) return 0;
    return pb_minimum_int(
        20,
        pb_maximum_int(
            1,
            3 +
            (game_member_stat(
                 game, PLEB_ROLE_INVENTOR,
                 PLEB_STAT_INTELLECT) -
             definition->stats[PLEB_STAT_INTELLECT].base) / 3 +
            beryl->bond));
}

int pb_advance_item_repairs(game_state *game)
{
    int repaired = 0;
    int intellect = pb_repair_intellect(game);
    int owner;
    int item;
    if (!game || intellect < 1) return 0;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            const pleb_item_def *definition = pleb_item(item);
            int progress;
            int chance;
            bool success;
            game_state staged;
            if (!definition || definition->repair_result < 0 ||
                game->personal_inventory[owner][item] < 1)
                continue;
            progress = pb_minimum_int(
                definition->repair_threshold,
                (int)game->repair_progress[owner][item] + intellect);
            game->repair_progress[owner][item] = (uint8_t)progress;
            chance = pb_minimum_int(
                75, 10 + intellect * 4 +
                    progress * 30 /
                    pb_maximum_int(1, definition->repair_threshold));
            success =
                progress >= definition->repair_threshold ||
                (int)(pb_next_random(game) % UINT32_C(100)) < chance;
            if (!success) continue;
            staged = *game;
            if (!pb_inventory_remove(&staged, owner, item, 1) ||
                !pb_inventory_add(
                    &staged, owner, definition->repair_result, 1))
                continue;
            if (game_inventory_quantity(&staged, owner, item) > 0)
                staged.repair_progress[owner][item] = UINT8_C(0);
            *game = staged;
            repaired++;
        }
    }
    return repaired;
}

int pb_inventory_recipient(
    const game_state *game, int preferred, int item, int quantity)
{
    int owner;
    if (!game) return -1;
    if (pb_inventory_item_group_owned(item))
        return pb_inventory_can_add(game, 0, item, quantity) ? 0 : -1;
    if (preferred >= 0 && preferred < PLEB_PARTY_COUNT &&
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)preferred)) != 0u &&
        pb_inventory_can_add(game, preferred, item, quantity))
        return preferred;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)owner)) != 0u &&
            pb_inventory_can_add(game, owner, item, quantity))
            return owner;
    return -1;
}

game_event pb_use_inventory_item(game_state *game, bool consumes_turn)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    const pleb_item_def *modifier = NULL;
    pleb_party_member *member;
    int *equipment_slot = NULL;
    pleb_equipment_preview preview;
    pleb_item_policy required_policy =
        consumes_turn ? PLEB_ITEM_BATTLE_USE : PLEB_ITEM_FIELD_USE;
    int owner =
        consumes_turn ? game->active_member : game->inventory_owner;
    int target = consumes_turn ? game->selected_party : owner;
    int modifier_item = -1;
    int modifier_percent = 100;
    int next_hp;
    int next_pp;
    pleb_condition next_condition;
    int previous_item;
    bool useful;
    if (!item || owner < 0 || owner >= PLEB_PARTY_COUNT ||
        target < 0 || target >= PLEB_PARTY_COUNT ||
        game_inventory_quantity(game, owner, game->selected_item) <= 0) {
        pb_set_message(game, "That inventory slot contains only potential.");
        return GAME_EVENT_ERROR;
    }
    if (!pb_item_has_policy(item, required_policy)) {
        pb_set_message(
            game,
            consumes_turn ?
            "That item's policy forbids battle use." :
            "That item's policy forbids field use.");
        return GAME_EVENT_ERROR;
    }
    if (item->family == PLEB_ITEM_FAMILY_MODIFIER) {
        if (game->selected_modifier[owner] == game->selected_item) {
            game->selected_modifier[owner] = -1;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s puts %s away.",
                game_custom_party_name(game, owner), item->name);
        } else {
            int recovery;
            game->selected_modifier[owner] = game->selected_item;
            recovery = consumes_turn ?
                pb_next_battle_recovery(
                    game, owner, game->selected_item + 1) : -1;
            if (recovery >= 0) game->selected_item = recovery;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s arms %s for the next compatible food.",
                game_custom_party_name(game, owner), item->name);
        }
        if (consumes_turn) {
            pb_push_battle_log(game);
            pb_advance_action_order(game);
        }
        return GAME_EVENT_ITEM;
    }
    member = &game->party[target];
    if (item->family == PLEB_ITEM_FAMILY_RECOVERY) {
        modifier_item = game->selected_modifier[owner];
        if (modifier_item >= 0) {
            modifier = pleb_item(modifier_item);
            if (!modifier ||
                modifier->family != PLEB_ITEM_FAMILY_MODIFIER ||
                game_inventory_quantity(
                    game, owner, modifier_item) <= 0) {
                game->selected_modifier[owner] = -1;
                pb_set_message(
                    game,
                    "The armed modifier is depleted and cannot combine.");
                return GAME_EVENT_ERROR;
            }
            if (item->accepted_modifier == PLEB_MODIFIER_NONE ||
                item->accepted_modifier != modifier->modifier_kind ||
                modifier->modifier_percent[target] <= 0) {
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s finds %s incompatible with %s.",
                    game_custom_party_name(game, target),
                    modifier->name, item->name);
                return GAME_EVENT_ERROR;
            }
            modifier_percent = modifier->modifier_percent[target];
        }
        next_hp = member->target_hp;
        next_pp = member->pp;
        next_condition = member->condition;
        if (item->heal_hp > 0)
            next_hp = pb_minimum_int(
                member->max_hp,
                member->target_hp +
                    item->heal_hp * modifier_percent / 100);
        if (item->heal_pp > 0)
            next_pp = pb_minimum_int(
                member->max_pp,
                member->pp +
                    item->heal_pp * modifier_percent / 100);
        if (item->cures_condition &&
            pb_condition_is_curable(next_condition))
            next_condition = PLEB_CONDITION_NONE;
        useful =
            next_hp != member->target_hp ||
            next_pp != member->pp ||
            next_condition != member->condition;
        if (!useful) {
            pb_set_message(game, "That item would accomplish almost nothing.");
            return GAME_EVENT_ERROR;
        }
        if (pb_item_has_policy(item, PLEB_ITEM_CONSUMES) &&
            !pb_inventory_remove(game, owner, game->selected_item, 1))
            return GAME_EVENT_ERROR;
        if (modifier &&
            pb_item_has_policy(modifier, PLEB_ITEM_CONSUMES) &&
            !pb_inventory_remove(game, owner, modifier_item, 1))
            return GAME_EVENT_ERROR;
        member->target_hp = next_hp;
        member->pp = next_pp;
        member->condition = next_condition;
        if (modifier)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s combines %s + %s for %d%% recovery.",
                game_custom_party_name(game, target),
                item->name, modifier->name,
                modifier_percent);
        else if (owner == target)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s uses %s.",
                game_custom_party_name(game, owner), item->name);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s gives %s to %s.",
                game_custom_party_name(game, owner), item->name,
                game_custom_party_name(game, target));
        if (consumes_turn) {
            pb_push_battle_log(game);
            pb_advance_action_order(game);
        }
        return GAME_EVENT_HEAL;
    }
    if (item->family != PLEB_ITEM_FAMILY_EQUIPMENT) {
        pb_set_message(game, "That item's use policy has no runtime effect.");
        return GAME_EVENT_ERROR;
    }
    if (consumes_turn) {
        pb_set_message(game, "Equipment changes wait until the field.");
        return GAME_EVENT_ERROR;
    }
    if (!game_equipment_preview(
            game, target, game->selected_item, &preview)) {
        pb_set_message(game, "That good does not fit an equipment slot.");
        return GAME_EVENT_ERROR;
    }
    if (!preview.eligible) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s cannot equip %s.",
            game_custom_party_name(game, target), item->name);
        return GAME_EVENT_ERROR;
    }
    if (!preview.return_fits) {
        pb_set_message(
            game,
            "No personal slot is free for the equipment being replaced.");
        return GAME_EVENT_ERROR;
    }
    equipment_slot = pb_member_equipment_slot(member, preview.slot);
    if (!equipment_slot) return GAME_EVENT_ERROR;
    previous_item = *equipment_slot;
    if (!pb_inventory_remove(game, owner, game->selected_item, 1))
        return GAME_EVENT_ERROR;
    if (previous_item >= 0 &&
        !pb_inventory_add(game, owner, previous_item, 1)) {
        (void)pb_inventory_add(game, owner, game->selected_item, 1);
        pb_set_message(
            game,
            "No personal slot is free for the equipment being replaced.");
        return GAME_EVENT_ERROR;
    }
    *equipment_slot = game->selected_item;
    (void)snprintf(game->message, sizeof game->message,
                   "%s equips %s in %s.",
                   game_custom_party_name(game, target), item->name,
                   game_equipment_slot_name(preview.slot));
    return GAME_EVENT_EQUIP;
}

static game_event give_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    game_state previous;
    uint8_t source_age;
    uint8_t source_progress;
    uint8_t target_age;
    uint8_t target_progress;
    int target_quantity;
    int owner;
    int target;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    target = game->inventory_target;
    if (pb_inventory_item_group_owned(game->selected_item)) {
        pb_set_message(game, "Group key goods stay with the whole party.");
        return GAME_EVENT_ERROR;
    }
    if (owner < 0 || owner >= PLEB_PARTY_COUNT ||
        target < 0 || target >= PLEB_PARTY_COUNT ||
        owner == target ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)target)) == 0u ||
        game_inventory_quantity(game, owner, game->selected_item) <= 0 ||
        !pb_inventory_can_add(game, target, game->selected_item, 1)) {
        pb_set_message(game, "That handoff has no safe destination slot.");
        return GAME_EVENT_ERROR;
    }
    previous = *game;
    source_age = game->item_age[owner][game->selected_item];
    source_progress =
        game->repair_progress[owner][game->selected_item];
    target_age = game->item_age[target][game->selected_item];
    target_progress =
        game->repair_progress[target][game->selected_item];
    target_quantity =
        game->personal_inventory[target][game->selected_item];
    if (!pb_inventory_remove(game, owner, game->selected_item, 1))
        return GAME_EVENT_ERROR;
    if (!pb_inventory_add(game, target, game->selected_item, 1)) {
        *game = previous;
        pb_set_message(game, "The handoff rolls back without losing the item.");
        return GAME_EVENT_ERROR;
    }
    if (item->family == PLEB_ITEM_FAMILY_TRANSFORMING) {
        game->item_age[target][game->selected_item] =
            target_quantity > 0 ?
            (uint8_t)pb_minimum_int((int)target_age, (int)source_age) :
            source_age;
    }
    if (item->repair_result >= 0)
        game->repair_progress[target][game->selected_item] =
            (uint8_t)pb_maximum_int(
                (int)target_progress, (int)source_progress);
    (void)snprintf(
        game->message, sizeof game->message,
        "%s gives %s to %s.",
        game_custom_party_name(game, owner), item->name,
        game_custom_party_name(game, target));
    return GAME_EVENT_ITEM;
}

game_event game_inventory_distribute_selected(game_state *game)
{
    const pleb_item_def *item;
    game_state previous;
    int original_target;
    int owner;
    int recipient;
    int recipients = 0;
    if (!game || game->mode != GAME_MODE_INVENTORY)
        return GAME_EVENT_NONE;
    item = pleb_item(game->selected_item);
    owner = game->inventory_owner;
    if (!item || owner < 0 || owner >= PLEB_PARTY_COUNT)
        return GAME_EVENT_ERROR;
    if (pb_inventory_item_group_owned(game->selected_item)) {
        pb_set_message(game, "Group key goods already belong to everyone.");
        return GAME_EVENT_ERROR;
    }
    for (recipient = 0; recipient < PLEB_PARTY_COUNT; ++recipient) {
        if (recipient == owner ||
            (game->joined_mask &
             (UINT32_C(1) << (unsigned int)recipient)) == UINT32_C(0) ||
            game_inventory_quantity(
                game, recipient, game->selected_item) > 0)
            continue;
        if (!pb_inventory_can_add(
                game, recipient, game->selected_item, 1)) {
            pb_set_message(
                game,
                "Party share needs one safe destination slot per recipient.");
            return GAME_EVENT_ERROR;
        }
        recipients++;
    }
    if (recipients == 0) {
        pb_set_message(game, "Every joined party member already has that good.");
        return GAME_EVENT_ERROR;
    }
    if (game_inventory_quantity(
            game, owner, game->selected_item) < recipients) {
        (void)snprintf(
            game->message, sizeof game->message,
            "Party share needs %d copies of %s.",
            recipients, item->name);
        return GAME_EVENT_ERROR;
    }
    previous = *game;
    original_target = game->inventory_target;
    for (recipient = 0; recipient < PLEB_PARTY_COUNT; ++recipient) {
        if (recipient == owner ||
            (game->joined_mask &
             (UINT32_C(1) << (unsigned int)recipient)) == UINT32_C(0) ||
            game_inventory_quantity(
                game, recipient, game->selected_item) > 0)
            continue;
        game->inventory_target = recipient;
        if (give_inventory_item(game) != GAME_EVENT_ITEM) {
            *game = previous;
            pb_set_message(
                game,
                "Party share rolled back without losing any goods.");
            return GAME_EVENT_ERROR;
        }
    }
    game->inventory_target = original_target;
    pb_inventory_repair_selection(game);
    (void)snprintf(
        game->message, sizeof game->message,
        "%s shares %s with %d party member%s.",
        game_custom_party_name(game, owner), item->name,
        recipients, recipients == 1 ? "" : "s");
    return GAME_EVENT_ITEM;
}

static game_event drop_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    int owner;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    if (!pb_item_has_policy(item, PLEB_ITEM_DROPPABLE)) {
        pb_set_message(game, "That item's policy forbids dropping it.");
        return GAME_EVENT_ERROR;
    }
    if (!pb_inventory_remove(game, owner, game->selected_item, 1)) {
        pb_set_message(game, "There is nothing there to drop.");
        return GAME_EVENT_ERROR;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "%s drops %s.", game_custom_party_name(game, owner), item->name);
    return GAME_EVENT_ITEM;
}

static game_event help_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    int owner;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    if (item->family == PLEB_ITEM_FAMILY_TRANSFORMING &&
        game_inventory_quantity(game, owner, game->selected_item) > 0) {
        uint8_t age = game->item_age[owner][game->selected_item];
        if (age > UINT8_C(0))
            (void)snprintf(
                game->message, sizeof game->message,
                "HELP // %s // changes in %u accepted step%s.",
                item->description, (unsigned int)age,
                age == UINT8_C(1) ? "" : "s");
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "HELP // %s // ready; transformation waits for space.",
                item->description);
    } else if (
        item->repair_result >= 0 &&
        game_inventory_quantity(game, owner, game->selected_item) > 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "HELP // %s // repair %u/%d at rest.",
            item->description,
            (unsigned int)game->repair_progress[
                owner][game->selected_item],
            item->repair_threshold);
    } else
        (void)snprintf(
            game->message, sizeof game->message,
            "HELP // %s", item->description);
    return GAME_EVENT_CONFIRM;
}

game_event pb_resolve_inventory_verb(game_state *game)
{
    game_event result = GAME_EVENT_ERROR;
    if (!game || game->mode != GAME_MODE_INVENTORY)
        return GAME_EVENT_NONE;
    switch (game->inventory_verb) {
    case PLEB_INVENTORY_USE:
        result = pb_use_inventory_item(game, false);
        break;
    case PLEB_INVENTORY_GIVE:
        result = give_inventory_item(game);
        break;
    case PLEB_INVENTORY_DROP:
        result = drop_inventory_item(game);
        break;
    case PLEB_INVENTORY_HELP:
        result = help_inventory_item(game);
        break;
    case PLEB_INVENTORY_VERB_COUNT:
        break;
    }
    pb_inventory_repair_selection(game);
    return result;
}

game_event game_toggle_inventory(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_INVENTORY) {
        game->mode = game->return_mode;
        pb_set_message(game, "Inventory closed with minimal paperwork.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_WORLD) {
        if (game->selected_party < 0 ||
            game->selected_party >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->selected_party)) == 0u)
            game->selected_party = pb_first_joined(game);
        if (game->selected_party < 0) return GAME_EVENT_ERROR;
        game->inventory_owner = game->selected_party;
        game->inventory_target =
            pb_next_joined(game, game->inventory_owner, 1);
        game->inventory_verb = PLEB_INVENTORY_USE;
        pb_inventory_repair_selection(game);
        game->return_mode = GAME_MODE_WORLD;
        game->mode = GAME_MODE_INVENTORY;
        pb_set_message(
            game,
            "Goods: arrows select; verbs act; CHECK filters, STATUS sorts, "
            "and ROLE shares.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        int offset;
        game->auto_battle = false;
        for (offset = 1; offset <= PLEB_INVENTORY_COUNT; ++offset) {
            int index = (game->selected_item + offset) % PLEB_INVENTORY_COUNT;
            const pleb_item_def *item = pleb_item(index);
            if (item && item->kind == PLEB_ITEM_CONSUMABLE &&
                game_inventory_quantity(
                    game, game->active_member, index) > 0) {
                game->selected_item = index;
                (void)snprintf(game->message, sizeof game->message,
                               "Battle item: %s.", item->name);
                return GAME_EVENT_CONFIRM;
            }
        }
        return GAME_EVENT_ERROR;
    }
    return GAME_EVENT_NONE;
}

game_event game_menu_move(game_state *game, int dx, int dy)
{
    int visible[PLEB_INVENTORY_COUNT];
    int count;
    int position = -1;
    int index;
    if (!game || game->mode != GAME_MODE_INVENTORY) return GAME_EVENT_NONE;
    if (dx != 0) {
        int direction = dx > 0 ? 1 : -1;
        if (game->inventory_verb == PLEB_INVENTORY_GIVE) {
            game->inventory_target = pb_next_joined(
                game, game->inventory_target, direction);
            if (game->inventory_target == game->inventory_owner)
                game->inventory_target = pb_next_joined(
                    game, game->inventory_target, direction);
        } else {
            game->inventory_owner = pb_next_joined(
                game, game->inventory_owner, direction);
            game->selected_party = game->inventory_owner;
            game->inventory_target = game->inventory_owner;
        }
        pb_inventory_repair_selection(game);
    }
    if (dy != 0) {
        count = game_inventory_visible_items(game, visible);
        for (index = 0; index < count; ++index)
            if (visible[index] == game->selected_item) {
                position = index;
                break;
            }
        if (count > 0) {
            if (position < 0) position = 0;
            else
                position =
                    (position + (dy > 0 ? 1 : count - 1)) % count;
            game->selected_item = visible[position];
        }
    }
    return GAME_EVENT_CURSOR;
}

game_event game_inventory_cycle_sort(game_state *game, int direction)
{
    int next;
    if (!game || game->mode != GAME_MODE_INVENTORY)
        return GAME_EVENT_NONE;
    next = (int)game->inventory_sort +
           (direction >= 0 ? 1 : PLEB_INVENTORY_SORT_COUNT - 1);
    game->inventory_sort =
        (pleb_inventory_sort)(next % PLEB_INVENTORY_SORT_COUNT);
    pb_inventory_repair_selection(game);
    (void)snprintf(
        game->message, sizeof game->message,
        "Goods sorted by %s.",
        game_inventory_sort_name(game->inventory_sort));
    return GAME_EVENT_CONFIRM;
}

game_event game_inventory_cycle_filter(game_state *game, int direction)
{
    int next;
    if (!game || game->mode != GAME_MODE_INVENTORY)
        return GAME_EVENT_NONE;
    next = (int)game->inventory_filter +
           (direction >= 0 ? 1 : PLEB_INVENTORY_FILTER_COUNT - 1);
    game->inventory_filter =
        (pleb_inventory_filter)(
            next % PLEB_INVENTORY_FILTER_COUNT);
    pb_inventory_repair_selection(game);
    (void)snprintf(
        game->message, sizeof game->message,
        "Goods filter: %s.",
        game_inventory_filter_name(game->inventory_filter));
    return GAME_EVENT_CONFIRM;
}

game_event game_inventory_select_verb(
    game_state *game, pleb_inventory_verb verb)
{
    static const char *const names[PLEB_INVENTORY_VERB_COUNT] = {
        "USE", "GIVE", "DROP", "HELP"
    };
    if (!game || game->mode != GAME_MODE_INVENTORY ||
        verb < PLEB_INVENTORY_USE ||
        verb >= PLEB_INVENTORY_VERB_COUNT)
        return GAME_EVENT_NONE;
    game->inventory_verb = verb;
    if (verb == PLEB_INVENTORY_GIVE) {
        if (game->inventory_target == game->inventory_owner ||
            game->inventory_target < 0 ||
            game->inventory_target >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->inventory_target)) == 0u)
            game->inventory_target =
                pb_next_joined(game, game->inventory_owner, 1);
        if (game->inventory_target == game->inventory_owner) {
            pb_set_message(game, "GIVE needs another joined party member.");
            return GAME_EVENT_ERROR;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "GIVE selected: recipient %s.",
            game_custom_party_name(game, game->inventory_target));
    } else {
        game->inventory_target = game->inventory_owner;
        (void)snprintf(
            game->message, sizeof game->message,
            "%s selected for %s.",
            names[verb],
            game_custom_party_name(game, game->inventory_owner));
    }
    pb_inventory_repair_selection(game);
    return GAME_EVENT_CONFIRM;
}
