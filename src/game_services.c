#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

game_event pb_use_rest_service(
    game_state *game, const pleb_object_def *object)
{
    game_state previous;
    int transformed;
    int repaired;
    int index;
    if (!game || !object || object->script != PLEB_SCRIPT_REST ||
        !object->service_id || object->service_price < 1)
        return GAME_EVENT_ERROR;
    if (game->cash < object->service_price) {
        (void)snprintf(
            game->message, sizeof game->message,
            "Lodging costs $%d; the party has $%d.",
            object->service_price, game->cash);
        return GAME_EVENT_ERROR;
    }
    previous = *game;
    game->cash -= object->service_price;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0))
            continue;
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
    }
    if (game->guest.active)
        game->guest.hp = game->guest.max_hp;
    game->rest_count++;
    game->remote_service_uses = 0u;
    game->checkpoint_area = game->area;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    game->event_serial++;
    transformed = pb_advance_item_transformations(game, false);
    repaired = pb_advance_item_repairs(game);
    if (!game_validate(game, NULL, 0u)) {
        *game = previous;
        pb_set_message(
            game,
            "The lodging transaction rolled back without charging anyone.");
        return GAME_EVENT_ERROR;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "REST #%u // HP/PP restored; $%d paid; %d transformed, %d repaired.",
        game->rest_count, object->service_price, transformed, repaired);
    return GAME_EVENT_HEAL;
}

static const pleb_object_def *active_service(
    const game_state *game)
{
    const pleb_object_def *object;
    if (!game || game->mode != GAME_MODE_SERVICE) return NULL;
    object = pleb_object(game->service_object);
    return object && object->service > PLEB_SERVICE_NONE &&
           object->service < PLEB_SERVICE_KIND_COUNT ?
           object : NULL;
}

game_event pb_open_service(
    game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    int owner;
    if (!game || !object ||
        object->service <= PLEB_SERVICE_NONE ||
        object->service >= PLEB_SERVICE_KIND_COUNT)
        return GAME_EVENT_ERROR;
    owner = game->selected_party;
    if (owner < 0 || owner >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)owner)) == UINT32_C(0))
        owner = pb_first_joined(game);
    if (owner < 0) return GAME_EVENT_ERROR;
    game->mode = GAME_MODE_SERVICE;
    game->return_mode = GAME_MODE_WORLD;
    game->service_object = object_index;
    game->service_cursor = 0;
    game->service_owner = owner;
    game->service_action = PLEB_SERVICE_PRIMARY;
    pb_set_message(
        game,
        "Service desk: arrows select, 1-4 choose an action, Enter confirms.");
    return GAME_EVENT_CONFIRM;
}

game_event pb_close_service(game_state *game)
{
    if (!game || game->mode != GAME_MODE_SERVICE)
        return GAME_EVENT_NONE;
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->service_object = -1;
    game->service_cursor = 0;
    game->service_owner = game->selected_party;
    game->service_action = PLEB_SERVICE_PRIMARY;
    pb_set_message(game, "Service desk closed. No transaction is pending.");
    return GAME_EVENT_CANCEL;
}

static const char *objective_hint(const game_state *game)
{
    size_t object_index;
    if (!game) return "The objective signal is unavailable.";
    if (game->campaign_program >= 0 ||
        game->milestone_flags != UINT32_C(0) ||
        game->story_stage >= 6)
        return game_campaign_objective(game);
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT; ++object_index) {
        const pleb_object_def *object = &PLEB_OBJECTS[object_index];
        int hint_index;
        if (object->service != PLEB_SERVICE_HINT ||
            object->hint_count < 1)
            continue;
        hint_index =
            game->story_stage <= 0 ? 0 :
            game->story_stage <= 2 ? 1 :
            game->story_stage <= 3 ? 2 :
                                     3;
        if (hint_index >= object->hint_count)
            hint_index = object->hint_count - 1;
        return object->hints[hint_index];
    }
    return "The objective signal is unavailable.";
}

static bool storage_can_add(
    const game_state *game, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    if (!game || !definition ||
        pb_inventory_item_group_owned(item) ||
        pb_item_has_policy(
            definition, PLEB_ITEM_DELIVERY_RESTRICTED))
        return false;
    if (game->storage_inventory[item] > 0)
        return game->storage_inventory[item] <
               PLEB_ITEM_STACK_LIMIT;
    return game_storage_used_slots(game) < PLEB_STORAGE_SLOTS;
}

static bool storage_put_one(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    uint8_t source_age;
    uint8_t source_progress;
    int previous_quantity;
    if (!game || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT ||
        game_inventory_quantity(game, owner, item) < 1 ||
        !storage_can_add(game, item))
        return false;
    source_age = game->item_age[owner][item];
    source_progress = game->repair_progress[owner][item];
    previous_quantity = game->storage_inventory[item];
    if (!pb_inventory_remove(game, owner, item, 1)) return false;
    game->storage_inventory[item]++;
    if (definition->family == PLEB_ITEM_FAMILY_TRANSFORMING)
        game->storage_age[item] =
            previous_quantity > 0 ?
            (uint8_t)pb_minimum_int(
                (int)game->storage_age[item], (int)source_age) :
            source_age;
    if (definition->repair_result >= 0)
        game->storage_repair_progress[item] =
            previous_quantity > 0 ?
            (uint8_t)pb_maximum_int(
                (int)game->storage_repair_progress[item],
                (int)source_progress) :
            source_progress;
    return true;
}

static bool storage_get_one(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    uint8_t stored_age;
    uint8_t stored_progress;
    uint8_t target_age;
    uint8_t target_progress;
    int target_quantity;
    if (!game || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT ||
        game->storage_inventory[item] < 1 ||
        !pb_inventory_can_add(game, owner, item, 1))
        return false;
    stored_age = game->storage_age[item];
    stored_progress = game->storage_repair_progress[item];
    target_age = game->item_age[owner][item];
    target_progress = game->repair_progress[owner][item];
    target_quantity = game->personal_inventory[owner][item];
    if (!pb_inventory_add(game, owner, item, 1)) return false;
    game->storage_inventory[item]--;
    if (definition->family == PLEB_ITEM_FAMILY_TRANSFORMING)
        game->item_age[owner][item] =
            target_quantity > 0 ?
            (uint8_t)pb_minimum_int(
                (int)target_age, (int)stored_age) :
            stored_age;
    if (definition->repair_result >= 0)
        game->repair_progress[owner][item] =
            target_quantity > 0 ?
            (uint8_t)pb_maximum_int(
                (int)target_progress, (int)stored_progress) :
            stored_progress;
    if (game->storage_inventory[item] == 0) {
        game->storage_age[item] = UINT8_C(0);
        game->storage_repair_progress[item] = UINT8_C(0);
    }
    return true;
}

game_event pb_service_store(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_store_entry *entry;
    const pleb_item_def *item;
    game_state staged;
    game_event equipped;
    int owner;
    if (!object || object->service != PLEB_SERVICE_STORE ||
        object->stock_count < 1)
        return GAME_EVENT_ERROR;
    entry = &object->stock[game->service_cursor];
    item = pleb_item(entry->item);
    owner = game->service_owner;
    if (!item || owner < 0 || owner >= PLEB_PARTY_COUNT)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        pleb_equipment_preview preview;
        if (game_equipment_preview(game, owner, entry->item, &preview))
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // BUY $%d SELL $%d // ATK %+d DEF %+d RES %+d.",
                item->name, entry->buy_price, entry->sell_price,
                preview.attack_after - preview.attack_before,
                preview.defense_after - preview.defense_before,
                preview.resistance_after - preview.resistance_before);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // BUY $%d SELL $%d // %s",
                item->name, entry->buy_price, entry->sell_price,
                item->description);
        return GAME_EVENT_CONFIRM;
    }
    if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (!pb_item_has_policy(item, PLEB_ITEM_SELLABLE) ||
            game_inventory_quantity(game, owner, entry->item) < 1) {
            pb_set_message(
                game,
                "The store only buys configured, sellable goods actually carried.");
            return GAME_EVENT_ERROR;
        }
        if (game->cash > PLEB_MAX_CASH - entry->sell_price) {
            pb_set_message(game, "Cash is at its cap; the sale is not applied.");
            return GAME_EVENT_ERROR;
        }
        staged = *game;
        if (!pb_inventory_remove(&staged, owner, entry->item, 1))
            return GAME_EVENT_ERROR;
        staged.cash += entry->sell_price;
        staged.event_serial++;
        if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
        *game = staged;
        (void)snprintf(
            game->message, sizeof game->message,
            "Sold %s from %s for the posted $%d refund.",
            item->name, game_custom_party_name(game, owner),
            entry->sell_price);
        return GAME_EVENT_CASH;
    }
    if (game->service_action != PLEB_SERVICE_PRIMARY &&
        game->service_action != PLEB_SERVICE_TERTIARY)
        return GAME_EVENT_ERROR;
    if (game->cash < entry->buy_price) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s costs $%d; only $%d is carried.",
            item->name, entry->buy_price, game->cash);
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (!pb_inventory_add(&staged, owner, entry->item, 1)) {
        pb_set_message(
            game,
            "Purchase rejected: that personal inventory has four occupied stacks.");
        return GAME_EVENT_ERROR;
    }
    staged.cash -= entry->buy_price;
    if (game->service_action == PLEB_SERVICE_TERTIARY) {
        staged.selected_item = entry->item;
        staged.inventory_owner = owner;
        staged.inventory_target = owner;
        equipped = pb_use_inventory_item(&staged, false);
        if (equipped != GAME_EVENT_EQUIP) {
            pb_set_message(
                game,
                "Equip-now rolled back: eligibility or return-space check failed.");
            return GAME_EVENT_ERROR;
        }
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    if (game->service_action == PLEB_SERVICE_TERTIARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Bought and equipped %s for %s at $%d.",
            item->name, game_custom_party_name(game, owner),
            entry->buy_price);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "Bought %s for $%d; %s carries it.",
            item->name, entry->buy_price,
            game_custom_party_name(game, owner));
    return game->service_action == PLEB_SERVICE_TERTIARY ?
           GAME_EVENT_EQUIP : GAME_EVENT_CASH;
}

static int service_bank_amount(const game_state *game, bool withdraw)
{
    static const int amounts[] = {10, 50, 100};
    if (!game) return 0;
    if (game->service_cursor >= 3)
        return withdraw ? game->bank_balance : game->cash;
    return amounts[game->service_cursor];
}

game_event pb_service_bank(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    game_state staged;
    int amount;
    bool withdraw;
    if (!object || object->service != PLEB_SERVICE_BANK)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "BANK // CASH $%d // BALANCE $%d // battle routing %s.",
            game->cash, game->bank_balance,
            game->auto_deposit ? "ON" : "OFF");
        return GAME_EVENT_CONFIRM;
    }
    if (game->service_action == PLEB_SERVICE_TERTIARY) {
        game->auto_deposit = !game->auto_deposit;
        game->event_serial++;
        (void)snprintf(
            game->message, sizeof game->message,
            "Remote battle-income deposit is now %s.",
            game->auto_deposit ? "ON" : "OFF");
        return GAME_EVENT_CONFIRM;
    }
    withdraw = game->service_action == PLEB_SERVICE_SECONDARY;
    if (!withdraw && game->service_action != PLEB_SERVICE_PRIMARY)
        return GAME_EVENT_ERROR;
    amount = service_bank_amount(game, withdraw);
    if (amount < 1) {
        pb_set_message(game, "That account side has nothing to transfer.");
        return GAME_EVENT_ERROR;
    }
    if ((!withdraw &&
         (game->cash < amount ||
          game->bank_balance > PLEB_MAX_CASH - amount)) ||
        (withdraw &&
         (game->bank_balance < amount ||
          game->cash > PLEB_MAX_CASH - amount))) {
        pb_set_message(
            game,
            "Bank transfer rejected: insufficient funds or destination cap.");
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (withdraw) {
        staged.bank_balance -= amount;
        staged.cash += amount;
    } else {
        staged.cash -= amount;
        staged.bank_balance += amount;
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s $%d // CASH $%d // BANK $%d.",
        withdraw ? "WITHDREW" : "DEPOSITED",
        amount, game->cash, game->bank_balance);
    return GAME_EVENT_CONFIRM;
}

game_event pb_service_storage(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_item_def *item = pleb_item(game->service_cursor);
    game_state staged;
    int owner = game->service_owner;
    if (!object || object->service != PLEB_SERVICE_STORAGE ||
        !item)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s // %s HAS %d // STORAGE %d // %d/%d stacks.",
            item->name, game_custom_party_name(game, owner),
            game_inventory_quantity(game, owner, game->service_cursor),
            game->storage_inventory[game->service_cursor],
            game_storage_used_slots(game), PLEB_STORAGE_SLOTS);
        return GAME_EVENT_CONFIRM;
    }
    staged = *game;
    if (game->service_action == PLEB_SERVICE_PRIMARY) {
        if (!storage_put_one(
                &staged, owner, game->service_cursor)) {
            pb_set_message(
                game,
                "Storage rejected that item: capacity, ownership, or delivery policy.");
            return GAME_EVENT_ERROR;
        }
    } else if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (!storage_get_one(
                &staged, owner, game->service_cursor)) {
            pb_set_message(
                game,
                "Retrieval rejected: nothing stored or no personal slot fits.");
            return GAME_EVENT_ERROR;
        }
    } else {
        pb_set_message(
            game,
            "Storage uses 1 STORE, 2 RETRIEVE, and 4 HELP.");
        return GAME_EVENT_CONFIRM;
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s one %s %s %s.",
        game->service_action == PLEB_SERVICE_PRIMARY ?
        "Stored" : "Retrieved",
        item->name,
        game->service_action == PLEB_SERVICE_PRIMARY ?
        "from" : "for",
        game_custom_party_name(game, owner));
    return GAME_EVENT_ITEM;
}

static bool condition_is_unusual(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition &&
           definition->cure == PLEB_CONDITION_CURE_SPECIALIST;
}

static bool member_needs_care(
    const pleb_party_member *member, bool specialist)
{
    if (!member) return false;
    if (specialist)
        return condition_is_unusual(member->condition);
    if (condition_is_unusual(member->condition)) return false;
    return member->hp < member->max_hp ||
           member->target_hp < member->max_hp ||
           member->pp < member->max_pp ||
           pb_condition_is_curable(member->condition);
}

void pb_apply_member_care(
    pleb_party_member *member, bool specialist)
{
    const pleb_condition_def *condition;
    if (!member) return;
    condition = pleb_condition_definition(member->condition);
    if (specialist) {
        if (condition &&
            condition->cure == PLEB_CONDITION_CURE_SPECIALIST)
            member->condition = PLEB_CONDITION_NONE;
        member->hp = pb_maximum_int(1, member->hp);
        member->target_hp = pb_maximum_int(1, member->target_hp);
    } else {
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        if (condition &&
            condition->cure == PLEB_CONDITION_CURE_ORDINARY)
            member->condition = PLEB_CONDITION_NONE;
    }
    member->guarding = false;
}

game_event pb_service_care(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    game_state staged;
    bool specialist;
    bool all;
    int count = 0;
    int index;
    int total;
    if (!object ||
        (object->service != PLEB_SERVICE_CLINIC &&
         object->service != PLEB_SERVICE_SPECIALIST))
        return GAME_EVENT_ERROR;
    specialist = object->service == PLEB_SERVICE_SPECIALIST;
    if (game->service_action == PLEB_SERVICE_HELP ||
        game->service_action == PLEB_SERVICE_TERTIARY) {
        pb_set_message(
            game,
            specialist ?
            "SPECIALIST // STRANGE, DIZZY, REROUTED, CHILLED // 1 one, 2 all." :
            "CLINIC // revives, restores HP/PP, cures ordinary conditions // 1 one, 2 all.");
        return GAME_EVENT_CONFIRM;
    }
    all = game->service_action == PLEB_SERVICE_SECONDARY;
    if (!all && game->service_action != PLEB_SERVICE_PRIMARY)
        return GAME_EVENT_ERROR;
    staged = *game;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if ((staged.joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0) ||
            (!all && index != staged.service_owner) ||
            !member_needs_care(&staged.party[index], specialist))
            continue;
        pb_apply_member_care(&staged.party[index], specialist);
        count++;
    }
    if (count < 1) {
        pb_set_message(
            game,
            specialist ?
            "No selected patient has an unusual condition." :
            condition_is_unusual(
                game->party[game->service_owner].condition) ?
            "That condition requires the lunar specialist." :
            "No selected patient needs ordinary clinic care.");
        return GAME_EVENT_ERROR;
    }
    total = object->service_price * count;
    if (game->cash < total) {
        (void)snprintf(
            game->message, sizeof game->message,
            "Care costs $%d for %d patient%s; only $%d is carried.",
            total, count, count == 1 ? "" : "s", game->cash);
        return GAME_EVENT_ERROR;
    }
    staged.cash -= total;
    staged.checkpoint_area = staged.area;
    staged.checkpoint_x = staged.player_x;
    staged.checkpoint_y = staged.player_y;
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s treated %d patient%s for $%d.",
        specialist ? "Specialist" : "Clinic",
        count, count == 1 ? "" : "s", total);
    return GAME_EVENT_HEAL;
}

game_event pb_service_remote(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_item_def *item = pleb_item(game->service_cursor);
    game_state staged;
    int amount;
    if (!object || object->service != PLEB_SERVICE_CHECKPOINT ||
        !item)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "PHONE // %u/%u remote calls used // 1 DEPOSIT, 2 DELIVER $%d, 3 CONTACT.",
            game->remote_service_uses,
            (unsigned int)PLEB_REMOTE_SERVICE_LIMIT,
            object->service_price);
        return GAME_EVENT_CONFIRM;
    }
    if (game->remote_service_uses >=
        PLEB_REMOTE_SERVICE_LIMIT) {
        pb_set_message(
            game,
            "Remote call limit reached. Lodging refreshes the service allowance.");
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (game->service_action == PLEB_SERVICE_PRIMARY) {
        amount = pb_minimum_int(
            staged.cash,
            PLEB_MAX_CASH - staged.bank_balance);
        if (amount < 1) {
            pb_set_message(
                game,
                "Remote deposit has no cash or bank capacity to move.");
            return GAME_EVENT_ERROR;
        }
        staged.cash -= amount;
        staged.bank_balance += amount;
    } else if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (staged.cash < object->service_price ||
            !storage_get_one(
                &staged, staged.service_owner,
                staged.service_cursor)) {
            pb_set_message(
                game,
                "Delivery failed safely: check fee, storage, policy, and personal capacity.");
            return GAME_EVENT_ERROR;
        }
        staged.cash -= object->service_price;
        amount = object->service_price;
    } else if (game->service_action == PLEB_SERVICE_TERTIARY) {
        amount = 0;
    } else {
        return GAME_EVENT_ERROR;
    }
    staged.remote_service_uses++;
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    if (game->service_action == PLEB_SERVICE_PRIMARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Remote deposit moved $%d; bank balance is $%d.",
            amount, game->bank_balance);
    else if (game->service_action == PLEB_SERVICE_SECONDARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Delivered %s to %s for $%d.",
            item->name,
            game_custom_party_name(game, game->service_owner), amount);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "CONTACT // %s", objective_hint(game));
    return game->service_action == PLEB_SERVICE_SECONDARY ?
           GAME_EVENT_ITEM : GAME_EVENT_CONFIRM;
}

game_event pb_resolve_service_action(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    if (!object) return GAME_EVENT_ERROR;
    switch (object->service) {
    case PLEB_SERVICE_CHECKPOINT:
        return pb_service_remote(game);
    case PLEB_SERVICE_STORE:
        return pb_service_store(game);
    case PLEB_SERVICE_BANK:
        return pb_service_bank(game);
    case PLEB_SERVICE_STORAGE:
        return pb_service_storage(game);
    case PLEB_SERVICE_CLINIC:
    case PLEB_SERVICE_SPECIALIST:
        return pb_service_care(game);
    case PLEB_SERVICE_HINT:
        (void)snprintf(
            game->message, sizeof game->message,
            "OBJECTIVE // %s", objective_hint(game));
        return GAME_EVENT_DIALOGUE;
    case PLEB_SERVICE_LODGING:
    case PLEB_SERVICE_NONE:
    case PLEB_SERVICE_KIND_COUNT:
        break;
    }
    return GAME_EVENT_ERROR;
}

game_event game_service_select_action(
    game_state *game, pleb_service_action action)
{
    if (!active_service(game) ||
        action < PLEB_SERVICE_PRIMARY ||
        action >= PLEB_SERVICE_ACTION_COUNT)
        return GAME_EVENT_NONE;
    game->service_action = action;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s service action selected. Enter confirms.",
        game_service_action_name(action));
    return GAME_EVENT_CONFIRM;
}

game_event pb_service_menu_move(
    game_state *game, int dx, int dy)
{
    const pleb_object_def *object = active_service(game);
    int cursor_count;
    if (!object) return GAME_EVENT_NONE;
    if (dx != 0 &&
        (object->service == PLEB_SERVICE_STORE ||
         object->service == PLEB_SERVICE_STORAGE ||
         object->service == PLEB_SERVICE_CLINIC ||
         object->service == PLEB_SERVICE_SPECIALIST ||
         object->service == PLEB_SERVICE_CHECKPOINT)) {
        game->service_owner = pb_next_joined(
            game, game->service_owner, dx > 0 ? 1 : -1);
        game->selected_party = game->service_owner;
    }
    if (object->service == PLEB_SERVICE_STORE)
        cursor_count = object->stock_count;
    else if (object->service == PLEB_SERVICE_BANK)
        cursor_count = 4;
    else if (object->service == PLEB_SERVICE_STORAGE ||
             object->service == PLEB_SERVICE_CHECKPOINT)
        cursor_count = PLEB_INVENTORY_COUNT;
    else
        cursor_count = 1;
    if (dy != 0 && cursor_count > 1) {
        game->service_cursor =
            (game->service_cursor +
             (dy > 0 ? 1 : cursor_count - 1)) %
            cursor_count;
    } else if (dy != 0 &&
               (object->service == PLEB_SERVICE_CLINIC ||
                object->service == PLEB_SERVICE_SPECIALIST)) {
        game->service_owner = pb_next_joined(
            game, game->service_owner, dy > 0 ? 1 : -1);
        game->selected_party = game->service_owner;
    }
    return GAME_EVENT_CURSOR;
}
